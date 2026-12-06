// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "Session.hpp"

#include "Commands.hpp"
#include "Mqtt.hpp"
#include "Tls.hpp"

#include <boost/asio/connect.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/address.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/asio/write.hpp>

#include <openssl/ssl.h>
#include <openssl/x509.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <utility>

namespace BambuLan {

namespace asio = boost::asio;
namespace ssl  = boost::asio::ssl;
using tcp      = boost::asio::ip::tcp;
using Clock    = std::chrono::steady_clock;

namespace {
constexpr uint16_t kPort      = 8883;
constexpr uint16_t kKeepalive = 60; // seconds
} // namespace

struct Session::Impl
{
    PrinterAddress printer;
    Trust          trust;

    asio::io_context                      io;
    ssl::context                          ctx { ssl::context::tls_client };
    std::unique_ptr<ssl::stream<tcp::socket>> stream;

    Mqtt::Decoder           decoder;
    std::array<uint8_t, 16384> rbuf {};
    bool                    reading { false };
    bool                    open { false };
    bool                    failed { false };
    std::string             fail_reason;
    std::deque<std::string> reports;
    bool                    got_connack { false }, got_suback { false };
    uint8_t                 connack_code { 0xFF }, suback_code { 0x80 };
    uint16_t                next_packet_id { 1 };
    Clock::time_point       last_send;
    std::string             pin, subject;

    uint16_t packet_id()
    {
        uint16_t id = next_packet_id++;
        if (next_packet_id == 0)
            next_packet_id = 1;
        return id;
    }

    void fail(const std::string &why)
    {
        if (! failed) {
            failed      = true;
            fail_reason = why;
        }
        open = false;
    }

    // Runs the io_context until done() or the deadline. Returns false on timeout.
    bool run_until(const std::function<bool()> &done, Clock::time_point deadline)
    {
        while (! done()) {
            if (failed)
                return true;
            const auto now = Clock::now();
            if (now >= deadline)
                return false;
            io.restart();
            io.run_one_for(deadline - now);
        }
        return true;
    }

    void start_read()
    {
        if (reading || ! stream)
            return;
        reading = true;
        stream->async_read_some(asio::buffer(rbuf), [this](const boost::system::error_code &ec, size_t n) {
            reading = false;
            if (ec) {
                fail(ec == asio::error::eof || ec == ssl::error::stream_truncated ? "the printer closed the connection" : ec.message());
                return;
            }
            decoder.feed(rbuf.data(), n);
            while (auto p = decoder.next())
                handle(*p);
            if (decoder.broken())
                fail("the printer sent data that is not MQTT");
            else
                start_read();
        });
    }

    void handle(const Mqtt::Packet &p)
    {
        switch (p.type) {
        case Mqtt::Type::ConnAck:
            got_connack  = true;
            connack_code = p.return_code();
            break;
        case Mqtt::Type::SubAck:
            got_suback  = true;
            suback_code = p.return_code();
            break;
        case Mqtt::Type::Publish:
            if (p.qos() == 1)
                write_async(Mqtt::puback(p.packet_id()));
            reports.push_back(p.payload());
            break;
        default: break; // PUBACK, PINGRESP
        }
    }

    // Writes are queued and sent one at a time; the read keeps running alongside.
    std::deque<Mqtt::Bytes> wqueue;
    bool                    writing { false };

    void write_async(Mqtt::Bytes bytes)
    {
        wqueue.push_back(std::move(bytes));
        pump_writes();
    }

    void pump_writes()
    {
        if (writing || wqueue.empty() || ! stream || failed)
            return;
        writing   = true;
        last_send = Clock::now();
        asio::async_write(*stream, asio::buffer(wqueue.front()), [this](const boost::system::error_code &ec, size_t) {
            writing = false;
            wqueue.pop_front();
            if (ec) {
                fail(ec.message());
                return;
            }
            pump_writes();
        });
    }

    bool flush(Clock::time_point deadline) { return run_until([this] { return wqueue.empty() && ! writing; }, deadline); }
};

Session::Session(PrinterAddress printer, Trust trust) : m(std::make_unique<Impl>())
{
    m->printer = std::move(printer);
    m->trust   = std::move(trust);
}

Session::~Session() { close(); }

bool Session::is_open() const { return m->open; }
const std::string &Session::peer_pin() const { return m->pin; }
const std::string &Session::peer_subject() const { return m->subject; }

bool Session::open(std::string &error, int timeout_ms)
{
    close();
    m->failed = false;
    m->fail_reason.clear();
    m->decoder        = Mqtt::Decoder();
    m->got_connack    = m->got_suback = false;
    m->pin.clear();
    m->subject.clear();
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);

    boost::system::error_code ec;
    const auto addr = asio::ip::make_address(m->printer.ip, ec);
    if (ec) {
        error = "not an IP address: " + m->printer.ip;
        return false;
    }
    if (m->printer.serial.empty() || m->printer.access_code.empty()) {
        error = "the printer's serial number and access code are both needed";
        return false;
    }

