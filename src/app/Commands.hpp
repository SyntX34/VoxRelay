#pragma once

#include "game/AccessManager.hpp"
#include "game/BanManager.hpp"
#include "game/Player.hpp"
#include "game/PlayerManager.hpp"
#include "game/TriggerManager.hpp"

#include <memory>
#include <regex>
#include <string>
#include <vector>

namespace voxrelay {

class VoxRelay;
class AudioManager;

struct TriggerSpec {
    enum class Kind { Exact, StartsWith, Regex };
    Kind kind = Kind::Exact;
    std::string text;
    std::regex pattern;
};

class BaseCommand {
public:
    BaseCommand(VoxRelay& app,
                AccessManager& accessManager,
                BanManager& banManager,
                PlayerManager& playerManager,
                AudioManager& audioManager,
                TriggerManager& triggerManager);
    virtual ~BaseCommand() = default;

    virtual std::string Name() const = 0;
    virtual int Order() const { return 0; }
    virtual void Init();
    virtual void Setup() {}

    virtual int Execute(const std::string& cmd, const std::string& args, const std::shared_ptr<Player>& player);
    virtual int ExecuteRegex(const std::string& line, const std::smatch& match,
                             const std::shared_ptr<Player>& player, std::string& rewrittenLine);

    const std::vector<TriggerSpec>& Triggers() const { return triggers_; }
    int Level() const { return level_; }

protected:
    const Json& GetCommandConfig() const;
    bool CheckChatCooldown(const std::shared_ptr<Player>& player) const;
    bool CheckDisabled(const std::shared_ptr<Player>& player) const;

    VoxRelay& app_;
    AccessManager& accessManager_;
    BanManager& banManager_;
    PlayerManager& playerManager_;
    AudioManager& audioManager_;
    TriggerManager& triggerManager_;

    std::vector<TriggerSpec> triggers_;
    int level_ = 0;
};

std::vector<std::unique_ptr<BaseCommand>> CreateAllCommands(VoxRelay& app,
                                                            AccessManager& accessManager,
                                                            BanManager& banManager,
                                                            PlayerManager& playerManager,
                                                            AudioManager& audioManager,
                                                            TriggerManager& triggerManager);

}
