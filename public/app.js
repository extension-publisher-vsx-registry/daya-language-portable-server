async function loadStats() {
  try {
    const res = await fetch('/api/stats');
    const data = await res.json();
    document.getElementById('statReq').textContent = data.total_requests ?? 0;
    document.getElementById('statActive').textContent = data.active_connections ?? 0;
    document.getElementById('statConn').textContent = data.total_connections ?? 0;
    document.getElementById('statSent').textContent = data.bytes_sent ?? 0;
  } catch (err) {
    console.error('Failed to load stats:', err);
  }
}

async function loadItems() {
  const tbody = document.getElementById('itemsBody');
  try {
    const res = await fetch('/api/items');
    const rows = await res.json();
    if (!Array.isArray(rows) || rows.length === 0) {
      tbody.innerHTML = '<tr><td colspan="3" class="muted">No rows yet. Add one above!</td></tr>';
      return;
    }
    tbody.innerHTML = rows.map(r => `
      <tr>
        <td>${r.id}</td>
        <td>${escapeHtml(String(r.name ?? ''))}</td>
        <td><span class="badge">${escapeHtml(String(r.status ?? ''))}</span></td>
      </tr>
    `).join('');
  } catch (err) {
    tbody.innerHTML = `<tr><td colspan="3" class="muted">Error: ${escapeHtml(err.message)}</td></tr>`;
  }
}

async function testProxy(prefix, outId) {
  const el = document.getElementById(outId);
  el.textContent = 'Checking ' + prefix + '...';
  try {
    const res = await fetch(prefix);
    const txt = await res.text();
    el.textContent = `HTTP ${res.status}: ${txt.slice(0, 200)}`;
  } catch (err) {
    el.textContent = 'Error: ' + err.message;
  }
}

function escapeHtml(str) {
  return str.replace(/[&<>"']/g, ch => ({
    '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
  }[ch]));
}

document.getElementById('itemForm').addEventListener('submit', async (e) => {
  e.preventDefault();
  const nameEl = document.getElementById('itemName');
  const statusEl = document.getElementById('itemStatus');
  const payload = { name: nameEl.value.trim(), status: statusEl.value.trim() };
  if (!payload.name) return;

  await fetch('/api/items', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(payload)
  });

  nameEl.value = '';
  await loadItems();
  await loadStats();
});

document.getElementById('refreshBtn').addEventListener('click', () => {
  loadStats();
  loadItems();
});

loadStats();
loadItems();
setInterval(loadStats, 3000);


async function loadNetwork() {
  const el = document.getElementById('lanUrls');
  if (!el) return;
  try {
    const res = await fetch('/api/network');
    const data = await res.json();
    const urls = Array.isArray(data.urls) ? data.urls : [];
    const list = [data.localhost, ...urls].filter(Boolean);
    el.innerHTML = list.map(u => `
      <div class="proxy-item">
        <code>${escapeHtml(u)}</code>
        <span class="badge">Port ${data.port}</span>
      </div>
    `).join('');
  } catch (err) {
    el.innerHTML = `<div class="muted">Error: ${escapeHtml(err.message)}</div>`;
  }
}

async function runPing() {
  const host = document.getElementById('diagHost').value.trim() || '127.0.0.1';
  const out = document.getElementById('diagOut');
  out.textContent = 'Pinging ' + host + '...';
  try {
    const res = await fetch('/api/net/ping?host=' + encodeURIComponent(host));
    const data = await res.json();
    out.textContent = data.output || JSON.stringify(data, null, 2);
  } catch (err) {
    out.textContent = 'Error: ' + err.message;
  }
}

async function runPortCheck() {
  const host = document.getElementById('diagHost').value.trim() || '127.0.0.1';
  const port = document.getElementById('diagPort').value.trim() || '18081';
  const out = document.getElementById('diagOut');
  out.textContent = `Checking TCP ${host}:${port}...`;
  try {
    const res = await fetch(`/api/net/check?host=${encodeURIComponent(host)}&port=${encodeURIComponent(port)}`);
    const data = await res.json();
    out.textContent = data.ok
      ? `OPEN: ${data.host}:${data.port} (${data.latency_ms} ms)`
      : `CLOSED / UNREACHABLE: ${data.host}:${data.port}`;
  } catch (err) {
    out.textContent = 'Error: ' + err.message;
  }
}

async function runFirewall() {
  const port = document.getElementById('diagPort').value.trim() || '18081';
  const out = document.getElementById('diagOut');
  out.textContent = `Checking Windows Firewall for port ${port}...`;
  try {
    const res = await fetch('/api/net/firewall?port=' + encodeURIComponent(port));
    const data = await res.json();
    out.textContent = `Rule DayaServer_${data.port}: ${data.rule_exists ? 'ALLOWED' : 'NOT FOUND (Run as Admin: fw_allow ' + data.port + ')'}\n\n${data.profiles || ''}`;
  } catch (err) {
    out.textContent = 'Error: ' + err.message;
  }
}

