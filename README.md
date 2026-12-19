# WSM — Daya Language & Full-Stack IOCP Server

This workspace contains:
1. **Daya (`.dya`) Interpreter** (`daya.asm` → `daya.exe`) — x86-64 NASM interpreter with variables, `if`/`elif`/`else`/`end`, `while`/`break`/`cont`/`end`, `pin`, terminal commands (`sys`, `spawn`), SQLite (`db_open`, `db_exec`, `srv_db`, `srv_db_post`), and HTTP server / reverse proxy (`srv_html`, `srv_text`, `srv_json`, `srv_dir`, `srv_proxy`, `srv_stats`, `srv_listen`).
2. **DayaServer (`daya_server.dll`)** — From-scratch Win32 IOCP + Winsock2 + SQLite3 HTTP/1.1 server & reverse proxy DLL.
3. **Web UI (`public/`)** — HTML, CSS, and JavaScript dashboard (`index.html`, `styles.css`, `app.js`).

## Quick Start

### Run the Full-Stack Daya Server (UI + SQLite + Laravel/npm Proxy)
```powershell
.\daya.exe package\server\main.dya
```
Open `http://127.0.0.1:18081/` in your browser.

### Run Daya Language Examples
```powershell
.\daya.exe package\pak\game_gui\main.dya
.\daya.exe package\pak\stats_chart\main.dya
.\daya.exe package\pak\game_tui\main.dya
.\daya.exe package\pak\all_packs_demo\main.dya
.\daya.exe package\pak\module_demo\main.dya
.\daya.exe package\pak\python_like\main.dya
.\daya.exe package\custom_var\main.dya
.\daya.exe package\string\main.dya
.\daya.exe package\input\main.dya
.\daya.exe package\loop\main.dya
.\daya.exe package\if\main.dya
```

See [docs/SERVER_DOCUMENTATION.md](docs/SERVER_DOCUMENTATION.md) for full English documentation and API reference.


### Built-in Package / Patch Installer (`daya.exe install`)
```powershell
.\daya.exe help
.\daya.exe install https://github.com/user/repo
.\daya.exe install https://example.com/my_pkg.zip
.\daya.exe install https://example.com/my_pkg.dya
```
Packages are installed into `package/pack/<package_name>/` with all folders and files extracted (similar to `git clone` / `wget`).


### Convert `.dya` to Standalone `.exe` & View SQLite in Terminal
```powershell
.\daya.exe build package\pak\tui_app\main.dya tui_app.exe
.\tui_app.exe

.\daya.exe db sql/localdata.sqlite "SELECT * FROM items"
```


### Build on Linux / macOS
```bash
chmod +x build.sh && ./build.sh
./daya package/pak/module_demo/main.dya
./daya build package/pak/gui_app/main.dya my_app web
```

### Build `daya.exe` from Assembly (with `icon/icon.ico`)
```powershell
nasm -f win64 daya.asm -o daya.o
windres daya.rc -O coff -o daya_res.o
gcc -no-pie daya.o daya_res.o -o daya.exe
```

### Check Version & Build GUI / Terminal / WebView `.exe`
```powershell
.\daya.exe -v
.\daya.exe build package\pak\gui_app\main.dya gui_app.exe gui
.\daya.exe build package\pak\tui_app\main.dya tui_app.exe terminal
.\daya.exe build package\pak\webview_app\main.dya webview_app.exe web
```
