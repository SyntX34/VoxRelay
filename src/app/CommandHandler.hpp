#pragma once

#include "app/Commands.hpp"
#include "game/BanManager.hpp"

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace voxrelay {

class CommandHandler {
public:
    CommandHandler(VoxRelay& app,
                   AccessManager& accessManager,
                   BanManager& banManager,
                   PlayerManager& playerManager,
                   AudioManager& audioManager,
                   TriggerManager& triggerManager);

    void Setup();
    void Reload();
    void HandleCommand(const std::string& line, const std::shared_ptr<Player>& player);

private:
    VoxRelay& app_;
    AccessManager& accessManager_;
    BanManager& banManager_;
    PlayerManager& playerManager_;
    AudioManager& audioManager_;
    TriggerManager& triggerManager_;

    std::mutex mutex_;
    std::vector<std::unique_ptr<BaseCommand>> commands_;
};

}
