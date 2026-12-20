/*
 * daya_posix.c — Cross-Platform Daya (.dya) Runtime, Server, WebView & Builder
 * Supports: Windows (MinGW-w64), Linux (GCC/Clang), macOS (Clang/GCC)
 *
 * Compile:
 *   Linux/macOS: cc -O3 src/daya_posix.c -o daya -lpthread -lm -lsqlite3
 *   Windows:     gcc -O3 src/daya_posix.c -o daya_portable.exe -lws2_32 -lm -lsqlite3
 */

#ifdef _WIN32
  #ifndef _WIN32_WINNT
    #define _WIN32_WINNT 0x0601
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <windows.h>
  #include <direct.h>
  #define DS_MKDIR(p) _mkdir(p)
  #define DS_SLEEP_MS(ms) Sleep((DWORD)(ms))
  #define DS_CLOSE_SOCK(s) closesocket(s)
  typedef SOCKET ds_sock_t;
  #define DS_BAD_SOCK INVALID_SOCKET
#else
  #include <unistd.h>
  #include <pthread.h>
  #include <sys/types.h>
  #include <sys/socket.h>
  #include <sys/stat.h>
  #include <netinet/in.h>
  #include <netinet/tcp.h>
  #include <arpa/inet.h>
  #include <netdb.h>
  #include <dirent.h>
  #define DS_MKDIR(p) mkdir(p, 0755)
  #define DS_SLEEP_MS(ms) usleep((useconds_t)(ms) * 1000)
  #define DS_CLOSE_SOCK(s) close(s)
  typedef int ds_sock_t;
  #define DS_BAD_SOCK (-1)
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>
#include <math.h>
#include <time.h>

#ifdef __APPLE__
  #include <mach-o/dyld.h>
  #define DAYA_OS_NAME "macOS"
#elif defined(_WIN32)
  #define DAYA_OS_NAME "Windows"
#else
  #define DAYA_OS_NAME "Linux"
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#if defined(__has_include)
  #if __has_include(<sqlite3.h>)
    #include <sqlite3.h>
    #define DAYA_HAS_SQLITE 1
  #endif
#endif
#ifndef DAYA_HAS_SQLITE
  #define DAYA_HAS_SQLITE 0
#endif

/* ------------------------------------------------------------------------- */
/* Cross-Platform Helpers                                                    */
/* ------------------------------------------------------------------------- */

static void enable_ansi(void) {
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(hOut, &mode)) SetConsoleMode(hOut, mode | 0x0004);
#endif
}

static int ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == *b;
}

static void ensure_dir_tree(const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char old = *p;
            *p = '\0';
            DS_MKDIR(tmp);
            *p = old;
        }
    }
    DS_MKDIR(tmp);
}

static int file_exists(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    fclose(fp);
    return 1;
}

static void get_self_exe(char *out, size_t cap) {
#ifdef _WIN32
    GetModuleFileNameA(NULL, out, (DWORD)cap);
#elif defined(__APPLE__)
    uint32_t sz = (uint32_t)cap;
    if (_NSGetExecutablePath(out, &sz) != 0) out[0] = '\0';
#else
    ssize_t n = readlink("/proc/self/exe", out, cap - 1);
    out[(n > 0) ? n : 0] = '\0';
#endif
}

/* ------------------------------------------------------------------------- */
/* Embedded Cross-Platform HTTP/1.1 Server + SQLite                          */
/* ------------------------------------------------------------------------- */

typedef struct {
    int kind; /* 0=static, 1=stats, 2=db_q, 3=db_p, 4=network */
    char method[16];
    char path[256];
    char content_type[128];
    char *body;
    size_t body_len;
    char *sql;
} px_route_t;

typedef struct {
    char prefix[256];
    char dir[512];
} px_dir_t;

typedef struct {
    ds_sock_t lsock;
    uint16_t port;
    volatile int running;
    px_route_t routes[128];
    int route_count;
    px_dir_t dirs[16];
    int dir_count;
    uint64_t total_req;
#if DAYA_HAS_SQLITE
    sqlite3 *db;
#endif
} px_server_t;

static px_server_t g_srv = { .lsock = DS_BAD_SOCK };

static const char *px_mime(const char *p) {
    const char *d = strrchr(p, '.');
    if (!d) return "application/octet-stream";
    if (ci_eq(d, ".html")) return "text/html; charset=utf-8";
    if (ci_eq(d, ".css"))  return "text/css; charset=utf-8";
    if (ci_eq(d, ".js"))   return "application/javascript; charset=utf-8";
    if (ci_eq(d, ".json")) return "application/json; charset=utf-8";
    if (ci_eq(d, ".svg"))  return "image/svg+xml";
    if (ci_eq(d, ".png"))  return "image/png";
    if (ci_eq(d, ".jpg") || ci_eq(d, ".jpeg")) return "image/jpeg";
    return "text/plain; charset=utf-8";
}

static void px_send_http(ds_sock_t c, int code, const char *ct, const char *body, size_t blen) {
    char hdr[512];
    int hn = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %d OK\r\nServer: DayaPortable/%s\r\nContent-Type: %s\r\n"
        "Content-Length: %zu\r\nConnection: close\r\n\r\n",
        code, DAYA_OS_NAME, ct ? ct : "text/plain; charset=utf-8", blen);
    send(c, hdr, hn, 0);
    if (body && blen > 0) send(c, body, (int)blen, 0);
}

