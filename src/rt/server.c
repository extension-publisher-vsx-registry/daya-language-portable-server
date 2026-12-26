/* Threaded HTTP/1.1 server: routes, static files, SQLite JSON API and reverse proxy. */
typedef enum { R_STATIC, R_STATS, R_DBQ, R_DBX, R_NETWORK, R_PING, R_CHECK, R_FW, R_PKGLIST, R_PKGADD, R_RUN, R_LLAMA, R_HANDLER } RKind;
typedef struct { RKind kind; char method[8], path[256], type[64]; char *data; size_t len; int port; Node *fn; } Route;
typedef struct { char prefix[256], dir[1024]; } DirMap;
typedef struct { char prefix[256], host[128]; int port; } Proxy;

static Route g_routes[256]; static volatile int g_nroutes;
static DirMap g_dirs[32]; static volatile int g_ndirs;
static Proxy g_proxies[32]; static volatile int g_nproxies;
static sqlite3 *g_db;
static mutex_t g_lock; static int g_lock_ready;
static volatile uint64_t g_requests, g_total_conn, g_bytes; static volatile int g_active;
static int g_servers;
static char *g_watch_files[260];
static time_t g_watch_mtimes[260];
static int g_nwatch;
static char **g_orig_argv;

static void watch_add(const char *path) {
    if (!path || !*path || g_nwatch >= 260) return;
    for (int i = 0; i < g_nwatch; i++) if (!strcmp(g_watch_files[i], path)) return;
    struct stat st;
    if (stat(path, &st) != 0) return;
    g_watch_files[g_nwatch] = strdup(path);
    g_watch_mtimes[g_nwatch] = st.st_mtime;
    g_nwatch++;
}
static int watch_changed(void) {
    for (int i = 0; i < g_nwatch; i++) {
        struct stat st;
        if (stat(g_watch_files[i], &st) == 0 && st.st_mtime != g_watch_mtimes[i]) return 1;
    }
    return 0;
}
static void reexec_self(void) {
#ifdef _WIN32
    STARTUPINFOA si = {0}; PROCESS_INFORMATION pi = {0}; si.cb = sizeof si;
    if (CreateProcessA(g_self, GetCommandLineA(), NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);
        exit((int)code);
    }
#else
    if (g_orig_argv) execv(g_self, g_orig_argv);
#endif
}

static void lock_init(void) { if (!g_lock_ready) { mutex_init(&g_lock); g_lock_ready = 1; } }

typedef void (*thread_fn)(void *);
typedef struct { thread_fn fn; void *arg; } ThreadStart;
#ifdef _WIN32
static unsigned __stdcall thread_tramp(void *p) { ThreadStart s = *(ThreadStart *)p; free(p); s.fn(s.arg); return 0; }
#else
static void *thread_tramp(void *p) { ThreadStart s = *(ThreadStart *)p; free(p); s.fn(s.arg); return NULL; }
#endif
static int thread_start(thread_fn fn, void *arg) {
    ThreadStart *s = (ThreadStart *)malloc(sizeof *s); s->fn = fn; s->arg = arg;
#ifdef _WIN32
    uintptr_t h = _beginthreadex(NULL, 0, thread_tramp, s, 0, NULL);
    if (!h) { free(s); return 0; } CloseHandle((HANDLE)h);
#else
    pthread_t t; if (pthread_create(&t, NULL, thread_tramp, s)) { free(s); return 0; } pthread_detach(t);
#endif
    return 1;
}

typedef struct {
    sock_t c; char method[8], path[1024], query[1024];
    char *head; size_t head_len; char *body; size_t body_len; int local; char ip[64]; const char *extra;
} Req;

