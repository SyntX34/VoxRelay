#pragma once

#include "game/Sourcemod.hpp"

#include <memory>
#include <string>

namespace voxrelay {

struct AudioStorage {
    int uses = 0;
    double lastUse = 0.0;
    double lastUseLength = 0.0;
    double timeUsed = 0.0;
};

class Player {
public:
    Player(int index,
           int userId,
           std::string uniqueId,
           std::string address,
           std::string name);

    void OnConnect();
    void OnActivate();
    void OnClientPostAdminCheck(uint32_t flagBits, const SourcemodConfig& smConfig);
    void OnInfo(const std::string& newName);
    void OnDisconnect(const std::string& reason);

    int index = 0;
    int userId = 0;
    std::string uniqueId;
    std::string address;
    std::string name;
    SourcemodAdmin admin;
    std::shared_ptr<AudioStorage> audioStorage;
    bool active = false;
    double chatCooldown = 0.0;
};

}
