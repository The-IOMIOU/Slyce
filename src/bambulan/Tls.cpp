// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "Tls.hpp"

#include <openssl/evp.h>
#include <openssl/x509v3.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509_vfy.h>

#include <string>
#include <vector>

namespace BambuLan {

namespace {

struct ConnState
{
    std::string  expected_pin;
    std::string *pin { nullptr };
    std::string *subject { nullptr };
};

int conn_state_index()
{
    static const int idx = SSL_get_ex_new_index(0, nullptr, nullptr, nullptr, [](void *, void *ptr, CRYPTO_EX_DATA *, int, long, void *) {
        delete static_cast<ConnState *>(ptr);
    });
    return idx;
}

int verify_cb(int preverified, X509_STORE_CTX *store)
{
    SSL *ssl = static_cast<SSL *>(X509_STORE_CTX_get_ex_data(store, SSL_get_ex_data_X509_STORE_CTX_idx()));
    auto *st = ssl ? static_cast<ConnState *>(SSL_get_ex_data(ssl, conn_state_index())) : nullptr;
    if (! st)
        return preverified;
    const int depth = X509_STORE_CTX_get_error_depth(store);
    X509     *cert  = X509_STORE_CTX_get_current_cert(store);
    if (depth == 0 && cert) {
        if (st->pin)
            *st->pin = public_key_pin(cert);
        if (st->subject) {
            char buf[512] = {};
            X509_NAME_oneline(X509_get_subject_name(cert), buf, sizeof(buf) - 1);
            *st->subject = buf;
        }
    }
    if (st->expected_pin.empty())
        return preverified;
    // Pin mode: the chain does not matter, the leaf key must match.
    if (depth != 0)
        return 1;
    return cert && public_key_pin(cert) == st->expected_pin ? 1 : 0;
}

} // namespace

bool configure_trust(SSL_CTX *ctx, const std::string &ca_file, const std::string &pinned_key, std::string &error)
{
    SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
    if (! pinned_key.empty()) {
        if (pinned_key.rfind("sha256//", 0) != 0) {
            error = "a pinned key looks like sha256//<base64>";
            return false;
        }
        return true;
    }
    if (ca_file.empty() || SSL_CTX_load_verify_locations(ctx, ca_file.c_str(), nullptr) != 1) {
        error = "cannot load the printer CA file: " + (ca_file.empty() ? std::string("(none given)") : ca_file);
        return false;
    }
    return true;
}

void prepare_connection(SSL *ssl, const std::string &serial, const std::string &pinned_key, std::string *pin, std::string *subject)
{
    SSL_set_tlsext_host_name(ssl, serial.c_str());
    auto *st         = new ConnState;
    st->expected_pin = pinned_key;
    st->pin          = pin;
    st->subject      = subject;
    SSL_set_ex_data(ssl, conn_state_index(), st);
    if (pinned_key.empty()) {
        // The certificate's name must be the serial number.
        X509_VERIFY_PARAM *param = SSL_get0_param(ssl);
        X509_VERIFY_PARAM_set_hostflags(param, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
        X509_VERIFY_PARAM_set1_host(param, serial.c_str(), serial.size());
    }
    SSL_set_verify(ssl, SSL_VERIFY_PEER, verify_cb);
}

std::string verify_failure(SSL *ssl, const std::string &fallback)
{
    const long res = SSL_get_verify_result(ssl);
    if (res != X509_V_OK)
        return X509_verify_cert_error_string(res);
    return fallback;
}

std::string public_key_pin(X509 *cert)
{
    if (! cert)
        return {};
    const int len = i2d_X509_PUBKEY(X509_get_X509_PUBKEY(cert), nullptr);
    if (len <= 0)
        return {};
    std::vector<unsigned char> der(static_cast<size_t>(len));
    unsigned char             *p = der.data();
    i2d_X509_PUBKEY(X509_get_X509_PUBKEY(cert), &p);
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int  digest_len = 0;
    if (EVP_Digest(der.data(), der.size(), digest, &digest_len, EVP_sha256(), nullptr) != 1)
        return {};
    unsigned char b64[64] = {};
    EVP_EncodeBlock(b64, digest, int(digest_len));
    return "sha256//" + std::string(reinterpret_cast<char *>(b64));
}

} // namespace BambuLan
