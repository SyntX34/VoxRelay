#include "game/Player.hpp"
#include "core/Logger.hpp"

namespace voxrelay {

Player::Player(int index,
               int userId,
               std::string uniqueId,
               std::string address,
               std::string name)
    : index(index),
      userId(userId),
      uniqueId(std::move(uniqueId)),
      address(std::move(address)),
      name(std::move(name)) {
    admin.name = this->name;
    admin.uniqueId = this->uniqueId;
    admin.flagBits = 0;
    admin.level = 0;
    audioStorage = std::make_shared<AudioStorage>();
}

void Player::OnConnect() {
    if (!audioStorage) {
        audioStorage = std::make_shared<AudioStorage>();
    }
}

void Player::OnActivate() {
    active = true;
}

void Player::OnClientPostAdminCheck(uint32_t flagBits, const SourcemodConfig& smConfig) {
    admin.flagBits = flagBits;
    admin.groups = smConfig.GetGroupsByFlags(flagBits);

    Logger::Instance().Info(
        "Player",
        "#" + std::to_string(userId) + " \"" + name + "\"(" + uniqueId + ") FlagBits: " + std::to_string(flagBits));

    auto highest = smConfig.GetHighestGroupLevel(admin.groups);
    if (highest.has_value() && highest->level > admin.level) {
        admin.level = highest->level;
    }
}

void Player::OnInfo(const std::string& newName) {
    name = newName;
}

void Player::OnDisconnect(const std::string&) {
    active = false;
}

}
