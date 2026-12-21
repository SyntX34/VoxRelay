#include "gui/GuiServer.hpp"
#include "core/Json.hpp"
#include "core/Logger.hpp"
#include "core/Utils.hpp"

#include <fstream>
#include <sstream>

namespace voxrelay {

namespace {

const char* kDashboardHtml = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>VoxRelay Control Panel</title>
<style>
  :root {
    --bg: #0f1117; --card: #181c26; --border: #262c3a;
    --text: #e6edf3; --muted: #8b949e; --accent: #3b82f6;
    --accent-hover: #2563eb; --danger: #ef4444; --ok: #22c55e;
  }
  * { box-sizing: border-box; margin: 0; padding: 0; }
  body { font-family: system-ui, -apple-system, Segoe UI, Roboto, sans-serif; background: var(--bg); color: var(--text); padding: 20px; }
  header { display: flex; justify-content: space-between; align-items: center; margin-bottom: 20px; padding-bottom: 14px; border-bottom: 1px solid var(--border); flex-wrap: wrap; gap: 12px; }
  h1 { font-size: 1.4rem; display: flex; align-items: center; gap: 10px; }
  .badge { font-size: 0.78rem; padding: 4px 10px; border-radius: 999px; font-weight: 600; }
  .badge.ok { background: rgba(34,197,94,0.18); color: var(--ok); }
  .badge.off { background: rgba(239,68,68,0.18); color: var(--danger); }
  .grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(340px, 1fr)); gap: 16px; }
  .card { background: var(--card); border: 1px solid var(--border); border-radius: 10px; padding: 16px; }
  .card h2 { font-size: 1rem; margin-bottom: 12px; color: #cbd5e1; display: flex; justify-content: space-between; align-items: center; }
  .row { display: flex; gap: 8px; margin-bottom: 10px; flex-wrap: wrap; align-items: center; }
  input, select, textarea { background: #0d1016; border: 1px solid var(--border); color: var(--text); border-radius: 6px; padding: 8px 10px; font-size: 0.9rem; }
  input[type="text"], textarea { width: 100%; }
  button { background: var(--accent); color: #fff; border: none; border-radius: 6px; padding: 8px 14px; font-weight: 600; cursor: pointer; font-size: 0.86rem; }
  button:hover { background: var(--accent-hover); }
  button.danger { background: var(--danger); }
  button.secondary { background: #2d3548; }
  .pill-list { display: flex; flex-wrap: wrap; gap: 6px; max-height: 180px; overflow-y: auto; }
  .pill { background: #23293a; border: 1px solid var(--border); color: var(--text); padding: 6px 10px; border-radius: 6px; cursor: pointer; font-size: 0.82rem; }
  .pill:hover { border-color: var(--accent); }
  .list { display: flex; flex-direction: column; gap: 6px; max-height: 200px; overflow-y: auto; font-size: 0.86rem; }
  .item { background: #12151e; border: 1px solid var(--border); border-radius: 6px; padding: 8px 10px; display: flex; justify-content: space-between; align-items: center; gap: 8px; }
  .muted { color: var(--muted); font-size: 0.82rem; }
  .logs { background: #0a0c10; border: 1px solid var(--border); border-radius: 6px; padding: 10px; height: 220px; overflow-y: auto; font-family: Consolas, monospace; font-size: 0.78rem; line-height: 1.45; white-space: pre-wrap; }
  .slider-row { display: grid; grid-template-columns: 80px 1fr 50px; align-items: center; gap: 10px; margin-bottom: 8px; font-size: 0.85rem; }
</style>
</head>
<body>
<header>
  <h1>VoxRelay <span class="muted" id="ver"></span> <span id="connBadge" class="badge off">Disconnected</span></h1>
  <div class="row" style="margin:0">
    <button onclick="apiPost('/api/stopall')" class="danger">Stop All</button>
    <button onclick="apiPost('/api/skip')" class="secondary">Skip</button>
    <button onclick="apiPost('/api/reload')" class="secondary">Reload Config</button>
  </div>
</header>

<div class="grid">
  <div class="card">
    <h2>Quick Play &amp; Command</h2>
    <div class="row">
      <input id="playInput" type="text" placeholder="YouTube search, URL, or !command (e.g. !yt never gonna give you up)">
    </div>
    <div class="row">
      <button onclick="runQuick('!yt ')">YouTube</button>
      <button onclick="runQuick('!tplay ')" class="secondary">Play URL</button>
      <button onclick="runQuick('!queue ')" class="secondary">Add to Queue</button>
      <button onclick="runQuick('!say ')" class="secondary">TTS Say</button>
      <button onclick="runRaw()" class="secondary">Run Raw</button>
    </div>
  </div>

  <div class="card">
    <h2>Audio FX (Live Filters) <button class="secondary" onclick="resetFx()">Reset</button></h2>
    <div class="slider-row"><span>Volume</span><input id="fxVol" type="range" min="0.1" max="2.0" step="0.05" value="1.0" oninput="updateFxLabel()"><span id="fxVolVal">1.00</span></div>
    <div class="slider-row"><span>Pitch</span><input id="fxPitch" type="range" min="0.5" max="2.0" step="0.05" value="1.0" oninput="updateFxLabel()"><span id="fxPitchVal">1.00</span></div>
    <div class="slider-row"><span>Speed</span><input id="fxSpeed" type="range" min="0.5" max="2.0" step="0.05" value="1.0" oninput="updateFxLabel()"><span id="fxSpeedVal">1.00</span></div>
    <div class="slider-row"><span>Bass (dB)</span><input id="fxBass" type="range" min="0" max="20" step="1" value="0" oninput="updateFxLabel()"><span id="fxBassVal">0</span></div>
    <button onclick="applyFx()">Apply FX</button>
  </div>

  <div class="card">
    <h2>Now Playing &amp; Queue</h2>
    <div class="list" id="activeList"><span class="muted">No active audio clips.</span></div>
    <h2 style="margin-top:12px">Queue <button class="secondary" onclick="apiPost('/api/clearqueue')">Clear</button></h2>
    <div class="list" id="queueList"><span class="muted">Queue is empty.</span></div>
  </div>

  <div class="card">
    <h2>Soundboard Triggers</h2>
    <div class="pill-list" id="triggerList"><span class="muted">Loading triggers...</span></div>
  </div>

  <div class="card">
    <h2>Connected Players (<span id="playerCount">0</span>)</h2>
    <div class="list" id="playerList"><span class="muted">No players connected.</span></div>
  </div>

  <div class="card">
    <h2>Recent History <button class="secondary" onclick="execCmd('!replay')">Replay Last</button></h2>
    <div class="list" id="historyList"><span class="muted">No history yet.</span></div>
  </div>
</div>

<div class="card" style="margin-top:16px">
  <h2>Live Logs</h2>
  <div class="logs" id="logBox"></div>
</div>

<script>
async function apiPost(path, body = {}) {
  await fetch(path, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(body) });
  refresh();
}
async function execCmd(cmd) {
  await apiPost('/api/exec', { command: cmd });
}
function runQuick(prefix) {
  const v = document.getElementById('playInput').value.trim();
  if (!v) return;
  execCmd(prefix + v);
  document.getElementById('playInput').value = '';
}
function runRaw() {
  const v = document.getElementById('playInput').value.trim();
  if (!v) return;
  execCmd(v);
  document.getElementById('playInput').value = '';
}
function updateFxLabel() {
  document.getElementById('fxVolVal').textContent = parseFloat(document.getElementById('fxVol').value).toFixed(2);
  document.getElementById('fxPitchVal').textContent = parseFloat(document.getElementById('fxPitch').value).toFixed(2);
  document.getElementById('fxSpeedVal').textContent = parseFloat(document.getElementById('fxSpeed').value).toFixed(2);
  document.getElementById('fxBassVal').textContent = document.getElementById('fxBass').value;
}
async function applyFx() {
  await apiPost('/api/fx', {
    volume: parseFloat(document.getElementById('fxVol').value),
    pitch: parseFloat(document.getElementById('fxPitch').value),
    speed: parseFloat(document.getElementById('fxSpeed').value),
    bass: parseFloat(document.getElementById('fxBass').value)
  });
}
async function resetFx() {
  document.getElementById('fxVol').value = 1.0;
  document.getElementById('fxPitch').value = 1.0;
  document.getElementById('fxSpeed').value = 1.0;
  document.getElementById('fxBass').value = 0;
  updateFxLabel();
  await applyFx();
}
async function refresh() {
  try {
    const r = await fetch('/api/status');
    const d = await r.json();
    document.getElementById('ver').textContent = 'v' + d.version;
    const badge = document.getElementById('connBadge');
    badge.textContent = d.connected ? 'Connected to SMAPI' : 'Waiting for SMAPI';
    badge.className = 'badge ' + (d.connected ? 'ok' : 'off');

    const activeEl = document.getElementById('activeList');
    activeEl.innerHTML = d.active_clips.length ? d.active_clips.map(c =>
      `<div class="item"><span>${c.player}: ${c.uri.slice(0, 60)}</span><span class="muted">${c.position.toFixed(1)}s</span></div>`
    ).join('') : '<span class="muted">No active audio clips.</span>';

    const queueEl = document.getElementById('queueList');
    queueEl.innerHTML = d.queue.length ? d.queue.map((q, i) =>
      `<div class="item"><span>#${i+1} ${q.title}</span><span class="muted">${q.player}</span></div>`
    ).join('') : '<span class="muted">Queue is empty.</span>';

    const trigEl = document.getElementById('triggerList');
    trigEl.innerHTML = d.triggers.length ? d.triggers.map(t =>
      `<span class="pill" onclick="execCmd('${t.replace(/'/g, "\\'")}')">${t}</span>`
    ).join('') : '<span class="muted">No triggers configured.</span>';

    document.getElementById('playerCount').textContent = d.players.length;
    const plEl = document.getElementById('playerList');
    plEl.innerHTML = d.players.length ? d.players.map(p =>
      `<div class="item"><span>#${p.userid} ${p.name}</span><span class="muted">lvl ${p.level} | ${p.unique_id}</span></div>`
    ).join('') : '<span class="muted">No players connected.</span>';

    const histEl = document.getElementById('historyList');
    histEl.innerHTML = d.history.length ? d.history.map(h =>
      `<div class="item"><span>${h.title}</span><span class="muted">${h.player}</span></div>`
    ).join('') : '<span class="muted">No history yet.</span>';

    const logBox = document.getElementById('logBox');
    logBox.textContent = d.logs.join('\n');
    logBox.scrollTop = logBox.scrollHeight;
  } catch (e) {}
}
refresh();
setInterval(refresh, 1500);
</script>
</body>
</html>
)HTML";

}

GuiServer::GuiServer(const std::string& host, uint16_t port, VoxRelayHandler& handler)
    : host_(host), port_(port), handler_(handler) {}

GuiServer::~GuiServer() {
    Stop();
}

bool GuiServer::Start() {
    if (!listenSock_.BindAndListen(host_, port_, 16)) {
        Logger::Instance().Error("GuiServer", "Failed to bind GUI server on " + host_ + ":" + std::to_string(port_));
        return false;
    }
    running_ = true;
    acceptThread_ = std::thread(&GuiServer::AcceptLoop, this);
    Logger::Instance().Info("GuiServer", "GUI dashboard available at " + Url());
    return true;
}

void GuiServer::Stop() {
    running_ = false;
    listenSock_.Close();
    if (acceptThread_.joinable()) {
        acceptThread_.join();
    }
}

std::string GuiServer::Url() const {
    std::string h = (host_ == "0.0.0.0" || host_.empty()) ? "127.0.0.1" : host_;
    return "http://" + h + ":" + std::to_string(port_) + "/";
}

void GuiServer::AcceptLoop() {
    while (running_.load()) {
        std::string peer;
        TcpSocket client = listenSock_.Accept(peer);
        if (!client.IsValid()) {
            if (!running_.load()) break;
            continue;
        }
        std::thread(&GuiServer::HandleClient, this, std::move(client)).detach();
    }
}

void GuiServer::SendHttp(TcpSocket& sock, int status, const std::string& contentType, const std::string& body) {
    std::string statusText = (status == 200) ? "OK" : (status == 404 ? "Not Found" : "Bad Request");
    std::ostringstream oss;
    oss << "HTTP/1.1 " << status << " " << statusText << "\r\n"
        << "Content-Type: " << contentType << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Connection: close\r\n"
        << "Cache-Control: no-store\r\n\r\n";
    std::string header = oss.str();
    sock.SendAll(header.data(), header.size());
    if (!body.empty()) {
        sock.SendAll(body.data(), body.size());
    }
}

void GuiServer::HandleClient(TcpSocket client) {
    std::string req;
    char buf[4096];
    ptrdiff_t n = client.Recv(buf, sizeof(buf));
    if (n <= 0) return;
    req.append(buf, static_cast<size_t>(n));

    size_t headerEnd = req.find("\r\n\r\n");
    if (headerEnd == std::string::npos) return;

    std::string headerPart = req.substr(0, headerEnd);
    std::string body = req.substr(headerEnd + 4);

    std::istringstream iss(headerPart);
    std::string method, path, version;
    iss >> method >> path >> version;

    std::string contentType = "application/json";
    int statusCode = 200;
    std::string respBody = HandleApiRequest(method, path, body, contentType, statusCode);
    SendHttp(client, statusCode, contentType, respBody);
}

std::string GuiServer::HandleApiRequest(const std::string& method,
                                        const std::string& path,
                                        const std::string& body,
                                        std::string& contentType,
                                        int& statusCode) {
    if (method == "GET" && (path == "/" || path == "/index.html")) {
        contentType = "text/html; charset=utf-8";
        return kDashboardHtml;
    }

    if (method == "GET" && path == "/api/status") {
        Json out = Json::MakeObject();
        out["version"] = VOXRELAY_VERSION;
        out["connected"] = handler_.IsConnected();

        Json activeArr = Json::MakeArray();
        if (auto* am = handler_.GetAudioManager()) {
            for (const auto& c : am->ActiveClipsInfo()) {
                Json item = Json::MakeObject();
                item["uri"] = c.uri;
                item["player"] = c.playerName;
                item["userid"] = c.userId;
                item["position"] = c.position;
                activeArr.PushBack(std::move(item));
            }
        }
        out["active_clips"] = std::move(activeArr);

        Json queueArr = Json::MakeArray();
        if (auto* am = handler_.GetAudioManager()) {
            for (const auto& q : am->QueueSnapshot()) {
                Json item = Json::MakeObject();
                item["title"] = q.title;
                item["player"] = q.player ? q.player->name : "CONSOLE";
                queueArr.PushBack(std::move(item));
            }
        }
        out["queue"] = std::move(queueArr);

        Json trigArr = Json::MakeArray();
        if (auto* tm = handler_.GetTriggerManager()) {
            for (const auto& kv : tm->VoiceTriggers()) {
                trigArr.PushBack(Json(kv.first));
            }
        }
        out["triggers"] = std::move(trigArr);

        Json playersArr = Json::MakeArray();
        if (auto* pm = handler_.GetPlayerManager()) {
            for (const auto& p : pm->AllPlayers()) {
                Json item = Json::MakeObject();
                item["userid"] = p->userId;
                item["name"] = p->name;
                item["unique_id"] = p->uniqueId;
                item["level"] = p->admin.level;
                playersArr.PushBack(std::move(item));
            }
        }
        out["players"] = std::move(playersArr);

        Json histArr = Json::MakeArray();
        if (auto* am = handler_.GetAudioManager()) {
            for (const auto& h : am->RecentHistory(15)) {
                Json item = Json::MakeObject();
                item["title"] = h.title;
                item["player"] = h.playerName;
                histArr.PushBack(std::move(item));
            }
        }
        out["history"] = std::move(histArr);

        Json logsArr = Json::MakeArray();
        for (const auto& line : Logger::Instance().RecentLogs(120)) {
            logsArr.PushBack(Json(line));
        }
        out["logs"] = std::move(logsArr);

        return out.Dump(-1);
    }

    if (method == "POST" && path == "/api/exec") {
        try {
            Json j = Json::Parse(body);
            std::string cmd = j.Get("command").AsString();
            if (!cmd.empty()) {
                handler_.ExecConsoleCommand(cmd);
            }
            return R"({"ok":true})";
        } catch (...) {
            statusCode = 400;
            return R"({"ok":false})";
        }
    }

    if (method == "POST" && path == "/api/stopall") {
        handler_.StopAllAudio();
        return R"({"ok":true})";
    }

    if (method == "POST" && path == "/api/skip") {
        if (auto* am = handler_.GetAudioManager()) am->SkipCurrent();
        return R"({"ok":true})";
    }

    if (method == "POST" && path == "/api/clearqueue") {
        if (auto* am = handler_.GetAudioManager()) am->ClearQueue();
        return R"({"ok":true})";
    }

    if (method == "POST" && path == "/api/reload") {
        handler_.TriggerReload();
        return R"({"ok":true})";
    }

    if (method == "POST" && path == "/api/fx") {
        try {
            Json j = Json::Parse(body);
            AudioFxSettings fx;
            fx.volume = j.Get("volume").AsDouble(1.0);
            fx.pitch = j.Get("pitch").AsDouble(1.0);
            fx.speed = j.Get("speed").AsDouble(1.0);
            fx.bassBoostDb = j.Get("bass").AsDouble(0.0);
            if (auto* am = handler_.GetAudioManager()) am->SetFx(fx);
            return R"({"ok":true})";
        } catch (...) {
            statusCode = 400;
            return R"({"ok":false})";
        }
    }

    statusCode = 404;
    return R"({"error":"not found"})";
}

}