static void px_handle_client(ds_sock_t c) {
    char buf[16384];
    int n = recv(c, buf, sizeof(buf) - 1, 0);
    if (n <= 0) { DS_CLOSE_SOCK(c); return; }
    buf[n] = '\0';
    g_srv.total_req++;

    char method[16] = {0}, path[512] = {0};
    sscanf(buf, "%15s %511s", method, path);
    char *qm = strchr(path, '?');
    if (qm) *qm = '\0';

    for (int i = 0; i < g_srv.route_count; i++) {
        px_route_t *r = &g_srv.routes[i];
        if (strcmp(r->method, method) == 0 && strcmp(r->path, path) == 0) {
            if (r->kind == 0) {
                px_send_http(c, 200, r->content_type, r->body, r->body_len);
                DS_CLOSE_SOCK(c); return;
            } else if (r->kind == 1) {
                char sb[256];
                int sn = snprintf(sb, sizeof(sb), "{\"total_requests\":%llu,\"os\":\"%s\"}",
                                  (unsigned long long)g_srv.total_req, DAYA_OS_NAME);
                px_send_http(c, 200, "application/json", sb, (size_t)sn);
                DS_CLOSE_SOCK(c); return;
            }
        }
    }

    for (int i = 0; i < g_srv.dir_count; i++) {
        size_t pl = strlen(g_srv.dirs[i].prefix);
        if (strncmp(path, g_srv.dirs[i].prefix, pl) == 0) {
            const char *rel = path + pl;
            if (*rel == '/') rel++;
            if (!*rel) rel = "index.html";
            if (!strstr(rel, "..")) {
                char fp_path[768];
                snprintf(fp_path, sizeof(fp_path), "%s/%s", g_srv.dirs[i].dir, rel);
                FILE *fp = fopen(fp_path, "rb");
                if (fp) {
                    fseek(fp, 0, SEEK_END);
                    long sz = ftell(fp);
                    fseek(fp, 0, SEEK_SET);
                    char *fb = (char *)malloc((size_t)sz + 1);
                    if (fb) {
                        size_t rd = fread(fb, 1, (size_t)sz, fp);
                        px_send_http(c, 200, px_mime(fp_path), fb, rd);
                        free(fb);
                    }
                    fclose(fp);
                    DS_CLOSE_SOCK(c); return;
                }
            }
        }
    }

    px_send_http(c, 404, "text/plain", "404 Not Found", 13);
    DS_CLOSE_SOCK(c);
}

#ifdef _WIN32
static DWORD WINAPI px_accept_loop(LPVOID arg)
#else
static void *px_accept_loop(void *arg)
#endif
{
    (void)arg;
    while (g_srv.running) {
        ds_sock_t c = accept(g_srv.lsock, NULL, NULL);
        if (c == DS_BAD_SOCK) break;
        px_handle_client(c);
    }
    return 0;
}

static void px_listen(const char *host, uint16_t port, int block) {
#ifdef _WIN32
    WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    ds_sock_t ls = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, host, &addr.sin_addr);
    if (bind(ls, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(ls, 64) != 0) {
        printf("[Daya] Failed to listen on %s:%u\n", host, (unsigned)port);
        return;
    }
    g_srv.lsock = ls;
    g_srv.port = port;
    g_srv.running = 1;
    if (block) {
        px_accept_loop(NULL);
    } else {
#ifdef _WIN32
        CreateThread(NULL, 0, px_accept_loop, NULL, 0, NULL);
#else
        pthread_t th; pthread_create(&th, NULL, px_accept_loop, NULL); pthread_detach(th);
#endif
    }
}

static void px_open_webview(const char *url, int w, int h) {
    char cmd[2048];
#ifdef _WIN32
    snprintf(cmd, sizeof(cmd), "start \"\" msedge --app=\"%s\" --window-size=%d,%d", url, w, h);
    system(cmd);
#elif defined(__APPLE__)
    snprintf(cmd, sizeof(cmd), "open -na \"Google Chrome\" --args --app=\"%s\" --window-size=%d,%d || open \"%s\"", url, w, h, url);
    system(cmd);
#else
    snprintf(cmd, sizeof(cmd), "(google-chrome --app=\"%s\" --window-size=%d,%d || chromium --app=\"%s\" || xdg-open \"%s\") >/dev/null 2>&1", url, w, h, url, url);
    system(cmd);
#endif
}

/* ------------------------------------------------------------------------- */
/* Cross-Platform Daya Lexer & Interpreter                                   */
/* ------------------------------------------------------------------------- */

enum {
    T_EOF = 0, T_NUM, T_STR, T_VAR, T_OP, T_NL,
    T_PIN, T_IF, T_ELIF, T_ELSE, T_END, T_WHILE, T_BREAK, T_CONT,
    T_MOD, T_RET, T_IMPORT, T_TRUE, T_FALSE, T_AND, T_OR, T_NOT,
    T_INPUT, T_LEN, T_RAND, T_SLEEP, T_FREAD, T_FWRITE, T_SYS, T_SPAWN,
    T_SRV_HTML, T_SRV_TEXT, T_SRV_JSON, T_SRV_DIR, T_SRV_STATS,
    T_SRV_LISTEN, T_SRV_LISTEN_BG, T_SRV_PUBLIC, T_SRV_PUBLIC_BG, T_GUI_WEB,
    T_ARR_SET, T_ARR_GET, T_MSQRT, T_MPOW, T_MFACT,
    T_TUI_RGB, T_TUI_RESET, T_TUI_HDR, T_TUI_CARD, T_ANIM_SPIN, T_ANIM_BAR
};

