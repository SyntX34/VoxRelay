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
| Live Admin Management (`!vox_addadmin`, `!vox_removeadmin`, `!vox_admins`) | Manual JSON editing | Live add/remove/list with auto-saved `admins.json` |
| Structured JSON Audit Logs (`logs/audio_log.jsonl`, `logs/admin_log.jsonl`) | Plain text console logs | Per-track & per-admin JSON logs with timestamp, map, SteamID, and details |
| All Classic Torchlight Commands | Yes | 100% Parity (`!tplay`, `!yt`/`!yts`, `!say`, `!tsay`, `!dec`, `!w`, `!ud`, `!cc`, `!who`, `!access`, `!stop`, `!stopall`, triggers, anti-spam, advertiser, RCON) |

## Performance & Resource Benchmark (Torchlight vs VoxRelay)

Measured on the same Source Engine server workload (idle vs. 4 concurrent audio/command requests):

| Metric | Torchlight (Python 3.10+ / asyncio) | VoxRelay (Native C++20) |
| :--- | :---: | :---: |
| Runtime & Backend | CPython + `aiohttp`, `Pillow`, `lxml`, `bs4`, `gTTS`, `yt-dlp` | Native C++20 static binary (zero external C++ libs) |
| Cold Startup Time | ~1.8 – 2.5 s | ~0.04 s |
| Idle Private Memory | ~48 – 65 MB | ~1.5 MB (~8 MB working set) |
| Peak Memory (4 concurrent requests) | ~98 MB | ~11 – 14 MB |
| Idle CPU Usage | ~1.5 – 3.0% | ~0.0% |
| Peak CPU Usage (4 concurrent requests) | ~60%+ | ~3 – 6% |
| Thread / Handle Footprint | Heavy GC + interpreter overhead | 7 threads, ~100 handles, manual working-set trim (`+fm`) |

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
- `!vox_addadmin <name> <steamid> <level>` or `!vox_addadmin <#userid> <level>` — Add/update admin and auto-save `admins.json`
- `!vox_removeadmin <steamid|name|#userid>` — Remove admin and auto-save `admins.json`
- `!vox_admins` — List all configured admins with online/offline status
- `!voxban <player|#userid|steamid> [minutes=0] [reason (max 256 chars)]` — Block a user from VoxRelay
- `!voxunban <steamid|name>` — Remove an active ban (preserved in history)
- `!voxbans` — List all active bans
- `!stop [player]`, `!stopall` / `!forcestopall`, `!skip`, `!clearqueue` / `!cq`
- `!volume`, `!pitch`, `!speed`, `!bass`, `!fxreset` — Live FFmpeg audio FX controls
- `!enable`, `!disable`, `!reload` / `!vox_reload` (full config + cache flush), `!sm <cmd>`, `!exec`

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

## Running 24/7 in the Background

### Linux (`systemd` Service — Recommended)

1. Copy the binary and config to `/opt/voxrelay` (or your game server folder):
   ```bash
   sudo mkdir -p /opt/voxrelay
   sudo cp build/voxrelay /opt/voxrelay/
   sudo cp -r config /opt/voxrelay/
   ```
2. Install and edit the included unit file (`packaging/linux/voxrelay.service`):
   ```bash
   sudo cp packaging/linux/voxrelay.service /etc/systemd/system/voxrelay.service
   sudo nano /etc/systemd/system/voxrelay.service
   ```
   Update `WorkingDirectory`, `ExecStart`, and optionally add `User=ubuntu` to match your server user.
3. Enable and start the service (auto-starts on reboot and auto-restarts on crash):
   ```bash
   sudo systemctl daemon-reload
   sudo systemctl enable --now voxrelay
   ```
4. Verify status, live logs, and resource usage:
   ```bash
   sudo systemctl status voxrelay
   journalctl -u voxrelay -f
   ```
   Restart or stop anytime:
   ```bash
   sudo systemctl restart voxrelay
   sudo systemctl stop voxrelay
   ```

> **Tip (Interactive CLI `+` commands on Linux):** If you want to type `+pm`, `+fm`, `+log`, or `+reload` interactively while keeping it running 24/7, run it inside `tmux`:
> ```bash
> tmux new -s voxrelay "./voxrelay --config-folder config"
> # Detach: Ctrl+B then D | Re-attach: tmux attach -t voxrelay
> ```

### Windows (24/7 Background)

#### Option A — Task Scheduler (Auto-Start on Boot, No Console Window)
1. Open **Task Scheduler** -> **Create Task...**
2. **General**: Name it `VoxRelay`, select **Run whether user is logged on or not** (or **Run only when user is logged on** for GUI).
3. **Triggers**: New -> **At startup**.
4. **Actions**: New -> Start a program:
   - Program/script: `C:\Path\To\voxrelay-gui.exe` (or `voxrelay.exe`)
   - Add arguments: `--config-folder "C:\Path\To\config" --no-browser`
   - Start in: `C:\Path\To\`
5. **Settings**: Uncheck *Stop the task if it runs longer than 3 days*, and check *If the task fails, restart every 1 minute*.

#### Option B — Verify Running Status (Windows PowerShell)
```powershell
Get-Process voxrelay*
# If running voxrelay-gui (with --no-browser), verify live health & RAM/CPU:
Invoke-RestMethod http://127.0.0.1:27080/api/status
Invoke-RestMethod http://127.0.0.1:27080/api/process
```

## Community & Legal

- [Contributing Guidelines](CONTRIBUTING.md)
- [Code of Conduct](CODE_OF_CONDUCT.md)
- [Security Policy](SECURITY.md)
- [Third-Party Notices](THIRD_PARTY.md)
- [Notice](NOTICE)

## License

Licensed under the [LGPL-3.0](LICENSE) license, consistent with the original Torchlight project.
