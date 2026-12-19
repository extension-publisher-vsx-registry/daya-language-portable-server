# DayaServer — Full-Stack Win32 IOCP Server, SQLite, Reverse Proxy & Terminal Runner

`daya_server.dll` is a zero-dependency, high-performance HTTP/1.1 server library built from scratch in C on top of **Windows Winsock2**, **I/O Completion Ports (IOCP)**, and **SQLite3**. It is natively integrated into the **Daya (`.dya`)** x86-64 assembly interpreter ([daya.asm](file:///c:/Users/User/Desktop/wsm/daya.asm)) via dynamic DLL loading (`LoadLibraryA` / `GetProcAddress`), and also exposes a C/C++ ABI ([include/daya_server.h](file:///c:/Users/User/Desktop/wsm/include/daya_server.h)).

---

## Key Features

- **Native Daya (`.dya`) Full-Stack Commands**:
  - **Web Server & UI**: `srv_html`, `srv_text`, `srv_json`, `srv_dir`, `srv_stats`, `srv_listen`
  - **Laravel & npm Reverse Proxy**: `srv_proxy` forwards routes like `/laravel/*` or `/npm/*` to upstream servers (`php artisan serve`, `npm run dev`, Vite, Express, etc.)
  - **Built-in `.sqlite` Database**: `db_open`, `db_exec`, `srv_db` (GET JSON), `srv_db_post` (POST SQL)
  - **Terminal & Process Runner**: `sys` (blocking, like `os.system`) and `spawn` (background process, e.g., running Laravel or `npm run dev` alongside DayaServer)
- **Win32 IOCP Event Loop**: Scales across CPU cores using `CreateIoCompletionPort` and `GetQueuedCompletionStatus` with non-blocking `WSARecv` / `WSASend` and HTTP/1.1 Keep-Alive.
- **Included Web UI (`public/`)**: Modern dark-mode dashboard ([public/index.html](file:///c:/Users/User/Desktop/wsm/public/index.html), [public/styles.css](file:///c:/Users/User/Desktop/wsm/public/styles.css), [public/app.js](file:///c:/Users/User/Desktop/wsm/public/app.js)) displaying live IOCP stats, SQLite CRUD table, and Laravel/npm proxy status.

---

## Building from Scratch (From 0)

### Prerequisites
- **NASM** (for assembling `daya.asm`)
- **GCC (MinGW-w64)** with `libsqlite3` (`-lws2_32 -lsqlite3`)

### 1. Compile `daya_server.dll`
```powershell
gcc -O3 -Wall -Wextra -shared src/daya_server.c -o daya_server.dll "-Wl,--out-implib,libdaya_server.a" -lws2_32 -lsqlite3
```

### 2. Assemble and Link `daya.exe` (with `icon/icon.ico` Embedded)
```powershell
nasm -f win64 daya.asm -o daya.o
windres daya.rc -O coff -o daya_res.o
gcc -no-pie daya.o daya_res.o -o daya.exe
```

### 3. Run the Full-Stack Daya Server
```powershell
.\daya.exe package\server\main.dya
```
Then open `http://127.0.0.1:18081/` in your browser to view the Web UI dashboard.

---

## Daya (`.dya`) Full-Stack Reference

### 1. Web Routes & Static UI
- `srv_html "<path>" "<html>"` — Serve a `GET` HTML response from memory.
- `srv_text "<path>" "<text>"` — Serve a `GET` plain-text response from memory.
- `srv_json "<path>" "<json>"` — Serve a `GET` JSON response from memory (supports `\"`, `\\`, `\n`, `\r`, `\t`).
- `srv_dir "<url_prefix>" "<local_dir>"` — Serve static files (HTML, CSS, JS, images, etc.) with MIME detection.
- `srv_stats "<path>"` — Expose live IOCP server metrics as JSON.
- `srv_listen <port_expr>` — Start the multi-threaded IOCP server on `127.0.0.1:<port>`.

### 2. Connecting to Laravel, npm, Vite, or Node.js (`srv_proxy` + `spawn`)
You can launch Laravel or `npm` in the background with `spawn` and proxy traffic to them:
```dya
; Launch Laravel and npm dev servers alongside DayaServer:
spawn "php artisan serve --port=8000"
spawn "npm run dev -- --port 5173"

; Forward /laravel/* -> http://127.0.0.1:8000/*
srv_proxy "/laravel" "127.0.0.1" 8000

; Forward /npm/* -> http://127.0.0.1:5173/*
srv_proxy "/npm" "127.0.0.1" 5173
```
All spawned child processes are automatically terminated when the server stops.

### 3. Built-in `.sqlite` Database (`db_open`, `db_exec`, `srv_db`, `srv_db_post`)
```dya
db_open "sql/localdata.sqlite"
db_exec "CREATE TABLE IF NOT EXISTS items (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL, status TEXT NOT NULL)"

; GET /api/items -> returns JSON array of rows
srv_db "/api/items" "SELECT id, name, status FROM items ORDER BY id DESC"

; POST /api/items with JSON body {"name":"Task 1","status":"active"} -> inserts row
srv_db_post "/api/items" "INSERT INTO items (name, status) VALUES (?, ?)"
```

### 4. Terminal Commands (`sys` & `spawn`)
- `sys "<command>"` — Run a terminal command synchronously and wait for it to finish (e.g., `sys "npm run build"`, `sys "php artisan migrate"`).
- `spawn "<command>"` — Run a terminal command asynchronously in the background alongside the server.

---

## C / DLL API Reference (`include/daya_server.h`)

- **Lifecycle**: `ds_create()`, `ds_destroy(srv)`, `ds_listen(srv, host, port, workers, block)`, `ds_stop(srv)`, `ds_get_stats(srv, &stats)`, `ds_version()`
- **Routing & Proxy**: `ds_route(...)`, `ds_route_static(...)`, `ds_serve_dir(...)`, `ds_proxy(srv, prefix, host, port)`, `ds_route_stats(srv, path)`, `ds_set_fallback(...)`
- **SQLite**: `ds_db_open(srv, path)`, `ds_db_exec(srv, sql)`, `ds_route_db_query(srv, path, sql)`, `ds_route_db_exec(srv, path, sql)`
- **Terminal**: `ds_sys(cmd)`, `ds_spawn(srv, cmd)`


---

## Core Daya Language Features & Package Examples

- **Custom Variable Names**: Python-style identifiers (`a`–`z`, `A`–`Z`, `_`, `0`–`9`, up to 256 variables), e.g. `masukan = 50`, `total_bayar = 40000`, `nama_depan = "Daya"`.
- **Strings & Concatenation**: Store strings in variables, concatenate strings and integers with `+` (`"Total: " + total_bayar`), and compare strings with `==` / `!=`.
- **Terminal Input**: `masukan = input` or `masukan = input "Prompt: "` (automatically parses integers for math/comparisons, or keeps text as a string).
- **Output**: `pin <expr>` (prints integers, strings, or combined expressions).
- **Conditionals & Loops**: `if`/`elif`/`else`/`end`, `while`/`cont`/`break`/`end`.

### Package Examples
- `.\daya.exe package\custom_var\main.dya` — Custom variable names (`masukan`, `harga_satuan`, `total_bayar`) + `if`/`elif`/`else`/`end`
- `.\daya.exe package\string\main.dya` — String variables, `+` concatenation, and `==` comparison
- `.\daya.exe package\input\main.dya` — Interactive terminal `input` + arithmetic + branching
- `.\daya.exe package\loop\main.dya` — `while`/`cont`/`break`/`end`
- `.\daya.exe package\if\main.dya` — `if`/`elif`/`else`/`end`
- `.\daya.exe package\server\main.dya` — Full-stack IOCP HTTP/1.1 server + SQLite + Web UI + Laravel/npm proxy


---

## Public/LAN Router Access (Mobile / HP) & Network Diagnostics

### 1. Exposing DayaServer to Your Router / Phone (HP)
Use `srv_public <port>` instead of `srv_listen <port>` to bind to `0.0.0.0` and automatically print all LAN IPv4 URLs:
```dya
srv_network "/api/network"
srv_net_tools
fw_status 18081
srv_public 18081
```
To allow incoming connections from your phone (HP) through Windows Firewall, run `fw_allow 18081` (or `netsh advfirewall firewall add rule name="DayaServer_18081" dir=in action=allow protocol=TCP localport=18081` in an Administrator terminal).

### 2. Built-in Network Diagnostics
- `net_ping "<host>"` — Run ICMP ping test and print latency/status.
- `net_check "<host>" <port>` — Test TCP port connectivity and measure latency in ms.
- `fw_status <port>` / `fw_allow <port>` — Check or add Windows Firewall inbound TCP rule for `<port>`.
- HTTP JSON Endpoints (enabled via `srv_net_tools` & `srv_network`):
  - `GET /api/network` — Returns active port, localhost URL, and all LAN/HP URLs.
  - `GET /api/net/ping?host=...` — Runs ping and returns JSON output.
  - `GET /api/net/check?host=...&port=...` — Tests TCP port and returns `{"ok":true,"latency_ms":...}`.
  - `GET /api/net/firewall?port=...` — Returns Windows Firewall rule and profile state.

### 3. Additional Python-Like Utilities in Daya (`.dya`)
- `file_write "<path>" <expr>` — Write string or integer to a file.
- `file_read "<path>"` — Read file contents into a string variable.
- `len <expr>` — Get string length.
- `rand <max_expr>` — Generate a random integer in `0 .. max-1`.
- `sleep <ms_expr>` — Pause execution for `<ms>` milliseconds.
- Example: `.\daya.exe package\python_like\main.dya`


---

## Daya CLI (`install`, `run`, `help`) & Line-Accurate Error Reporting

### Built-in CLI Commands
- `daya.exe <file.dya>` or `daya.exe run <file.dya>` — Run a Daya script.
- `daya.exe install <url> [package_name]` — Built-in HTTP/HTTPS package, `.zip` archive, and GitHub repository installer (`git clone` / `wget`-style). Automatically creates `package/pack/<package_name>/`, downloads and extracts all files and subfolders (for GitHub repos and `.zip` archives) or saves the file into its package folder, and lists all installed files.
- `daya.exe help` — Display CLI usage.
- Inside `.dya` scripts: `wget "<url>" "<output_path>"`.

### Error Diagnostics
Daya tracks token line numbers and reports the exact line number, cause, and fix suggestion for syntax/runtime errors (e.g., division by zero, unterminated string, missing `=`, missing `)`, or missing `end`).


---

## Standalone `.exe` Builder, SQLite Terminal Viewer, TUI & Native Win32 GUI

### 1. Convert `.dya` to Standalone `.exe` (`daya.exe build`)
Compile any `.dya` script into a fast, standalone Windows `.exe`:
```powershell
.\daya.exe build main.dya main.exe
.\main.exe
```
`daya.exe build` embeds the `.dya` script directly inside the executable (`DAYAEXEC` footer) so `main.exe` runs immediately with no external `.dya` file required.

### 2. SQLite Terminal Viewer (`daya.exe db` & `db_show`)
Inspect `.sqlite` databases directly in the terminal as formatted ASCII tables:
```powershell
.\daya.exe db sql/localdata.sqlite
.\daya.exe db sql/localdata.sqlite "SELECT * FROM items"
```
Inside `.dya` scripts:
```dya
db_open "sql/localdata.sqlite"
db_show "SELECT id, name, status FROM items"
```

### 3. Terminal UI (TUI) & Native Win32 GUI
- **TUI commands**:
  - `cls` — Clear terminal screen.
  - `color <fg>` — Set Windows console text color (e.g., `color 11` for cyan, `color 7` for default).
  - `box "<title>" "<message>"` — Render a bordered box in the terminal.
  - Example: `.\daya.exe package\pak\tui_app\main.dya`
- **Native Win32 GUI commands**:
  - `gui_msg "<title>" "<text>"` — Show a native Windows MessageBox.
  - `gui_win "<title>" <width> <height>` — Create a native Win32 window.
  - `gui_label "<text>" <x> <y> <w> <h>` — Add a text label.
  - `gui_btn "<text>" <x> <y> <w> <h> "<click_message>"` — Add a clickable button.
  - `gui_show` — Display the window and run the Win32 message loop.
  - Example: `.\daya.exe package\pak\gui_app\main.dya`


---

## CLI Version (`-v`), GUI/Terminal/WebView `.exe` Build Modes

### 1. Check Daya Version
```powershell
.\daya.exe -v
```

### 2. Compile `.dya` to `.exe` with Subsystem Mode
- **GUI mode (no console/terminal window)**:
  ```powershell
  .\daya.exe build package\pak\gui_app\main.dya gui_app.exe gui
  ```
- **Terminal mode (console window)**:
  ```powershell
  .\daya.exe build package\pak\tui_app\main.dya tui_app.exe terminal
  ```
- **WebView Desktop App mode (Electron-like window + built-in server)**:
  ```powershell
  .\daya.exe build package\pak\webview_app\main.dya webview_app.exe web
  ```
  In `web` / `gui` mode, `daya_server.dll` patches the PE Optional Header `Subsystem` to `IMAGE_SUBSYSTEM_WINDOWS_GUI (2)` so no terminal window appears.

### 3. Background Server + Electron-like WebView (`gui_web`)
- `srv_listen_bg <port>` / `srv_public_bg <port>` — Start the IOCP HTTP/1.1 server (and any `spawn`ed Laravel/npm processes) in background threads without blocking.
- `gui_web "<title>" "<url>" <width> <height>` — Open a native Chromium/Edge WebView desktop window (`--app=...`, no address bar) and shut down the server cleanly when the window is closed.
- Example: [package/pak/webview_app/main.dya](file:///c:/Users/User/Desktop/wsm/package/pak/webview_app/main.dya).


---

## Full Win32 GUI Dashboard, Auto `data/*.sqlite`, Web Package Installer & Auto Laravel/npm

### 1. Native Win32 GUI Dashboard + SQLite Integration
Build complete desktop applications with panels, text inputs, live SQLite listboxes, SQL action buttons, and command buttons:
- `gui_win "<title>" <w> <h>` — Create the main window.
- `gui_panel "<title>" <x> <y> <w> <h>` — Add a grouped section panel.
- `gui_label "<text>" <x> <y> <w> <h>` — Add a text label.
- `gui_input "<default_text>" <x> <y> <w> <h>` — Add a text input box (values are bound in order to `?` parameters in `gui_btn_sql`).
- `gui_list <x> <y> <w> <h>` — Add a scrollable listbox for SQLite rows.
- `gui_db_refresh "<SELECT_SQL>"` — Populate the listbox from SQLite.
- `gui_btn_sql "<label>" <x> <y> <w> <h> "<INSERT_OR_UPDATE_SQL>"` — Execute SQL with input values and auto-refresh the listbox.
- `gui_btn_cmd "<label>" <x> <y> <w> <h> "<terminal_cmd>"` — Launch a command/URL when clicked.
- `gui_show` — Run the Win32 GUI event loop.
- Example: [package/pak/gui_app/main.dya](file:///c:/Users/User/Desktop/wsm/package/pak/gui_app/main.dya) (compile with `.\daya.exe build package\pak\gui_app\main.dya gui_dashboard.exe gui`).

### 2. Automatic `data/*.sqlite` Database Packaging & `srv_auto_dev`
- `db_open "data/app.sqlite"` automatically creates the `data/` directory and initializes the `.sqlite` database file inside `data/`.
- `srv_auto_dev` automatically detects `artisan` (Laravel → `http://127.0.0.1:8000`) and `package.json` (npm/Vite → `http://127.0.0.1:5173`) and starts them in the background when the server or compiled `.exe` launches.

### 3. Web Package Installer & Terminal Runner (`public/`)
When `srv_net_tools` is enabled, the Web UI ([public/index.html](file:///c:/Users/User/Desktop/wsm/public/index.html)) includes:
- **Windows Package Installer**: `GET /api/pkg/list` & `POST /api/pkg/install` (installs GitHub repos, `.zip`, or files directly into `package/pack/` from the browser/WebView).
- **Windows Terminal Runner**: `POST /api/sys/run` (executes terminal commands and returns output in the UI).


---

## Functions (`mod` / `def`), `package/pack/` Imports & Pythonic Syntax in `.dya`

### 1. User-Defined Functions (`mod` or `def` + `ret` / `return`)
Define reusable functions (with recursion and local parameter scoping):
```dya
mod faktorial(n):
    if n <= 1:
        ret 1
    end
    ret n * faktorial(n - 1)
end

print "Faktorial 5 = " + faktorial(5)
```
Both `mod` and `def` are supported, and both `ret` and `return` work.

### 2. Importing Installed Packages (`import`)
`import <name>` or `import "<name>"` automatically resolves packages installed via `.\daya.exe install <url>` inside `package/pack/<name>/`:
- Checks `package/pack/<name>/main.dya`, `index.dya`, `<name>.dya`, `<name>.dya` file, and `package/pak/<name>/main.dya`.
```dya
import helper
sapa("Daya Developer")
```

### 3. Python-Style Syntax Conveniences (Daya `.dya` Only)
- Optional trailing `:` on `if ...:`, `elif ...:`, `else:`, `while ...:`, and `mod name(...):`
- `print` as an alias for `pin`
- `def` as an alias for `mod`
- `return` as an alias for `ret`
- `true` (`1`) and `false` (`0`) boolean literals
- Example: `.\daya.exe package\pak\module_demo\main.dya`


---

## Standard Package Suite (10+ Packs in `package/pack/`), Package Authoring & Llama Server

### 1. Built-in Packages in `package/pack/`
1. **`stats`** — `sum2`, `sum3`, `mean2`, `mean3`, `min2`, `max2`, `range2`, `variance2`, `pct`
2. **`mathlib`** — `abs_val`, `pow_int`, `gcd`, `lcm`, `is_even`, `is_prime`, `fib`, `clamp`
3. **`strlib`** — `join2`, `wrap_tag`, `badge`, `repeat_str`, `is_empty`
4. **`finance`** — `diskon`, `pajak`, `total_harga`, `bunga_sederhana`, `cicilan_bulanan`
5. **`sysinfo`** — `banner`, `cek_port`, `ping_host`, `cek_fw`
6. **`dblib`** — `init_db`, `tampil_tabel`, `sql_exec`
7. **`netlib`** — `buat_json`, `buat_html`, `pasang_api_standar`
8. **`crypto`** — `gen_otp`, `gen_token`, `checksum_num`
9. **`datetime`** — `jam_ke_detik`, `menit_ke_detik`, `detik_ke_menit`, `hari_ke_jam`, `hitung_umur`
10. **`llama`** — `llama_boot`, `llama_chat`, `llama_chat_at`, `llama_expose`

Run all 10 packs together:
```powershell
.\daya.exe package\pak\all_packs_demo\main.dya
```

### 2. How Other Users Can Create & Share Their Own Packages
Use `package/pack/TEMPLATE/main.dya` as a starting point:
1. Create a GitHub repository containing `main.dya` at its root with `mod` (or `def`) functions and `ret` (or `return`).
2. Anyone can install it with:
   ```powershell
   .\daya.exe install https://github.com/<user>/<repo>
   ```
3. And import it in any `.dya` script with:
   ```dya
   import <repo>
   ```

### 3. Running Llama.cpp Server & Generating AI Responses
- `llama_start "<model.gguf>" <port>` — Spawns `llama-server` in the background and proxies `/llama/*` to `127.0.0.1:<port>`.
- `llama_ask "<host>" <port> "<prompt>"` — Sends a `/v1/chat/completions` request and returns the assistant's response text as a Daya string.
- `srv_llama "<route_path>" "<host>" <port>` — Exposes a `POST` JSON chat endpoint (`{"prompt":"..."}` → `{"ok":true,"reply":"..."}`) on DayaServer.


---

## Visual Statistics Charts, Games (TUI & 2D GUI), App Icons & 15+ Python-like Packs

### 1. Statistics Chart Images & Preview (`plot` Pack)
Generate crisp SVG bar charts directly from `.dya` and open them in the default viewer/browser:
```dya
import plot
bar_chart("public/charts/stats.svg", "Daya Statistics Overview", "Jan,Feb,Mar,Apr,May,Jun", "40,85,65,92,74,98")
open_preview("public/charts/stats.svg")
```
- Built-in commands: `chart_svg "<out.svg>" "<title>" "<labels_csv>" "<values_csv>"` and `preview "<path_or_url>"`.
- Example: `.\daya.exe package\pak\stats_chart\main.dya`.

### 2. Terminal Games & Native 2D Win32 GUI Games
- **Terminal Game (`package/pak/game_tui/main.dya`)**: Uses `cls`, `color`, `tui_at x y text`, and non-blocking `key_poll`.
- **2D GUI Game (`package/pak/game_gui/main.dya`)**: Double-buffered Win32 GDI canvas using `game_win`, `game_clear`, `game_rect`, `game_text`, `game_present`, and `game_key`.

### 3. GUI & `.exe` App Icons (`icon/icon.ico` & `icon/icon.png`)
- Place `icon/icon.ico` (and `icon/icon.png` for the Web UI) in the `icon/` folder.
- `daya.exe build <file.dya> <out.exe> gui` automatically embeds `icon/icon.ico` into the `.exe` PE resources (`RT_ICON` / `RT_GROUP_ICON`) so Windows Explorer displays your app icon.
- In `.dya` scripts, you can also set a custom icon with `gui_icon "icon/icon.ico"`.

### 4. Additional Python-like Packs (`package/pack/`)
- `plot` (charts & preview), `jsonlib` (JSON builders), `oslib` (OS/file/process), `gamelib` (TUI & 2D GUI game helpers), `csvlib` (CSV helpers), alongside `stats`, `mathlib`, `strlib`, `finance`, `sysinfo`, `dblib`, `netlib`, `crypto`, `datetime`, `llama`, and `TEMPLATE`.


---

## Custom `.exe` Icon, `theme` Pack & Modern GUI App Studio

### 1. Custom Icon in GUI, Web UI & Compiled `.exe`
Pass a custom `.ico` file as the 5th argument to `daya.exe build`:
```powershell
.\daya.exe build package\pak\gui_app\main.dya gui_studio.exe web icon/icon.ico
.\daya.exe build package\pak\custom_exe\main.dya custom_app.exe gui icon/icon.ico
```
- `icon/icon.ico` is embedded into the `.exe` PE resources (`RT_ICON` / `RT_GROUP_ICON`) and applied to Win32 GUI/Game windows via `gui_icon`.
- `icon/icon.png` is served at `/icon/icon.png` for browser tabs, WebView, and UI headers.

### 2. `theme` Pack & `custom_exe` Example
- `package/pack/theme/main.dya` (`import theme`): `set_icon(path)`, `launch_web_app(title, url, w, h, icon)`, `build_custom_exe(dya, exe, mode, icon)`.
- `package/pak/custom_exe/main.dya`: Example customizing window title, size, icon, and SQLite records before compiling to `.exe`.

### 3. Modern HTML/CSS/JS GUI App Studio (`public/gui_app.html`)
- `package/pak/gui_app/main.dya` launches a modern glassmorphism GUI App Studio (`public/gui_app.html`, `public/gui_app.css`, `public/gui_app.js`) with live GUI App settings (title, dimensions, build mode, custom icon, SQLite path, `.dya` code generator, and live SQLite table editor).


---

## Multimedia (`media` Pack: Audio, Video, PNG/JPG/JPEG/BMP/GIF) & Modern Snake Game

### 1. `media` Pack (`package/pack/media/main.dya`)
Import `media` to play audio, play video, and draw images in PNG, JPG, JPEG, BMP, GIF, or TIFF formats (powered by Windows `winmm.dll` and `gdiplus.dll`):
- `audio_play "<path>"` / `play_audio(path)` — Play MP3, WAV, OGG, or MIDI audio asynchronously.
- `audio_stop` / `stop_audio()` — Stop active audio playback.
- `video_play "<path>" <w> <h>` / `play_video(path, w, h)` — Open a hardware-accelerated video player window (MP4, WebM, AVI, MOV).
- `game_image "<path>" <x> <y> <w> <h>` / `draw_image(path, x, y, w, h)` — Draw cached PNG, JPG, JPEG, BMP, GIF, or TIFF sprites onto the 2D game canvas.
- `gui_image "<path>" <x> <y> <w> <h>` / `draw_gui_image(path, x, y, w, h)` — Draw PNG/JPG/JPEG/BMP/GIF images onto a Win32 GUI window.
- `game_beep <freq> <ms>` / `play_sfx(freq, ms)` — Zero-latency asynchronous sound effects.

### 2. Arrays (`arr_set` / `arr_get`) & Modern Snake Game (`package/pak/game_gui/main.dya`)
- `arr_set <index> <value>` and `arr_get <index>` provide 4096 64-bit integer array slots.
- [package/pak/game_gui/main.dya](file:///c:/Users/User/Desktop/wsm/package/pak/game_gui/main.dya) is a complete **Modern Snake Game (Game Ular)** written 100% in `.dya` using `arr_set`/`arr_get`, PNG & BMP sprites (`assets/bg_grid.bmp`, `assets/snake_head.png`, `assets/food.png`), and sound effects (`assets/eat.wav` + `game_beep`):
  ```powershell
  .\daya.exe package\pak\game_gui\main.dya
  .\daya.exe build package\pak\game_gui\main.dya snake_game.exe gui icon/icon.ico
  ```


---

## English Error Diagnostics, Text-to-Speech (`tts`) & Developer Packs

### 1. English Error Diagnostics
All syntax and runtime errors report the exact line number, cause, and fix suggestion in English (e.g., `Daya Error on line 2: Division or modulo by zero.` + `Suggestion: Ensure the divisor is not 0 before dividing.`).

### 2. Text-to-Speech (`tts` Pack)
Speak text aloud via Windows `System.Speech`:
```dya
import tts
speak("Welcome to Daya Server!")
```
Built-in keyword: `tts_speak "<text>"`.

### 3. Developer Application Packs (`package/pack/`)
- **`tts`** — `speak`, `announce`
- **`env`** — `app_port`, `db_path`, `save_env`, `load_env`
- **`logger`** — `log_info`, `log_ok`, `log_warn`, `log_err`, `log_to_file`
- **`validator`** — `min_len`, `max_len`, `in_range`, `is_positive`
- **`router`** — `api_health`, `api_crud_sqlite`, `serve_frontend`


---

## Game Engine, Server Middleware, Auth & Developer Builder Packs

### 1. New Developer Packs (`package/pack/`)
- **`game_engine`** ([package/pack/game_engine/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/game_engine/main.dya)): `rect_hit`, `grid_hit`, `clamp_val`, `patrol_next`.
- **`middleware`** ([package/pack/middleware/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/middleware/main.dya)): `ok_json`, `err_json`, `register_health`.
- **`auth`** ([package/pack/auth/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/auth/main.dya)): `gen_api_key`, `verify_pin`, `hash_num`.
- **`builder`** ([package/pack/builder/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/builder/main.dya)): `build_terminal`, `build_gui`, `build_web`, `compile_dll`.

### 2. Snake Game with Moving Enemies
[package/pak/game_gui/main.dya](file:///c:/Users/User/Desktop/wsm/package/pak/game_gui/main.dya) (and [main.dya](file:///c:/Users/User/Desktop/wsm/main.dya)) includes 2 patrolling enemies (`assets/enemy.png`), `grid_hit` enemy collision, growing snake body (`arr_set` / `arr_get`), PNG/BMP sprites, and WAV/beep sound effects.


---

## Pure `.dya` Modern Animated Sidebar Dashboard (`gui_modern` Pack)

### `gui_modern` ([package/pack/gui_modern/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/gui_modern/main.dya))
Generates a complete modern HTML + CSS + JavaScript dashboard (glassmorphism cards, animated sidebar navigation, keyframe transitions, live IOCP stats, and SQLite CRUD) directly from `.dya` code:
- `dash_css()`, `dash_js()`, `dash_html(title, subtitle)`
- `dash_build_assets(title, subtitle)` — Writes `public/modern_dash.html`, `public/modern_dash.css`, and `public/modern_dash.js`.
- `dash_launch(title, subtitle, port, width, height, icon_path)` — Builds the UI assets, opens `data/app.sqlite`, starts the background IOCP server, and opens the WebView window.

Example ([package/pak/gui_app/main.dya](file:///c:/Users/User/Desktop/wsm/package/pak/gui_app/main.dya)):
```dya
import gui_modern

dash_launch("Daya Modern Dashboard", "Sidebar + Animations + SQLite", 18083, 1140, 720, "icon/icon.ico")
```
Compile to a standalone GUI `.exe`:
```powershell
.\daya.exe build package\pak\gui_app\main.dya gui_modern_app.exe web icon/icon.ico
```


---

## Composable GUI Elements & Python-Style GUI Packs (`package/pack/`)

### 1. Composable `gui_modern` Elements ([package/pack/gui_modern/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/gui_modern/main.dya))
Assemble custom animated dashboards directly in `.dya` by calling individual UI element functions:
- **Layout**: `ui_head(title)`, `ui_sidebar_open(title, subtitle)`, `ui_nav_item(tab_id, label, is_active)`, `ui_sidebar_close()`, `ui_tab_open(tab_id, heading, is_active)`, `ui_tab_close()`, `ui_grid_open()`, `ui_grid_close()`, `ui_footer()`
- **Widgets**: `ui_stat_card(label, id, val)`, `ui_card(title, body_html)`, `ui_badge(text)`, `ui_button(label, onclick_js)`, `ui_sqlite_crud_widget()`
- **Theme & Launch**: `ui_write_app(html, accent_hex, accent2_hex)`, `ui_run_webview(title, port, w, h, icon_path)`
- Example: [package/pak/gui_app/main.dya](file:///c:/Users/User/Desktop/wsm/package/pak/gui_app/main.dya)

### 2. Full Python-Style GUI Packs
- **`gui_tk`** ([package/pack/gui_tk/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/gui_tk/main.dya)) — Tkinter-style native Win32 widgets (`tk_window`, `tk_frame`, `tk_label`, `tk_entry`, `tk_button`, `tk_sql_button`, `tk_listbox`, `tk_alert`, `tk_mainloop`).
- **`gui_qt`** ([package/pack/gui_qt/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/gui_qt/main.dya)) — PyQt/PySide-style widgets (`q_application`, `q_main_window`, `q_group_box`, `q_label`, `q_line_edit`, `q_push_button`, `q_cmd_button`, `q_list_widget`, `q_exec`).
- **`gui_kivy`** ([package/pack/gui_kivy/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/gui_kivy/main.dya)) — Kivy-style touch/responsive cards (`kv_box`, `kv_button`, `kv_label`, `kv_input`, `kv_run_app`).
- **`gui_simple`** ([package/pack/gui_simple/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/gui_simple/main.dya)) — PySimpleGUI-style rapid widgets (`sg_window`, `sg_text`, `sg_input`, `sg_button`, `sg_popup`, `sg_read`).
- **`gui_toga`** ([package/pack/gui_toga/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/gui_toga/main.dya)) — Toga-style app & table elements (`toga_box`, `toga_button`, `toga_table`, `toga_app`).


---

## Multi-DLL Architecture (`daya_server`, `daya_math`, `daya_health`, `daya_anim`)

Daya loads 4 specialized native DLLs on demand via `LoadLibraryA` / `GetProcAddress`:
1. **`daya_server.dll`** (`src/daya_server.c`): Win32 IOCP HTTP/1.1 server, SQLite3, reverse proxy, WebView, GDI+ images, WinMM audio, TTS, `.exe` builder, and animated Red → Yellow → Green `daya.exe install` downloader.
2. **`daya_math.dll`** (`src/daya_math.c`): Scientific math (`m_sqrt`, `m_sin`, `m_cos`, `m_tan`, `m_log`, `m_pow`, `m_fact`). Pack: **`math_adv`** ([package/pack/math_adv/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/math_adv/main.dya)).
3. **`daya_health.dll`** (`src/daya_health.c`): Laptop/PC hardware health check (`pc_health`, `pc_ram`, `pc_disk`, `pc_battery`, `pc_uptime`). Pack: **`health`** ([package/pack/health/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/health/main.dya)).
4. **`daya_anim.dll`** (`src/daya_anim.c`): Terminal animations & ANSI color palettes (`anim_spin`, `anim_bar`, `anim_type`, `anim_rainbow`). Pack: **`anim`** ([package/pack/anim/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/anim/main.dya)).

### Compile All 4 DLLs from Scratch
```powershell
gcc -O3 -Wall -Wextra -shared src/daya_server.c -o daya_server.dll "-Wl,--out-implib,libdaya_server.a" -lws2_32 -lsqlite3 -lwinhttp -luser32 -lgdi32 -lshell32 -lgdiplus -lwinmm
gcc -O3 -Wall -Wextra -shared src/daya_math.c -o daya_math.dll -lm
gcc -O3 -Wall -Wextra -shared src/daya_health.c -o daya_health.dll
gcc -O3 -Wall -Wextra -shared src/daya_anim.c -o daya_anim.dll
```


---

## Full 7-DLL Ecosystem, Custom RGB Colors & Modern Terminal UI (`tui_modern`)

### Additional Developer DLLs (`src/`)
5. **`daya_fs.dll`** (`src/daya_fs.c`): Filesystem & scaffolding (`fs_mkdir`, `fs_exists`, `fs_copy`, `fs_rm`, `fs_ls`). Pack: **`fslib`** ([package/pack/fslib/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/fslib/main.dya)).
6. **`daya_sec.dll`** (`src/daya_sec.c`): Cryptography & IDs (`sec_hash`, `sec_uuid`, `sec_b64e`, `sec_b64d`). Pack: **`seclib`** ([package/pack/seclib/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/seclib/main.dya)).
7. **`daya_tui.dll`** (`src/daya_tui.c`): 24-bit TrueColor RGB Terminal UI (`tui_rgb`, `tui_bgrgb`, `tui_reset`, `tui_header`, `tui_card`, `tui_badge`, `tui_line`).

### Custom RGB Color & Modern Terminal UI Packs (`package/pack/`)
- **`color_pal`** ([package/pack/color_pal/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/color_pal/main.dya)): `rgb`, `bg_rgb`, `reset_color`, `print_rgb`, `neon_cyan`, `neon_pink`, `emerald`, `amber`, `crimson`, `indigo`.
- **`tui_modern`** ([package/pack/tui_modern/main.dya](file:///c:/Users/User/Desktop/wsm/package/pack/tui_modern/main.dya)): `m_header`, `m_card`, `m_badge`, `m_divider`, `m_kv`, `m_status_ok`, `m_status_warn`.
- Example Modern Terminal Studio: `.\daya.exe package\pak\tui_app\main.dya` ([package/pak/tui_app/main.dya](file:///c:/Users/User/Desktop/wsm/package/pak/tui_app/main.dya)).


---

## Cross-Platform Support (Windows, Linux & macOS)

Daya includes a cross-platform portable runtime ([src/daya_posix.c](file:///c:/Users/User/Desktop/wsm/src/daya_posix.c)) that compiles natively on **Linux**, **macOS**, and **Windows**, supporting `.dya` scripts, `import` from `package/pack/`, HTTP/1.1 servers, WebView (`gui_web`), and standalone binary compilation (`build`).

### 1. Build & Run on Linux / macOS
```bash
chmod +x build.sh
./build.sh
./daya package/pak/module_demo/main.dya
./daya package/pak/gui_app/main.dya
./daya build package/pak/gui_app/main.dya my_gui_app web
```
Or using `make`:
```bash
make
./daya -v
```

### 2. Build & Run on Windows
```powershell
.\build.ps1
.\daya.exe -v
.\daya.exe build package\pak\gui_app\main.dya gui_app.exe web icon/icon.ico
```

### 3. WebView Behavior Across All 3 Operating Systems
- **Windows**: Launches Microsoft Edge / Chrome in `--app` WebView mode (and `gui` / `web` `.exe` builds patch the PE subsystem to hide the console window).
- **macOS**: Launches Chrome `--app` or Safari / `open` automatically.
- **Linux**: Launches Google Chrome / Chromium `--app` or `xdg-open` automatically.