loadNetwork();


async function loadPackages() {
  const listEl = document.getElementById('pkgList');
  if (!listEl) return;
  try {
    const res = await fetch('/api/pkg/list');
    const pkgs = await res.json();
    if (!Array.isArray(pkgs) || pkgs.length === 0) {
      listEl.innerHTML = '<div class="muted">No packages in package/pack/ yet.</div>';
      return;
    }
    listEl.innerHTML = pkgs.map(p => `
      <div class="proxy-item">
        <code>package/pack/${escapeHtml(p)}/</code>
        <span class="badge">Installed</span>
      </div>
    `).join('');
  } catch (err) {
    listEl.innerHTML = `<div class="muted">Error: ${escapeHtml(err.message)}</div>`;
  }
}

const pkgForm = document.getElementById('pkgForm');
if (pkgForm) {
  pkgForm.addEventListener('submit', async (e) => {
    e.preventDefault();
    const url = document.getElementById('pkgUrl').value.trim();
    const name = document.getElementById('pkgName').value.trim();
    const statusEl = document.getElementById('pkgStatus');
    if (!url) return;
    statusEl.textContent = 'Downloading & installing ' + url + '...';
    try {
      const res = await fetch('/api/pkg/install', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ url, name })
      });
      const data = await res.json();
      statusEl.textContent = data.ok ? 'Installed successfully!' : ('Failed: ' + (data.error || 'Error'));
      document.getElementById('pkgUrl').value = '';
      document.getElementById('pkgName').value = '';
      await loadPackages();
    } catch (err) {
      statusEl.textContent = 'Error: ' + err.message;
    }
  });
}

const sysForm = document.getElementById('sysForm');
if (sysForm) {
  sysForm.addEventListener('submit', async (e) => {
    e.preventDefault();
    const cmd = document.getElementById('sysCmd').value.trim();
    const outEl = document.getElementById('sysOut');
    if (!cmd) return;
    outEl.textContent = 'Running: ' + cmd + '...';
    try {
      const res = await fetch('/api/sys/run', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ cmd })
      });
      const data = await res.json();
      outEl.textContent = `[exit ${data.exit_code}]\n${data.output || ''}`;
    } catch (err) {
      outEl.textContent = 'Error: ' + err.message;
    }
  });
}

loadPackages();


function renderLiveChart(stats) {
  const host = document.getElementById('liveChart');
  if (!host) return;
  const items = [
    { label: 'Requests', val: stats.total_requests || 0, color: '#6366f1' },
    { label: 'Active Conn', val: stats.active_connections || 0, color: '#22d3ee' },
    { label: 'Total Conn', val: stats.total_connections || 0, color: '#10b981' },
    { label: 'KB Recv', val: Math.round((stats.bytes_received || 0) / 1024), color: '#f59e0b' },
    { label: 'KB Sent', val: Math.round((stats.bytes_sent || 0) / 1024), color: '#ec4899' },
  ];
  const max = Math.max(1, ...items.map(i => i.val));
  const w = 720, h = 170, barW = 72, gap = 58, startX = 56;
  const bars = items.map((it, idx) => {
    const bh = Math.max(4, Math.round((it.val / max) * 100));
    const x = startX + idx * (barW + gap);
    const y = 125 - bh;
    return `
      <rect x="${x}" y="${y}" width="${barW}" height="${bh}" rx="8" fill="${it.color}" opacity="0.9"/>
      <text x="${x + barW/2}" y="${y - 6}" text-anchor="middle" fill="#f8fafc" font-size="12" font-weight="600">${it.val}</text>
      <text x="${x + barW/2}" y="148" text-anchor="middle" fill="#94a3b8" font-size="12">${it.label}</text>
    `;
  }).join('');
  host.innerHTML = `<svg viewBox="0 0 ${w} ${h}" width="100%" height="${h}">${bars}</svg>`;
}

const _origLoadStats = loadStats;
loadStats = async function () {
  try {
    const res = await fetch('/api/stats');
    const data = await res.json();
    document.getElementById('statReq').textContent = data.total_requests ?? 0;
    document.getElementById('statActive').textContent = data.active_connections ?? 0;
    document.getElementById('statConn').textContent = data.total_connections ?? 0;
    document.getElementById('statSent').textContent = data.bytes_sent ?? 0;
    renderLiveChart(data);
  } catch (err) {
    console.error('Failed to load stats:', err);
  }
};
loadStats();
