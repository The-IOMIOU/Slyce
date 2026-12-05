// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#pragma once

// Certificate checks shared by the MQTT session and the FTPS upload.

#include <openssl/ssl.h>
#include <openssl/x509.h>

#include <string>

namespace BambuLan {

// Loads the CA file into the context (CA mode) or nothing (pin mode). TLS 1.2 or newer.
bool configure_trust(SSL_CTX *ctx, const std::string &ca_file, const std::string &pinned_key, std::string &error);

// Per connection: sends the serial as SNI and checks the certificate against it (CA mode), or against the
// pin (pin mode). Records the leaf certificate's pin and subject into *pin and *subject, which must outlive
// the connection.
void prepare_connection(SSL *ssl, const std::string &serial, const std::string &pinned_key, std::string *pin, std::string *subject);

// Why a handshake failed, from the verification result when there is one.
std::string verify_failure(SSL *ssl, const std::string &fallback);

// "sha256//<base64>" of the certificate's public key, the format curl's CURLOPT_PINNEDPUBLICKEY takes.
std::string public_key_pin(X509 *cert);

} // namespace BambuLan
