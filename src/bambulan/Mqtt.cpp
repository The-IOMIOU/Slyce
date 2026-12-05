// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "Mqtt.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

namespace BambuLan {
namespace Mqtt {

namespace {

void append_u16(Bytes &out, uint16_t v)
{
    out.push_back(uint8_t(v >> 8));
    out.push_back(uint8_t(v & 0xFF));
}

void append_string(Bytes &out, const std::string &s)
{
    if (s.size() > 0xFFFF)
        throw std::length_error("MQTT string longer than 65535 bytes");
    append_u16(out, uint16_t(s.size()));
    out.insert(out.end(), s.begin(), s.end());
}

Bytes packet(uint8_t first_byte, const Bytes &body)
{
    Bytes out;
    out.reserve(body.size() + 5);
    out.push_back(first_byte);
    append_remaining_length(out, body.size());
    out.insert(out.end(), body.begin(), body.end());
    return out;
}

uint16_t read_u16(const Bytes &b, size_t at) { return at + 1 < b.size() ? uint16_t((b[at] << 8) | b[at + 1]) : 0; }

} // namespace

void append_remaining_length(Bytes &out, size_t len)
{
    if (len > 268435455)
        throw std::length_error("MQTT packet too large");
    do {
        uint8_t byte = uint8_t(len % 128);
        len /= 128;
        if (len > 0)
            byte |= 0x80;
        out.push_back(byte);
    } while (len > 0);
}

Bytes connect(const std::string &client_id, const std::string &username, const std::string &password, uint16_t keepalive_s)
{
    Bytes body;
    append_string(body, "MQTT");
    body.push_back(4); // protocol level 3.1.1
    uint8_t flags = 0x02; // clean session
    if (! username.empty())
        flags |= 0x80;
    if (! password.empty())
        flags |= 0x40;
    body.push_back(flags);
    append_u16(body, keepalive_s);
    append_string(body, client_id);
    if (! username.empty())
        append_string(body, username);
    if (! password.empty())
        append_string(body, password);
    return packet(0x10, body);
}

Bytes subscribe(uint16_t packet_id, const std::string &topic, uint8_t qos)
{
    Bytes body;
    append_u16(body, packet_id);
    append_string(body, topic);
    body.push_back(qos & 3);
    return packet(0x82, body);
}

Bytes publish(const std::string &topic, const std::string &payload, uint8_t qos, uint16_t packet_id)
{
    Bytes body;
    append_string(body, topic);
    if (qos > 0)
        append_u16(body, packet_id);
    body.insert(body.end(), payload.begin(), payload.end());
    return packet(uint8_t(0x30 | ((qos & 3) << 1)), body);
}

Bytes puback(uint16_t packet_id)
{
    Bytes body;
    append_u16(body, packet_id);
    return packet(0x40, body);
}

Bytes pingreq() { return { 0xC0, 0x00 }; }
Bytes disconnect() { return { 0xE0, 0x00 }; }

std::string Packet::topic() const
{
    if (type != Type::Publish || body.size() < 2)
        return {};
    const size_t len = read_u16(body, 0);
    return 2 + len <= body.size() ? std::string(body.begin() + 2, body.begin() + 2 + len) : std::string();
}

std::string Packet::payload() const
{
    if (type != Type::Publish || body.size() < 2)
        return {};
    size_t at = 2 + read_u16(body, 0) + (qos() > 0 ? 2 : 0);
    return at <= body.size() ? std::string(body.begin() + at, body.end()) : std::string();
}

uint16_t Packet::packet_id() const
{
    if (type == Type::Publish)
        return qos() > 0 ? read_u16(body, 2 + read_u16(body, 0)) : 0;
    return read_u16(body, 0);
}

uint8_t Packet::return_code() const
{
    if (type == Type::ConnAck)
        return body.size() >= 2 ? body[1] : 0xFF;
    if (type == Type::SubAck)
        return body.size() >= 3 ? body[2] : 0x80;
    return 0;
}

void Decoder::feed(const uint8_t *data, size_t len)
{
    if (m_pos > 0 && m_pos == m_buf.size()) {
        m_buf.clear();
        m_pos = 0;
    }
    m_buf.insert(m_buf.end(), data, data + len);
}

std::optional<Packet> Decoder::next()
{
    if (m_broken || m_buf.size() - m_pos < 2)
        return std::nullopt;
    // Remaining Length
    size_t len = 0, mult = 1, at = m_pos + 1;
    for (int i = 0;; ++i) {
        if (at >= m_buf.size())
            return std::nullopt; // need more bytes
        if (i == 4) {
            m_broken = true;
            return std::nullopt;
        }
        const uint8_t b = m_buf[at++];
        len += size_t(b & 0x7F) * mult;
        mult *= 128;
        if ((b & 0x80) == 0)
            break;
    }
    if (m_buf.size() - at < len)
        return std::nullopt;
    Packet p;
    const uint8_t first = m_buf[m_pos];
    const uint8_t type  = uint8_t(first >> 4);
    if (type == 0 || type == 15) {
        m_broken = true;
        return std::nullopt;
    }
    p.type  = Type(type);
    p.flags = uint8_t(first & 0x0F);
    p.body.assign(m_buf.begin() + at, m_buf.begin() + at + len);
    m_pos = at + len;
    // Drop consumed bytes now and then, so a long session does not grow the buffer.
    if (m_pos > 65536) {
        m_buf.erase(m_buf.begin(), m_buf.begin() + m_pos);
        m_pos = 0;
    }
    return p;
}

std::string connack_message(uint8_t code)
{
    switch (code) {
    case 0: return "accepted";
    case 1: return "unacceptable protocol version";
    case 2: return "client id rejected";
    case 3: return "server unavailable";
    case 4: return "bad user name or password (check the access code)";
    case 5: return "not authorised";
    default: return "unknown CONNACK code " + std::to_string(code);
    }
}

} // namespace Mqtt
} // namespace BambuLan
