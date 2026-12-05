// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

// Minimal MQTT 3.1.1 packet encoding and decoding: what a Bambu printer's local broker needs
// (CONNECT, SUBSCRIBE, PUBLISH at QoS 0/1, PUBACK, PING, DISCONNECT). No I/O here.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace BambuLan {
namespace Mqtt {

using Bytes = std::vector<uint8_t>;

enum class Type : uint8_t {
    Connect = 1, ConnAck = 2, Publish = 3, PubAck = 4, Subscribe = 8, SubAck = 9,
    PingReq = 12, PingResp = 13, Disconnect = 14,
};

// Remaining Length field: 1 to 4 bytes, 7 bits each. Values above 268435455 cannot be encoded.
void append_remaining_length(Bytes &out, size_t len);

Bytes connect(const std::string &client_id, const std::string &username, const std::string &password, uint16_t keepalive_s);
Bytes subscribe(uint16_t packet_id, const std::string &topic, uint8_t qos);
Bytes publish(const std::string &topic, const std::string &payload, uint8_t qos, uint16_t packet_id);
Bytes puback(uint16_t packet_id);
Bytes pingreq();
Bytes disconnect();

struct Packet
{
    Type     type { Type::Connect };
    uint8_t  flags { 0 };   // low nibble of the fixed header
    Bytes    body;          // variable header and payload

    // PUBLISH
    std::string topic() const;
    std::string payload() const;
    uint8_t     qos() const { return uint8_t((flags >> 1) & 3); }
    // PUBLISH with QoS > 0, PUBACK, SUBACK
    uint16_t    packet_id() const;
    // CONNACK return code (0 = accepted), SUBACK first return code (0x80 = failure)
    uint8_t     return_code() const;
};

// Splits a byte stream into packets. Feed it whatever arrives; it keeps partial packets.
class Decoder
{
public:
    void                  feed(const uint8_t *data, size_t len);
    std::optional<Packet> next();
    // Set when the stream is not valid MQTT; no further packets come out.
    bool                  broken() const { return m_broken; }

private:
    Bytes  m_buf;
    size_t m_pos { 0 };
    bool   m_broken { false };
};

std::string connack_message(uint8_t code);

} // namespace Mqtt
} // namespace BambuLan
