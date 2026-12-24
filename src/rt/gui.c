/* Cross-platform windows, forms and 2D games, drawn by the system browser in app mode. */
static char g_token[33];
static Buf g_widgets, g_frame, g_events;
static char *g_published;              /* last presented frame (JSON array) */
static uint64_t g_seq;
static int g_keys[64], g_key_head, g_key_tail;
static char g_title[256] = "Daya", g_icon[1024];
static int g_win_w = 640, g_win_h = 480, g_gui_port, g_is_game;
static double g_last_seen; static int g_connected;
typedef struct { int kind; char *data; } Action;
static Action g_actions[128]; static int g_nactions, g_nwidgets;
static char g_images[128][512]; static int g_nimages;
static char g_list_sql[2048];
#ifdef _WIN32
static HANDLE g_browser;
#else
static pid_t g_browser;
#endif

static void make_token(void) {
    if (g_token[0]) return;
    unsigned char r[16]; secure_random(r, 16);
    for (int i = 0; i < 16; i++) snprintf(g_token + i * 2, 3, "%02x", r[i]);
}
static int find_browser(char *out, size_t cap) {
    if (getenv("DAYA_BROWSER")) { snprintf(out, cap, "%s", getenv("DAYA_BROWSER")); return 1; }
#ifdef _WIN32
    static const char *env[] = { "ProgramFiles(x86)", "ProgramFiles", "LOCALAPPDATA" };
    static const char *rel[] = { "Microsoft\\Edge\\Application\\msedge.exe", "Google\\Chrome\\Application\\chrome.exe" };
    for (int r = 0; r < 2; r++) for (int e = 0; e < 3; e++) if (getenv(env[e])) {
        snprintf(out, cap, "%s\\%s", getenv(env[e]), rel[r]); if (is_file(out)) return 1; }
#elif defined(__APPLE__)
    static const char *app[] = { "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome", "/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge",
        "/Applications/Brave Browser.app/Contents/MacOS/Brave Browser", "/Applications/Chromium.app/Contents/MacOS/Chromium" };
    for (int i = 0; i < 4; i++) if (is_file(app[i])) { snprintf(out, cap, "%s", app[i]); return 1; }
#else
    static const char *bin[] = { "google-chrome", "chromium", "chromium-browser", "microsoft-edge", "brave-browser" };
    for (int i = 0; i < 5; i++) if (program_exists(bin[i])) { snprintf(out, cap, "%s", bin[i]); return 1; }
#endif
    return 0;
}
/* Returns 1 when we own the window process (and can detect that it was closed). */
static int open_window(const char *url, int w, int h) {
    if (getenv("DAYA_HEADLESS")) { printf("[gui] %s\n", url); fflush(stdout); return 0; }
    char exe[1024];
    if (!find_browser(exe, sizeof exe)) { open_url(url); return 0; }
    char app[2200], size[64], prof[1200];
    snprintf(app, sizeof app, "--app=%s", url);
    snprintf(size, sizeof size, "--window-size=%d,%d", w, h);
#ifdef _WIN32
    char tmp[600]; GetTempPathA(sizeof tmp, tmp);
    snprintf(prof, sizeof prof, "--user-data-dir=%sdaya-window-%lu", tmp, GetCurrentProcessId());
    Buf c = {0};
    win_quote(&c, exe); buf_str(&c, " "); win_quote(&c, app); buf_fmt(&c, " %s ", size); win_quote(&c, prof);
    buf_str(&c, " --no-first-run --no-default-browser-check");
    STARTUPINFOA si = {0}; PROCESS_INFORMATION pi = {0}; si.cb = sizeof si;
    BOOL ok = CreateProcessA(NULL, c.p, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi);
    free(c.p); if (!ok) { open_url(url); return 0; }
    CloseHandle(pi.hThread); g_browser = pi.hProcess; return 1;
#else
    const char *home = getenv("HOME");
    snprintf(prof, sizeof prof, "--user-data-dir=%s/.cache/daya/window-%d", home ? home : "/tmp", (int)getpid());
    fflush(stdout);
    pid_t p = fork();
    if (p < 0) return 0;
    if (!p) {
        int nul = open("/dev/null", O_RDWR); if (nul >= 0) { dup2(nul, 1); dup2(nul, 2); }
        execlp(exe, exe, app, size, prof, "--no-first-run", "--no-default-browser-check", (char *)NULL); _exit(127);
    }
    g_browser = p; return 1;
#endif
}
static int window_closed(void) {
    if (!g_browser) return 0;
#ifdef _WIN32
    return WaitForSingleObject(g_browser, 0) == WAIT_OBJECT_0;
#else
    int st; return waitpid(g_browser, &st, WNOHANG) == g_browser;
#endif
}
static void gui_web(const char *title, const char *url, int w, int h) {
    (void)title;
    if (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) rt_error("gui_web needs an http(s) URL");
    if (!open_window(url, w, h)) {
        if (g_servers) { puts("[Daya] App is running. Press Ctrl+C to stop."); fflush(stdout); while (!getenv("DAYA_HEADLESS")) sleep_ms(1000); }
        return;
    }
    while (!window_closed()) sleep_ms(200);
    g_browser = 0;
}

