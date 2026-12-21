#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace voxrelay {

class Utils {
public:
    static std::string GetNum(const std::string& textNum);
    static int ParseTime(const std::string& timeStr);
    static std::string HumanSize(int64_t sizeBytes);
    static std::string FormatDuration(int64_t seconds);
    static std::string ToLower(const std::string& s);
    static std::string Trim(const std::string& s);
    static std::string UrlEncode(const std::string& s);
    static std::vector<std::string> WrapText(const std::string& text, size_t maxWidth);
    static double MonotonicSeconds();
};

}
