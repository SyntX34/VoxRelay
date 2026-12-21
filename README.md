# VoxRelay

A native **C++20** audio streaming and chat-command daemon for Source Engine dedicated servers (`srcds`).

> **Notice:** VoxRelay is a complete C++20 conversion of the original Python [Torchlight](https://github.com/srcdslab/torchlight) project by BotoX & srcdslab. It was rewritten from a personal POV over Python to achieve significantly lower CPU usage, deterministic memory control, faster startup, zero Python runtime overhead, and more configurable runtime options.

**Author:** [SyntX34](https://github.com/SyntX34)  
**Repository:** [https://github.com/SyntX34/VoxRelay](https://github.com/SyntX34/VoxRelay)  
**Original Project:** [srcdslab/torchlight](https://github.com/srcdslab/torchlight)

## Features (100% Parity + GUI & New Source Engine Features)

- **CLI & Graphical Control Panel**: Run headless with `voxrelay` (CLI) or launch `voxrelay-gui` for a live browser-based control panel (soundboard triggers, quick YouTube/URL/TTS play, queue viewer, live audio FX sliders, connected players, playback history, and real-time logs).
- **Audio Streaming (`FFmpeg` + `curl`)**: Stream local audio triggers, direct HTTP/HTTPS URLs, and YouTube audio directly to `sm-ext-Voice` with SOCKS5 proxy support and real-time position tracking.
- **New Source Engine Capabilities (Beyond Torchlight)**:
  - **Audio Queue**: `!queue` / `!q`, `!skip`, `!clearqueue` / `!cq` for sequential playback.
  - **Live Audio FX Filters**: `!volume <0.1-2.0>`, `!pitch <0.5-2.0>`, `!speed <0.5-2.0>`, `!bass <0-25>`, `!fxreset` via FFmpeg audio filter chains.
  - **Source Engine HUD Now-Playing**: Optional `PrintCenterTextAll` / `PrintHintTextToAll` announcements (`Hud.NowPlayingMode`: `"off"`, `"center"`, `"hint"`).
  - **Playback History & Replay**: `!history` and `!replay` to re-play the last track.
  - **SourceMod Server Bridge**: `!players` (live player list) and admin-only `!sm <server_command>` via `SMJSONAPI`.
- **Full Command Suite**:
  - Playback & Media: `!tplay`, `!yt`, `!yts`, `!random`, `!search`, voice triggers (`triggers.json`), `!stop`, `!stopall` / `!forcestopall`
  - Text-to-Speech & Translation: `!say` / `!say<lang>`, `!tsay<lang>`, `!dec` (DECTalk)
  - Info & Utilities: `!access`, `!who`, `!whois`, `!cc` (WolframAlpha), `!define` / `!ud` (UrbanDictionary), `!w` / `!vv` (OpenWeather), `!wunder` (WUnderground), automatic URL metadata filter (`URLFilter`)
  - Moderation & Control: `!enable`, `!disable`, `!votedisable` / `!disablevote`, `!reload`, `!exec`
- **SourceMod Integration**: Full `SMJSONAPI` TCP client with auto-reconnect, event/forward subscriptions, late-load replay, and `SourceRCON` server.
- **Anti-Spam & Advertiser**: Per-level audio limits (`Uses`, `TotalTime`, `MaxLength`, `DelayFactor`), sliding-window anti-spam cooldowns, vote-to-stop, and configurable hint advertiser.
- **Extended Configurability**: Configurable chat prefix/line lengths, network timeouts, audio buffer size, updater interval, external tool paths (`ffmpeg`, `curl`, `yt-dlp`), extra FFmpeg args, vote ratios, RCON welcome message, and optional file logging.

## Requirements

### Runtime
- [FFmpeg](https://ffmpeg.org/)
- `curl` (preinstalled on Windows 10/11 and most Linux distributions)
- [yt-dlp](https://github.com/yt-dlp/yt-dlp) (for `!yt` / `!yts` / YouTube `!tplay`)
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

### GUI
```bash
voxrelay-gui --config-folder config
```
Opens the control panel automatically at `http://127.0.0.1:27080/` (pass `--no-browser` for headless servers or `--port <port>` to override).

Options:
- `--config-folder <path>`: Path to `config.json`, `admins.json`, `flags.json`, `triggers.json` (default: `config`)
- `--no-proxy-check`: Skip startup network & proxy diagnostics
- `--version`: Print version and exit
- `--help`: Show CLI help

## Community & Legal

- [Contributing Guidelines](CONTRIBUTING.md)
- [Code of Conduct](CODE_OF_CONDUCT.md)
- [Security Policy](SECURITY.md)
- [Third-Party Notices](THIRD_PARTY.md)
- [Notice](NOTICE)

## License

Licensed under the [LGPL-3.0](LICENSE) license, consistent with the original Torchlight project.
