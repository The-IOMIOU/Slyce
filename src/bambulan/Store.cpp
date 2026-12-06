// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "Store.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <system_error>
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
#include <wincred.h>
#endif

namespace BambuLan {

namespace {

#ifdef _WIN32
std::wstring widen(const std::string &s)
{
    if (s.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

std::wstring target_for(const std::string &serial) { return widen("Slyce/BambuLan/" + serial); }
#endif

} // namespace

#ifdef _WIN32
bool credential_store_available() { return true; }

bool save_access_code(const std::string &serial, const std::string &code, std::string &error)
{
    std::wstring target = target_for(serial);
    std::wstring user   = L"bblp";
    CREDENTIALW  cred {};
    cred.Type               = CRED_TYPE_GENERIC;
    cred.TargetName         = target.data();
    cred.UserName           = user.data();
    cred.CredentialBlobSize = DWORD(code.size());
    cred.CredentialBlob     = reinterpret_cast<LPBYTE>(const_cast<char *>(code.data()));
    cred.Persist            = CRED_PERSIST_LOCAL_MACHINE;
    if (! CredWriteW(&cred, 0)) {
        error = "could not save the access code in Windows Credential Manager (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    return true;
}

std::optional<std::string> load_access_code(const std::string &serial)
{
    PCREDENTIALW cred = nullptr;
    if (! CredReadW(target_for(serial).c_str(), CRED_TYPE_GENERIC, 0, &cred))
        return std::nullopt;
    std::string code(reinterpret_cast<const char *>(cred->CredentialBlob), cred->CredentialBlobSize);
    CredFree(cred);
    return code;
}

bool delete_access_code(const std::string &serial) { return CredDeleteW(target_for(serial).c_str(), CRED_TYPE_GENERIC, 0) != 0; }
#else
bool credential_store_available() { return false; }
bool save_access_code(const std::string &, const std::string &, std::string &error)
{
    error = "saving access codes is not supported on this system yet";
    return false;
}
std::optional<std::string> load_access_code(const std::string &) { return std::nullopt; }
bool delete_access_code(const std::string &) { return false; }
#endif

const SavedPrinter *PrinterBook::find(const std::string &serial) const
{
    for (const SavedPrinter &p : printers)
        if (p.serial == serial)
            return &p;
    return nullptr;
}

const SavedPrinter *PrinterBook::default_printer() const
{
    if (const SavedPrinter *p = find(default_serial))
        return p;
    return printers.size() == 1 ? &printers.front() : nullptr;
}

void PrinterBook::upsert(const SavedPrinter &p)
{
    for (SavedPrinter &q : printers)
        if (q.serial == p.serial) {
            q.ip = p.ip;
            if (! p.name.empty())
                q.name = p.name;
            q.pin = p.pin;
            return;
        }
    printers.push_back(p);
}

bool PrinterBook::remove(const std::string &serial)
{
    const auto before = printers.size();
    printers.erase(std::remove_if(printers.begin(), printers.end(), [&](const SavedPrinter &p) { return p.serial == serial; }), printers.end());
    if (default_serial == serial)
        default_serial.clear();
    return printers.size() != before;
}

PrinterBook PrinterBook::load(const std::string &path)
{
    PrinterBook                 book;
    std::ifstream               in(std::filesystem::u8path(path));
    if (! in)
        return book;
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_discarded() || ! j.is_object())
        return book;
    if (auto it = j.find("default"); it != j.end() && it->is_string())
        book.default_serial = it->get<std::string>();
    if (auto it = j.find("printers"); it != j.end() && it->is_array())
        for (const auto &e : *it) {
            if (! e.is_object() || ! e.contains("serial") || ! e["serial"].is_string())
                continue;
            SavedPrinter p;
            p.serial = e["serial"].get<std::string>();
            if (e.contains("ip") && e["ip"].is_string())
                p.ip = e["ip"].get<std::string>();
            if (e.contains("name") && e["name"].is_string())
                p.name = e["name"].get<std::string>();
            if (e.contains("pin") && e["pin"].is_string())
                p.pin = e["pin"].get<std::string>();
            book.printers.push_back(p);
        }
    return book;
}

bool PrinterBook::save(const std::string &path, std::string &error) const
{
    nlohmann::json j;
    j["default"]  = default_serial;
    j["printers"] = nlohmann::json::array();
    for (const SavedPrinter &p : printers)
        j["printers"].push_back({ { "serial", p.serial }, { "ip", p.ip }, { "name", p.name }, { "pin", p.pin } });
    const std::filesystem::path file = std::filesystem::u8path(path);
    std::error_code             ec;
    if (file.has_parent_path())
        std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::trunc);
    if (! out) {
        error = "cannot write " + path;
        return false;
    }
    out << j.dump(2) << '\n';
    return bool(out);
}

std::string default_book_path()
{
#ifdef _WIN32
    if (const char *appdata = std::getenv("APPDATA"))
        return std::string(appdata) + "\\Slyce\\bambu-lan.json";
    return "bambu-lan.json";
#else
    if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        return std::string(xdg) + "/slyce/bambu-lan.json";
    if (const char *home = std::getenv("HOME"))
        return std::string(home) + "/.config/slyce/bambu-lan.json";
    return "bambu-lan.json";
#endif
}

} // namespace BambuLan
