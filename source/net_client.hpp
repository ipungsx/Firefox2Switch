#pragma once

#include <string>

namespace f2s {

struct HttpResponse {
    bool ok = false;
    long statusCode = 0;
    std::string finalUrl;
    std::string contentType;
    std::string body;
    std::string error;
};

namespace net {

// Global libcurl initialization/cleanup.
void init();
void shutdown();

// Fetch an HTTP/HTTPS URL using Firefox for Android User-Agent.
HttpResponse fetchUrl(const std::string& url);

} // namespace net

} // namespace f2s