static int ci_prefix(const char *a, const char *p) {
    while (*p) if (tolower((unsigned char)*a++) != tolower((unsigned char)*p++)) return 0;
    return 1;
}
static void header_value(const Req *r, const char *name, char *out, size_t cap) {
    out[0] = 0; size_t n = strlen(name);
    for (const char *p = r->head; (p = strstr(p, "\r\n")) && p[2] != '\r';) {
        p += 2;
        if (ci_prefix(p, name) && p[n] == ':') {
            p += n + 1; while (*p == ' ') p++;
            size_t l = strcspn(p, "\r\n"); if (l >= cap) l = cap - 1;
            memcpy(out, p, l); out[l] = 0; return;
        }
    }
}
static void api_dispatch(Req *r, Node *fn, const char *pattern);
static int route_match(const char *pat, const char *path, Value *params);
static char g_cors[256];
static const char *status_text(int c) {
    switch (c) {
    case 200: return "OK"; case 201: return "Created"; case 204: return "No Content"; case 301: return "Moved Permanently"; case 302: return "Found";
    case 400: return "Bad Request"; case 401: return "Unauthorized"; case 403: return "Forbidden"; case 404: return "Not Found";
    case 405: return "Method Not Allowed"; case 409: return "Conflict"; case 415: return "Unsupported Media Type"; case 422: return "Unprocessable Entity";
    case 429: return "Too Many Requests"; case 500: return "Internal Server Error"; case 502: return "Bad Gateway";
    default: return c < 400 ? "OK" : "Error";
    }
}
static void respond(Req *r, int code, const char *type, const char *body, size_t len) {
    char h[512];
    const char *msg = status_text(code);
    int n = snprintf(h, sizeof h, "HTTP/1.1 %d %s\r\nServer: Daya/" DAYA_VERSION "\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
                     "X-Content-Type-Options: nosniff\r\nCache-Control: no-cache\r\nConnection: close\r\n", code, msg, type, len);
    send_all(r->c, h, (size_t)n);
    if (r->extra) send_all(r->c, r->extra, strlen(r->extra));
    send_all(r->c, "\r\n", 2);
    if (strcmp(r->method, "HEAD") && len) send_all(r->c, body, len);
    g_bytes += len;
}
static void reply_text(Req *r, int code, const char *s) { respond(r, code, "text/plain; charset=utf-8", s, strlen(s)); }
static void reply_json(Req *r, int code, const char *s) { respond(r, code, "application/json; charset=utf-8", s, strlen(s)); }

static const char *mime_of(const char *p) {
    const char *d = strrchr(p, '.'); if (!d) return "application/octet-stream";
    static const char *t[][2] = { {".html","text/html; charset=utf-8"}, {".htm","text/html; charset=utf-8"}, {".css","text/css; charset=utf-8"},
        {".js","application/javascript; charset=utf-8"}, {".mjs","application/javascript; charset=utf-8"}, {".json","application/json; charset=utf-8"},
        {".svg","image/svg+xml"}, {".png","image/png"}, {".jpg","image/jpeg"}, {".jpeg","image/jpeg"}, {".gif","image/gif"}, {".webp","image/webp"},
        {".bmp","image/bmp"}, {".ico","image/x-icon"}, {".woff","font/woff"}, {".woff2","font/woff2"}, {".wasm","application/wasm"},
        {".mp3","audio/mpeg"}, {".wav","audio/wav"}, {".mp4","video/mp4"}, {".webm","video/webm"}, {".pdf","application/pdf"}, {".txt","text/plain; charset=utf-8"} };
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) {
        const char *a = d, *b = t[i][0];
        while (*a && *b && tolower((unsigned char)*a) == *b) a++, b++;
        if (!*a && !*b) return t[i][1];
    }
    return "application/octet-stream";
}
static int hexv(int c) { return isdigit(c) ? c - '0' : isxdigit(c) ? (tolower(c) - 'a' + 10) : -1; }
static void url_decode(char *s, int plus) {
    char *o = s;
    for (; *s; s++) {
        if (*s == '%' && hexv((unsigned char)s[1]) >= 0 && hexv((unsigned char)s[2]) >= 0) { *o++ = (char)(hexv((unsigned char)s[1]) * 16 + hexv((unsigned char)s[2])); s += 2; }
        else *o++ = (plus && *s == '+') ? ' ' : *s;
    }
    *o = 0;
}
static void query_param(const char *q, const char *key, char *out, size_t cap) {
    out[0] = 0; size_t k = strlen(key);
    while (q && *q) {
        const char *e = strchr(q, '&'); size_t n = e ? (size_t)(e - q) : strlen(q);
        if (n > k && !strncmp(q, key, k) && q[k] == '=') {
            size_t l = n - k - 1; if (l >= cap) l = cap - 1;
            memcpy(out, q + k + 1, l); out[l] = 0; url_decode(out, 1); return;
        }
        q = e ? e + 1 : NULL;
    }
}
static void json_field(const char *body, const char *key, char *out, size_t cap) {
    out[0] = 0; if (!body) return;
    char pat[128]; snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(body, pat); if (!p) return;
    p += strlen(pat); while (*p == ' ' || *p == ':') p++;
    size_t i = 0;
    if (*p != '"') { while (*p && !strchr(",}] \r\n", *p) && i + 1 < cap) out[i++] = *p++; }
    else for (p++; *p && *p != '"' && i + 1 < cap; p++) {
        if (*p == '\\' && p[1]) { p++; out[i++] = *p == 'n' ? '\n' : *p == 't' ? '\t' : *p == 'r' ? '\r' : *p; }
        else out[i++] = *p;
    }
    out[i] = 0;
}