    m->ctx = ssl::context(ssl::context::tls_client);
    std::string tls_error;
    if (! configure_trust(m->ctx.native_handle(), m->trust.ca_file, m->trust.pinned_key, tls_error)) {
        error = tls_error;
        return false;
    }
    m->stream = std::make_unique<ssl::stream<tcp::socket>>(m->io, m->ctx);
    SSL *ssl  = m->stream->native_handle();
    prepare_connection(ssl, m->printer.serial, m->trust.pinned_key, &m->pin, &m->subject);

    // TCP connect
    bool done = false;
    m->stream->lowest_layer().async_connect(tcp::endpoint(addr, kPort), [&](const boost::system::error_code &e) { ec = e; done = true; });
    if (! m->run_until([&] { return done; }, deadline)) {
        error = "no answer from " + m->printer.ip + ":8883 (is the printer on, in LAN Only mode with Developer Mode on?)";
        close();
        return false;
    }
    if (ec) {
        error = "cannot connect to " + m->printer.ip + ":8883: " + ec.message();
        close();
        return false;
    }

    // TLS handshake, with the certificate check
    done = false;
    m->stream->async_handshake(ssl::stream_base::client, [&](const boost::system::error_code &e) { ec = e; done = true; });
    if (! m->run_until([&] { return done; }, deadline)) {
        error = "TLS handshake timed out";
        close();
        return false;
    }
    if (ec) {
        error = m->trust.pinned_key.empty() ? "the printer's certificate was not accepted (" + verify_failure(ssl, ec.message()) + ")"
                                            : std::string("the printer's key does not match the trusted pin");
        close();
        return false;
    }
    if (! m->trust.pinned_key.empty() && m->pin != m->trust.pinned_key) {
        error = "the printer's key does not match the trusted pin";
        close();
        return false;
    }

    // MQTT login and subscription
    std::random_device rd;
    const std::string client_id = "slyce-" + std::to_string(rd() % 1000000);
    m->start_read();
    m->write_async(Mqtt::connect(client_id, "bblp", m->printer.access_code, kKeepalive));
    if (! m->run_until([&] { return m->got_connack; }, deadline) || m->failed) {
        error = m->failed ? m->fail_reason : "the printer did not answer the MQTT login";
        close();
        return false;
    }
    if (m->connack_code != 0) {
        error = "login refused: " + Mqtt::connack_message(m->connack_code);
        close();
        return false;
    }
    m->write_async(Mqtt::subscribe(m->packet_id(), report_topic(m->printer.serial), 0));
    if (! m->run_until([&] { return m->got_suback; }, deadline) || m->failed) {
        error = m->failed ? m->fail_reason : "the printer did not confirm the subscription";
        close();
        return false;
    }
    if (m->suback_code == 0x80) {
        error = "the printer refused the subscription to " + report_topic(m->printer.serial) + " (wrong serial number?)";
        close();
        return false;
    }
    m->open = true;
    return true;
}

bool Session::send(const std::string &json, std::string &error, uint8_t qos)
{
    if (! m->open) {
        error = m->failed ? m->fail_reason : "not connected";
        return false;
    }
    m->write_async(Mqtt::publish(request_topic(m->printer.serial), json, qos, qos > 0 ? m->packet_id() : 0));
    if (! m->flush(Clock::now() + std::chrono::seconds(10)) || m->failed) {
        error = m->failed ? m->fail_reason : "sending timed out";
        return false;
    }
    return true;
}

bool Session::poll(int timeout_ms, const std::function<void(const std::string &)> &on_report, std::string &error)
{
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    while (m->open) {
        if (Clock::now() - m->last_send > std::chrono::seconds(kKeepalive / 2))
            m->write_async(Mqtt::pingreq());
        m->start_read();
        const auto now = Clock::now();
        if (now >= deadline && m->reports.empty())
            break;
        if (m->reports.empty()) {
            m->io.restart();
            m->io.run_one_for(std::min<Clock::duration>(deadline - now, std::chrono::seconds(1)));
        }
        while (! m->reports.empty()) {
            std::string r = std::move(m->reports.front());
            m->reports.pop_front();
            if (on_report)
                on_report(r);
        }
        if (m->failed)
            break;
    }
    if (m->failed) {
        error = m->fail_reason;
        return false;
    }
    return m->open;
}

void Session::close()
{
    if (m->stream) {
        if (m->open) {
            m->write_async(Mqtt::disconnect());
            m->flush(Clock::now() + std::chrono::seconds(2));
        }
        boost::system::error_code ignored;
        m->stream->lowest_layer().close(ignored);
        m->io.restart();
        m->io.poll(); // let cancelled handlers finish before the stream goes away
        m->stream.reset();
    }
    m->open    = false;
    m->reading = false;
    m->writing = false;
    m->wqueue.clear();
    m->reports.clear();
}

} // namespace BambuLan
