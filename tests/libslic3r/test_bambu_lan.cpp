// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
// The Bambu LAN protocol pieces that need no printer: MQTT packets and the command/report JSON.
#include "bambulan/Commands.hpp"
#include "bambulan/Mqtt.hpp"
#include "bambulan/Store.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <nlohmann/json.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <system_error>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace BambuLan;
using Mqtt::Bytes;

TEST_CASE("MQTT remaining lengths use 7 bits per byte", "[BambuLan]")
{
    const auto [len, expected] = GENERATE(table<size_t, Bytes>({
        { 0, { 0x00 } },
        { 127, { 0x7F } },
        { 128, { 0x80, 0x01 } },
        { 16383, { 0xFF, 0x7F } },
        { 16384, { 0x80, 0x80, 0x01 } },
        { 268435455, { 0xFF, 0xFF, 0xFF, 0x7F } },
    }));
    Bytes out;
    Mqtt::append_remaining_length(out, len);
    CHECK(out == expected);
}

TEST_CASE("An MQTT CONNECT carries the 3.1.1 header, clean session and the credentials", "[BambuLan]")
{
    const Bytes expected = { 0x10, 19,                                   // CONNECT, remaining length
                             0x00, 0x04, 'M', 'Q', 'T', 'T', 0x04,       // protocol name and level
                             0xC2, 0x00, 60,                             // user + password + clean session, keepalive
                             0x00, 0x01, 'c', 0x00, 0x01, 'u', 0x00, 0x01, 'p' };
    CHECK(Mqtt::connect("c", "u", "p", 60) == expected);
}

TEST_CASE("Packets split across reads decode once complete", "[BambuLan]")
{
    const std::string payload(300, 'x'); // long enough for a two-byte remaining length
    const Bytes       wire = Mqtt::publish("device/SN/report", payload, 1, 0x1234);

    Mqtt::Decoder dec;
    for (size_t i = 0; i + 1 < wire.size(); ++i) {
        dec.feed(&wire[i], 1);
        REQUIRE_FALSE(dec.next().has_value());
    }
    dec.feed(&wire.back(), 1);
    const auto p = dec.next();
    REQUIRE(p.has_value());
    CHECK(p->type == Mqtt::Type::Publish);
    CHECK(p->qos() == 1);
    CHECK(p->topic() == "device/SN/report");
    CHECK(p->payload() == payload);
    CHECK(p->packet_id() == 0x1234);
    CHECK_FALSE(dec.next().has_value());
}

TEST_CASE("Several packets in one read come out in order", "[BambuLan]")
{
    Bytes wire = { 0x20, 0x02, 0x00, 0x05 };                    // CONNACK, refused: not authorised
    const Bytes suback = { 0x90, 0x03, 0x00, 0x01, 0x80 };      // SUBACK, failure
    const Bytes pub    = Mqtt::publish("t", "{}", 0, 0);
    wire.insert(wire.end(), suback.begin(), suback.end());
    wire.insert(wire.end(), pub.begin(), pub.end());

    Mqtt::Decoder dec;
    dec.feed(wire.data(), wire.size());
    auto a = dec.next(), b = dec.next(), c = dec.next();
    REQUIRE(a.has_value());
    REQUIRE(b.has_value());
    REQUIRE(c.has_value());
    CHECK(a->type == Mqtt::Type::ConnAck);
    CHECK(a->return_code() == 5);
    CHECK(b->type == Mqtt::Type::SubAck);
    CHECK(b->return_code() == 0x80);
    CHECK(c->payload() == "{}");
    CHECK(c->qos() == 0);
}

TEST_CASE("A stream that is not MQTT is reported broken", "[BambuLan]")
{
    const Bytes junk = { 0x00, 0x00 };
    Mqtt::Decoder dec;
    dec.feed(junk.data(), junk.size());
    CHECK_FALSE(dec.next().has_value());
    CHECK(dec.broken());
}

TEST_CASE("The print command names the uploaded file and the plate", "[BambuLan]")
{
    Sequence          seq;
    ProjectFileParams p;
    p.file_name = "raft brim.gcode.3mf";
    p.plate     = 2;

    const auto first  = nlohmann::json::parse(cmd_pushall(seq));
    const auto j      = nlohmann::json::parse(cmd_project_file(seq, p));
    CHECK(first["pushing"]["command"] == "pushall");
    CHECK(first["pushing"]["sequence_id"] == "1");
    const auto &print = j["print"];
    CHECK(print["sequence_id"] == "2");
    CHECK(print["command"] == "project_file");
    CHECK(print["param"] == "Metadata/plate_2.gcode");
    CHECK(print["url"] == "ftp:///raft brim.gcode.3mf");
    CHECK(print["subtask_name"] == "raft brim.gcode.3mf");
    CHECK(print["use_ams"] == false);
    CHECK(print["bed_levelling"] == true);
}

TEST_CASE("An AMS mapping is sent as a JSON array", "[BambuLan]")
{
    Sequence          seq;
    ProjectFileParams p;
    p.file_name   = "a.gcode.3mf";
    p.use_ams     = true;
    p.ams_mapping = "[0, -1]";
    const auto j  = nlohmann::json::parse(cmd_project_file(seq, p));
    REQUIRE(j["print"]["ams_mapping"].is_array());
    CHECK(j["print"]["ams_mapping"][0] == 0);
    CHECK(j["print"]["ams_mapping"][1] == -1);
    CHECK(j["print"]["use_ams"] == true);
}

