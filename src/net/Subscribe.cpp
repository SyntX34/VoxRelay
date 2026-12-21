#include "net/Subscribe.hpp"
#include "core/Logger.hpp"

namespace voxrelay {

SubscribeBase::SubscribeBase(AsyncClient& client, std::string moduleName)
    : client_(client), module_(std::move(moduleName)) {}

std::vector<bool> SubscribeBase::Register(const std::vector<std::string>& events) {
    Json req = Json::MakeObject();
    req["method"] = "subscribe";
    req["module"] = module_;
    Json::Array evArr;
    for (const auto& e : events) evArr.emplace_back(e);
    req["events"] = Json(std::move(evArr));

    auto resp = client_.Send(req);
    std::vector<bool> results;
    if (!resp.has_value() || !resp->Get("events").IsArray()) {
        return results;
    }

    const auto& respEvents = resp->Get("events").AsArray();
    std::lock_guard<std::mutex> lock(mutex_);
    for (size_t i = 0; i < respEvents.size() && i < events.size(); ++i) {
        bool ok = respEvents[i].AsInt(-1) >= 0;
        results.push_back(ok);
        if (ok && callbacks_.find(events[i]) == callbacks_.end()) {
            callbacks_[events[i]] = {};
        }
    }
    return results;
}

std::vector<bool> SubscribeBase::Unregister(const std::vector<std::string>& events) {
    Json req = Json::MakeObject();
    req["method"] = "unsubscribe";
    req["module"] = module_;
    Json::Array evArr;
    for (const auto& e : events) evArr.emplace_back(e);
    req["events"] = Json(std::move(evArr));

    auto resp = client_.Send(req);
    std::vector<bool> results;
    if (!resp.has_value() || !resp->Get("events").IsArray()) {
        return results;
    }

    const auto& respEvents = resp->Get("events").AsArray();
    std::lock_guard<std::mutex> lock(mutex_);
    for (size_t i = 0; i < respEvents.size() && i < events.size(); ++i) {
        bool ok = respEvents[i].AsInt(-1) >= 0;
        results.push_back(ok);
        if (ok) {
            callbacks_.erase(events[i]);
        }
    }
    return results;
}

bool SubscribeBase::Hook(const std::string& eventName, EventCallback callback) {
    bool needsRegister = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        needsRegister = (callbacks_.find(eventName) == callbacks_.end());
    }
    if (needsRegister) {
        auto res = Register({eventName});
        if (res.empty() || !res[0]) return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    callbacks_[eventName].push_back(std::move(callback));
    return true;
}

std::vector<bool> SubscribeBase::Replay(const std::vector<std::string>& events) {
    std::vector<std::string> filtered;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& e : events) {
            if (callbacks_.find(e) != callbacks_.end()) {
                filtered.push_back(e);
            }
        }
    }

    Json req = Json::MakeObject();
    req["method"] = "replay";
    req["module"] = module_;
    Json::Array evArr;
    for (const auto& e : filtered) evArr.emplace_back(e);
    req["events"] = Json(std::move(evArr));

    auto resp = client_.Send(req);
    std::vector<bool> results;
    if (!resp.has_value() || !resp->Get("events").IsArray()) {
        return results;
    }
    for (const auto& item : resp->Get("events").AsArray()) {
        results.push_back(item.AsInt(-1) >= 0);
    }
    return results;
}

bool SubscribeBase::OnPublish(const Json& obj) {
    const Json& event = obj.Get("event");
    std::string name = event.Get("name").AsString();
    const Json& data = event.Get("data");

    std::vector<EventCallback> copy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = callbacks_.find(name);
        if (it == callbacks_.end()) return false;
        copy = it->second;
    }

    for (const auto& cb : copy) {
        try {
            cb(data);
        } catch (const std::exception& ex) {
            Logger::Instance().Error("Subscribe", "Event callback error for " + name + ": " + ex.what());
        }
    }
    return true;
}

}