/* ---------------------------------------------------------------- page */
static const char GUI_JS[] =
"const T=location.pathname.split('/')[1],U=p=>'/'+T+p,S=document.getElementById('c');\n"
"async function act(i){const v=[...document.querySelectorAll('input')].map(e=>e.value);\n"
" const r=await (await fetch(U('/act?i='+i),{method:'POST',body:JSON.stringify(v)})).json();\n"
" if(r.alert!==undefined)alert(r.alert);if(r.list)fill(r.list)}\n"
"function fill(a){for(const l of document.querySelectorAll('.list')){l.textContent='';for(const x of a){const d=document.createElement('div');d.textContent=x;l.appendChild(d)}}}\n"
"async function list(){if(document.querySelector('.list'))fill((await (await fetch(U('/list'))).json()))}\n"
"list();setInterval(()=>fetch(U('/ping')).catch(()=>window.close()),1000);\n";
static const char GAME_JS[] =
"const T=location.pathname.split('/')[1],U=p=>'/'+T+p,c=document.getElementById('g'),x=c.getContext('2d'),I={};let seq=0,ac;\n"
"function img(p){if(!I[p]){I[p]=new Image();I[p].src=U('/img?p='+encodeURIComponent(p))}return I[p]}\n"
"const rgb=a=>`rgb(${a[0]},${a[1]},${a[2]})`;\n"
"function beep(f,ms){ac=ac||new AudioContext();const o=ac.createOscillator(),g=ac.createGain();o.frequency.value=f;g.gain.value=.08;o.connect(g);g.connect(ac.destination);o.start();o.stop(ac.currentTime+ms/1000)}\n"
"function ev(e){if(e[0]=='beep')beep(e[1],e[2]);if(e[0]=='audio')new Audio(U('/img?p='+encodeURIComponent(e[1]))).play().catch(()=>{})}\n"
"function draw(o){for(const d of o){if(d[0]=='c'){x.fillStyle=rgb(d.slice(1));x.fillRect(0,0,c.width,c.height)}\n"
" else if(d[0]=='r'){x.fillStyle=rgb(d.slice(5));x.fillRect(d[1],d[2],d[3],d[4])}\n"
" else if(d[0]=='t'){x.fillStyle=rgb(d.slice(4));x.font='bold 13px system-ui,sans-serif';x.textBaseline='top';x.fillText(d[3],d[1],d[2])}\n"
" else if(d[0]=='i'){const m=img(d[1]);if(m.complete&&m.naturalWidth)x.drawImage(m,d[2],d[3],d[4],d[5])}}}\n"
"addEventListener('keydown',e=>{ac=ac||new AudioContext();fetch(U('/key?c='+e.keyCode),{method:'POST'});e.preventDefault()});\n"
"async function loop(){try{const r=await (await fetch(U('/frame?s='+seq))).json();if(r.seq!=seq){seq=r.seq;draw(r.ops)}r.events.forEach(ev)}catch(e){window.close();return}setTimeout(loop,30)}loop();\n";

