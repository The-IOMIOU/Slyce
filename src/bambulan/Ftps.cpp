// Copyright (c) 2026 Tiberiu Bolohan. Licensed under AGPL-3.0
#include "Ftps.hpp"

#include <curl/curl.h>

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

namespace BambuLan {

namespace {

struct ProgressCtx
{
    const UploadProgressFn *fn { nullptr };
};

int on_progress(void *p, curl_off_t, curl_off_t, curl_off_t ultotal, curl_off_t ulnow)
{
    auto *ctx = static_cast<ProgressCtx *>(p);
    if (ctx && ctx->fn && *ctx->fn)
        return (*ctx->fn)(uint64_t(ulnow), uint64_t(ultotal)) ? 0 : 1;
    return 0;
}

struct CurlGlobal
{
    CurlGlobal() { curl_global_init(CURL_GLOBAL_DEFAULT); }
};

} // namespace

bool upload_file(const PrinterAddress &printer, const Trust &trust, const std::string &local_path, const std::string &remote_name,
                 std::string &error, const UploadProgressFn &progress)
{
    static CurlGlobal global;

    FILE *f = std::fopen(local_path.c_str(), "rb");
    if (! f) {
        error = "cannot open " + local_path;
        return false;
    }
    std::unique_ptr<FILE, int (*)(FILE *)> file(f, &std::fclose);
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);

    std::unique_ptr<CURL, void (*)(CURL *)> curl(curl_easy_init(), &curl_easy_cleanup);
    if (! curl) {
        error = "curl could not start";
        return false;
    }
    CURL *c = curl.get();

    char *escaped = curl_easy_escape(c, remote_name.c_str(), int(remote_name.size()));
    const std::string url = "ftps://" + printer.serial + ":990/" + (escaped ? escaped : "");
    curl_free(escaped);
    // The serial is the certificate's name; tell curl which address it is.
    const std::string resolve = printer.serial + ":990:" + printer.ip;
    std::unique_ptr<curl_slist, void (*)(curl_slist *)> resolve_list(curl_slist_append(nullptr, resolve.c_str()), &curl_slist_free_all);

    char errbuf[CURL_ERROR_SIZE] = {};
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, errbuf);
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_RESOLVE, resolve_list.get());
    curl_easy_setopt(c, CURLOPT_USERNAME, "bblp");
    curl_easy_setopt(c, CURLOPT_PASSWORD, printer.access_code.c_str());
    curl_easy_setopt(c, CURLOPT_UPLOAD, 1L);
    curl_easy_setopt(c, CURLOPT_READDATA, f);
    curl_easy_setopt(c, CURLOPT_INFILESIZE_LARGE, curl_off_t(size));
    curl_easy_setopt(c, CURLOPT_USE_SSL, long(CURLUSESSL_ALL));
    curl_easy_setopt(c, CURLOPT_FTP_SKIP_PASV_IP, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_SSLVERSION, long(CURL_SSLVERSION_TLSv1_2));
    if (trust.pinned_key.empty()) {
        curl_easy_setopt(c, CURLOPT_CAINFO, trust.ca_file.c_str());
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    } else {
        // Pin mode: the chain is not checked, the printer's key must match the pin.
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L);
        curl_easy_setopt(c, CURLOPT_PINNEDPUBLICKEY, trust.pinned_key.c_str());
    }
    ProgressCtx pctx { &progress };
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, on_progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &pctx);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);

    const CURLcode rc = curl_easy_perform(c);
    if (rc != CURLE_OK) {
        error = std::string("upload failed: ") + (errbuf[0] ? errbuf : curl_easy_strerror(rc));
        return false;
    }
    return true;
}

} // namespace BambuLan