/* ---------------------------------------------------------------- SQLite */
static int db_open_path(const char *path) {
    lock_init(); make_parent(path);
    sqlite3 *d = NULL;
    if (sqlite3_open(path, &d) != SQLITE_OK) { fprintf(stderr, "[SQLite] cannot open %s\n", path); sqlite3_close(d); return 0; }
    sqlite3_busy_timeout(d, 5000);
    mutex_lock(&g_lock); if (g_db) sqlite3_close(g_db); g_db = d; mutex_unlock(&g_lock);
    return 1;
}
static void db_rows_json(sqlite3_stmt *st, Buf *b) {
    buf_str(b, "["); int first = 1;
    while (sqlite3_step(st) == SQLITE_ROW) {
        buf_str(b, first ? "{" : ",{"); first = 0;
        for (int c = 0; c < sqlite3_column_count(st); c++) {
            if (c) buf_str(b, ",");
            buf_json_str(b, sqlite3_column_name(st, c)); buf_str(b, ":");
            int t = sqlite3_column_type(st, c);
            if (t == SQLITE_NULL) buf_str(b, "null");
            else if (t == SQLITE_INTEGER || t == SQLITE_FLOAT) buf_str(b, (const char *)sqlite3_column_text(st, c));
            else buf_json_str(b, (const char *)sqlite3_column_text(st, c));
        }
        buf_str(b, "}");
    }
    buf_str(b, "]");
}
static void db_print_table(sqlite3 *db, const char *sql) {
    if (!db) { puts("[SQLite Error] Database not opened. Use db_open \"path.sqlite\" first."); return; }
    if (!strcmp(sql, "TABLES") || !strcmp(sql, "tables")) sql = "SELECT name AS table_name, type FROM sqlite_master WHERE type IN ('table','view') ORDER BY name";
    char **t = NULL, *err = NULL; int rows = 0, cols = 0;
    if (sqlite3_get_table(db, sql, &t, &rows, &cols, &err) != SQLITE_OK) { printf("[SQLite Error] %s\n", err ? err : "query failed"); sqlite3_free(err); return; }
    if (cols) {
        int w[64], stride = cols; if (cols > 64) cols = 64;
        for (int c = 0; c < cols; c++) w[c] = 3;
        for (int r = 0; r <= rows; r++) for (int c = 0; c < cols; c++) {
            int l = t[r * stride + c] ? (int)strlen(t[r * stride + c]) : 4; if (l > 40) l = 40; if (l > w[c]) w[c] = l;
        }
        for (int r = -1; r <= rows + 1; r++) {
            if (r == -1 || r == 1 || r == rows + 1) { for (int c = 0; c < cols; c++) { putchar('+'); for (int i = 0; i < w[c] + 2; i++) putchar('-'); } puts("+"); }
            if (r >= 0 && r <= rows) {
                for (int c = 0; c < cols; c++) { const char *v = t[r * stride + c] ? t[r * stride + c] : "NULL"; printf("| %-*.*s ", w[c], w[c], v); }
                puts("|");
            }
        }
        printf("(%d row%s)\n", rows, rows == 1 ? "" : "s");
    }
    sqlite3_free_table(t);
}

/* ---------------------------------------------------------------- llama.cpp client */
static int llama_ask(const char *host, int port, const char *prompt, Buf *answer) {
    sock_t s = tcp_connect(host, port, 3000);
    if (s == BAD_SOCK) { buf_fmt(answer, "[llama offline] no server at %s:%d (start one with llama_start)", host, port); return 0; }
    Buf body = {0}, req = {0}, res = {0};
    buf_str(&body, "{\"prompt\":"); buf_json_str(&body, prompt); buf_str(&body, ",\"n_predict\":256}");
    buf_fmt(&req, "POST /completion HTTP/1.0\r\nHost: %s\r\nContent-Type: application/json\r\nContent-Length: %zu\r\n\r\n%s", host, body.n, body.p);
    send_all(s, req.p, req.n);
    char t[4096]; int n;
    while ((n = (int)recv(s, t, sizeof t, 0)) > 0 && res.n < (1u << 20)) buf_add(&res, t, (size_t)n);
    close_sock(s);
    char *out = (char *)malloc(res.n + 1); out[0] = 0;
    char *b = res.p ? strstr(res.p, "\r\n\r\n") : NULL;
    if (b) json_field(b, "content", out, res.n + 1);
    buf_str(answer, out[0] ? out : "[llama] empty or unexpected reply");
    free(out); free(body.p); free(req.p); free(res.p); return 1;
}

/* ---------------------------------------------------------------- routes */
static Route *route_add(const char *method, const char *path, RKind kind) {
    lock_init();
    int i;
    for (i = 0; i < g_nroutes; i++) if (!strcmp(g_routes[i].method, method) && !strcmp(g_routes[i].path, path)) break;
    if (i == 256) rt_error("too many server routes");
    Route *r = &g_routes[i];
    free(r->data); memset(r, 0, sizeof *r);
    snprintf(r->method, sizeof r->method, "%s", method); snprintf(r->path, sizeof r->path, "%s", path); r->kind = kind;
    if (i == g_nroutes) g_nroutes++;
    return r;
}
static int install_package(const char *url, const char *custom);

