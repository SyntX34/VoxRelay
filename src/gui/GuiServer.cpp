#include "gui/GuiServer.hpp"
#include "core/Json.hpp"
#include "core/Logger.hpp"
#include "core/ProcessMonitor.hpp"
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
  .tabs { display: flex; gap: 8px; margin-bottom: 18px; border-bottom: 1px solid var(--border); padding-bottom: 10px; }
  .tab-btn { background: transparent; color: var(--muted); border: 1px solid transparent; padding: 7px 14px; border-radius: 6px; cursor: pointer; font-weight: 600; }
  .tab-btn.active { background: #1e2433; color: var(--text); border-color: var(--border); }
  .hidden { display: none !important; }
  .pv-wrap { max-width: 920px; margin: 0 auto; }
  .pv-metrics { display: grid; grid-template-columns: repeat(4, 1fr); gap: 12px; margin: 16px 0; }
  @media (max-width: 720px) { .pv-metrics { grid-template-columns: repeat(2, 1fr); } }
  .pv-metric { background: #12151d; border: 1px solid var(--border); border-radius: 8px; padding: 14px 16px; }
  .pv-metric .val { font-size: 1.45rem; font-weight: 700; margin-bottom: 4px; }
  .pv-metric .lbl { font-size: 0.8rem; color: var(--muted); }
  .pv-charts { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; margin-bottom: 20px; }
  @media (max-width: 720px) { .pv-charts { grid-template-columns: 1fr; } }
  .pv-chart-card { background: #12151d; border: 1px solid var(--border); border-radius: 8px; padding: 12px 14px; }
  .pv-chart-hdr { display: flex; justify-content: space-between; font-size: 0.82rem; color: var(--muted); margin-bottom: 8px; }
  canvas.spark { width: 100%; height: 96px; display: block; }
  table.pv-table { width: 100%; border-collapse: collapse; font-size: 0.88rem; margin-bottom: 20px; }
  table.pv-table th { text-align: left; color: var(--muted); font-weight: 500; padding: 8px 6px; border-bottom: 1px solid var(--border); }
  table.pv-table td { padding: 10px 6px; border-bottom: 1px solid #1d2230; }
  table.pv-table th:not(:first-child), table.pv-table td:not(:first-child) { text-align: right; }
  .pv-detail-row { display: flex; justify-content: space-between; padding: 10px 2px; border-bottom: 1px solid #1d2230; font-size: 0.88rem; }
  .pv-detail-row span:first-child { color: #cbd5e1; }
  .pv-detail-row span:last-child { font-weight: 600; }
  .spike-badge { background: rgba(239,68,68,0.2); color: #f87171; padding: 2px 8px; border-radius: 999px; font-size: 0.74rem; margin-left: 8px; font-weight: 600; }
  .switch { position: relative; display: inline-block; width: 42px; height: 22px; }
  .switch input { opacity: 0; width: 0; height: 0; }
  .slider-toggle { position: absolute; cursor: pointer; inset: 0; background: #2d3548; border-radius: 22px; transition: .2s; }
  .slider-toggle:before { position: absolute; content: ""; height: 16px; width: 16px; left: 3px; bottom: 3px; background: #fff; border-radius: 50%; transition: .2s; }
  .switch input:checked + .slider-toggle { background: #6366f1; }
  .switch input:checked + .slider-toggle:before { transform: translateX(20px); }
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

<div class="tabs">
  <button id="tabBtnDash" class="tab-btn active" onclick="switchTab('dash')">Dashboard</button>
  <button id="tabBtnProc" class="tab-btn" onclick="switchTab('proc')">Process Viewer</button>
</div>

<div id="tabDash">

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
</div>

<div id="tabProc" class="pv-wrap hidden">
  <h2 style="font-size:1.35rem;margin-bottom:6px">Process Viewer</h2>
  <p class="muted" style="margin-bottom:18px">What VoxRelay is using right now: its own process and any helpers it has started. Updated every second while this page is open.</p>

  <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:16px;gap:12px">
    <div>
      <div style="font-weight:600;margin-bottom:3px">High Performance Mode</div>
      <div class="muted">Reduces dashboard polling frequency to keep UI overhead minimal.</div>
    </div>
    <label class="switch">
      <input id="perfToggle" type="checkbox" onchange="togglePerfMode()">
      <span class="slider-toggle"></span>
    </label>
  </div>

  <div class="pv-metrics">
    <div class="pv-metric"><div class="val" id="pvMem">0 MB</div><div class="lbl">Memory</div></div>
    <div class="pv-metric"><div class="val" id="pvRam">0 MB</div><div class="lbl">In RAM, with shared</div></div>
    <div class="pv-metric"><div class="val"><span id="pvCpu">0%</span><span id="pvSpike" class="spike-badge hidden">HIGH CPU</span></div><div class="lbl">Processor</div></div>
    <div class="pv-metric"><div class="val" id="pvThreads">0</div><div class="lbl">Threads</div></div>
  </div>

  <div class="pv-charts">
    <div class="pv-chart-card">
      <div class="pv-chart-hdr"><span>Memory, last minute</span><span id="pvMemMax">100 MB</span></div>
      <canvas id="memChart" class="spark" width="420" height="96"></canvas>
    </div>
    <div class="pv-chart-card">
      <div class="pv-chart-hdr"><span>Processor, last minute</span><span id="pvCpuMax">25%</span></div>
      <canvas id="cpuChart" class="spark" width="420" height="96"></canvas>
    </div>
  </div>

  <h3 style="font-size:1rem;margin-bottom:8px">Processes</h3>
  <table class="pv-table">
    <thead><tr><th>Name</th><th>PID</th><th>Processor</th><th>Memory</th><th>Threads</th></tr></thead>
    <tbody id="pvProcRows"></tbody>
  </table>

  <h3 style="font-size:1rem;margin-bottom:8px">VoxRelay in detail</h3>
  <div style="margin-bottom:16px">
    <div class="pv-detail-row"><span>Reserved memory (commit)</span><span id="pvCommit">0 MB</span></div>
    <div class="pv-detail-row"><span>Most in RAM since it started</span><span id="pvPeakRam">0 MB</span></div>
    <div class="pv-detail-row"><span>Processor time used</span><span id="pvCpuTime">0.0 s</span></div>
    <div class="pv-detail-row"><span>Peak CPU / Spikes (&ge;25%)</span><span id="pvPeakCpu">0.0% (0 spikes)</span></div>
    <div class="pv-detail-row"><span>Handles</span><span id="pvHandles">0</span></div>
    <div class="pv-detail-row"><span>Running for</span><span id="pvUptime">0 s</span></div>
  </div>

  <button class="secondary" onclick="trimMem()">Free unused memory</button>
</div>

<script>
let activeTab = 'dash';
let perfMode = false;
function switchTab(t) {
  activeTab = t;
  document.getElementById('tabDash').classList.toggle('hidden', t !== 'dash');
  document.getElementById('tabProc').classList.toggle('hidden', t !== 'proc');
  document.getElementById('tabBtnDash').classList.toggle('active', t === 'dash');
  document.getElementById('tabBtnProc').classList.toggle('active', t === 'proc');
  if (t === 'proc') refreshProcess(); else refresh();
}
function togglePerfMode() {
  perfMode = document.getElementById('perfToggle').checked;
}
function fmtBytes(b) {
  if (b >= 1073741824) return (b / 1073741824).toFixed(2) + ' GB';
  if (b >= 1048576) return (b / 1048576).toFixed(1) + ' MB';
  if (b >= 1024) return Math.round(b / 1024) + ' KB';
  return b + ' B';
}
function fmtUptime(s) {
  s = Math.floor(s);
  const h = Math.floor(s / 3600);
  const m = Math.floor((s % 3600) / 60);
  const sec = s % 60;
  if (h > 0) return h + ' h ' + m + ' min';
  if (m > 0) return m + ' min ' + sec + ' s';
  return sec + ' s';
}
function drawSpark(canvasId, values, maxVal, strokeColor, fillColor) {
  const c = document.getElementById(canvasId);
  if (!c) return;
  const ctx = c.getContext('2d');
  const w = c.width, h = c.height;
  ctx.clearRect(0, 0, w, h);
  ctx.strokeStyle = '#1f2533';
  ctx.beginPath(); ctx.moveTo(0, h - 1); ctx.lineTo(w, h - 1); ctx.stroke();
  if (!values.length) return;
  const step = w / 59;
  const startX = w - (values.length - 1) * step;
  ctx.beginPath();
  values.forEach((v, i) => {
    const x = startX + i * step;
    const y = h - Math.min(1, v / maxVal) * (h - 6) - 2;
    if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
  });
  ctx.strokeStyle = strokeColor;
  ctx.lineWidth = 2;
  ctx.stroke();
  ctx.lineTo(w, h);
  ctx.lineTo(startX, h);
  ctx.closePath();
  ctx.fillStyle = fillColor;
  ctx.fill();
}
async function trimMem() {
  await fetch('/api/process/trim', { method: 'POST' });
  refreshProcess();
}
async function refreshProcess() {
  try {
    const r = await fetch('/api/process');
    const p = await r.json();
    document.getElementById('pvMem').textContent = fmtBytes(p.private_bytes);
    document.getElementById('pvRam').textContent = fmtBytes(p.working_set_bytes);
    document.getElementById('pvCpu').textContent = p.cpu_percent.toFixed(1) + '%';
    document.getElementById('pvSpike').classList.toggle('hidden', p.cpu_percent < 25.0);
    document.getElementById('pvThreads').textContent = p.thread_count;
    document.getElementById('pvCommit').textContent = fmtBytes(p.commit_bytes);
    document.getElementById('pvPeakRam').textContent = fmtBytes(p.peak_working_set_bytes);
    document.getElementById('pvCpuTime').textContent = p.total_cpu_seconds.toFixed(1) + ' s';
    document.getElementById('pvPeakCpu').textContent = p.peak_cpu_percent.toFixed(1) + '% (' + p.cpu_spike_count + ' spikes)';
    document.getElementById('pvHandles').textContent = p.handle_count;
    document.getElementById('pvUptime').textContent = fmtUptime(p.uptime_seconds);

    document.getElementById('pvProcRows').innerHTML = p.processes.map(pr =>
      `<tr><td><b>${pr.name}</b></td><td>${pr.pid}</td><td>${pr.cpu_percent.toFixed(1)}%</td><td>${fmtBytes(pr.memory_bytes)}</td><td>${pr.threads}</td></tr>`
    ).join('');

    const memVals = p.history.map(x => x.mem);
    const maxMem = Math.max(104857600, ...memVals.map(v => v * 1.25));
    document.getElementById('pvMemMax').textContent = fmtBytes(maxMem);
    drawSpark('memChart', memVals, maxMem, '#6366f1', 'rgba(99,102,241,0.18)');

    const cpuVals = p.history.map(x => x.cpu);
    const maxCpu = Math.max(25, ...cpuVals.map(v => Math.ceil(v / 10) * 10));
    document.getElementById('pvCpuMax').textContent = maxCpu + '%';
    const isHigh = p.cpu_percent >= 25.0;
    drawSpark('cpuChart', cpuVals, maxCpu, isHigh ? '#ef4444' : '#22c55e', isHigh ? 'rgba(239,68,68,0.2)' : 'rgba(34,197,94,0.18)');
  } catch (e) {}
}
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
setInterval(() => {
  if (activeTab === 'proc') {
    refreshProcess();
  } else if (!perfMode) {
    refresh();
  }
}, 1000);
setInterval(() => {
  if (activeTab === 'dash' && perfMode) refresh();
}, 4000);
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

    if (method == "GET" && path == "/api/process") {
        return ProcessMonitor::Instance().SampleToJson().Dump(-1);
    }

    if (method == "POST" && path == "/api/process/trim") {
        bool ok = ProcessMonitor::Instance().TrimMemory();
        return ok ? R"({"ok":true})" : R"({"ok":false})";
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