static void html_esc(Buf *b, const char *s) {
    for (; *s; s++) {
        if (*s == '<') buf_str(b, "&lt;"); else if (*s == '>') buf_str(b, "&gt;");
        else if (*s == '&') buf_str(b, "&amp;"); else if (*s == '"') buf_str(b, "&quot;"); else buf_add(b, s, 1);
    }
}
static void query_list(const char *sql, Buf *b) {
    buf_str(b, "[");
    mutex_lock(&g_lock);
    sqlite3_stmt *st = NULL; int first = 1;
    if (g_db && *sql && sqlite3_prepare_v2(g_db, sql, -1, &st, NULL) == SQLITE_OK)
        while (sqlite3_step(st) == SQLITE_ROW) {
            Buf row = {0}; buf_add(&row, "", 0);
            for (int c = 0; c < sqlite3_column_count(st); c++) { const char *v = (const char *)sqlite3_column_text(st, c); if (c) buf_str(&row, "  |  "); buf_str(&row, v ? v : "NULL"); }
            if (!first) buf_str(b, ","); first = 0; buf_json_str(b, row.p); free(row.p);
        }
    sqlite3_finalize(st);
    mutex_unlock(&g_lock);
    buf_str(b, "]");
}
static int image_allowed(const char *p) { for (int i = 0; i < g_nimages; i++) if (!strcmp(g_images[i], p)) return 1; return 0; }
static void image_allow(const char *p) { if (!image_allowed(p) && g_nimages < 128) snprintf(g_images[g_nimages++], 512, "%s", p); }