/* Admin endpoints accept only same-origin requests from this computer. */
static int admin_allowed(Req *r) {
    char host[256], origin[256];
    header_value(r, "Host", host, sizeof host); header_value(r, "Origin", origin, sizeof origin);
    int lh = !strncmp(host, "127.0.0.1", 9) || !strncmp(host, "localhost", 9);
    if (!r->local || !lh) return 0;
    if (!strcmp(r->method, "POST")) {
        char type[128]; header_value(r, "Content-Type", type, sizeof type);
        if (!ci_prefix(type, "application/json")) return 0;
        if (origin[0]) { const char *o = strstr(origin, "://"); if (!o || strcmp(o + 3, host)) return 0; }
    }
    return 1;
}
static void handle_route(Req *r, Route *rt) {
    if (rt->kind == R_HANDLER) { api_dispatch(r, rt->fn, rt->path); return; }
    Buf b = {0}; buf_add(&b, "", 0);
    switch (rt->kind) {
    case R_HANDLER: break;
    case R_STATIC: respond(r, 200, rt->type, rt->data, rt->len); break;
    case R_STATS:
        buf_fmt(&b, "{\"total_requests\":%llu,\"active_connections\":%d,\"total_connections\":%llu,\"bytes_sent\":%llu,\"os\":\"" DAYA_OS "\"}",
                (unsigned long long)g_requests, g_active, (unsigned long long)g_total_conn, (unsigned long long)g_bytes);
        reply_json(r, 200, b.p); break;
    case R_NETWORK:
        buf_fmt(&b, "{\"port\":%d,\"os\":\"" DAYA_OS "\",\"ips\":", rt->port); lan_ips(&b); buf_str(&b, "}");
        reply_json(r, 200, b.p); break;
    case R_DBQ: case R_DBX: {
        mutex_lock(&g_lock);
        sqlite3_stmt *st = NULL;
        if (!g_db || sqlite3_prepare_v2(g_db, rt->data, -1, &st, NULL) != SQLITE_OK) reply_json(r, 500, "{\"ok\":false,\"error\":\"database query failed\"}");
        else if (rt->kind == R_DBQ) { db_rows_json(st, &b); reply_json(r, 200, b.p); }
        else {
            /* Bind "?" parameters from JSON fields, in the order of the INSERT column list. */
            int np = sqlite3_bind_parameter_count(st);
            const char *cols = strchr(rt->data, '(');
            char *vals = (char *)malloc(r->body_len + 1);
            for (int i = 0; i < np && i < 32; i++) {
                char key[64] = {0};
                if (cols) {
                    cols++; while (*cols == ' ') cols++;
                    size_t l = strcspn(cols, ",) "); if (l < sizeof key) memcpy(key, cols, l);
                    cols = strchr(cols, ',');
                }
                if (!key[0]) snprintf(key, sizeof key, "p%d", i + 1);
                json_field(r->body, key, vals, r->body_len + 1);
                sqlite3_bind_text(st, i + 1, vals, -1, SQLITE_TRANSIENT);
            }
            free(vals);
            char type[128]; header_value(r, "Content-Type", type, sizeof type);
            if (!ci_prefix(type, "application/json")) reply_json(r, 415, "{\"ok\":false,\"error\":\"send application/json\"}");
            else if (sqlite3_step(st) == SQLITE_DONE) reply_json(r, 200, "{\"ok\":true}");
            else reply_json(r, 500, "{\"ok\":false,\"error\":\"insert failed\"}");
        }
        sqlite3_finalize(st); mutex_unlock(&g_lock); break; }
    case R_PING: case R_CHECK: case R_FW: {
        char host[256], port[16]; Buf out = {0}; buf_add(&out, "", 0); int ok;
        query_param(r->query, "host", host, sizeof host); query_param(r->query, "port", port, sizeof port);
        if (!admin_allowed(r)) { reply_json(r, 403, "{\"ok\":false,\"error\":\"only available on this computer\"}"); free(out.p); break; }
        if (rt->kind == R_PING) ok = net_ping(host[0] ? host : "127.0.0.1", &out) == 0;
        else if (rt->kind == R_CHECK) {
            sock_t s = safe_host(host) ? tcp_connect(host, atoi(port), 2000) : BAD_SOCK;
            ok = s != BAD_SOCK; if (ok) close_sock(s);
            buf_str(&out, ok ? "port is open" : "port is closed");
        } else ok = firewall_status(atoi(port), &out) == 0;
        buf_fmt(&b, "{\"ok\":%s,\"output\":", ok ? "true" : "false"); buf_json_str(&b, out.p); buf_str(&b, "}");
        reply_json(r, 200, b.p); free(out.p); break; }
    case R_PKGLIST: {
        DIR *d = opendir("package/pack"); struct dirent *e; int first = 1;
        buf_str(&b, "[");
        while (d && (e = readdir(d))) {
            if (e->d_name[0] == '.' || e->d_name[0] == '_') continue;
            if (!first) buf_str(&b, ","); first = 0; buf_json_str(&b, e->d_name);
        }
        if (d) closedir(d);
        buf_str(&b, "]"); reply_json(r, 200, b.p); break; }
    case R_PKGADD: case R_RUN: {
        if (!admin_allowed(r)) { reply_json(r, 403, "{\"ok\":false,\"error\":\"only available on this computer\"}"); break; }
        char a[2048], name[256];
        if (rt->kind == R_PKGADD) {
            json_field(r->body, "url", a, sizeof a); json_field(r->body, "name", name, sizeof name);
            reply_json(r, 200, install_package(a, name) == 0 ? "{\"ok\":true,\"message\":\"Installed into package/pack/\"}" : "{\"ok\":false,\"error\":\"Install failed\"}");
        } else {
            json_field(r->body, "cmd", a, sizeof a);
            Buf out = {0}; buf_add(&out, "", 0);
#ifdef _WIN32
            const char *argv[] = { "cmd.exe", "/c", a, NULL };
#else
            const char *argv[] = { "/bin/sh", "-c", a, NULL };
#endif
            int rc = run_argv(argv, NULL, &out);
            buf_fmt(&b, "{\"ok\":%s,\"exit_code\":%d,\"output\":", rc == 0 ? "true" : "false", rc);
            buf_json_str(&b, out.p); buf_str(&b, "}"); reply_json(r, 200, b.p); free(out.p);
        }
        break; }
    case R_LLAMA: {
        char *prompt = (char *)malloc(r->body_len + 2048);
        json_field(r->body, "prompt", prompt, r->body_len + 1);
        if (!prompt[0]) query_param(r->query, "prompt", prompt, 2048);
        Buf ans = {0}; llama_ask(rt->data, rt->port, prompt, &ans);
        buf_str(&b, "{\"content\":"); buf_json_str(&b, ans.p); buf_str(&b, "}");
        reply_json(r, 200, b.p); free(ans.p); free(prompt); break; }
    }
    free(b.p);
}

