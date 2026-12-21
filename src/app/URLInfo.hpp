#pragma once

#include "core/Json.hpp"

#include <optional>
#include <string>

namespace voxrelay {

class URLInfo {
public:
    static std::string ExtractPageMetadata(const std::string& content,
                                           const std::string& contentType,
                                           int64_t contentLength);
    static std::string FetchUrlMetadata(const std::string& url,
                                        int timeoutSec = 5,
                                        const std::string& curlBin = "curl");
    static std::string FetchUrlText(const std::string& url,
                                    int timeoutSec = 5,
                                    const std::string& curlBin = "curl");
    static int ParseUrlRealTime(const std::string& url);

    static std::optional<Json> GetYoutubeInfo(const std::string& url,
                                              const std::string& proxy = "",
                                              const std::string& cookies = "",
                                              const std::string& ytDlpBin = "yt-dlp");
    static std::optional<Json> GetFirstValidEntry(const Json::Array& entries,
                                                  const std::string& proxy = "",
                                                  const std::string& cookies = "",
                                                  const std::string& ytDlpBin = "yt-dlp");
    static std::string GetAudioStreamUrl(const Json& info,
                                         const std::string& proxy = "",
                                         const std::string& cookies = "",
                                         const std::string& ytDlpBin = "yt-dlp");
};

}