/* The GUI listens on loopback only and every URL carries a random token. */
static int gui_hook(Req *r) {
    size_t tl = strlen(g_token);
    char host[128]; header_value(r, "Host", host, sizeof host);
    if (strncmp(host, "127.0.0.1", 9) || r->path[0] != '/' || strncmp(r->path + 1, g_token, tl)) return 0;
    const char *p = r->path + 1 + tl;
    Buf b = {0}; buf_add(&b, "", 0);
    mutex_lock(&g_lock); g_last_seen = now_seconds(); g_connected = 1; mutex_unlock(&g_lock);
    if (!strcmp(p, "/") || !*p) {
        buf_str(&b, "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><title>"); html_esc(&b, g_title);
        buf_str(&b, "</title>");
        if (g_icon[0]) buf_fmt(&b, "<link rel=icon href='/%s/icon'>", g_token);
        if (g_is_game) {
            buf_fmt(&b, "<style>body{margin:0;background:#000;display:grid;place-items:center;min-height:100vh}canvas{max-width:100vw;max-height:100vh}</style>"
                        "<canvas id=g width=%d height=%d></canvas><script src=game.js></script>", g_win_w, g_win_h);
        } else {
            buf_fmt(&b, "<style>body{margin:0;font:14px system-ui,sans-serif;background:#0f172a;color:#e2e8f0}#c{position:relative;width:%dpx;height:%dpx;margin:auto}"
                        "#c>*{position:absolute;box-sizing:border-box}.p{border:1px solid #334155;border-radius:8px;padding:4px 10px;color:#94a3b8}"
                        "input{background:#020617;color:#fff;border:1px solid #334155;border-radius:6px;padding:0 8px}button{background:#4f46e5;color:#fff;border:0;border-radius:6px;cursor:pointer}"
                        ".list{border:1px solid #334155;border-radius:6px;overflow:auto;background:#020617;padding:4px 8px}</style><div id=c>", g_win_w, g_win_h);
            buf_str(&b, g_widgets.p ? g_widgets.p : "");
            buf_str(&b, "</div><script src=ui.js></script>");
        }
        respond(r, 200, "text/html; charset=utf-8", b.p, b.n);
    } else if (!strcmp(p, "/ui.js")) respond(r, 200, "application/javascript", GUI_JS, sizeof GUI_JS - 1);
    else if (!strcmp(p, "/game.js")) respond(r, 200, "application/javascript", GAME_JS, sizeof GAME_JS - 1);
    else if (!strcmp(p, "/ping")) reply_text(r, 200, "ok");
    else if (!strcmp(p, "/icon") || !strcmp(p, "/img")) {
        char f[1100];
        if (!strcmp(p, "/icon")) snprintf(f, sizeof f, "%s", g_icon); else query_param(r->query, "p", f, sizeof f);
        size_t n; char *d = (!strcmp(p, "/icon") || image_allowed(f)) ? read_all(f, &n) : NULL;
        if (d) { respond(r, 200, mime_of(f), d, n); free(d); } else reply_text(r, 404, "not found");
    } else if (!strcmp(p, "/list")) { query_list(g_list_sql, &b); reply_json(r, 200, b.p); }
    else if (!strcmp(p, "/key")) {
        char c[16]; query_param(r->query, "c", c, sizeof c);
        mutex_lock(&g_lock);
        int next = (g_key_tail + 1) % 64;
        if (next != g_key_head) { g_keys[g_key_tail] = atoi(c); g_key_tail = next; }
        mutex_unlock(&g_lock); reply_text(r, 200, "ok");
    } else if (!strcmp(p, "/frame")) {
        mutex_lock(&g_lock);
        buf_fmt(&b, "{\"seq\":%llu,\"ops\":%s,\"events\":[%s]}", (unsigned long long)g_seq, g_published ? g_published : "[]", g_events.p ? g_events.p : "");
        g_events.n = 0; if (g_events.p) g_events.p[0] = 0;
        mutex_unlock(&g_lock); reply_json(r, 200, b.p);
    } else if (!strcmp(p, "/act") && !strcmp(r->method, "POST")) {
        char i[16]; query_param(r->query, "i", i, sizeof i);
        int k = atoi(i);
        if (k < 0 || k >= g_nactions) reply_json(r, 404, "{}");
        else {
            Action *a = &g_actions[k];
            if (a->kind == 0) { buf_str(&b, "{\"alert\":"); buf_json_str(&b, a->data); buf_str(&b, "}"); }
            else if (a->kind == 1) {
                mutex_lock(&g_lock);
                char *err = NULL; int ok = g_db && sqlite3_exec(g_db, a->data, NULL, NULL, &err) == SQLITE_OK;
                mutex_unlock(&g_lock);
                buf_str(&b, "{\"alert\":"); buf_json_str(&b, ok ? "OK" : err ? err : "database not open"); buf_str(&b, ",\"list\":");
                sqlite3_free(err); query_list(g_list_sql, &b); buf_str(&b, "}");
            } else { shell_run(a->data); buf_str(&b, "{}"); }
            reply_json(r, 200, b.p);
        }
    } else { free(b.p); return 0; }
    free(b.p); return 1;
}
static void gui_start(void) {
    make_token(); lock_init();
    if (!g_gui_port) g_gui_port = server_listen("127.0.0.1", 0, 0, 1);
    if (!g_gui_port) rt_error("cannot start the local GUI server");
}
static void gui_url(char *out, size_t cap) { snprintf(out, cap, "http://127.0.0.1:%d/%s/", g_gui_port, g_token); }
static void gui_window(const char *title, int w, int h) {
    snprintf(g_title, sizeof g_title, "%s", title); g_win_w = w; g_win_h = h; g_is_game = 0;
}
static int gui_action(int kind, const char *data) {
    if (g_nactions >= 128) rt_error("too many buttons");
    g_actions[g_nactions].kind = kind; g_actions[g_nactions].data = strdup(data); return g_nactions++;
}
static void gui_widget(const char *kind, const char *text, int x, int y, int w, int h, int action) {
    Buf *b = &g_widgets; g_nwidgets++;
    char st[128]; snprintf(st, sizeof st, "style='left:%dpx;top:%dpx;width:%dpx;height:%dpx'", x, y, w, h);
    if (!strcmp(kind, "button")) { buf_fmt(b, "<button %s onclick='act(%d)'>", st, action); html_esc(b, text); buf_str(b, "</button>"); }
    else if (!strcmp(kind, "input")) { buf_fmt(b, "<input %s placeholder=\"", st); html_esc(b, text); buf_str(b, "\">"); }
    else if (!strcmp(kind, "list")) buf_fmt(b, "<div class=list %s></div>", st);
    else { buf_fmt(b, "<div %s%s>", !strcmp(kind, "panel") ? "class=p " : "", st); html_esc(b, text); buf_str(b, "</div>"); }
}
static void gui_show(void) {
    gui_start();
    char url[256]; gui_url(url, sizeof url);
    int owned = open_window(url, g_win_w + 24, g_win_h + 48);
    if (!owned && getenv("DAYA_HEADLESS")) return;
    double start = now_seconds();
    for (;;) {
        sleep_ms(200);
        if (window_closed()) break;
        mutex_lock(&g_lock); double seen = g_last_seen; int con = g_connected; mutex_unlock(&g_lock);
        if (!owned && con && now_seconds() - seen > 4) break;
        if (!con && now_seconds() - start > 60) break;
    }
}
static void gui_msgbox(const char *title, const char *text) {
    if (getenv("DAYA_HEADLESS")) { printf("[%s] %s\n", title, text); return; }
#ifdef _WIN32
    int (WINAPI *mb)(HWND, LPCSTR, LPCSTR, UINT) = (void *)GetProcAddress(LoadLibraryA("user32.dll"), "MessageBoxA");
    if (mb) mb(NULL, text, title, 0x40);
#elif defined(__APPLE__)
    const char *a[] = { "osascript", "-e", "on run argv", "-e", "display dialog (item 2 of argv) with title (item 1 of argv) buttons {\"OK\"}", "-e", "end run", title, text, NULL };
    run_argv(a, NULL, NULL);
#else
    Buf t = {0}, m = {0}; buf_fmt(&t, "--title=%s", title); buf_fmt(&m, "--text=%s", text);
    const char *a[] = { "zenity", "--info", "--no-markup", t.p, m.p, NULL };
    if (!program_exists("zenity") || run_argv(a, NULL, NULL) < 0) printf("[%s] %s\n", title, text);
    free(t.p); free(m.p);
#endif
}