typedef struct { int kind; int line; int64_t num; char *str; } tok_t;
typedef struct { char name[64]; int is_str; int64_t num; char *str; } var_t;
typedef struct { int var_id; int pcnt; int params[8]; int body_idx; } func_t;

static tok_t g_toks[16384];
static int g_ntok = 0;
static var_t g_vars[512];
static int g_nvar = 0;
static func_t g_funcs[128];
static int g_nfunc = 0;
static int64_t g_arr[4096];
static int g_flow = 0; /* 1=break, 2=cont, 3=ret */
static int g_last_str = 0;
static int64_t g_ret_num = 0;
static char *g_ret_str = NULL;
static int g_ret_is_str = 0;

static int intern_var(const char *s) {
    for (int i = 0; i < g_nvar; i++) if (strcmp(g_vars[i].name, s) == 0) return i;
    if (g_nvar >= 512) return 0;
    snprintf(g_vars[g_nvar].name, 64, "%s", s);
    return g_nvar++;
}

static int kw_kind(const char *w) {
    struct { const char *k; int t; } tbl[] = {
        {"pin", T_PIN}, {"print", T_PIN}, {"if", T_IF}, {"elif", T_ELIF}, {"else", T_ELSE},
        {"end", T_END}, {"while", T_WHILE}, {"break", T_BREAK}, {"cont", T_CONT},
        {"mod", T_MOD}, {"def", T_MOD}, {"ret", T_RET}, {"return", T_RET},
        {"import", T_IMPORT}, {"true", T_TRUE}, {"false", T_FALSE},
        {"and", T_AND}, {"or", T_OR}, {"not", T_NOT}, {"input", T_INPUT},
        {"len", T_LEN}, {"rand", T_RAND}, {"sleep", T_SLEEP},
        {"file_read", T_FREAD}, {"file_write", T_FWRITE}, {"sys", T_SYS}, {"spawn", T_SPAWN},
        {"srv_html", T_SRV_HTML}, {"srv_text", T_SRV_TEXT}, {"srv_json", T_SRV_JSON},
        {"srv_dir", T_SRV_DIR}, {"srv_stats", T_SRV_STATS},
        {"srv_listen", T_SRV_LISTEN}, {"srv_listen_bg", T_SRV_LISTEN_BG},
        {"srv_public", T_SRV_PUBLIC}, {"srv_public_bg", T_SRV_PUBLIC_BG},
        {"gui_web", T_GUI_WEB}, {"arr_set", T_ARR_SET}, {"arr_get", T_ARR_GET},
        {"m_sqrt", T_MSQRT}, {"m_pow", T_MPOW}, {"m_fact", T_MFACT},
        {"tui_rgb", T_TUI_RGB}, {"tui_reset", T_TUI_RESET}, {"tui_header", T_TUI_HDR},
        {"tui_card", T_TUI_CARD}, {"anim_spin", T_ANIM_SPIN}, {"anim_bar", T_ANIM_BAR},
        {NULL, 0}
    };
    for (int i = 0; tbl[i].k; i++) if (strcmp(w, tbl[i].k) == 0) return tbl[i].t;
    return -1;
}

static int lex_source(const char *src) {
    int start_idx = g_ntok;
    int line = 1;
    const char *p = src;
    while (*p && g_ntok < 16380) {
        if (*p == ' ' || *p == '\t' || *p == '\r') { p++; continue; }
        if (*p == ';' || *p == '#') { while (*p && *p != '\n') p++; continue; }
        if (*p == '\n') { g_toks[g_ntok++] = (tok_t){T_NL, line++, 0, NULL}; p++; continue; }
        if (*p == '"') {
            p++;
            char buf[8192]; int bi = 0;
            while (*p && *p != '"' && bi < 8190) {
                if (*p == '\\' && *(p + 1)) {
                    p++;
                    if (*p == 'n') buf[bi++] = '\n';
                    else if (*p == 'r') buf[bi++] = '\r';
                    else if (*p == 't') buf[bi++] = '\t';
                    else buf[bi++] = *p;
                    p++;
                } else buf[bi++] = *p++;
            }
            buf[bi] = '\0';
            if (*p == '"') p++;
            g_toks[g_ntok++] = (tok_t){T_STR, line, 0, strdup(buf)};
            continue;
        }
        if (isdigit((unsigned char)*p)) {
            int64_t v = 0;
            while (isdigit((unsigned char)*p)) { v = v * 10 + (*p - '0'); p++; }
            g_toks[g_ntok++] = (tok_t){T_NUM, line, v, NULL};
            continue;
        }
        if (isalpha((unsigned char)*p) || *p == '_') {
            char w[64]; int wi = 0;
            while ((isalnum((unsigned char)*p) || *p == '_') && wi < 63) w[wi++] = *p++;
            w[wi] = '\0';
            int kw = kw_kind(w);
            if (kw >= 0) g_toks[g_ntok++] = (tok_t){kw, line, 0, NULL};
            else g_toks[g_ntok++] = (tok_t){T_VAR, line, intern_var(w), NULL};
            continue;
        }
        if ((p[0] == '=' && p[1] == '=') || (p[0] == '!' && p[1] == '=') ||
            (p[0] == '<' && p[1] == '=') || (p[0] == '>' && p[1] == '=')) {
            int op = (p[0] == '=') ? 101 : (p[0] == '!') ? 102 : (p[0] == '<') ? 103 : 104;
            g_toks[g_ntok++] = (tok_t){T_OP, line, op, NULL};
            p += 2; continue;
        }
        g_toks[g_ntok++] = (tok_t){T_OP, line, (unsigned char)*p, NULL};
        p++;
    }
    g_toks[g_ntok++] = (tok_t){T_EOF, line, 0, NULL};
    return start_idx;
}

