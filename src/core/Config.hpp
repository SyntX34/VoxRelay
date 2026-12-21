#pragma once

#include "core/Json.hpp"

#include <string>

namespace voxrelay {

class Config {
public:
    explicit Config(const std::string& configFolder, const std::string& configFilename = "config.json");

    bool Load();

    const std::string& Folder() const { return configFolder_; }
    const std::string& Filename() const { return configFilename_; }
    const std::string& Filepath() const { return configFilepath_; }

    const Json& Root() const { return root_; }
    const Json& Get(const std::string& key) const { return root_.Get(key); }
    bool Contains(const std::string& key) const { return root_.Contains(key); }

private:
    std::string configFolder_;
    std::string configFilename_;
    std::string configFilepath_;
    Json root_;
};

}
