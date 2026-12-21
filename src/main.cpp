#include "app/VoxRelayHandler.hpp"
#include "core/Config.hpp"
#include "core/Json.hpp"
#include "core/Logger.hpp"
#include "net/HttpClient.hpp"
#include "net/Socket.hpp"
#include "net/SourceRCON.hpp"

#include <atomic>
#include <csignal>
#include <iostream>
#include <string>

namespace {

std::atomic<bool> gStopRequested{false};

void HandleSignal(int) {
    gStopRequested = true;
}

void PrintHelp() {
    std::cout
        << "VoxRelay v" << VOXRELAY_VERSION << " - Native C++20 Source Engine Audio & Bot Daemon\n"
        << "Author: SyntX34\n\n"
        << "Usage: voxrelay [options]\n"
        << "  --config-folder <path>   Configuration folder path (default: config)\n"
        << "  --no-proxy-check         Skip startup network and proxy diagnostics\n"
        << "  --version                Print version and exit\n"
        << "  --help                   Show this help message and exit\n";
}

void RunProxyDiagnostics(const std::string& proxyUrl, const std::string& curlBin) {
    std::cout << "============================================================\n";
    std::cout << " Network & Proxy Status Check (VoxRelay)\n";
    std::cout << "============================================================\n";
    std::cout << "  Target Proxy : " << (proxyUrl.empty() ? "(none)" : proxyUrl) << "\n";

    auto direct = voxrelay::HttpClient::Get("https://api.ipify.org?format=json", 3, "", 0, curlBin);
    if (direct.ok && !direct.body.empty()) {
        try {
            auto j = voxrelay::Json::Parse(direct.body);
            std::cout << "  Normal IP    : " << j.Get("ip").AsString("Unknown") << "\n";
        } catch (...) {
            std::cout << "  Normal IP    : Parse error\n";
        }
    } else {
        std::cout << "  Normal IP    : Direct check failed\n";
    }

    if (!proxyUrl.empty()) {
        std::string host = "127.0.0.1";
        uint16_t port = 40000;
        size_t schemePos = proxyUrl.find("://");
        std::string hostPort = (schemePos != std::string::npos) ? proxyUrl.substr(schemePos + 3) : proxyUrl;
        size_t colon = hostPort.rfind(':');
        if (colon != std::string::npos) {
            host = hostPort.substr(0, colon);
            try {
                port = static_cast<uint16_t>(std::stoi(hostPort.substr(colon + 1)));
            } catch (...) {}
        }

        voxrelay::TcpSocket probe;
        if (probe.Connect(host, port, 2000)) {
            std::cout << "  Proxy Port   : " << port << " is OPEN and CONNECTED\n";
            probe.Close();
        } else {
            std::cout << "  Proxy Port   : " << port << " is NOT REACHABLE\n";
        }

        auto proxied = voxrelay::HttpClient::Get("https://api.ipify.org?format=json", 4, proxyUrl, 0, curlBin);
        if (proxied.ok && !proxied.body.empty()) {
            try {
                auto j = voxrelay::Json::Parse(proxied.body);
                std::cout << "  Proxy IP     : " << j.Get("ip").AsString("Unknown") << "\n";
            } catch (...) {
                std::cout << "  Proxy IP     : Parse error\n";
            }
        } else {
            std::cout << "  Proxy IP     : Proxy internet check failed\n";
        }
    }
    std::cout << "============================================================\n";
}

}

int main(int argc, char** argv) {
    std::string configFolder = "config";
    bool skipProxyCheck = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            PrintHelp();
            return 0;
        }
        if (arg == "--version" || arg == "-v") {
            std::cout << "VoxRelay " << VOXRELAY_VERSION << "\n";
            return 0;
        }
        if (arg == "--no-proxy-check") {
            skipProxyCheck = true;
            continue;
        }
        if (arg == "--config-folder" && i + 1 < argc) {
            configFolder = argv[++i];
            continue;
        }
    }

    if (!voxrelay::SocketRuntime::Init()) {
        std::cerr << "Failed to initialize socket runtime.\n";
        return 1;
    }

    voxrelay::Config config(configFolder);
    if (!config.Load()) {
        std::cerr << "Failed to load configuration from " << config.Filepath() << "\n";
        voxrelay::SocketRuntime::Cleanup();
        return 1;
    }

    const auto& logCfg = config.Get("Logging");
    voxrelay::Logger::Instance().Configure(
        logCfg.Get("level").AsString("INFO"),
        logCfg.Get("file").AsString("")
    );

    if (!skipProxyCheck && config.Get("StartupProxyCheck").AsBool(true)) {
        std::string proxy = config.Get("VoiceServer").Get("Proxy").AsString();
        if (proxy.empty()) {
            proxy = config.Get("Command").Get("YouTubeSearch").Get("parameters").Get("proxy").AsString();
        }
        std::string curlBin = config.Get("Tools").Get("CurlPath").AsString("curl");
        RunProxyDiagnostics(proxy, curlBin);
    }

    std::signal(SIGINT, HandleSignal);
    std::signal(SIGTERM, HandleSignal);

    voxrelay::VoxRelayHandler handler(config);

    const auto& rconCfg = config.Get("TorchRCON");
    voxrelay::SourceRCONServer rconServer(
        rconCfg.Get("Host").AsString("0.0.0.0"),
        static_cast<uint16_t>(rconCfg.Get("Port").AsInt(27004)),
        rconCfg.Get("Password").AsString("supersecretpassword"),
        rconCfg.Get("WelcomeMessage").AsString("Welcome to VoxRelay! - Authenticated!\n"),
        [&handler](const std::string& cmd) { handler.ExecConsoleCommand(cmd); }
    );
    rconServer.Start();

    handler.Run(gStopRequested);

    voxrelay::Logger::Instance().Info("Main", "Shutting down VoxRelay...");
    handler.StopAllAudio();
    rconServer.Stop();
    voxrelay::SocketRuntime::Cleanup();
    return 0;
}