static int64_t eval_expr(int *pos, char **out_str);
static void run_block(int *pos);
static int resolve_import_posix(const char *name, char *out, size_t cap);

static int64_t eval_unary(int *pos, char **out_str);

static int64_t eval_primary(int *pos, char **out_str) {
    tok_t *t = &g_toks[*pos];
    if (t->kind == T_NUM) { g_last_str = 0; (*pos)++; return t->num; }
    if (t->kind == T_TRUE) { g_last_str = 0; (*pos)++; return 1; }
    if (t->kind == T_FALSE) { g_last_str = 0; (*pos)++; return 0; }
    if (t->kind == T_STR) { g_last_str = 1; *out_str = t->str; (*pos)++; return 0; }
    if (t->kind == T_ARR_GET) {
        (*pos)++; char *d = NULL; int64_t idx = eval_unary(pos, &d);
        g_last_str = 0; return g_arr[idx & 4095];
    }
    if (t->kind == T_LEN) {
        (*pos)++; char *s = NULL; eval_unary(pos, &s);
        g_last_str = 0; return s ? (int64_t)strlen(s) : 0;
    }
    if (t->kind == T_RAND) {
        (*pos)++; char *d = NULL; int64_t mx = eval_unary(pos, &d);
        g_last_str = 0; return (mx > 0) ? (rand() % mx) : 0;
    }
    if (t->kind == T_MSQRT) {
        (*pos)++; char *d = NULL; int64_t v = eval_unary(pos, &d);
        g_last_str = 0; return (v > 0) ? (int64_t)llround(sqrt((double)v)) : 0;
    }
    if (t->kind == T_MFACT) {
        (*pos)++; char *d = NULL; int64_t n = eval_unary(pos, &d);
        int64_t r = 1; for (int64_t i = 2; i <= n && i <= 20; i++) r *= i;
        g_last_str = 0; return r;
    }
    if (t->kind == T_FREAD) {
        (*pos)++; char *p = NULL; eval_unary(pos, &p);
        FILE *fp = p ? fopen(p, "rb") : NULL;
        if (!fp) { g_last_str = 1; *out_str = strdup(""); return 0; }
        fseek(fp, 0, SEEK_END); long sz = ftell(fp); fseek(fp, 0, SEEK_SET);
        char *b = (char *)malloc((size_t)sz + 1);
        size_t rd = fread(b, 1, (size_t)sz, fp); b[rd] = '\0'; fclose(fp);
        g_last_str = 1; *out_str = b; return 0;
    }
    if (t->kind == T_VAR) {
        int vid = (int)t->num;
        if (g_toks[*pos + 1].kind == T_OP && g_toks[*pos + 1].num == '(') {
            for (int f = 0; f < g_nfunc; f++) {
                if (g_funcs[f].var_id == vid) {
                    *pos += 2;
                    int64_t av[8] = {0}; char *as[8] = {0}; int ais[8] = {0}; int ac = 0;
                    while (!(g_toks[*pos].kind == T_OP && g_toks[*pos].num == ')') && g_toks[*pos].kind != T_EOF) {
                        if (g_toks[*pos].kind == T_OP && g_toks[*pos].num == ',') { (*pos)++; continue; }
                        av[ac] = eval_expr(pos, &as[ac]);
                        ais[ac] = g_last_str;
                        ac++;
                    }
                    if (g_toks[*pos].kind == T_OP && g_toks[*pos].num == ')') (*pos)++;
                    var_t saved[8];
                    for (int p = 0; p < g_funcs[f].pcnt; p++) {
                        int pid = g_funcs[f].params[p];
                        saved[p] = g_vars[pid];
                        g_vars[pid].num = (p < ac) ? av[p] : 0;
                        g_vars[pid].str = (p < ac) ? as[p] : NULL;
                        g_vars[pid].is_str = (p < ac) ? ais[p] : 0;
                    }
                    int ret_pos = *pos;
                    int body = g_funcs[f].body_idx;
                    g_flow = 0; g_ret_num = 0; g_ret_is_str = 0;
                    run_block(&body);
                    g_flow = 0;
                    for (int p = 0; p < g_funcs[f].pcnt; p++) g_vars[g_funcs[f].params[p]] = saved[p];
                    *pos = ret_pos;
                    g_last_str = g_ret_is_str;
                    *out_str = g_ret_str;
                    return g_ret_num;
                }
            }
        }
        (*pos)++;
        g_last_str = g_vars[vid].is_str;
        *out_str = g_vars[vid].str;
        return g_vars[vid].num;
    }
    if (t->kind == T_OP && t->num == '(') {
        (*pos)++;
        int64_t v = eval_expr(pos, out_str);
        if (g_toks[*pos].kind == T_OP && g_toks[*pos].num == ')') (*pos)++;
        return v;
    }
    printf("Daya Error on line %d: Invalid expression.\n", t->line);
    exit(1);
}

