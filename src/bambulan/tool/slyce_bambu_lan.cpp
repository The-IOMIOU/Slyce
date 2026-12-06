// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
//
// slyce-bambu-lan: talk to a Bambu printer over the local network (LAN Only mode + Developer Mode).
// A developer tool until the printer agent and the new UI land (decision record 0005).

#include "../Commands.hpp"
#include "../Ftps.hpp"
#include "../Session.hpp"
#include "../Store.hpp"

#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

#ifndef BAMBULAN_DEFAULT_CA
#define BAMBULAN_DEFAULT_CA ""
#endif

using namespace BambuLan;

namespace {

int usage()
{
    std::cerr <<
        "usage: slyce-bambu-lan [--ip <address>] [--serial <serial>] [--ca <pem> | --pin sha256//...] <command>\n"
        "\n"
        "first time, once per printer:\n"
        "  pair --ip <address> --serial <serial> [--name <name>]\n"
        "                              check the access code and remember the printer; the code goes\n"
        "                              into the system credential store, so it is not asked again\n"
        "\n"
        "then (the paired printer is used when --serial is left out):\n"
        "  status                      show the printer's state\n"
        "  watch                       keep showing the state until Ctrl+C\n"
        "  print <file.gcode.3mf>      upload and start printing\n"
        "        [--plate N] [--no-level] [--timelapse] [--ams <mapping, e.g. [0]>]\n"
        "  upload <file>               upload only\n"
        "  pause | resume | stop       control the running print\n"
        "  light on | light off        switch the chamber light (a harmless test of commands)\n"
        "  printers                    list paired printers\n"
        "  forget [--serial <serial>]  remove a printer and its saved access code\n"
        "\n"
        "The printer must be in LAN Only mode with Developer Mode on for commands; status works without.\n"
        "SLYCE_BAMBU_CODE, when set, is used instead of the saved access code.\n";
    return 2;
}

// Reads a line without showing it on the screen.
std::string read_secret()
{
    std::string line;
#ifdef _WIN32
    HANDLE in   = GetStdHandle(STD_INPUT_HANDLE);
    DWORD  mode = 0;
    const bool console = GetConsoleMode(in, &mode) != 0;
    if (console)
        SetConsoleMode(in, mode & ~DWORD(ENABLE_ECHO_INPUT));
    std::getline(std::cin, line);
    if (console)
        SetConsoleMode(in, mode);
#else
    termios old {};
    const bool tty = tcgetattr(STDIN_FILENO, &old) == 0;
    if (tty) {
        termios quiet = old;
        quiet.c_lflag &= ~tcflag_t(ECHO);
        tcsetattr(STDIN_FILENO, TCSANOW, &quiet);
    }
    std::getline(std::cin, line);
    if (tty)
        tcsetattr(STDIN_FILENO, TCSANOW, &old);
#endif
    std::cout << std::endl;
    return line;
}

std::string base_name(const std::string &path)
{
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool wait_for_state(Session &s, Status &st, int seconds, std::string &err)
{
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < until) {
        if (! s.poll(500, [&](const std::string &r) { st.merge_report(r); }, err))
            return false;
        if (st.gcode_state)
            return true;
    }
    err = "no status report within " + std::to_string(seconds) + " s";
    return false;
}

// Waits for the printer's answer to a command, by its name. Each report is looked at on its own: the
// answer is usually followed at once by a status report that carries a different command name.
bool wait_for_reply(Session &s, Status &st, const std::string &command, int seconds, std::string &err)
{
    std::optional<std::string> result, reason;
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < until && ! result) {
        if (! s.poll(500, [&](const std::string &r) {
                Status one;
                if (one.merge_report(r) && one.command && *one.command == command && one.result && ! result) {
                    result = one.result;
                    reason = one.reason;
                }
                st.merge_report(r);
            }, err))
            return false;
    }
    if (! result) {
        err = "no answer to " + command + " within " + std::to_string(seconds) + " s (it may still have worked; check the printer)";
        return false;
    }
    std::string res = *result;
    for (char &ch : res)
        ch = char(std::tolower((unsigned char) ch));
    if (res == "success")
        return true;
    err = "the printer answered " + *result + (reason && ! reason->empty() ? " (" + *reason + ")" : "");
    return false;
}

} // namespace

