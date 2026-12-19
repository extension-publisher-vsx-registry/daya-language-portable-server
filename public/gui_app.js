function showTab(id, btn) {
  document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
  document.querySelectorAll('.nav-btn').forEach(b => b.classList.remove('active'));
  document.getElementById('tab-' + id).classList.add('active');
  if (btn) btn.classList.add('active');
}

function updateCode() {
  const title = document.getElementById('cfgTitle').value.trim() || 'My Daya App';
  const width = document.getElementById('cfgWidth').value || '1100';
  const height = document.getElementById('cfgHeight').value || '720';
  const mode = document.getElementById('cfgMode').value;
  const port = document.getElementById('cfgPort').value || '18083';
  const icon = document.getElementById('cfgIcon').value.trim() || 'icon/icon.ico';
  const db = document.getElementById('cfgDb').value.trim() || 'data/app.sqlite';
  const exe = document.getElementById('cfgExe').value.trim() || 'my_app.exe';

  const dya = `import theme\n\nset_icon("${icon}")\nsrv_auto_dev\ndb_open "${db}"\ndb_exec "CREATE TABLE IF NOT EXISTS items (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL, status TEXT NOT NULL)"\n\nsrv_db "/api/items" "SELECT id, name, status FROM items ORDER BY id DESC"\nsrv_db_post "/api/items" "INSERT INTO items (name, status) VALUES (?, ?)"\nsrv_dir "/public" "./public"\nsrv_dir "/icon" "./icon"\n\nsrv_listen_bg ${port}\ngui_web "${title}" "http://127.0.0.1:${port}/public/gui_app.html" ${width} ${height}`;
  document.getElementById('genDya').textContent = dya;
  document.getElementById('genCmd').textContent = `.\\daya.exe build main.dya ${exe} ${mode} ${icon}`;

  document.getElementById('prevTitle').textContent = title;
  document.getElementById('prevMode').textContent = mode;
  document.getElementById('prevSize').textContent = `${width} x ${height}`;
  document.getElementById('prevIcon').textContent = icon;
  document.getElementById('prevDb').textContent = db;
}

function copyBuildCmd() {
  const txt = document.getElementById('genCmd').textContent;
  navigator.clipboard?.writeText(txt);
}

async function loadDb() {
  const tbody = document.getElementById('dbRows');
  try {
    const res = await fetch('/api/items');
    const rows = await res.json();
    tbody.innerHTML = rows.map(r => `<tr><td>${r.id}</td><td>${r.name}</td><td>${r.status}</td></tr>`).join('') || '<tr><td colspan="3">No rows</td></tr>';
  } catch (e) {
    tbody.innerHTML = '<tr><td colspan="3">Database offline</td></tr>';
  }
}

document.getElementById('dbForm')?.addEventListener('submit', async (e) => {
  e.preventDefault();
  const name = document.getElementById('dbName').value.trim();
  const status = document.getElementById('dbStatus').value.trim();
  if (!name) return;
  await fetch('/api/items', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ name, status })
  });
  document.getElementById('dbName').value = '';
  loadDb();
});

updateCode();
loadDb();
