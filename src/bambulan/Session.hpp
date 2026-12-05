// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

// A connection to a Bambu printer's local MQTT broker (TLS, port 8883), for printers in LAN Only mode
// with Developer Mode on (decision record 0005).
//
// The printer's certificate is checked properly: it must chain to a trusted Bambu CA and carry the
// printer's serial number as its name (sent as SNI). If a printer's CA is not bundled, the user can
// instead trust that one printer's public key (a pin, as shown after a failed check). Verification is
// never switched off.
//
// Single-threaded: call everything from one thread. poll() runs the I/O.

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace BambuLan {

struct PrinterAddress
{
    std::string ip;
    std::string serial;
    std::string access_code;
};

struct Trust
{
    // PEM file with the CA certificates to trust.
    std::string ca_file;
    // Instead of the CA: the printer's public key pin, "sha256//<base64>". Empty to use the CA.
    std::string pinned_key;
};

class Session
{
public:
    Session(PrinterAddress printer, Trust trust);
    ~Session();
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;

    // Connects, checks the certificate, logs in and subscribes to the printer's reports.
    bool open(std::string &error, int timeout_ms = 15000);
    // Publishes a command on the printer's request topic.
    bool send(const std::string &json, std::string &error, uint8_t qos = 1);
    // Runs I/O for up to timeout_ms, handing each report to on_report. Returns false once the connection
    // is lost (error says why); a quiet printer is not an error.
    bool poll(int timeout_ms, const std::function<void(const std::string &)> &on_report, std::string &error);
    void close();
    bool is_open() const;

    // The printer certificate seen in the last handshake, even a rejected one: its public key pin and
    // subject. Use the pin to trust a printer whose CA is not bundled.
    const std::string &peer_pin() const;
    const std::string &peer_subject() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace BambuLan
