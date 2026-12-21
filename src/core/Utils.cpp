#include "core/Utils.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <sstream>

namespace voxrelay {

std::string Utils::GetNum(const std::string& textNum) {
    std::string ret;
    for (char c : textNum) {
        if (std::isdigit(static_cast<unsigned char>(c))) {
            ret.push_back(c);
        } else if (!ret.empty()) {
            break;
        } else if (c == '-') {
            ret.push_back(c);
        }
    }
    return ret;
}

int Utils::ParseTime(const std::string& timeStr) {
    bool negative = false;
    int realTime = 0;
    std::string cur = timeStr;

    while (!cur.empty()) {
        std::string valRaw = GetNum(cur);
        if (valRaw.empty() || valRaw == "-") break;

        int val = std::stoi(valRaw);
        if (val == 0) break;

        if (val < 0) {
            cur.erase(0, 1);
            if (realTime == 0) negative = true;
        }
        val = std::abs(val);

        size_t valLen = static_cast<size_t>(std::floor(std::log10(static_cast<double>(val)))) + 1;
        if (cur.size() > valLen) {
            char mult = static_cast<char>(std::tolower(static_cast<unsigned char>(cur[valLen])));
            cur = cur.substr(valLen + 1);
            if (mult == 'h') val *= 3600;
            else if (mult == 'm') val *= 60;
        } else {
            cur.clear();
        }

        realTime += val;
    }

    return negative ? -realTime : realTime;
}

std::string Utils::HumanSize(int64_t sizeBytes) {
    if (sizeBytes < 0) return "Unknown";
    if (sizeBytes == 1) return "1 byte";

    struct SuffixEntry {
        const char* suffix;
        int precision;
    };
    static constexpr SuffixEntry kTable[] = {
        {"bytes", 0},
        {"KB", 0},
        {"MB", 1},
        {"GB", 2},
        {"TB", 2},
        {"PB", 2}
    };

    double num = static_cast<double>(sizeBytes);
    const char* suffix = kTable[0].suffix;
    int precision = 0;

    for (const auto& entry : kTable) {
        if (num < 1024.0) {
            suffix = entry.suffix;
            precision = entry.precision;
            break;
        }
        num /= 1024.0;
        suffix = entry.suffix;
        precision = entry.precision;
    }

    std::ostringstream oss;
    if (precision == 0) {
        oss << static_cast<int64_t>(num) << suffix;
    } else {
        oss << std::fixed << std::setprecision(precision) << num << suffix;
    }
    return oss.str();
}

std::string Utils::FormatDuration(int64_t seconds) {
    if (seconds < 0) seconds = 0;
    int64_t hrs = seconds / 3600;
    int64_t mins = (seconds % 3600) / 60;
    int64_t secs = seconds % 60;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld:%02lld:%02lld",
                  static_cast<long long>(hrs),
                  static_cast<long long>(mins),
                  static_cast<long long>(secs));
    return std::string(buf);
}

std::string Utils::ToLower(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

std::string Utils::Trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string Utils::UrlEncode(const std::string& s) {
    std::ostringstream oss;
    oss << std::hex << std::uppercase;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            oss << static_cast<char>(c);
        } else {
            oss << '%' << std::setw(2) << std::setfill('0') << static_cast<int>(c);
        }
    }
    return oss.str();
}

std::vector<std::string> Utils::WrapText(const std::string& text, size_t maxWidth) {
    std::vector<std::string> lines;
    if (text.empty() || maxWidth == 0) return lines;

    size_t pos = 0;
    while (pos < text.size()) {
        if (text.size() - pos <= maxWidth) {
            lines.push_back(text.substr(pos));
            break;
        }
        size_t split = text.rfind(' ', pos + maxWidth);
        if (split == std::string::npos || split <= pos) {
            lines.push_back(text.substr(pos, maxWidth));
            pos += maxWidth;
        } else {
            lines.push_back(text.substr(pos, split - pos));
            pos = split + 1;
        }
    }
    return lines;
}

double Utils::MonotonicSeconds() {
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<double>(now).count();
}

}
