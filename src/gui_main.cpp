#include "app/VoxRelayHandler.hpp"
#include "core/Config.hpp"
#include "core/Logger.hpp"
#include "gui/GuiServer.hpp"
#include "net/Socket.hpp"
#include "net/SourceRCON.hpp"

#include <atomic>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

std::atomic<bool> gStopRequested{false};

void HandleSignal(int) {
    gStopRequested = true;
}

void OpenBrowserUrl(const std::string& url) {
#ifdef _WIN32
    ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
    std::string cmd = "xdg-open \"" + url + "\" >/dev/null 2>&1 &";
    std::system(cmd.c_str());
#endif
}

void PrintHelp() {
    std::cout
        << "VoxRelay GUI v" << VOXRELAY_VERSION << " - Graphical Control Panel for VoxRelay\n"
        << "Author: SyntX34\n\n"
        << "Usage: voxrelay-gui [options]\n"
        << "  --config-folder <path>   Configuration folder path (default: config)\n"
        << "  --port <port>            Override GUI web port (default from config: 27080)\n"
        << "  --no-browser             Do not automatically open the browser\n"
        << "  --version                Print version and exit\n"
        << "  --help                   Show this help message and exit\n";
}

}

int main(int argc, char** argv) {
    std::string configFolder = "config";
    uint16_t portOverride = 0;
    bool noBrowser = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            PrintHelp();
            return 0;
        }
        if (arg == "--version" || arg == "-v") {
            std::cout << "VoxRelay GUI " << VOXRELAY_VERSION << "\n";
            return 0;
        }
        if (arg == "--no-browser") {
            noBrowser = true;
            continue;
        }
        if (arg == "--config-folder" && i + 1 < argc) {
            configFolder = argv[++i];
            continue;
        }
        if (arg == "--port" && i + 1 < argc) {
            try {
                portOverride = static_cast<uint16_t>(std::stoi(argv[++i]));
            } catch (...) {}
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

    const auto& guiCfg = config.Get("Gui");
    std::string guiHost = guiCfg.Get("Host").AsString("127.0.0.1");
    uint16_t guiPort = portOverride > 0 ? portOverride : static_cast<uint16_t>(guiCfg.Get("Port").AsInt(27080));
    bool autoOpen = !noBrowser && guiCfg.Get("AutoOpenBrowser").AsBool(true);

    voxrelay::GuiServer guiServer(guiHost, guiPort, handler);
    if (guiServer.Start() && autoOpen) {
        OpenBrowserUrl(guiServer.Url());
    }

    handler.Run(gStopRequested);

    guiServer.Stop();
    handler.StopAllAudio();
    rconServer.Stop();
    voxrelay::SocketRuntime::Cleanup();
    return 0;
}
