#include "net_client.hpp"

#include <curl/curl.h>

namespace f2s::net {

namespace {

constexpr size_t kMaxResponseBytes = 4 * 1024 * 1024; // 4 MB safety cap for Switch RAM

struct WriteContext {
    std::string* body = nullptr;
    bool truncated = false;
};

size_t writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* ctx = static_cast<WriteContext*>(userdata);
    size_t bytes = size * nmemb;
    if (!ctx || !ctx->body) return 0;

    if (ctx->body->size() + bytes > kMaxResponseBytes) {
        size_t remaining = (ctx->body->size() < kMaxResponseBytes)
                               ? (kMaxResponseBytes - ctx->body->size())
                               : 0;
        if (remaining > 0) {
            ctx->body->append(ptr, remaining);
        }
        ctx->truncated = true;
        // Return bytes so curl doesn't treat cap as a hard write error
        return bytes;
    }

    ctx->body->append(ptr, bytes);
    return bytes;
}

} // namespace

void init() {
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

void shutdown() {
    curl_global_cleanup();
}

HttpResponse fetchUrl(const std::string& url) {
    HttpResponse resp;
    resp.finalUrl = url;

    CURL* curl = curl_easy_init();
    if (!curl) {
        resp.error = "Failed to initialize libcurl.";
        return resp;
    }

    WriteContext ctx{&resp.body, false};

    // Present as Firefox for Android (Fenix) so sites serve clean mobile layouts
    constexpr const char* kFirefoxAndroidUA =
        "Mozilla/5.0 (Android 14; Mobile; rv:132.0) Gecko/132.0 Firefox/132.0";

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, kFirefoxAndroidUA);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 8L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 12L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 25L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, ""); // gzip/deflate if available
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

#ifdef __SWITCH__
    // Nintendo Switch homebrew typically lacks a system CA bundle in RomFS/SD;
    // allow HTTPS connections to succeed out-of-the-box without manual CA setup.
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
#endif

    CURLcode res = curl_easy_perform(curl);
    if (res != CURLE_OK) {
        resp.error = curl_easy_strerror(res);
        curl_easy_cleanup(curl);
        return resp;
    }

    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &resp.statusCode);

    char* effUrl = nullptr;
    if (curl_easy_getinfo(curl, CURLINFO_EFFECTIVE_URL, &effUrl) == CURLE_OK && effUrl) {
        resp.finalUrl = effUrl;
    }

    char* ct = nullptr;
    if (curl_easy_getinfo(curl, CURLINFO_CONTENT_TYPE, &ct) == CURLE_OK && ct) {
        resp.contentType = ct;
    }

    resp.ok = (resp.statusCode >= 200 && resp.statusCode < 400);
    if (!resp.ok) {
        resp.error = "HTTP Error " + std::to_string(resp.statusCode);
    }

    curl_easy_cleanup(curl);
    return resp;
}

} // namespace f2s::net