static int64_t eval_unary(int *pos, char **out_str) {
    if (g_toks[*pos].kind == T_NOT) { (*pos)++; int64_t v = eval_unary(pos, out_str); g_last_str = 0; return !v; }
    if (g_toks[*pos].kind == T_OP && g_toks[*pos].num == '-') { (*pos)++; return -eval_unary(pos, out_str); }
    return eval_primary(pos, out_str);
}

static int64_t eval_mul(int *pos, char **out_str) {
    int64_t v = eval_unary(pos, out_str);
    while (g_toks[*pos].kind == T_OP && (g_toks[*pos].num == '*' || g_toks[*pos].num == '/' || g_toks[*pos].num == '%')) {
        int op = (int)g_toks[*pos].num; (*pos)++;
        char *rs = NULL; int64_t r = eval_unary(pos, &rs);
        if (op == '*') v *= r;
        else if (op == '/') v = r ? (v / r) : 0;
        else v = r ? (v % r) : 0;
        g_last_str = 0;
    }
    return v;
}

static int64_t eval_add(int *pos, char **out_str) {
    char *ls = NULL;
    int64_t lv = eval_mul(pos, &ls);
    int l_is_s = g_last_str;
    while (g_toks[*pos].kind == T_OP && (g_toks[*pos].num == '+' || g_toks[*pos].num == '-')) {
        int op = (int)g_toks[*pos].num; (*pos)++;
        char *rs = NULL; int64_t rv = eval_mul(pos, &rs);
        int r_is_s = g_last_str;
        if (op == '+' && (l_is_s || r_is_s)) {
            char b1[64], b2[64];
            if (!l_is_s) { snprintf(b1, sizeof(b1), "%lld", (long long)lv); ls = b1; }
            if (!r_is_s) { snprintf(b2, sizeof(b2), "%lld", (long long)rv); rs = b2; }
            size_t n1 = ls ? strlen(ls) : 0, n2 = rs ? strlen(rs) : 0;
            char *cat = (char *)malloc(n1 + n2 + 1);
            if (ls) memcpy(cat, ls, n1);
            if (rs) memcpy(cat + n1, rs, n2);
            cat[n1 + n2] = '\0';
            ls = cat; l_is_s = 1;
        } else {
            lv = (op == '+') ? (lv + rv) : (lv - rv);
            l_is_s = 0;
        }
    }
    g_last_str = l_is_s;
    *out_str = ls;
    return lv;
}

static int64_t eval_cmp(int *pos, char **out_str) {
    char *ls = NULL; int64_t lv = eval_add(pos, &ls); int l_is_s = g_last_str;
    if (g_toks[*pos].kind == T_OP && (g_toks[*pos].num == 101 || g_toks[*pos].num == 102 ||
        g_toks[*pos].num == 103 || g_toks[*pos].num == 104 || g_toks[*pos].num == '<' || g_toks[*pos].num == '>')) {
        int op = (int)g_toks[*pos].num; (*pos)++;
        char *rs = NULL; int64_t rv = eval_add(pos, &rs); int r_is_s = g_last_str;
        g_last_str = 0;
        if (l_is_s && r_is_s) {
            int c = strcmp(ls ? ls : "", rs ? rs : "");
            return (op == 101) ? (c == 0) : (op == 102) ? (c != 0) : (op == '<') ? (c < 0) : (op == '>') ? (c > 0) : (op == 103) ? (c <= 0) : (c >= 0);
        }
        return (op == 101) ? (lv == rv) : (op == 102) ? (lv != rv) : (op == '<') ? (lv < rv) : (op == '>') ? (lv > rv) : (op == 103) ? (lv <= rv) : (lv >= rv);
    }
    g_last_str = l_is_s; *out_str = ls; return lv;
}

static int64_t eval_and(int *pos, char **out_str) {
    int64_t v = eval_cmp(pos, out_str);
    while (g_toks[*pos].kind == T_AND) { (*pos)++; char *d = NULL; int64_t r = eval_cmp(pos, &d); v = (v && r); g_last_str = 0; }
    return v;
}

static int64_t eval_expr(int *pos, char **out_str) {
    int64_t v = eval_and(pos, out_str);
    while (g_toks[*pos].kind == T_OR) { (*pos)++; char *d = NULL; int64_t r = eval_and(pos, &d); v = (v || r); g_last_str = 0; }
    return v;
}

static void skip_eol(int *pos) {
    while (g_toks[*pos].kind != T_EOF && g_toks[*pos].kind != T_NL) (*pos)++;
    if (g_toks[*pos].kind == T_NL) (*pos)++;
}

static void skip_to_alt_or_end(int *pos) {
    int depth = 0;
    while (g_toks[*pos].kind != T_EOF) {
        int k = g_toks[*pos].kind;
        if (k == T_IF || k == T_WHILE || (k == T_MOD && g_toks[*pos + 1].kind == T_VAR)) depth++;
        else if (k == T_END) { if (depth == 0) return; depth--; }
        else if (depth == 0 && (k == T_ELIF || k == T_ELSE)) return;
        (*pos)++;
    }
}

