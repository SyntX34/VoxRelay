#include "game/Sourcemod.hpp"
#include "core/Logger.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace voxrelay {

SourcemodConfig::SourcemodConfig(const std::string& configFolder,
                                 const Config& config,
                                 const std::string& configFilename)
    : config_(config) {
    namespace fs = std::filesystem;
    configFilepath_ = (fs::weakly_canonical(fs::absolute(configFolder)) / configFilename).string();
}

bool SourcemodConfig::Load() {
    orderedFlagValues_.clear();
    smGroups_.clear();

    try {
        std::ifstream ifs(configFilepath_);
        if (!ifs.is_open()) {
            Logger::Instance().Error("SourcemodConfig", "Unable to open " + configFilepath_);
            return false;
        }
        std::ostringstream oss;
        oss << ifs.rdbuf();
        Json flagsJson = Json::Parse(oss.str());
        if (flagsJson.IsObject()) {
            for (const auto& kv : flagsJson.AsObject()) {
                orderedFlagValues_.push_back(kv.second.Get("value").AsString());
            }
        }
    } catch (const std::exception& ex) {
        Logger::Instance().Error("SourcemodConfig", std::string("Failed to load flags: ") + ex.what());
        return false;
    }

    const Json& groups = config_.Get("SourcemodGroups");
    if (groups.IsArray()) {
        for (const auto& g : groups.AsArray()) {
            SourcemodGroup grp;
            grp.name = g.Get("name").AsString();
            grp.level = static_cast<int>(g.Get("level").AsInt(0));
            const Json& fArr = g.Get("flags");
            if (fArr.IsArray()) {
                for (const auto& f : fArr.AsArray()) {
                    grp.flags.push_back(f.AsString());
                }
            }
            smGroups_.push_back(std::move(grp));
        }
    }

    return true;
}

std::vector<std::string> SourcemodConfig::FlagBitsToFlags(uint32_t flagBits) const {
    std::vector<std::string> out;
    for (size_t i = 0; i < orderedFlagValues_.size() && i < 32; ++i) {
        if (flagBits & (1u << i)) {
            out.push_back(orderedFlagValues_[i]);
        }
    }
    return out;
}

std::vector<SourcemodGroup> SourcemodConfig::GetGroupsByFlags(uint32_t flagBits) const {
    std::vector<SourcemodGroup> matched;
    auto flags = FlagBitsToFlags(flagBits);
    for (const auto& grp : smGroups_) {
        if (!grp.flags.empty()) {
            for (const auto& f : flags) {
                if (std::find(grp.flags.begin(), grp.flags.end(), f) != grp.flags.end()) {
                    if (std::find(matched.begin(), matched.end(), grp) == matched.end()) {
                        matched.push_back(grp);
                    }
                }
            }
        } else {
            matched.push_back(grp);
        }
    }
    return matched;
}

std::optional<SourcemodGroup> SourcemodConfig::GetHighestGroupLevel(const std::vector<SourcemodGroup>& groups) const {
    std::optional<SourcemodGroup> highest;
    for (const auto& g : groups) {
        if (!highest.has_value() || g.level > highest->level) {
            highest = g;
        }
    }
    return highest;
}

}
