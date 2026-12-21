#include "app/VoxRelayHandler.hpp"
#include "core/Config.hpp"
#include "core/Json.hpp"
#include "core/Logger.hpp"
#include "core/ProcessMonitor.hpp"
#include "core/Utils.hpp"
#include "net/HttpClient.hpp"
#include "net/Socket.hpp"
#include "net/SourceRCON.hpp"

#include <atomic>
#include <csignal>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>
#include <thread>

namespace {

std::atomic<bool> gStopRequested{false};
std::atomic<int> gSigCount{0};

void HandleSignal(int) {
    int c = ++gSigCount;
    gStopRequested = true;
    if (c >= 2) {
        std::_Exit(0);
    }
}

void PrintCliCommands() {
    std::cout
        << "CLI Console Commands:\n"
        << "  +quit / +exit   Cleanly shut down VoxRelay\n"
        << "  +pm             Show live Performance Monitor (CPU, RAM, threads, handles)\n"
        << "  +fm             Free unused working-set memory\n"
        << "  +log [N]        Show last N log lines (default: 20)\n"
        << "  +reload         Reload config, triggers, admins, and ban database\n"
        << "  +stopall        Stop all active audio clips and clear queue\n"
        << "  +bans           List active VoxRelay bans\n"
        << "  +help           Show this command list\n"
        << "  !<cmd>          Execute any in-game command as CONSOLE\n";
}

void StartCliConsole(voxrelay::VoxRelayHandler& handler) {
    std::thread([&handler]() {
        std::string line;
        while (!gStopRequested.load() && std::getline(std::cin, line)) {
            line = voxrelay::Utils::Trim(line);
            if (line.empty()) continue;

            std::string low = voxrelay::Utils::ToLower(line);
            if (low == "+quit" || low == "+exit") {
                gStopRequested = true;
                break;
            } else if (low == "+help") {
                PrintCliCommands();
            } else if (low == "+pm") {
                auto st = voxrelay::ProcessMonitor::Instance().Sample();
                std::cout << std::fixed << std::setprecision(1)
                          << "[PM] PID: " << st.pid
                          << " | CPU: " << st.cpuPercent << "% (Peak: " << st.peakCpuPercent << "%, Spikes: " << st.cpuSpikeCount << ")"
                          << " | Mem: " << voxrelay::Utils::HumanSize(static_cast<int64_t>(st.privateBytes))
                          << " | RAM: " << voxrelay::Utils::HumanSize(static_cast<int64_t>(st.workingSetBytes))
                          << " (Peak: " << voxrelay::Utils::HumanSize(static_cast<int64_t>(st.peakWorkingSetBytes)) << ")"
                          << " | Threads: " << st.threadCount
                          << " | Handles: " << st.handleCount
                          << " | Uptime: " << static_cast<int64_t>(st.uptimeSeconds) << "s\n";
            } else if (low == "+fm") {
                auto before = voxrelay::ProcessMonitor::Instance().Sample();
                voxrelay::ProcessMonitor::Instance().TrimMemory();
                auto after = voxrelay::ProcessMonitor::Instance().Sample();
                std::cout << "[FM] Trimmed RAM: "
                          << voxrelay::Utils::HumanSize(static_cast<int64_t>(before.workingSetBytes))
                          << " -> "
                          << voxrelay::Utils::HumanSize(static_cast<int64_t>(after.workingSetBytes)) << "\n";
            } else if (low.rfind("+log", 0) == 0) {
                size_t n = 20;
                if (line.size() > 5) {
                    try { n = static_cast<size_t>(std::stoul(line.substr(5))); } catch (...) {}
                }
                for (const auto& entry : voxrelay::Logger::Instance().RecentLogs(n)) {
                    std::cout << entry << "\n";
                }
            } else if (low == "+reload") {
                handler.TriggerReload();
                std::cout << "[CLI] Configuration reloaded.\n";
            } else if (low == "+stopall") {
                handler.StopAllAudio();
                std::cout << "[CLI] Stopped all audio.\n";
            } else if (low == "+bans") {
                if (auto* bm = handler.GetBanManager()) {
                    auto bans = bm->ActiveBans();
                    std::cout << "[CLI] Active bans (" << bans.size() << "):\n";
                    for (const auto& b : bans) {
                        std::cout << "  #" << b.id << " " << b.name << " (" << b.uniqueId << ") - " << b.reason << "\n";
                    }
                }
            } else if (line[0] == '!') {
                handler.ExecConsoleCommand(line);
            } else {
                std::cout << "Unknown CLI command. Type +help for available commands.\n";
            }
        }
    }).detach();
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
    StartCliConsole(handler);

    handler.Run(gStopRequested);

    voxrelay::Logger::Instance().Info("Main", "Shutting down VoxRelay...");
    handler.StopAllAudio();
    rconServer.Stop();
    voxrelay::SocketRuntime::Cleanup();
    std::_Exit(0);
}