/* Never publish source code, secrets or databases through a static folder. */
static int private_file(const char *rel) {
    if (rel[0] == '.' || strstr(rel, "/.") || strchr(rel, '\\') || strchr(rel, ':')) return 1;
    const char *d = strrchr(rel, '.');
    static const char *ext[] = { ".php", ".dya", ".sqlite", ".db", ".env", ".pem", ".key", NULL };
    for (int i = 0; d && ext[i]; i++) {
        const char *a = d, *b = ext[i];
        while (*a && *b && tolower((unsigned char)*a) == *b) a++, b++;
        if (!*a && !*b) return 1;
    }
    size_t n = strlen(rel);
    return n && (rel[n - 1] == '.' || rel[n - 1] == ' ');
}
static int try_static(Req *r) {
    if (strcmp(r->method, "GET") && strcmp(r->method, "HEAD")) return 0;
    char path[1024]; snprintf(path, sizeof path, "%s", r->path); url_decode(path, 0);
    int best = -1; size_t tried = (size_t)-1;
    for (;;) {                                   /* longest prefix first */
        best = -1; size_t bl = 0;
        for (int i = 0; i < g_ndirs; i++) {
            size_t l = strlen(g_dirs[i].prefix);
            if (l >= tried || (best >= 0 && l <= bl)) continue;
            if (!strncmp(path, g_dirs[i].prefix, l) && (l == 1 || !path[l] || path[l] == '/')) best = i, bl = l;
        }
        if (best < 0) return 0;
        tried = bl;
        const char *rel = path + bl; while (*rel == '/') rel++;
        if (!*rel) rel = "index.html";
        if (private_file(rel)) continue;
        char f[2300]; snprintf(f, sizeof f, "%s/%s", g_dirs[best].dir, rel);
        if (!is_file(f)) continue;
        size_t n; char *d = read_all(f, &n);
        if (!d) continue;
        respond(r, 200, mime_of(f), d, n); free(d); return 1;
    }
}
static int try_proxy(Req *r) {
    int best = -1; size_t bl = 0;
    for (int i = 0; i < g_nproxies; i++) {
        size_t l = strlen(g_proxies[i].prefix);
        if (!strncmp(r->path, g_proxies[i].prefix, l) && (l == 1 || !r->path[l] || r->path[l] == '/') && l > bl) best = i, bl = l;
    }
    if (best < 0) return 0;
    Proxy *p = &g_proxies[best];
    sock_t up = tcp_connect(p->host, p->port, 3000);
    if (up == BAD_SOCK) {
        Buf m = {0}; buf_fmt(&m, "502: nothing is listening on %s:%d yet (is the dev server still starting?)", p->host, p->port);
        reply_text(r, 502, m.p); free(m.p); return 1;
    }
    const char *rest = bl == 1 ? r->path : r->path + bl;
    Buf q = {0};
    buf_fmt(&q, "%s %s%s%s HTTP/1.1\r\n", r->method, *rest ? rest : "/", r->query[0] ? "?" : "", r->query);
    const char *h = strstr(r->head, "\r\n");
    while (h && h[2] != '\r') {
        h += 2; const char *e = strstr(h, "\r\n"); if (!e) break;
        if (!ci_prefix(h, "Connection:") && !ci_prefix(h, "Upgrade:") && !ci_prefix(h, "Transfer-Encoding:") && !ci_prefix(h, "Content-Length:"))
            buf_add(&q, h, (size_t)(e - h) + 2);
        h = e;
    }
    buf_fmt(&q, "Content-Length: %zu\r\nConnection: close\r\n\r\n", r->body_len);
    buf_add(&q, r->body, r->body_len);
    send_all(up, q.p, q.n); free(q.p);
    char t[16384]; int n;
    while ((n = (int)recv(up, t, sizeof t, 0)) > 0) { if (!send_all(r->c, t, (size_t)n)) break; g_bytes += (unsigned)n; }
    close_sock(up); return 1;
}

