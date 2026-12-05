// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

// Remembers paired printers so the access code is typed once (decision record 0005).
//
// - The access code is a secret: it goes into the operating system's credential store, keyed by the
//   printer's serial number. On Windows that is the Credential Manager, encrypted to the user's login.
//   Other systems are not supported yet; there the code is asked for each time.
// - The rest (serial, last known IP, a name, which printer is the default) is not secret and lives in a
//   small JSON file in the user's settings folder.

#include <optional>
#include <string>
#include <vector>

namespace BambuLan {

// Whether this build can keep access codes in a credential store.
bool credential_store_available();
bool save_access_code(const std::string &serial, const std::string &code, std::string &error);
std::optional<std::string> load_access_code(const std::string &serial);
bool delete_access_code(const std::string &serial);

struct SavedPrinter
{
    std::string serial;
    std::string ip;
    std::string name;
    // Public key pin, for a printer whose certificate authority is not bundled; usually empty.
    std::string pin;
};

struct PrinterBook
{
    std::vector<SavedPrinter> printers;
    std::string               default_serial;

    const SavedPrinter *find(const std::string &serial) const;
    const SavedPrinter *default_printer() const;
    // Adds or updates by serial.
    void upsert(const SavedPrinter &p);
    bool remove(const std::string &serial);

    // A missing or unreadable file gives an empty book.
    static PrinterBook load(const std::string &path);
    bool               save(const std::string &path, std::string &error) const;
};

// %APPDATA%\Slyce\bambu-lan.json on Windows, $XDG_CONFIG_HOME/slyce or ~/.config/slyce elsewhere.
std::string default_book_path();

} // namespace BambuLan
