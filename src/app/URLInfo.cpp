#include "app/URLInfo.hpp"
#include "core/Logger.hpp"
#include "core/Process.hpp"
#include "core/Utils.hpp"
#include "net/HttpClient.hpp"

#include <cstring>
#include <filesystem>
#include <regex>
#include <sstream>

namespace voxrelay {

namespace {

bool ParseImageHeader(const std::string& data, std::string& format, int& width, int& height) {
    const auto* b = reinterpret_cast<const unsigned char*>(data.data());
    size_t n = data.size();

    /* PNG */
    if (n >= 24 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G') {
        format = "PNG";
        width = (b[16] << 24) | (b[17] << 16) | (b[18] << 8) | b[19];
        height = (b[20] << 24) | (b[21] << 16) | (b[22] << 8) | b[23];
        return true;
    }

    /* GIF */
    if (n >= 10 && std::memcmp(b, "GIF8", 4) == 0) {
        format = "GIF";
        width = b[6] | (b[7] << 8);
        height = b[8] | (b[9] << 8);
        return true;
    }

    /* JPEG */
    if (n >= 4 && b[0] == 0xFF && b[1] == 0xD8) {
        size_t i = 2;
        while (i + 9 < n) {
            if (b[i] != 0xFF) { ++i; continue; }
            unsigned char marker = b[i + 1];
            if (marker == 0xC0 || marker == 0xC2) {
                format = "JPEG";
                height = (b[i + 5] << 8) | b[i + 6];
                width = (b[i + 7] << 8) | b[i + 8];
                return true;
            }
            int segLen = (b[i + 2] << 8) | b[i + 3];
            if (segLen < 2) break;
            i += 2 + static_cast<size_t>(segLen);
        }
        format = "JPEG";
        width = 0;
        height = 0;
        return true;
    }

    return false;
}

std::string CleanYoutubeUrl(const std::string& rawUrl) {
    std::string clean = Utils::Trim(rawUrl);
    std::string lower = Utils::ToLower(clean);
    if ((lower.find("youtube.com") != std::string::npos || lower.find("youtu.be") != std::string::npos) &&
        lower.find("ytsearch") == std::string::npos) {
        size_t vPos = clean.find("v=");
        if (vPos != std::string::npos) {
            std::string vid = clean.substr(vPos + 2);
            size_t amp = vid.find('&');
            if (amp != std::string::npos) vid.resize(amp);
            return "https://www.youtube.com/watch?v=" + vid;
        }
        size_t shortPos = clean.find("youtu.be/");
        if (shortPos != std::string::npos) {
            std::string vid = clean.substr(shortPos + 9);
            size_t q = vid.find('?');
            if (q != std::string::npos) vid.resize(q);
            return "https://www.youtube.com/watch?v=" + vid;
        }
    }
    return clean;
}

}

std::string URLInfo::ExtractPageMetadata(const std::string& content,
                                         const std::string& contentType,
                                         int64_t contentLength) {
    std::string ctLower = Utils::ToLower(contentType);
    if (ctLower.rfind("text", 0) == 0) {
        if (ctLower.rfind("text/plain", 0) != 0) {
            std::regex titleRe("<title[^>]*>([\\s\\S]*?)</title>", std::regex::icase);
            std::smatch m;
            if (std::regex_search(content, m, titleRe) && m.size() > 1) {
                std::string title = Utils::Trim(m[1].str());
                if (!title.empty()) {
                    return "[URL] " + title;
                }
            }
        }
        return "";
    }

    if (ctLower.rfind("image", 0) == 0) {
        std::string fmt = "IMAGE";
        int w = 0, h = 0;
        ParseImageHeader(content, fmt, w, h);
        return "[IMAGE] " + fmt + " | Width: " + std::to_string(w) +
               " | Height: " + std::to_string(h) +
               " | Size: " + Utils::HumanSize(contentLength);
    }

    std::string typeLabel = contentType.empty() ? "application/octet-stream" : contentType;
    return "[FILE] " + typeLabel + " | Size: " + Utils::HumanSize(contentLength);
}

std::string URLInfo::FetchUrlMetadata(const std::string& url, int timeoutSec, const std::string& curlBin) {
    HttpResponse resp = HttpClient::Get(url, timeoutSec, "", 65536, curlBin);
    if (!resp.ok) return "";
    return ExtractPageMetadata(resp.body, resp.contentType, resp.contentLength);
}

std::string URLInfo::FetchUrlText(const std::string& url, int timeoutSec, const std::string& curlBin) {
    HttpResponse resp = HttpClient::Get(url, timeoutSec, "", 65536, curlBin);
    if (!resp.ok) return "";
    if (Utils::ToLower(resp.contentType).rfind("text/plain", 0) == 0) {
        return resp.body;
    }
    return "";
}

int URLInfo::ParseUrlRealTime(const std::string& url) {
    size_t pos = url.find("&t=");
    if (pos == std::string::npos) pos = url.find("?t=");
    if (pos == std::string::npos) pos = url.find("#t=");
    if (pos == std::string::npos) return 0;

    std::string timeStr = url.substr(pos + 3);
    size_t cut = timeStr.find_first_of("&?#");
    if (cut != std::string::npos) timeStr.resize(cut);
    if (timeStr.empty()) return 0;
    return Utils::ParseTime(timeStr);
}

std::optional<Json> URLInfo::GetYoutubeInfo(const std::string& url,
                                            const std::string& proxy,
                                            const std::string& cookies,
                                            const std::string& ytDlpBin) {
    std::string cleanUrl = CleanYoutubeUrl(url);
    std::string lower = Utils::ToLower(cleanUrl);

    std::vector<std::string> cmd = {ytDlpBin, "--dump-json"};
    if (lower.find("ytsearch") == std::string::npos &&
        lower.find("playlist") == std::string::npos &&
        lower.find("list=") == std::string::npos) {
        cmd.push_back("--no-playlist");
    }
    if (!proxy.empty()) {
        cmd.push_back("--proxy");
        cmd.push_back(proxy);
    }
    if (!cookies.empty() && std::filesystem::exists(cookies)) {
        cmd.push_back("--cookies");
        cmd.push_back(cookies);
    }
    cmd.push_back(cleanUrl);

    ProcessResult res = ChildProcess::RunCapture(cmd);
    if (res.exitCode != 0 || res.stdoutData.empty()) {
        Logger::Instance().Warning("URLInfo", "yt-dlp --dump-json failed: " + res.stderrData.substr(0, 150));
        return std::nullopt;
    }

    std::istringstream iss(res.stdoutData);
    std::string firstLine;
    while (std::getline(iss, firstLine)) {
        firstLine = Utils::Trim(firstLine);
        if (!firstLine.empty()) {
            try {
                return Json::Parse(firstLine);
            } catch (const std::exception& ex) {
                Logger::Instance().Warning("URLInfo", std::string("Failed parsing yt-dlp JSON: ") + ex.what());
                return std::nullopt;
            }
        }
    }
    return std::nullopt;
}

std::optional<Json> URLInfo::GetFirstValidEntry(const Json::Array& entries,
                                                const std::string& proxy,
                                                const std::string& cookies,
                                                const std::string& ytDlpBin) {
    for (const auto& entry : entries) {
        std::string inputUrl;
        if (entry.Contains("id") && !entry.Get("id").AsString().empty()) {
            inputUrl = "https://www.youtube.com/watch?v=" + entry.Get("id").AsString();
        } else {
            inputUrl = entry.Get("url").AsString();
        }
        if (inputUrl.empty()) continue;
        auto info = GetYoutubeInfo(inputUrl, proxy, cookies, ytDlpBin);
        if (info.has_value()) return info;
    }
    return std::nullopt;
}

std::string URLInfo::GetAudioStreamUrl(const Json& info,
                                       const std::string& proxy,
                                       const std::string& cookies,
                                       const std::string& ytDlpBin) {
    std::string targetUrl;
    std::string vid = info.Get("id").AsString();
    if (!vid.empty()) {
        targetUrl = "https://www.youtube.com/watch?v=" + vid;
    } else {
        targetUrl = info.Get("webpage_url").AsString();
        if (targetUrl.empty()) targetUrl = info.Get("url").AsString();
        targetUrl = CleanYoutubeUrl(targetUrl);
    }

    std::vector<std::string> cmd = {
        ytDlpBin,
        "--no-playlist",
        "--extractor-args", "youtube:player_client=ios,android,tv_embedded,web",
        "-f", "bestaudio/best",
        "-g"
    };
    if (!proxy.empty()) {
        cmd.push_back("--proxy");
        cmd.push_back(proxy);
    }
    if (!cookies.empty() && std::filesystem::exists(cookies)) {
        cmd.push_back("--cookies");
        cmd.push_back(cookies);
    }
    cmd.push_back(targetUrl);

    ProcessResult res = ChildProcess::RunCapture(cmd);
    if (res.exitCode != 0 || res.stdoutData.empty()) {
        return "";
    }

    std::istringstream iss(res.stdoutData);
    std::string line;
    std::string lastNonEmpty;
    while (std::getline(iss, line)) {
        line = Utils::Trim(line);
        if (!line.empty()) lastNonEmpty = line;
    }
    return lastNonEmpty;
}

}