typedef int (*http_hook)(Req *);
static int gui_hook(Req *r);
typedef struct { sock_t c; int local, gui; char ip[64]; } Conn;

static int read_request(sock_t c, Buf *in, Req *r) {
    char t[8192]; char *end = NULL;
    while (!end) {
        int n = (int)recv(c, t, sizeof t, 0); if (n <= 0) return 0;
        buf_add(in, t, (size_t)n);
        end = strstr(in->p, "\r\n\r\n");
        if (!end && in->n > 65536) return 0;
    }
    r->head_len = (size_t)(end - in->p) + 4;
    char target[1024] = {0};
    if (sscanf(in->p, "%7s %1023s", r->method, target) != 2 || target[0] != '/') return 0;
    char *q = strchr(target, '?');
    if (q) { *q = 0; snprintf(r->query, sizeof r->query, "%s", q + 1); }
    snprintf(r->path, sizeof r->path, "%s", target);
    r->head = in->p;
    char cl[32]; header_value(r, "Content-Length", cl, sizeof cl);
    unsigned long long want = strtoull(cl, NULL, 10);
    if (want > (32u << 20)) return 0;
    while (in->n < r->head_len + want) {
        int n = (int)recv(c, t, sizeof t, 0); if (n <= 0) return 0;
        buf_add(in, t, (size_t)n);
    }
    r->head = in->p; r->body = in->p + r->head_len; r->body_len = (size_t)want;
    r->body[want] = 0;
    return 1;
}
static void serve_conn(void *arg) {
    Conn *cn = (Conn *)arg;
    Req r; memset(&r, 0, sizeof r); r.c = cn->c; r.local = cn->local; snprintf(r.ip, sizeof r.ip, "%s", cn->ip);
    Buf in = {0};
    g_active++; g_total_conn++;
    sock_timeout(cn->c, 30);
    if (read_request(cn->c, &in, &r)) {
        g_requests++;
        if (cn->gui) { if (!gui_hook(&r)) reply_text(&r, 404, "404 Not Found"); }
        else {
            int done = 0;
            for (int i = 0; i < g_nroutes && !done; i++) {
                Route *rt = &g_routes[i];
                if (rt->kind != R_HANDLER && !strcmp(rt->path, r.path) && (!strcmp(rt->method, r.method) || (!strcmp(r.method, "HEAD") && !strcmp(rt->method, "GET")))) { handle_route(&r, rt); done = 1; }
            }
            int other_method = 0;
            for (int i = 0; i < g_nroutes && !done; i++) {
                Route *rt = &g_routes[i];
                if (rt->kind != R_HANDLER || !route_match(rt->path, r.path, NULL)) continue;
                if (!strcmp(rt->method, r.method) || (!strcmp(r.method, "HEAD") && !strcmp(rt->method, "GET"))) { handle_route(&r, rt); done = 1; }
                else other_method = 1;
            }
            if (!done && other_method) {
                done = 1;
                if (!strcmp(r.method, "OPTIONS") && g_cors[0]) {
                    Buf h = {0};
                    buf_fmt(&h, "Access-Control-Allow-Origin: %s\r\nAccess-Control-Allow-Methods: GET, POST, PUT, PATCH, DELETE\r\nAccess-Control-Allow-Headers: Content-Type, Authorization\r\n", g_cors);
                    r.extra = h.p; respond(&r, 204, "text/plain", "", 0); r.extra = NULL; free(h.p);
                } else reply_json(&r, 405, "{\"ok\":false,\"error\":\"method not allowed\"}");
            }
            if (!done) done = try_static(&r);
            if (!done) done = try_proxy(&r);
            if (!done) reply_text(&r, 404, "404 Not Found");
        }
    }
    close_sock(cn->c); free(in.p); free(cn); g_active--;
}
typedef struct { sock_t ls; int gui; } Listener;
static void accept_loop(void *arg) {
    Listener *l = (Listener *)arg;
    for (;;) {
        struct sockaddr_in a; socklen_t al = sizeof a;
        sock_t c = accept(l->ls, (struct sockaddr *)&a, &al);
        if (c == BAD_SOCK) { sleep_ms(50); continue; }
        Conn *cn = (Conn *)malloc(sizeof *cn);
        cn->c = c; cn->gui = l->gui; cn->local = (ntohl(a.sin_addr.s_addr) >> 24) == 127;
        inet_ntop(AF_INET, &a.sin_addr, cn->ip, sizeof cn->ip);
        if (!thread_start(serve_conn, cn)) { close_sock(c); free(cn); }
    }
}
/* Returns the bound port, or 0. port 0 picks a free one. */
static void il_release(void);
static int server_listen(const char *host, int port, int block, int gui) {
    net_init(); lock_init();
    sock_t ls = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
#ifdef _WIN32
    setsockopt(ls, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof one);
#else
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
    fcntl(ls, F_SETFD, FD_CLOEXEC);
#endif
    struct sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); inet_pton(AF_INET, host, &a.sin_addr);
    if (ls == BAD_SOCK || bind(ls, (struct sockaddr *)&a, sizeof a) || listen(ls, 128)) {
        fprintf(stderr, "[Daya] Cannot listen on %s:%d (is the port already in use?)\n", host, port);
        if (ls != BAD_SOCK) close_sock(ls);
        return 0;
    }
    socklen_t al = sizeof a; getsockname(ls, (struct sockaddr *)&a, &al);
    port = ntohs(a.sin_port);
    for (int i = 0; i < g_nroutes; i++) if (g_routes[i].kind == R_NETWORK) g_routes[i].port = port;
    Listener *l = (Listener *)malloc(sizeof *l); l->ls = ls; l->gui = gui;
    if (!gui) {
        g_servers++;
        printf("[Daya] Server on http://127.0.0.1:%d/\n", port);
        if (!strcmp(host, "0.0.0.0")) { Buf b = {0}; lan_ips(&b); printf("[Daya] Also reachable from your network: %s port %d\n", b.p, port); free(b.p); }
        fflush(stdout);
    }
    if (block) {
        il_release();
        if (!gui && g_nwatch > 0 && !getenv("DAYA_NO_WATCH")) {
            if (!thread_start(accept_loop, l)) return 0;
            for (;;) {
                sleep_ms(400);
                if (watch_changed()) {
                    sleep_ms(80);
                    puts("[Daya] File saved, reloading server..."); fflush(stdout);
                    close_sock(ls);
                    reexec_self();
                    break;
                }
            }
        } else {
            accept_loop(l);
        }
    }
    else if (!thread_start(accept_loop, l)) return 0;
    return port;
}