TEST_CASE("Partial status reports merge into one state", "[BambuLan]")
{
    // P1-series printers send only the fields that changed.
    Status st;
    CHECK(st.merge_report(R"({"print":{"command":"push_status","gcode_state":"RUNNING","mc_percent":42,"layer_num":10,"total_layer_num":100}})"));
    CHECK(st.merge_report(R"({"print":{"command":"push_status","nozzle_temper":219.6,"nozzle_target_temper":220}})"));
    CHECK_FALSE(st.merge_report("not json"));
    CHECK_FALSE(st.merge_report(R"({"info":{}})"));
    REQUIRE(st.gcode_state.has_value());
    CHECK(*st.gcode_state == "RUNNING");
    REQUIRE(st.percent.has_value());
    CHECK(*st.percent == 42);
    REQUIRE(st.layer.has_value());
    CHECK(*st.layer == 10);
    const std::string s = st.summary();
    CHECK(s.find("RUNNING") != std::string::npos);
    CHECK(s.find("42%") != std::string::npos);
    CHECK(s.find("layer 10/100") != std::string::npos);
}

TEST_CASE("The chamber light command carries every ledctrl field", "[BambuLan]")
{
    Sequence   seq;
    const auto j = nlohmann::json::parse(cmd_chamber_light(seq, true));
    const auto &sys = j["system"];
    CHECK(sys["command"] == "ledctrl");
    CHECK(sys["led_node"] == "chamber_light");
    CHECK(sys["led_mode"] == "on");
    // Only used when flashing, but the printer expects them present.
    CHECK(sys.contains("led_on_time"));
    CHECK(sys.contains("led_off_time"));
    CHECK(sys.contains("loop_times"));
    CHECK(sys.contains("interval_time"));
    CHECK(nlohmann::json::parse(cmd_chamber_light(seq, false))["system"]["led_mode"] == "off");
}

TEST_CASE("A reply to a system command is read for its result", "[BambuLan]")
{
    Status st;
    CHECK(st.merge_report(R"({"system":{"sequence_id":"3","command":"ledctrl","led_node":"chamber_light","result":"SUCCESS"}})"));
    REQUIRE(st.command.has_value());
    CHECK(*st.command == "ledctrl");
    REQUIRE(st.result.has_value());
    CHECK(*st.result == "SUCCESS");
    CHECK_FALSE(st.gcode_state.has_value());
}

TEST_CASE("Paired printers survive a save and load, without the access code", "[BambuLan]")
{
    const std::string path = (std::filesystem::temp_directory_path() / ("slyce-book-" + std::to_string(std::random_device {}()) + ".json")).string();
    PrinterBook book;
    book.upsert({ "01P00A000000001", "192.168.0.10", "Workshop", "" });
    book.upsert({ "01P00A000000002", "192.168.0.11", "", "sha256//abc=" });
    book.upsert({ "01P00A000000001", "192.168.0.99", "", "" }); // moved: new address, name kept
    book.default_serial = "01P00A000000002";
    std::string err;
    REQUIRE(book.save(path, err));

    const PrinterBook back = PrinterBook::load(path);
    std::error_code   ec;
    std::filesystem::remove(path, ec);
    REQUIRE(back.printers.size() == 2);
    const SavedPrinter *a = back.find("01P00A000000001");
    REQUIRE(a != nullptr);
    CHECK(a->ip == "192.168.0.99");
    CHECK(a->name == "Workshop");
    REQUIRE(back.default_printer() != nullptr);
    CHECK(back.default_printer()->serial == "01P00A000000002");
    CHECK(back.default_printer()->pin == "sha256//abc=");
}

TEST_CASE("The printer book file holds no access code", "[BambuLan]")
{
    const std::string path = (std::filesystem::temp_directory_path() / ("slyce-book-" + std::to_string(std::random_device {}()) + ".json")).string();
    PrinterBook book;
    book.upsert({ "01P00A000000003", "192.168.0.12", "", "" });
    std::string err;
    REQUIRE(book.save(path, err));
    std::ifstream     in(path);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    std::error_code ec;
    std::filesystem::remove(path, ec);
    CHECK(text.find("access") == std::string::npos);
    CHECK(text.find("code") == std::string::npos);
}

TEST_CASE("A missing printer book loads empty", "[BambuLan]")
{
    const PrinterBook book = PrinterBook::load("Z:/does/not/exist/bambu-lan.json");
    CHECK(book.printers.empty());
    CHECK(book.default_printer() == nullptr);
}

// Touches the real credential store, so it is hidden from normal runs: run with "[BambuLanStore]".
TEST_CASE("Access codes round-trip through the credential store", "[.][BambuLanStore]")
{
    if (! credential_store_available())
        SKIP("no credential store on this system");
    const std::string serial = "SLYCE-TEST-" + std::to_string(std::random_device {}());
    std::string       err;
    REQUIRE(save_access_code(serial, "12345678", err));
    const auto code = load_access_code(serial);
    REQUIRE(code.has_value());
    CHECK(*code == "12345678");
    CHECK(delete_access_code(serial));
    CHECK_FALSE(load_access_code(serial).has_value());
}
