# VoxRelay

A native **C++20** audio streaming, soundboard, and chat-command daemon for Source Engine dedicated servers (`srcds`).

> **Notice:** VoxRelay is a complete C++20 rewrite of the original Python [Torchlight](https://github.com/srcdslab/torchlight) project by BotoX & srcdslab. It was converted from a personal engineering POV over Python to achieve dramatically lower CPU usage, ~1.5 MB private RAM footprint, instant startup, zero Python runtime overhead, a native desktop GUI + Process Viewer, and modern Source Engine features.

**Author:** [SyntX34](https://github.com/SyntX34)  
**Repository:** [https://github.com/SyntX34/VoxRelay](https://github.com/SyntX34/VoxRelay)  
**Original Project:** [srcdslab/torchlight](https://github.com/srcdslab/torchlight)

## Torchlight vs VoxRelay

| Feature | Torchlight (Python) | VoxRelay (C++20) |
| :--- | :---: | :---: |
| Core Language & Footprint | Python 3.10+ (~60–120 MB RAM, high CPU) | Native C++20 (~1.5 MB private RAM, ~0% idle CPU) |
| External C++ Dependencies | Many pip packages (`aiohttp`, `Pillow`, `lxml`, `gTTS`, etc.) | Zero external C++ libraries (self-contained binary) |
| Desktop GUI (`voxrelay-gui`) | None | Native frameless desktop app + live dashboard |
| Built-in Process Viewer | None | Live CPU/RAM sparklines, spike detection, threads, handles, memory trim |
| Interactive CLI Console (`+` commands) | None | `+pm`, `+fm`, `+log`, `+reload`, `+stopall`, `+bans`, `+quit`, `+help` |
| YouTube WARP Proxy Streaming | `yt-dlp -g` + `curl` (prone to 403 / stream errors) | Direct `yt-dlp -o -` piped to FFmpeg stdin (`android_vr`/`tv`/`ios`/`web`) |
| Audio Queue (`!queue`, `!skip`, `!clearqueue`) | None | Built-in sequential queue with auto-advance |
| Live Audio FX (`!volume`, `!pitch`, `!speed`, `!bass`, `!fxreset`) | Static volume only | Real-time FFmpeg DSP filter chains |
| Source Engine HUD Now-Playing | Chat only | Optional `PrintCenterTextAll` / `PrintHintTextToAll` HUD |
| Playback History & Replay (`!history`, `!replay`) | None | Rolling 50-track history with one-command replay |
| Persistent User Ban Database (`voxrelay.db`) | None | Atomic DB with timed/permanent bans, 256-char reason, full history |
| Ban Status & History (`!banstatus`, `!myban`, `!banhistory`) | None | Check own or another user's ban status and history |
| Dynamic Public/Admin Help (`!voxhelp` / `!vhelp`) | None | Role-aware command listing |
| SourceMod Server Bridge (`!players`, `!sm`) | None | Live player list & admin `ServerCommand` bridge |
| All Classic Torchlight Commands | Yes | 100% Parity (`!tplay`, `!yt`/`!yts`, `!say`, `!tsay`, `!dec`, `!w`, `!ud`, `!cc`, `!who`, `!access`, `!stop`, `!stopall`, triggers, anti-spam, advertiser, RCON) |

## In-Game Commands

### Public & Audio
- `!voxhelp` / `!vhelp` — Show available public (and admin) commands
- `!yt` / `!yts <query|url>` — Search and stream YouTube directly through WARP proxy
- `!tplay <url>` — Play direct audio URL or YouTube link
- `!queue` / `!q [url]` — View queue or add a track
- `!history` / `!replay` — View recent tracks or replay the last track
- `!say<lang> <text>` / `!tsay<lang> <text>` — Google TTS & Translate+TTS
- `!dec <text>` — DECTalk speech synthesis
- `!random`, `!search <term>`, and all triggers in `triggers.json`
- `!banstatus [user]` / `!myban` / `!banhistory [user]` — Check ban status and history (works even while banned)
- `!players`, `!access`, `!who`, `!whois`, `!w`, `!wunder`, `!ud`/`!define`, `!cc`, `!votedisable`

### Admin & Moderation
- `!voxban <player|#userid|steamid> [minutes=0] [reason (max 256 chars)]` — Block a user from VoxRelay
- `!voxunban <steamid|name>` — Remove an active ban (preserved in history)
- `!voxbans` — List all active bans
- `!stop [player]`, `!stopall` / `!forcestopall`, `!skip`, `!clearqueue` / `!cq`
- `!volume`, `!pitch`, `!speed`, `!bass`, `!fxreset` — Live FFmpeg audio FX controls
- `!enable`, `!disable`, `!reload`, `!sm <cmd>`, `!exec`

## Interactive CLI Commands

While running `voxrelay` in a terminal, type any of these directly:
- `+pm` — Print live Performance Monitor (CPU %, peak, spikes, RAM, threads, handles, uptime)
- `+fm` — Free unused working-set memory
- `+log [N]` — Print last `N` log entries (default 20)
- `+reload` — Reload config, triggers, admins, and ban database
- `+stopall` — Stop all active audio and clear queue
- `+bans` — List active bans
- `+quit` / `+exit` — Clean shutdown (`CTRL+C` also shuts down cleanly)
- `!<command>` — Run any in-game command as `CONSOLE`

## Requirements

### Runtime
- [FFmpeg](https://ffmpeg.org/)
- `curl` (preinstalled on Windows 10/11 and most Linux distributions)
- [yt-dlp](https://github.com/yt-dlp/yt-dlp) + Node.js (for `!yt` / `!yts` / YouTube `!tplay`)
- [DECTalk](https://github.com/dectalk/dectalk) (optional, for `!dec`)

### Game Server
- [sm-ext-AsyncSocket](https://github.com/srcdslab/sm-ext-asyncsocket)
- [smjansson](https://github.com/srcdslab/sm-ext-SMJansson)
- [SMJSONAPI](https://github.com/srcdslab/sm-plugin-SMJSONAPI)
- [sm-ext-Voice](https://github.com/srcdslab/sm-ext-Voice)

## Building from Source

```bash
git clone https://github.com/SyntX34/VoxRelay.git
cd VoxRelay
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## Usage

### CLI
```bash
voxrelay --config-folder config
```

### Desktop GUI
```bash
voxrelay-gui --config-folder config
```
Launches as a native desktop app window (`http://127.0.0.1:27080/`). Pass `--no-browser` for headless servers or `--port <port>` to override.

## Community & Legal

- [Contributing Guidelines](CONTRIBUTING.md)
- [Code of Conduct](CODE_OF_CONDUCT.md)
- [Security Policy](SECURITY.md)
- [Third-Party Notices](THIRD_PARTY.md)
- [Notice](NOTICE)

## License

Licensed under the [LGPL-3.0](LICENSE) license, consistent with the original Torchlight project.
