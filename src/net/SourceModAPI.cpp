#include "net/SourceModAPI.hpp"
#include "core/Logger.hpp"

namespace voxrelay {

SourceModAPI::SourceModAPI(AsyncClient& client) : client_(client) {}

Json SourceModAPI::Call(const std::string& function, const Json::Array& args) {
    Json req = Json::MakeObject();
    req["method"] = "function";
    req["function"] = function;
    req["args"] = Json(args);

    auto resp = client_.Send(req);
    if (!resp.has_value() || !resp->IsObject()) {
        return Json::MakeObject();
    }
    if (resp->Contains("error") && !resp->Get("error").IsNull() && !resp->Get("error").AsString().empty()) {
        Logger::Instance().Error("SourceModAPI", function + " error: " + resp->Get("error").AsString());
    }
    return *resp;
}

void SourceModAPI::CPrintToChatAll(const std::string& message) {
    Call("CPrintToChatAll", {Json(message)});
}

void SourceModAPI::CPrintToChat(int clientIndex, const std::string& message) {
    Call("CPrintToChat", {Json(clientIndex), Json(message)});
}

void SourceModAPI::PrintCenterTextAll(const std::string& message) {
    Call("PrintCenterTextAll", {Json(message)});
}

void SourceModAPI::PrintHintTextToAll(const std::string& message) {
    Call("PrintHintTextToAll", {Json(message)});
}

void SourceModAPI::ServerCommand(const std::string& command) {
    Call("ServerCommand", {Json(command)});
}

int SourceModAPI::GetUserFlagBits(int clientIndex) {
    Json res = Call("GetUserFlagBits", {Json(clientIndex)});
    return static_cast<int>(res.Get("result").AsInt(0));
}

}
