#pragma once

#include "core/Json.hpp"
#include "net/AsyncClient.hpp"

#include <string>
#include <vector>

namespace voxrelay {

class SourceModAPI {
public:
    explicit SourceModAPI(AsyncClient& client);

    Json Call(const std::string& function, const Json::Array& args);
    void CPrintToChatAll(const std::string& message);
    void CPrintToChat(int clientIndex, const std::string& message);
    void PrintCenterTextAll(const std::string& message);
    void PrintHintTextToAll(const std::string& message);
    void ServerCommand(const std::string& command);
    int GetUserFlagBits(int clientIndex);

private:
    AsyncClient& client_;
};

}
