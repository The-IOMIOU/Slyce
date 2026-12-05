// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

// Upload to a Bambu printer's storage over implicit FTPS (port 990), with the same certificate checks
// as the MQTT session: the URL names the printer by its serial number and curl is told which IP that
// is, so SNI and the name check use the serial.

#include "Session.hpp"

#include <cstdint>
#include <functional>
#include <string>

namespace BambuLan {

// Return false from it to cancel.
using UploadProgressFn = std::function<bool(uint64_t sent, uint64_t total)>;

bool upload_file(const PrinterAddress &printer, const Trust &trust, const std::string &local_path, const std::string &remote_name,
                 std::string &error, const UploadProgressFn &progress = {});

} // namespace BambuLan
