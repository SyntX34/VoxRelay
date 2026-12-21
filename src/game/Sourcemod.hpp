#pragma once

#include "core/Config.hpp"
#include "core/Json.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace voxrelay {

struct SourcemodGroup {
    std::string name;
    int level = 0;
    std::vector<std::string> flags;

    bool operator==(const SourcemodGroup& other) const {
        return name == other.name && level == other.level && flags == other.flags;
    }
};

struct SourcemodAdmin {
    std::string name;
    std::string uniqueId;
    uint32_t flagBits = 0;
    std::vector<SourcemodGroup> groups;
    int level = 0;
};

class SourcemodConfig {
public:
    SourcemodConfig(const std::string& configFolder,
                    const Config& config,
                    const std::string& configFilename = "flags.json");

    bool Load();

    std::vector<std::string> FlagBitsToFlags(uint32_t flagBits) const;
    std::vector<SourcemodGroup> GetGroupsByFlags(uint32_t flagBits) const;
    std::optional<SourcemodGroup> GetHighestGroupLevel(const std::vector<SourcemodGroup>& groups) const;

private:
    const Config& config_;
    std::string configFilepath_;
    std::vector<std::string> orderedFlagValues_;
    std::vector<SourcemodGroup> smGroups_;
};

}