static void skip_past_end(int *pos) {
    int depth = 0;
    while (g_toks[*pos].kind != T_EOF) {
        int k = g_toks[*pos].kind;
        if (k == T_IF || k == T_WHILE || (k == T_MOD && g_toks[*pos + 1].kind == T_VAR)) depth++;
        else if (k == T_END) { if (depth == 0) { (*pos)++; return; } depth--; }
        (*pos)++;
    }
}

static int run_file(const char *path);

static void run_block(int *pos) {
    while (g_flow == 0) {
        int k = g_toks[*pos].kind;
        if (k == T_EOF || k == T_END || k == T_ELIF || k == T_ELSE) break;
        if (k == T_NL) { (*pos)++; continue; }

        if (k == T_PIN) {
            (*pos)++; char *s = NULL; int64_t v = eval_expr(pos, &s);
            if (g_last_str) printf("%s\n", s ? s : "");
            else printf("%lld\n", (long long)v);
        } else if (k == T_BREAK) { (*pos)++; g_flow = 1; break; }
        else if (k == T_CONT)  { (*pos)++; g_flow = 2; break; }
        else if (k == T_RET) {
            (*pos)++;
            if (g_toks[*pos].kind != T_NL && g_toks[*pos].kind != T_EOF && g_toks[*pos].kind != T_END) {
                g_ret_num = eval_expr(pos, &g_ret_str);
                g_ret_is_str = g_last_str;
            }
            g_flow = 3; break;
        } else if (k == T_IMPORT) {
            (*pos)++;
            const char *name = (g_toks[*pos].kind == T_STR) ? g_toks[*pos].str : g_vars[g_toks[*pos].num].name;
            (*pos)++;
            char resolved[1024] = {0};
            if (resolve_import_posix(name, resolved, sizeof(resolved)) == 0) {
                run_file(resolved);
            } else {
                fprintf(stderr, "Daya Error: Failed to import '%s'.\n", name ? name : "");
            }
        } else if (k == T_MOD) {
            (*pos)++;
            if (g_toks[*pos].kind == T_VAR) {
                func_t *fn = &g_funcs[g_nfunc++];
                fn->var_id = (int)g_toks[*pos].num; fn->pcnt = 0; (*pos)++;
                if (g_toks[*pos].kind == T_OP && g_toks[*pos].num == '(') {
                    (*pos)++;
                    while (!(g_toks[*pos].kind == T_OP && g_toks[*pos].num == ')') && g_toks[*pos].kind != T_EOF) {
                        if (g_toks[*pos].kind == T_VAR) fn->params[fn->pcnt++] = (int)g_toks[*pos].num;
                        (*pos)++;
                    }
                    if (g_toks[*pos].kind == T_OP && g_toks[*pos].num == ')') (*pos)++;
                }
                skip_eol(pos);
                fn->body_idx = *pos;
                skip_past_end(pos);
            } else if (g_toks[*pos].kind == T_STR) {
                run_file(g_toks[*pos].str); (*pos)++;
            }
        } else if (k == T_IF) {
            (*pos)++; char *d = NULL; int64_t cond = eval_expr(pos, &d); skip_eol(pos);
            while (!cond) {
                skip_to_alt_or_end(pos);
                if (g_toks[*pos].kind == T_ELIF) { (*pos)++; cond = eval_expr(pos, &d); skip_eol(pos); }
                else if (g_toks[*pos].kind == T_ELSE) { (*pos)++; skip_eol(pos); cond = 1; }
                else break;
            }
            if (cond) {
                run_block(pos);
                if (g_flow == 0) {
                    while (g_toks[*pos].kind == T_ELIF || g_toks[*pos].kind == T_ELSE) { (*pos)++; skip_to_alt_or_end(pos); }
                    if (g_toks[*pos].kind == T_END) (*pos)++;
                }
            } else if (g_toks[*pos].kind == T_END) (*pos)++;
        } else if (k == T_WHILE) {
            (*pos)++; int cond_pos = *pos;
            while (1) {
                *pos = cond_pos; char *d = NULL; int64_t c = eval_expr(pos, &d); skip_eol(pos);
                if (!c) break;
                g_flow = 0; run_block(pos);
                if (g_flow == 1) break;
                g_flow = 0;
            }
            g_flow = 0; *pos = cond_pos; skip_past_end(pos);
        } else if (k == T_FWRITE) {
            (*pos)++; char *p = NULL, *txt = NULL; eval_expr(pos, &p); int64_t nv = eval_expr(pos, &txt);
            FILE *fp = p ? fopen(p, "wb") : NULL;
            if (fp) { if (g_last_str && txt) fwrite(txt, 1, strlen(txt), fp); else fprintf(fp, "%lld", (long long)nv); fclose(fp); }
        } else if (k == T_SYS) {
            (*pos)++; char *c = NULL; eval_expr(pos, &c); if (c) system(c);
        } else if (k == T_SLEEP) {
            (*pos)++; char *d = NULL; DS_SLEEP_MS(eval_expr(pos, &d));
        } else if (k == T_ARR_SET) {
            (*pos)++; char *d = NULL; int64_t idx = eval_expr(pos, &d); int64_t val = eval_expr(pos, &d);
            g_arr[idx & 4095] = val;
        } else if (k == T_SRV_HTML || k == T_SRV_TEXT || k == T_SRV_JSON) {
            (*pos)++; char *p = NULL, *b = NULL; eval_expr(pos, &p); eval_expr(pos, &b);
            px_route_t *r = &g_srv.routes[g_srv.route_count++];
            r->kind = 0; snprintf(r->method, 16, "GET"); snprintf(r->path, 256, "%s", p ? p : "/");
            snprintf(r->content_type, 128, "%s", k == T_SRV_HTML ? "text/html" : k == T_SRV_JSON ? "application/json" : "text/plain");
            r->body = strdup(b ? b : ""); r->body_len = strlen(r->body);
        } else if (k == T_SRV_STATS) {
            (*pos)++; char *p = NULL; eval_expr(pos, &p);
            px_route_t *r = &g_srv.routes[g_srv.route_count++];
            r->kind = 1; snprintf(r->method, 16, "GET"); snprintf(r->path, 256, "%s", p ? p : "/api/stats");
        } else if (k == T_SRV_DIR) {
            (*pos)++; char *p = NULL, *d = NULL; eval_expr(pos, &p); eval_expr(pos, &d);
            snprintf(g_srv.dirs[g_srv.dir_count].prefix, 256, "%s", p ? p : "/");
            snprintf(g_srv.dirs[g_srv.dir_count].dir, 512, "%s", d ? d : ".");
            g_srv.dir_count++;
        } else if (k == T_SRV_LISTEN || k == T_SRV_LISTEN_BG || k == T_SRV_PUBLIC || k == T_SRV_PUBLIC_BG) {
            (*pos)++; char *d = NULL; uint16_t pt = (uint16_t)eval_expr(pos, &d);
            int bg = (k == T_SRV_LISTEN_BG || k == T_SRV_PUBLIC_BG);
            const char *h = (k == T_SRV_PUBLIC || k == T_SRV_PUBLIC_BG) ? "0.0.0.0" : "127.0.0.1";
            px_listen(h, pt, !bg);
        } else if (k == T_GUI_WEB) {
            (*pos)++; char *t = NULL, *u = NULL, *d = NULL; eval_expr(pos, &t); eval_expr(pos, &u);
            int w = (int)eval_expr(pos, &d); int h = (int)eval_expr(pos, &d);
            px_open_webview(u ? u : "http://127.0.0.1:8080", w, h);
        } else if (k == T_TUI_RGB) {
            (*pos)++; char *d = NULL;
            int r = (int)eval_expr(pos, &d), g = (int)eval_expr(pos, &d), b = (int)eval_expr(pos, &d);
            printf("\x1b[38;2;%d;%d;%dm", r & 255, g & 255, b & 255);
        } else if (k == T_TUI_RESET) {
            (*pos)++; printf("\x1b[0m");
        } else if (k == T_TUI_HDR || k == T_TUI_CARD) {
            (*pos)++; char *t = NULL, *s = NULL, *d = NULL; eval_expr(pos, &t); eval_expr(pos, &s);
            int r = (int)eval_expr(pos, &d), g = (int)eval_expr(pos, &d), b = (int)eval_expr(pos, &d);
            printf("\x1b[38;2;%d;%d;%dm[%s]\x1b[0m %s\n", r & 255, g & 255, b & 255, t ? t : "", s ? s : "");
        } else if (k == T_VAR) {
            if (g_toks[*pos + 1].kind == T_OP && g_toks[*pos + 1].num == '(') {
                char *d = NULL; eval_primary(pos, &d);
            } else {
                int vid = (int)g_toks[*pos].num; (*pos)++;
                if (g_toks[*pos].kind == T_OP && g_toks[*pos].num == '=') {
                    (*pos)++; char *s = NULL; int64_t v = eval_expr(pos, &s);
                    g_vars[vid].num = v; g_vars[vid].str = s; g_vars[vid].is_str = g_last_str;
                }
            }
        } else {
            (*pos)++;
        }
    }
}

