#include "app/CommandHandler.hpp"
#include "app/VoxRelay.hpp"
#include "core/Logger.hpp"
#include "core/Utils.hpp"

#include <algorithm>
#include <ctime>

namespace voxrelay {

CommandHandler::CommandHandler(VoxRelay& app,
                               AccessManager& accessManager,
                               BanManager& banManager,
                               PlayerManager& playerManager,
                               AudioManager& audioManager,
                               TriggerManager& triggerManager)
    : app_(app),
      accessManager_(accessManager),
      banManager_(banManager),
      playerManager_(playerManager),
      audioManager_(audioManager),
      triggerManager_(triggerManager) {}

void CommandHandler::Setup() {
    std::lock_guard<std::mutex> lock(mutex_);
    commands_.clear();
    commands_ = CreateAllCommands(app_, accessManager_, banManager_, playerManager_, audioManager_, triggerManager_);
    std::sort(commands_.begin(), commands_.end(), [](const auto& a, const auto& b) {
        return a->Order() > b->Order();
    });
    for (auto& cmd : commands_) {
        cmd->Init();
        cmd->Setup();
    }
    Logger::Instance().Info("CommandHandler", "Loaded " + std::to_string(commands_.size()) + " commands");
}

void CommandHandler::Reload() {
    Setup();
    Logger::Instance().Info("CommandHandler", "Commands reloaded");
}

void CommandHandler::HandleCommand(const std::string& rawLine, const std::shared_ptr<Player>& player) {
    if (!player) return;

    std::string line = rawLine;
    std::string cmdToken;
    std::string argToken;
    size_t sp = line.find(' ');
    if (sp == std::string::npos) {
        cmdToken = line;
    } else {
        cmdToken = line.substr(0, sp);
        argToken = Utils::Trim(line.substr(sp + 1));
    }

    std::string lastUrl = app_.LastUrl();
    if (!argToken.empty() && !lastUrl.empty()) {
        size_t pos = argToken.find("!last");
        while (pos != std::string::npos) {
            argToken.replace(pos, 5, lastUrl);
            pos = argToken.find("!last", pos + lastUrl.size());
        }
        line = cmdToken + " " + argToken;
    }

    int level = player->admin.level;
    std::string cmdLower = Utils::ToLower(cmdToken);
    bool isBanCheckCmd = (cmdLower == "!banstatus" || cmdLower == "!myban" || cmdLower == "!banhistory");
    if (player->index != 0 && !isBanCheckCmd) {
        auto ban = banManager_.CheckBan(player->uniqueId);
        if (ban.has_value()) {
            std::string msg = "{orange}[Blocked]{default} You are blocked from using VoxRelay";
            if (!ban->reason.empty()) msg += " (" + ban->reason + ")";
            if (ban->expiresAtEpoch > 0) {
                int64_t rem = ban->expiresAtEpoch - static_cast<int64_t>(std::time(nullptr));
                if (rem > 0) msg += " | " + std::to_string((rem + 59) / 60) + " min left";
            } else {
                msg += " | Permanent";
            }
            app_.SayPrivate(player, msg);
            return;
        }
    }
    std::string deniedMsg;
    int ret = -1;
    bool hasRet = false;

    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& command : commands_) {
        for (const auto& trig : command->Triggers()) {
            bool matched = false;
            std::smatch regexMatch;

            if (trig.kind == TriggerSpec::Kind::StartsWith) {
                std::string cmdLow = Utils::ToLower(cmdToken);
                std::string trigLow = Utils::ToLower(trig.text);
                matched = cmdLow.rfind(trigLow, 0) == 0;
            } else if (trig.kind == TriggerSpec::Kind::Exact) {
                matched = (Utils::ToLower(cmdToken) == Utils::ToLower(trig.text));
            } else {
                matched = std::regex_search(line, regexMatch, trig.pattern);
            }

            if (!matched) continue;

            if (level < command->Level()) {
                deniedMsg = "You do not have access to this command! (You: " +
                            std::to_string(level) + " | Required: " + std::to_string(command->Level()) + ")";
                continue;
            }

            try {
                if (trig.kind == TriggerSpec::Kind::Regex) {
                    std::string rewritten;
                    int r = command->ExecuteRegex(line, regexMatch, player, rewritten);
                    if (!rewritten.empty()) {
                        size_t rsp = rewritten.find(' ');
                        if (rsp == std::string::npos) {
                            cmdToken = rewritten;
                            argToken.clear();
                        } else {
                            cmdToken = rewritten.substr(0, rsp);
                            argToken = Utils::Trim(rewritten.substr(rsp + 1));
                        }
                        line = rewritten;
                        hasRet = false;
                    } else {
                        ret = r;
                        hasRet = true;
                    }
                } else {
                    ret = command->Execute(cmdToken, argToken, player);
                    hasRet = true;
                }
            } catch (const std::exception& ex) {
                Logger::Instance().Error("CommandHandler", std::string("Command error: ") + ex.what());
                app_.SayChat(std::string("Error: ") + ex.what());
            }

            deniedMsg.clear();
            if (hasRet && ret > 0) break;
        }
        if (hasRet && ret >= 0) break;
    }

    if (!deniedMsg.empty()) {
        app_.SayPrivate(player, deniedMsg);
    }
}

}