/* ---------------------------------------------------------------- Laravel / npm */
static const char *find_project(const char *marker) {
    static const char *dirs[] = { ".", "laravel", "app", "web", "frontend", NULL };
    for (int i = 0; dirs[i]; i++) {
        char p[512]; snprintf(p, sizeof p, "%s/%s", dirs[i], marker);
        if (is_file(p)) return dirs[i];
    }
    return NULL;
}
static void auto_dev(void) {
    const char *d = find_project("artisan");
    if (d) {
        if (!program_exists("php")) puts("[Daya] Laravel found, but PHP is not installed (https://php.new).");
        else {
            char p[600]; Buf c = {0};
            snprintf(p, sizeof p, "%s/vendor/autoload.php", d);
            if (!is_file(p)) {
                if (program_exists("composer")) buf_str(&c, "composer install --no-interaction && ");
                else puts("[Daya] Laravel: vendor/ is missing and Composer is not installed.");
            }
            snprintf(p, sizeof p, "%s/.env", d);
            char ex[600]; snprintf(ex, sizeof ex, "%s/.env.example", d);
            if (!is_file(p) && is_file(ex)) {
                size_t n; char *e = read_all(ex, &n); if (e) { write_all(p, e, n, "wb"); free(e); }
                buf_str(&c, "php artisan key:generate --force && ");
            }
            buf_str(&c, "php artisan serve --host=127.0.0.1 --port=8000");
            printf("[Daya] Starting Laravel in %s on http://127.0.0.1:8000\n", d); fflush(stdout);
            spawn_bg(c.p, d); free(c.p);
        }
    }
    d = find_project("package.json");
    if (d) {
        char p[600]; snprintf(p, sizeof p, "%s/package.json", d);
        char *j = read_all(p, NULL);
        char *scripts = j ? strstr(j, "\"scripts\"") : NULL;
        const char *script = scripts && strstr(scripts, "\"dev\"") ? "dev" : scripts && strstr(scripts, "\"start\"") ? "start" : NULL;
        if (!script) { free(j); return; }
        if (!program_exists("npm")) puts("[Daya] package.json found, but Node.js/npm is not installed (https://nodejs.org).");
        else {
            Buf c = {0};
            snprintf(p, sizeof p, "%s/node_modules", d);
            if (!is_dir(p) || is_file(".daya-npm-stale")) { buf_str(&c, "npm install && "); remove(".daya-npm-stale"); }   /* also runs postinstall (patch-package) */
            buf_fmt(&c, "npm run %s", script);
            if (strstr(j, "vite")) buf_str(&c, " -- --host 127.0.0.1 --port 5173");
            printf("[Daya] Starting npm run %s in %s\n", script, d); fflush(stdout);
#ifdef _WIN32
            SetEnvironmentVariableA("PORT", "5173");
#else
            setenv("PORT", "5173", 0);
#endif
            spawn_bg(c.p, d); free(c.p);
        }
        free(j);
    }
}