static char g_script_dir[1024] = {0};

static void extract_dir(const char *path, char *out, size_t cap) {
    if (!path || !*path || cap == 0) { if (cap) out[0] = '\0'; return; }
    snprintf(out, cap, "%s", path);
    char *s1 = strrchr(out, '/');
    char *s2 = strrchr(out, '\\');
    char *sep = (s1 && s2) ? (s1 > s2 ? s1 : s2) : (s1 ? s1 : s2);
    if (sep) *sep = '\0';
    else out[0] = '\0';
}

static int resolve_import_posix(const char *name, char *out, size_t cap) {
    if (!name || !*name || !out || cap == 0) return -1;
    char self[1024] = {0}, exe_dir[1024] = {0};
    get_self_exe(self, sizeof(self));
    extract_dir(self, exe_dir, sizeof(exe_dir));

    const char *bases[4] = {
        "",
        g_script_dir,
        exe_dir,
#ifdef _WIN32
        ""
#else
        "/usr/local/share/daya"
#endif
    };
    for (int b = 0; b < 4; b++) {
        if (b > 0 && !bases[b][0]) continue;
        char prefix[1030];
        if (bases[b][0]) snprintf(prefix, sizeof(prefix), "%s/", bases[b]);
        else prefix[0] = '\0';

        char cands[11][1280];
        snprintf(cands[0], 1280, "%spackage/pack/%s/main.dya", prefix, name);
        snprintf(cands[1], 1280, "%spackage/pack/%s/index.dya", prefix, name);
        snprintf(cands[2], 1280, "%spackage/pack/%s/%s.dya", prefix, name, name);
        snprintf(cands[3], 1280, "%spackage/pack/%s.dya", prefix, name);
        snprintf(cands[4], 1280, "%spackage/pack/%s", prefix, name);
        snprintf(cands[5], 1280, "%spackage/pak/%s/main.dya", prefix, name);
        snprintf(cands[6], 1280, "%spackage/pak/%s/index.dya", prefix, name);
        snprintf(cands[7], 1280, "%spackage/pak/%s/%s.dya", prefix, name, name);
        snprintf(cands[8], 1280, "%spackage/pak/%s.dya", prefix, name);
        snprintf(cands[9], 1280, "%s%s.dya", prefix, name);
        snprintf(cands[10], 1280, "%s%s", prefix, name);
        for (int i = 0; i < 11; i++) {
            if (file_exists(cands[i])) {
                snprintf(out, cap, "%s", cands[i]);
                return 0;
            }
        }
    }
    return -1;
}

