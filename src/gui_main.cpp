#include "app/VoxRelayHandler.hpp"
#include "core/Config.hpp"
#include "core/Logger.hpp"
#include "gui/GuiServer.hpp"
#include "net/Socket.hpp"
#include "net/SourceRCON.hpp"

#include <atomic>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

std::atomic<bool> gStopRequested{false};

void HandleSignal(int) {
    gStopRequested = true;
}

#ifdef _WIN32
std::string FindChromiumAppHost() {
    const std::vector<std::string> candidates = {
        "C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe",
        "C:\\Program Files\\Microsoft\\Edge\\Application\\msedge.exe",
        "C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe",
        "C:\\Program Files (x86)\\Google\\Chrome\\Application\\chrome.exe"
    };
    for (const auto& p : candidates) {
        if (std::filesystem::exists(p)) return p;
    }
    return "";
}

bool LaunchDesktopWindowAndWait(const std::string& url) {
    std::string browserExe = FindChromiumAppHost();
    if (browserExe.empty()) {
        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return false;
    }

    auto profileDir = (std::filesystem::temp_directory_path() / "VoxRelayAppProfile").string();
    std::string cmdLine = "\"" + browserExe + "\" --app=\"" + url +
                          "\" --window-size=1180,820 --user-data-dir=\"" + profileDir +
                          "\" --no-first-run --disable-extensions";

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<char> buf(cmdLine.begin(), cmdLine.end());
    buf.push_back('\0');

    if (!CreateProcessA(nullptr, buf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return false;
    }

    std::thread([pi]() {
        WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        gStopRequested = true;
    }).detach();
    return true;
}
#else
void LaunchDesktopWindowAndWait(const std::string& url) {
    std::string cmd = "xdg-open \"" + url + "\" >/dev/null 2>&1 &";
    std::system(cmd.c_str());
}
#endif

void PrintHelp() {
    std::cout
        << "VoxRelay GUI v" << VOXRELAY_VERSION << " - Graphical Control Panel for VoxRelay\n"
        << "Author: SyntX34\n\n"
        << "Usage: voxrelay-gui [options]\n"
        << "  --config-folder <path>   Configuration folder path (default: config)\n"
        << "  --port <port>            Override GUI web port (default from config: 27080)\n"
        << "  --no-browser             Do not automatically open the desktop window\n"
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
        return 1;
    }

    voxrelay::Config config(configFolder);
    if (!config.Load()) {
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
        LaunchDesktopWindowAndWait(guiServer.Url());
    }

    handler.Run(gStopRequested);

    guiServer.Stop();
    handler.StopAllAudio();
    rconServer.Stop();
    voxrelay::SocketRuntime::Cleanup();
    return 0;
}

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return main(__argc, __argv);
}
#endif
