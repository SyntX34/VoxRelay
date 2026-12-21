#pragma once

#include <cstdint>

namespace voxrelay {

struct Clients {
    static constexpr int MAXPLAYERS = 65;
    static constexpr int MAX_NAME_LENGTH = 128;
    static constexpr int MAX_AUTHID_LENGTH = 64;
};

struct AdminFlagBits {
    static constexpr uint32_t ADMFLAG_RESERVATION = 1u << 0;
    static constexpr uint32_t ADMFLAG_GENERIC     = 1u << 1;
    static constexpr uint32_t ADMFLAG_KICK        = 1u << 2;
    static constexpr uint32_t ADMFLAG_BAN         = 1u << 3;
    static constexpr uint32_t ADMFLAG_UNBAN       = 1u << 4;
    static constexpr uint32_t ADMFLAG_SLAY        = 1u << 5;
    static constexpr uint32_t ADMFLAG_CHANGEMAP   = 1u << 6;
    static constexpr uint32_t ADMFLAG_CONVARS     = 1u << 7;
    static constexpr uint32_t ADMFLAG_CONFIG      = 1u << 8;
    static constexpr uint32_t ADMFLAG_CHAT        = 1u << 9;
    static constexpr uint32_t ADMFLAG_VOTE        = 1u << 10;
    static constexpr uint32_t ADMFLAG_PASSWORD    = 1u << 11;
    static constexpr uint32_t ADMFLAG_RCON        = 1u << 12;
    static constexpr uint32_t ADMFLAG_CHEATS      = 1u << 13;
    static constexpr uint32_t ADMFLAG_ROOT        = 1u << 14;
    static constexpr uint32_t ADMFLAG_CUSTOM1     = 1u << 15;
    static constexpr uint32_t ADMFLAG_CUSTOM2     = 1u << 16;
    static constexpr uint32_t ADMFLAG_CUSTOM3     = 1u << 17;
    static constexpr uint32_t ADMFLAG_CUSTOM4     = 1u << 18;
    static constexpr uint32_t ADMFLAG_CUSTOM5     = 1u << 19;
    static constexpr uint32_t ADMFLAG_CUSTOM6     = 1u << 20;
};

}