/* ---------------------------------------------------------------- package installer */
static int install_package(const char *url, const char *custom) {
    if (!url || (strncmp(url, "https://", 8) && strncmp(url, "http://", 7))) { puts("[daya] install needs an http(s) URL"); return -1; }
    char u[1024]; snprintf(u, sizeof u, "%s", url); u[strcspn(u, "?#")] = 0;
    size_t n = strlen(u); while (n && u[n - 1] == '/') u[--n] = 0;
    const char *slash = strrchr(u, '/'); const char *raw = slash ? slash + 1 : u;
    char name[128]; snprintf(name, sizeof name, "%s", custom && *custom ? custom : raw);
    char *dot = strrchr(name, '.'); if (dot && (!custom || !*custom)) *dot = 0;
    for (char *p = name; *p; p++) if (!isalnum((unsigned char)*p) && *p != '_' && *p != '-') *p = '_';
    if (!name[0]) return -1;
    char dir[256]; snprintf(dir, sizeof dir, "package/pack/%s", name);
    make_dirs(dir);
    const char *gh = strstr(u, "github.com/");
    int repo = gh && strchr(gh + 11, '/') && !strchr(strchr(gh + 11, '/') + 1, '/');
    size_t rl = strlen(raw);
    int archive = repo || (rl > 4 && !strcmp(raw + rl - 4, ".zip")) || (rl > 7 && !strcmp(raw + rl - 7, ".tar.gz"));
    if (!archive) {
        char f[1300]; snprintf(f, sizeof f, "%s/%s", dir, rl > 4 && !strcmp(raw + rl - 4, ".dya") ? "main.dya" : raw);
        if (curl_fetch("GET", u, NULL, f, NULL)) return -1;
        printf("[daya] Installed %s\n", f); return 0;
    }
    char tmp[300]; snprintf(tmp, sizeof tmp, "package/pack/_%s.download", name);
    int rc = -1;
    if (repo) {
        char base[1100]; snprintf(base, sizeof base, "%s", u);
        size_t bl = strlen(base); if (bl > 4 && !strcmp(base + bl - 4, ".git")) base[bl - 4] = 0;
        char z[1200]; snprintf(z, sizeof z, "%s/archive/HEAD.tar.gz", base);
        rc = curl_fetch("GET", z, NULL, tmp, NULL);
    } else rc = curl_fetch("GET", u, NULL, tmp, NULL);
    if (rc) { printf("[daya] Download failed: %s\n", url); remove(tmp); return -1; }
    int zip = !repo && !strcmp(raw + rl - 4, ".zip");
    const char *a[10]; int k = 0;
#ifdef __linux__
    if (zip) { a[k++] = "unzip"; a[k++] = "-oq"; a[k++] = tmp; a[k++] = "-d"; a[k++] = dir; }
    else
#endif
    { a[k++] = "tar"; a[k++] = "-xf"; a[k++] = tmp; if (repo) a[k++] = "--strip-components=1"; a[k++] = "-C"; a[k++] = dir; (void)zip; }
    a[k] = NULL;
    rc = run_argv(a, NULL, NULL);
    remove(tmp);
    if (rc) { puts("[daya] Could not extract the archive"); return -1; }
    printf("[daya] Installed into %s/  ->  import %s\n", dir, name);
    return 0;
}
