#pragma once

#include "core/Json.hpp"
#include "net/AsyncClient.hpp"

#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace voxrelay {

class SubscribeBase {
public:
    using EventCallback = std::function<void(const Json&)>;

    SubscribeBase(AsyncClient& client, std::string moduleName);
    virtual ~SubscribeBase() = default;

    std::vector<bool> Register(const std::vector<std::string>& events);
    std::vector<bool> Unregister(const std::vector<std::string>& events);
    bool Hook(const std::string& eventName, EventCallback callback);
    std::vector<bool> Replay(const std::vector<std::string>& events);
    bool OnPublish(const Json& obj);

private:
    AsyncClient& client_;
    std::string module_;
    std::mutex mutex_;
    std::unordered_map<std::string, std::vector<EventCallback>> callbacks_;
};

class GameEvents : public SubscribeBase {
public:
    explicit GameEvents(AsyncClient& client) : SubscribeBase(client, "gameevents") {}
};

class Forwards : public SubscribeBase {
public:
    explicit Forwards(AsyncClient& client) : SubscribeBase(client, "forwards") {}
};

}
