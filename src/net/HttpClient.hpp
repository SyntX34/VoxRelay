#pragma once

#include <cstdint>
#include <string>

namespace voxrelay {

struct HttpResponse {
    bool ok = false;
    int statusCode = 0;
    std::string contentType;
    int64_t contentLength = -1;
    std::string body;
};

class HttpClient {
public:
    static HttpResponse Get(const std::string& url,
                            int timeoutSec = 5,
                            const std::string& proxy = "",
                            size_t maxBytes = 0,
                            const std::string& curlBinary = "curl");

    static bool DownloadToFile(const std::string& url,
                               const std::string& outFile,
                               int timeoutSec = 10,
                               const std::string& proxy = "",
                               const std::string& curlBinary = "curl");
};

}
