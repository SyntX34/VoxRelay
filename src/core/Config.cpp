#include "core/Config.hpp"
#include "core/Logger.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <limits.h>
#include <unistd.h>
#endif

namespace voxrelay {

namespace {

std::filesystem::path GetExecutableDir() {
#ifdef _WIN32
    char buf[MAX_PATH] = {};
    DWORD len = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (len > 0) return std::filesystem::path(buf).parent_path();
#else
    char buf[PATH_MAX] = {};
    ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (len > 0) return std::filesystem::path(std::string(buf, static_cast<size_t>(len))).parent_path();
#endif
    return std::filesystem::current_path();
}

}

Config::Config(const std::string& configFolder, const std::string& configFilename)
    : configFilename_(configFilename) {
    namespace fs = std::filesystem;
    fs::path direct = fs::absolute(configFolder);
    if (fs::exists(direct / configFilename_)) {
        configFolder_ = fs::weakly_canonical(direct).string();
        configFilepath_ = (fs::path(configFolder_) / configFilename_).string();
        return;
    }

    fs::path exeDir = GetExecutableDir();
    std::vector<fs::path> candidates = {
        exeDir / configFolder,
        exeDir.parent_path() / configFolder,
        exeDir.parent_path().parent_path() / configFolder
    };
    for (const auto& cand : candidates) {
        if (fs::exists(cand / configFilename_)) {
            configFolder_ = fs::weakly_canonical(cand).string();
            configFilepath_ = (fs::path(configFolder_) / configFilename_).string();
            return;
        }
    }

    configFolder_ = fs::weakly_canonical(direct).string();
    configFilepath_ = (fs::path(configFolder_) / configFilename_).string();
}

bool Config::Load() {
    try {
        std::ifstream ifs(configFilepath_);
        if (!ifs.is_open()) {
            Logger::Instance().Error("Config", "Unable to open " + configFilepath_);
            return false;
        }
        std::ostringstream oss;
        oss << ifs.rdbuf();
        root_ = Json::Parse(oss.str());
        return true;
    } catch (const std::exception& ex) {
        Logger::Instance().Error("Config", std::string("Failed to parse config: ") + ex.what());
        return false;
    }
}

}