/* ---------------------------------------------------------------- game */
static void game_win(const char *title, int w, int h) {
    snprintf(g_title, sizeof g_title, "%s", title); g_win_w = w; g_win_h = h; g_is_game = 1;
    gui_start();
    char url[256]; gui_url(url, sizeof url);
    open_window(url, w + 16, h + 40);
    g_last_seen = now_seconds();
}
static void game_op(const char *fmt, ...) {
    if (g_frame.n > (1u << 20)) return;
    char t[256]; va_list a; va_start(a, fmt); vsnprintf(t, sizeof t, fmt, a); va_end(a);
    if (g_frame.n) buf_str(&g_frame, ",");
    buf_str(&g_frame, t);
}
static void game_event(const char *json) {
    lock_init(); mutex_lock(&g_lock);
    if (g_events.n < 4000) { if (g_events.n) buf_str(&g_events, ","); buf_str(&g_events, json); }
    mutex_unlock(&g_lock);
}
/* Publishes the drawn frame; returns 0 once the window has been closed. */
static int game_present(void) {
    if (!g_gui_port) return 0;
    mutex_lock(&g_lock);
    if (g_frame.n) {
        free(g_published); Buf f = {0}; buf_str(&f, "["); buf_str(&f, g_frame.p); buf_str(&f, "]");
        g_published = f.p; g_seq++; g_frame.n = 0;
    }
    double seen = g_last_seen; int con = g_connected;
    mutex_unlock(&g_lock);
    if (window_closed()) return 0;
    return now_seconds() - seen < (con ? 4 : 30);
}
static int game_key(void) {
    if (!g_gui_port) return 0;
    mutex_lock(&g_lock); int k = 0;
    if (g_key_head != g_key_tail) { k = g_keys[g_key_head]; g_key_head = (g_key_head + 1) % 64; }
    mutex_unlock(&g_lock); return k;
}

/* ---------------------------------------------------------------- SVG chart */
static int chart_svg(const char *path, const char *title, const char *labels, const char *values) {
    double v[64], max = 1; char lab[64][64]; int n = 0, nl = 0;
    for (const char *p = values; p && *p && n < 64; p = strchr(p, ','), p = p ? p + 1 : NULL) { v[n] = strtod(p, NULL); if (v[n] > max) max = v[n]; n++; }
    for (const char *p = labels; p && *p && nl < 64;) { size_t l = strcspn(p, ","); snprintf(lab[nl++], 64, "%.*s", (int)(l > 63 ? 63 : l), p); p += l; if (*p) p++; }
    Buf b = {0};
    buf_str(&b, "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 640 360\" font-family=\"system-ui,sans-serif\"><rect width=\"640\" height=\"360\" fill=\"#0f172a\"/><text x=\"24\" y=\"32\" fill=\"#f8fafc\" font-size=\"18\" font-weight=\"700\">");
    html_esc(&b, title); buf_str(&b, "</text>");
    double step = n ? 592.0 / n : 592;
    for (int i = 0; i < n; i++) {
        double h = v[i] > 0 ? v[i] / max * 240 : 0, x = 24 + i * step;
        buf_fmt(&b, "<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" rx=\"4\" fill=\"#6366f1\"/>", x + step * .15, 310 - h, step * .7, h);
        buf_fmt(&b, "<text x=\"%.1f\" y=\"%.1f\" fill=\"#e2e8f0\" font-size=\"12\" text-anchor=\"middle\">%g</text>", x + step / 2, 302 - h, v[i]);
        buf_fmt(&b, "<text x=\"%.1f\" y=\"332\" fill=\"#94a3b8\" font-size=\"12\" text-anchor=\"middle\">", x + step / 2);
        html_esc(&b, i < nl ? lab[i] : ""); buf_str(&b, "</text>");
    }
    buf_str(&b, "</svg>\n");
    int ok = write_all(path, b.p, b.n, "wb"); free(b.p); return ok;
}