int main(int argc, char **argv)
{
    PrinterAddress printer;
    Trust          trust;
    trust.ca_file = BAMBULAN_DEFAULT_CA;
    std::vector<std::string> args;
    ProjectFileParams        pf;
    std::string              name;

    for (int i = 1; i < argc; ++i) {
        const std::string a    = argv[i];
        auto              next = [&](std::string &out) {
            if (i + 1 >= argc)
                return false;
            out = argv[++i];
            return true;
        };
        std::string v;
        if (a == "--ip") { if (! next(printer.ip)) return usage(); }
        else if (a == "--serial") { if (! next(printer.serial)) return usage(); }
        else if (a == "--ca") { if (! next(trust.ca_file)) return usage(); }
        else if (a == "--pin") { if (! next(trust.pinned_key)) return usage(); }
        else if (a == "--name") { if (! next(name)) return usage(); }
        else if (a == "--plate") { if (! next(v)) return usage(); pf.plate = std::atoi(v.c_str()); }
        else if (a == "--no-level") pf.bed_levelling = false;
        else if (a == "--timelapse") pf.timelapse = true;
        else if (a == "--ams") { if (! next(pf.ams_mapping)) return usage(); pf.use_ams = true; }
        else if (a == "-h" || a == "--help") return usage();
        else args.push_back(a);
    }
    if (args.empty())
        return usage();
    const std::string cmd       = args[0];
    const std::string book_path = default_book_path();
    PrinterBook       book      = PrinterBook::load(book_path);
    std::string       err;

    if (cmd == "printers") {
        if (book.printers.empty())
            std::cout << "No paired printers. Pair one with: slyce-bambu-lan pair --ip <address> --serial <serial>" << std::endl;
        for (const SavedPrinter &p : book.printers)
            std::cout << (p.serial == book.default_serial ? "* " : "  ") << p.serial << "  " << p.ip
                      << (p.name.empty() ? "" : "  " + p.name)
                      << (load_access_code(p.serial) ? "" : "  (no saved access code)") << std::endl;
        return 0;
    }

    // Which printer: --serial, else the paired default. Its IP: --ip, else the one remembered.
    if (printer.serial.empty() && cmd != "pair") {
        if (const SavedPrinter *d = book.default_printer())
            printer.serial = d->serial;
    }
    if (printer.serial.empty()) {
        std::cerr << "Which printer? Give --serial, or pair one first:\n  slyce-bambu-lan pair --ip <address> --serial <serial>" << std::endl;
        return 2;
    }
    const SavedPrinter *saved = book.find(printer.serial);

    if (cmd == "forget") {
        const bool had_code = delete_access_code(printer.serial);
        const bool had_entry = book.remove(printer.serial);
        if (had_entry && ! book.save(book_path, err))
            std::cerr << err << std::endl;
        std::cout << (had_entry || had_code ? "Forgot " : "Nothing saved for ") << printer.serial << "." << std::endl;
        return 0;
    }

    const bool ip_given = ! printer.ip.empty();
    if (! ip_given && saved)
        printer.ip = saved->ip;
    if (printer.ip.empty()) {
        std::cerr << "No address for " << printer.serial << ". Give --ip (the printer shows it under Settings > WLAN)." << std::endl;
        return 2;
    }
    if (trust.pinned_key.empty() && saved && ! saved->pin.empty())
        trust.pinned_key = saved->pin;

    bool code_from_store = false;
    if (const char *code = std::getenv("SLYCE_BAMBU_CODE"))
        printer.access_code = code;
    if (printer.access_code.empty() && cmd != "pair") {
        if (auto stored = load_access_code(printer.serial)) {
            printer.access_code = *stored;
            code_from_store     = true;
        }
    }
    if (printer.access_code.empty()) {
        std::cout << "Access code for " << printer.serial << " (not shown): " << std::flush;
        printer.access_code = read_secret();
    }

    if (cmd == "pair") {
        Session session(printer, trust);
        if (! session.open(err)) {
            std::cerr << "Cannot pair: " << err << std::endl;
            if (! session.peer_pin().empty() && trust.pinned_key.empty() && err.rfind("the printer's certificate", 0) == 0)
                std::cerr << "\nThe printer presented: " << session.peer_subject() << "\n"
                          << "If CN above is your printer's serial number, pair with --pin " << session.peer_pin() << "\n";
            return 1;
        }
        session.close();
        SavedPrinter entry { printer.serial, printer.ip, name, trust.pinned_key };
        book.upsert(entry);
        book.default_serial = printer.serial;
        if (! book.save(book_path, err)) {
            std::cerr << err << std::endl;
            return 1;
        }
        if (! save_access_code(printer.serial, printer.access_code, err)) {
            std::cerr << "Paired, but " << err << "; the code will be asked for each time." << std::endl;
            return 0;
        }
        std::cout << "Paired with " << printer.serial << " at " << printer.ip << ". The access code is saved in "
                  << "Windows Credential Manager, so from now on just run, for example:\n  slyce-bambu-lan status" << std::endl;
        return 0;
    }


    if (cmd == "upload" || cmd == "print") {
        if (args.size() < 2)
            return usage();
        const std::string path = args[1], name = base_name(args[1]);
        std::cout << "Uploading " << name << " ..." << std::endl;
        int last = -1;
        if (! upload_file(printer, trust, path, name, err, [&](uint64_t sent, uint64_t total) {
                const int pct = total ? int(sent * 100 / total) : 0;
                if (pct / 10 != last / 10) {
                    std::cout << "  " << pct << "%" << std::endl;
                    last = pct;
                }
                return true;
            })) {
            std::cerr << err << std::endl;
            return 1;
        }
        std::cout << "Uploaded." << std::endl;
        if (cmd == "upload")
            return 0;
        pf.file_name = name;
    }

    Session session(printer, trust);
    if (! session.open(err)) {
        std::cerr << "Cannot connect: " << err << std::endl;
        if (code_from_store && err.rfind("login refused", 0) == 0)
            std::cerr << "The saved access code was refused; it changes when it is refreshed on the printer.\n"
                      << "Pair again: slyce-bambu-lan pair --ip " << printer.ip << " --serial " << printer.serial << std::endl;
        else if (! ip_given && err.rfind("no answer", 0) == 0)
            std::cerr << "The printer's address may have changed; check Settings > WLAN and add --ip <address>." << std::endl;
        if (! session.peer_pin().empty() && trust.pinned_key.empty() && err.rfind("the printer's certificate", 0) == 0) {
            std::cerr << "\nThe printer presented: " << session.peer_subject() << "\n"
                      << "If CN above is your printer's serial number, you can trust this one printer with:\n"
                      << "  --pin " << session.peer_pin() << "\n";
        }
        return 1;
    }
    std::cout << "Connected to " << printer.serial << "." << std::endl;
    // Remember a new address for a paired printer.
    if (ip_given && saved && saved->ip != printer.ip) {
        SavedPrinter moved = *saved;
        moved.ip           = printer.ip;
        book.upsert(moved);
        if (book.save(book_path, err))
            std::cout << "Saved its new address " << printer.ip << "." << std::endl;
    }

    Sequence seq;
    Status   st;
    if (! session.send(cmd_pushall(seq), err)) {
        std::cerr << err << std::endl;
        return 1;
    }

    if (cmd == "status") {
        if (! wait_for_state(session, st, 15, err)) {
            std::cerr << err << std::endl;
            return 1;
        }
        std::cout << st.summary() << std::endl;
        return 0;
    }
    if (cmd == "watch") {
        std::string last;
        while (session.poll(1000, [&](const std::string &r) { st.merge_report(r); }, err)) {
            const std::string now = st.summary();
            if (now != last)
                std::cout << now << std::endl;
            last = now;
        }
        std::cerr << err << std::endl;
        return 1;
    }

    std::string json, reply;
    if (cmd == "print") { json = cmd_project_file(seq, pf); reply = "project_file"; }
    else if (cmd == "pause") { json = cmd_pause(seq); reply = "pause"; }
    else if (cmd == "resume") { json = cmd_resume(seq); reply = "resume"; }
    else if (cmd == "stop") { json = cmd_stop(seq); reply = "stop"; }
    else if (cmd == "light" && args.size() >= 2 && (args[1] == "on" || args[1] == "off")) { json = cmd_chamber_light(seq, args[1] == "on"); reply = "ledctrl"; }
    else return usage();

    if (! session.send(json, err)) {
        std::cerr << err << std::endl;
        return 1;
    }
    if (! wait_for_reply(session, st, reply, 20, err)) {
        std::cerr << err << std::endl;
        return 1;
    }
    std::cout << "The printer accepted " << reply << "." << std::endl;
    if (wait_for_state(session, st, 10, err))
        std::cout << st.summary() << std::endl;
    return 0;
}