static int run_file(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    char prev_dir[1024];
    snprintf(prev_dir, sizeof(prev_dir), "%s", g_script_dir);
    extract_dir(path, g_script_dir, sizeof(g_script_dir));
    fseek(fp, 0, SEEK_END); long sz = ftell(fp); fseek(fp, 0, SEEK_SET);
    char *buf = (char *)malloc((size_t)sz + 1);
    size_t rd = fread(buf, 1, (size_t)sz, fp); buf[rd] = '\0'; fclose(fp);
    int pos = lex_source(buf);
    free(buf);
    run_block(&pos);
    snprintf(g_script_dir, sizeof(g_script_dir), "%s", prev_dir);
    return 0;
}

static int build_portable(const char *dya_path, const char *out_path, const char *mode) {
    char self[1024] = {0};
    get_self_exe(self, sizeof(self));
    if (!self[0]) return -1;

    FILE *fs = fopen(self, "rb"), *fd = fopen(dya_path, "rb"), *fo = fopen(out_path, "wb");
    if (!fs || !fd || !fo) { if (fs) fclose(fs); if (fd) fclose(fd); if (fo) fclose(fo); return -2; }

    char buf[16384]; size_t n;
    while ((n = fread(buf, 1, sizeof(buf), fs)) > 0) fwrite(buf, 1, n, fo);
    fclose(fs);

    fseek(fd, 0, SEEK_END); uint64_t dsz = (uint64_t)ftell(fd); fseek(fd, 0, SEEK_SET);
    while ((n = fread(buf, 1, sizeof(buf), fd)) > 0) fwrite(buf, 1, n, fo);
    fclose(fd);

    fwrite(&dsz, sizeof(uint64_t), 1, fo);
    fwrite("DAYAEXEC", 1, 8, fo);
    fclose(fo);
#ifndef _WIN32
    chmod(out_path, 0755);
#endif
    printf("[build:%s] Built standalone %s (%s mode, %llu bytes embedded)\n",
           DAYA_OS_NAME, out_path, mode ? mode : "terminal", (unsigned long long)dsz);
    return 0;
}

static int try_embedded(void) {
    char self[1024] = {0};
    get_self_exe(self, sizeof(self));
    FILE *fp = self[0] ? fopen(self, "rb") : NULL;
    if (!fp) return 0;
    if (fseek(fp, -16, SEEK_END) != 0) { fclose(fp); return 0; }
    uint64_t sz = 0; char magic[9] = {0};
    fread(&sz, sizeof(uint64_t), 1, fp);
    fread(magic, 1, 8, fp);
    if (strcmp(magic, "DAYAEXEC") != 0 || sz == 0 || sz > 1048576) { fclose(fp); return 0; }
    fseek(fp, -(long)(sz + 16), SEEK_END);
    char *buf = (char *)malloc((size_t)sz + 1);
    fread(buf, 1, (size_t)sz, fp); buf[sz] = '\0'; fclose(fp);
    int pos = lex_source(buf); free(buf);
    run_block(&pos);
    return 1;
}

int main(int argc, char **argv) {
    enable_ansi();
    srand((unsigned int)time(NULL));
    if (try_embedded()) return 0;

    if (argc < 2 || strcmp(argv[1], "help") == 0) {
        printf("Daya Portable (%s) v2.2\nUsage:\n  daya <file.dya>\n  daya -v\n  daya build <file.dya> <out> [terminal|gui|web]\n", DAYA_OS_NAME);
        return 0;
    }
    if (strcmp(argv[1], "-v") == 0) {
        printf("Daya Portable v2.2 (%s)\n", DAYA_OS_NAME);
        return 0;
    }
    if (strcmp(argv[1], "build") == 0 && argc >= 4) {
        return build_portable(argv[2], argv[3], argc >= 5 ? argv[4] : "terminal");
    }
    if (strcmp(argv[1], "install") == 0 && argc >= 3) {
        ensure_dir_tree("package/pack");
        char cmd[1024];
        snprintf(cmd, sizeof(cmd), "curl -L -o package/pack/_dl.tmp \"%s\"", argv[2]);
        return system(cmd);
    }
    return run_file(argv[1]);
}
