#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#include <mmsystem.h>
#include <shlobj.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <conio.h>
#include <sqlite3.h>

#define DAYA_SERVER_EXPORTS
#include "../include/daya_server.h"

#define DS_VERSION_STR      "1.1.0"
#define DS_RECV_BUF_SIZE    65536
#define DS_INLINE_SEND_SIZE 65536
#define DS_MAX_HEADERS      64
#define DS_MAX_ROUTES       256
#define DS_MAX_STATIC_DIRS  32
#define DS_MAX_PROXIES      32
#define DS_MAX_CHILDREN     32
#define DS_SHUTDOWN_KEY     ((ULONG_PTR)0xDEAD10C9ULL)

typedef enum {
    CONN_RECV = 1,
    CONN_SEND = 2
} ds_conn_state_t;

typedef struct ds_header {
    const char *name;
    const char *value;
} ds_header_t;

struct ds_req {
    const char *method;
    const char *path;
    const char *query;
    const char *body;
    size_t body_len;
    ds_header_t headers[DS_MAX_HEADERS];
    int header_count;
    int keep_alive;
};

struct ds_res {
    int status_code;
    char content_type[128];
    char extra_headers[2048];
    size_t extra_headers_len;
    const char *body;
    size_t body_len;
    char *owned_body;
    int sent;
};

typedef struct ds_route_entry {
    int is_static;
    int kind; /* 0 = normal/static, 1 = stats, 2 = db_query, 3 = db_exec, 4 = network */
    char method[16];
    char path[256];
    ds_handler_fn handler;
    void *user_data;
    char *sql;
    /* Prebuilt HTTP responses for zero-copy static routes */
    char *prebuilt_ka;
    size_t prebuilt_ka_len;
    char *prebuilt_close;
    size_t prebuilt_close_len;
} ds_route_entry_t;

typedef struct ds_static_dir {
    char url_prefix[256];
    size_t prefix_len;
    char local_dir[MAX_PATH];
} ds_static_dir_t;

typedef struct ds_proxy_entry {
    char url_prefix[256];
    size_t prefix_len;
    char target_host[128];
    uint16_t target_port;
} ds_proxy_entry_t;

struct ds_server {
    SOCKET listen_sock;
    uint16_t listen_port;
    HANDLE iocp;
    HANDLE accept_thread;
    HANDLE *worker_threads;
    int worker_count;
    volatile LONG running;

    ds_route_entry_t routes[DS_MAX_ROUTES];
    int route_count;

    ds_static_dir_t static_dirs[DS_MAX_STATIC_DIRS];
    int static_dir_count;

    ds_proxy_entry_t proxies[DS_MAX_PROXIES];
    int proxy_count;

    sqlite3 *db;
    CRITICAL_SECTION db_lock;

    HANDLE child_procs[DS_MAX_CHILDREN];
    int child_count;

    ds_handler_fn fallback;
    void *fallback_user_data;

    CRITICAL_SECTION lock;

    volatile LONGLONG total_requests;
    volatile LONGLONG active_connections;
    volatile LONGLONG total_connections;
    volatile LONGLONG bytes_received;
    volatile LONGLONG bytes_sent;
};

typedef struct ds_conn {
    OVERLAPPED ov;
    SOCKET sock;
    ds_server_t *srv;
    ds_conn_state_t state;
    WSABUF wsabuf;

    char recv_buf[DS_RECV_BUF_SIZE];
    size_t recv_len;

    char inline_send[DS_INLINE_SEND_SIZE];
    char *send_heap;
    const char *send_ptr;
    size_t send_len;
    size_t send_pos;

    int keep_alive;
} ds_conn_t;

/* ------------------------------------------------------------------------- */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------- */

static int ds_stricmp_ascii(const char *a, const char *b) {
    while (*a && *b) {
        unsigned char ca = (unsigned char)*a;
        unsigned char cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return (int)ca - (int)cb;
        a++;
        b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

static const char *ds_status_text(int code) {
    switch (code) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 304: return "Not Modified";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 503: return "Service Unavailable";
        default:  return "OK";
    }
}

static const char *ds_mime_type(const char *path) {
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    if (ds_stricmp_ascii(dot, ".html") == 0 || ds_stricmp_ascii(dot, ".htm") == 0)
        return "text/html; charset=utf-8";
    if (ds_stricmp_ascii(dot, ".css") == 0)
        return "text/css; charset=utf-8";
    if (ds_stricmp_ascii(dot, ".js") == 0 || ds_stricmp_ascii(dot, ".mjs") == 0)
        return "application/javascript; charset=utf-8";
    if (ds_stricmp_ascii(dot, ".json") == 0)
        return "application/json; charset=utf-8";
    if (ds_stricmp_ascii(dot, ".txt") == 0)
        return "text/plain; charset=utf-8";
    if (ds_stricmp_ascii(dot, ".png") == 0)
        return "image/png";
    if (ds_stricmp_ascii(dot, ".jpg") == 0 || ds_stricmp_ascii(dot, ".jpeg") == 0)
        return "image/jpeg";
    if (ds_stricmp_ascii(dot, ".gif") == 0)
        return "image/gif";
    if (ds_stricmp_ascii(dot, ".svg") == 0)
        return "image/svg+xml";
    if (ds_stricmp_ascii(dot, ".ico") == 0)
        return "image/x-icon";
    if (ds_stricmp_ascii(dot, ".wasm") == 0)
        return "application/wasm";
    return "application/octet-stream";
}

static char *ds_build_raw_response(
    int status_code,
    const char *content_type,
    const char *extra_headers,
    size_t extra_headers_len,
    const char *body,
    size_t body_len,
    int keep_alive,
    char *inline_buf,
    size_t inline_cap,
    char **out_heap,
    size_t *out_total_len
) {
    const char *ct = (content_type && *content_type) ? content_type : "text/plain; charset=utf-8";
    const char *conn_hdr = keep_alive ? "keep-alive" : "close";
    char head[4096];
    int head_len = snprintf(
        head, sizeof(head),
        "HTTP/1.1 %d %s\r\n"
        "Server: DayaServer/%s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: %s\r\n",
        status_code, ds_status_text(status_code),
        DS_VERSION_STR,
        ct,
        body_len,
        conn_hdr
    );
    if (head_len < 0) head_len = 0;

    size_t total = (size_t)head_len + extra_headers_len + 2 + body_len;
    char *dst = NULL;
    *out_heap = NULL;

    if (inline_buf && total <= inline_cap) {
        dst = inline_buf;
    } else {
        dst = (char *)malloc(total);
        if (!dst) return NULL;
        *out_heap = dst;
    }

    size_t off = 0;
    memcpy(dst + off, head, (size_t)head_len);
    off += (size_t)head_len;

    if (extra_headers && extra_headers_len > 0) {
        memcpy(dst + off, extra_headers, extra_headers_len);
        off += extra_headers_len;
    }

    dst[off++] = '\r';
    dst[off++] = '\n';

    if (body && body_len > 0) {
        memcpy(dst + off, body, body_len);
        off += body_len;
    }

    *out_total_len = off;
    return dst;
}

/* ------------------------------------------------------------------------- */
/* Connection management                                                     */
/* ------------------------------------------------------------------------- */

static void ds_conn_close(ds_conn_t *conn) {
    if (!conn) return;
    if (conn->sock != INVALID_SOCKET) {
        closesocket(conn->sock);
        conn->sock = INVALID_SOCKET;
    }
    if (conn->send_heap) {
        free(conn->send_heap);
        conn->send_heap = NULL;
    }
    if (conn->srv) {
        InterlockedDecrement64(&conn->srv->active_connections);
    }
    free(conn);
}

static int ds_conn_post_recv(ds_conn_t *conn) {
    DWORD flags = 0;
    DWORD recvd = 0;
    ZeroMemory(&conn->ov, sizeof(conn->ov));
    conn->state = CONN_RECV;
    conn->wsabuf.buf = conn->recv_buf + conn->recv_len;
    conn->wsabuf.len = (ULONG)(DS_RECV_BUF_SIZE - 1 - conn->recv_len);
    if (conn->wsabuf.len == 0) {
        return -1;
    }
    int rc = WSARecv(conn->sock, &conn->wsabuf, 1, &recvd, &flags, &conn->ov, NULL);
    if (rc == SOCKET_ERROR) {
        int err = WSAGetLastError();
        if (err != WSA_IO_PENDING) {
            return -1;
        }
    }
    return 0;
}

static int ds_conn_post_send(ds_conn_t *conn) {
    DWORD sent = 0;
    ZeroMemory(&conn->ov, sizeof(conn->ov));
    conn->state = CONN_SEND;
    conn->wsabuf.buf = (CHAR *)(conn->send_ptr + conn->send_pos);
    conn->wsabuf.len = (ULONG)(conn->send_len - conn->send_pos);
    int rc = WSASend(conn->sock, &conn->wsabuf, 1, &sent, 0, &conn->ov, NULL);
    if (rc == SOCKET_ERROR) {
        int err = WSAGetLastError();
        if (err != WSA_IO_PENDING) {
            return -1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Static file helper                                                        */
/* ------------------------------------------------------------------------- */

static int ds_try_serve_static_dir(ds_server_t *srv, ds_req_t *req, ds_res_t *res) {
    if (strcmp(req->method, "GET") != 0 && strcmp(req->method, "HEAD") != 0) {
        return 0;
    }

    for (int i = 0; i < srv->static_dir_count; i++) {
        ds_static_dir_t *sd = &srv->static_dirs[i];
        if (strncmp(req->path, sd->url_prefix, sd->prefix_len) != 0) {
            continue;
        }
        const char *rel = req->path + sd->prefix_len;
        if (*rel == '/') rel++;
        if (*rel == '\0') rel = "index.html";

        /* Prevent directory traversal */
        if (strstr(rel, "..") != NULL || strchr(rel, '\\') != NULL) {
            ds_res_text(res, 403, "Forbidden");
            return 1;
        }

        char full_path[MAX_PATH * 2];
        snprintf(full_path, sizeof(full_path), "%s/%s", sd->local_dir, rel);

        FILE *fp = fopen(full_path, "rb");
        if (!fp) continue;

        fseek(fp, 0, SEEK_END);
        long fsize = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        if (fsize < 0) {
            fclose(fp);
            continue;
        }

        char *buf = (char *)malloc((size_t)fsize + 1);
        if (!buf) {
            fclose(fp);
            ds_res_text(res, 500, "Out of memory");
            return 1;
        }

        size_t nread = fread(buf, 1, (size_t)fsize, fp);
        fclose(fp);

        res->status_code = 200;
        snprintf(res->content_type, sizeof(res->content_type), "%s", ds_mime_type(full_path));
        if (strcmp(req->method, "HEAD") == 0) {
            free(buf);
            res->body = "";
            res->body_len = 0;
        } else {
            res->owned_body = buf;
            res->body = buf;
            res->body_len = nread;
        }
        res->sent = 1;
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------------- */
/* SQLite JSON & Reverse Proxy Helpers                                       */
/* ------------------------------------------------------------------------- */

typedef struct ds_strbuf {
    char *data;
    size_t len;
    size_t cap;
} ds_strbuf_t;

static int ds_sb_append(ds_strbuf_t *sb, const char *s, size_t n) {
    if (sb->len + n + 1 > sb->cap) {
        size_t new_cap = sb->cap ? sb->cap * 2 : 4096;
        while (new_cap < sb->len + n + 1) new_cap *= 2;
        char *p = (char *)realloc(sb->data, new_cap);
        if (!p) return -1;
        sb->data = p;
        sb->cap = new_cap;
    }
    memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
    return 0;
}

static int ds_sb_append_json_str(ds_strbuf_t *sb, const char *s) {
    if (ds_sb_append(sb, "\"", 1) != 0) return -1;
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            unsigned char c = *p;
            if (c == '"')       { if (ds_sb_append(sb, "\\\"", 2) != 0) return -1; }
            else if (c == '\\') { if (ds_sb_append(sb, "\\\\", 2) != 0) return -1; }
            else if (c == '\n') { if (ds_sb_append(sb, "\\n", 2) != 0) return -1; }
            else if (c == '\r') { if (ds_sb_append(sb, "\\r", 2) != 0) return -1; }
            else if (c == '\t') { if (ds_sb_append(sb, "\\t", 2) != 0) return -1; }
            else if (c < 0x20)  {
                char u[8];
                snprintf(u, sizeof(u), "\\u%04x", c);
                if (ds_sb_append(sb, u, 6) != 0) return -1;
            } else {
                if (ds_sb_append(sb, (const char *)p, 1) != 0) return -1;
            }
        }
    }
    return ds_sb_append(sb, "\"", 1);
}

static void ds_handle_db_query(ds_server_t *srv, const char *sql, ds_res_t *res) {
    if (!srv->db || !sql) {
        ds_res_json(res, 500, "{\"error\":\"Database not opened\"}");
        return;
    }

    EnterCriticalSection(&srv->db_lock);
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(srv->db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        const char *err = sqlite3_errmsg(srv->db);
        ds_strbuf_t eb = {0};
        ds_sb_append(&eb, "{\"error\":", 9);
        ds_sb_append_json_str(&eb, err);
        ds_sb_append(&eb, "}", 1);
        LeaveCriticalSection(&srv->db_lock);
        ds_res_send(res, 500, "application/json; charset=utf-8", eb.data ? eb.data : "{}", eb.len);
        free(eb.data);
        return;
    }

    ds_strbuf_t sb = {0};
    ds_sb_append(&sb, "[", 1);
    int ncols = sqlite3_column_count(stmt);
    int row_idx = 0;

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        if (row_idx++ > 0) ds_sb_append(&sb, ",", 1);
        ds_sb_append(&sb, "{", 1);
        for (int c = 0; c < ncols; c++) {
            if (c > 0) ds_sb_append(&sb, ",", 1);
            const char *cname = sqlite3_column_name(stmt, c);
            ds_sb_append_json_str(&sb, cname ? cname : "col");
            ds_sb_append(&sb, ":", 1);
            int ctype = sqlite3_column_type(stmt, c);
            if (ctype == SQLITE_INTEGER) {
                char num[64];
                int n = snprintf(num, sizeof(num), "%lld", (long long)sqlite3_column_int64(stmt, c));
                ds_sb_append(&sb, num, (size_t)n);
            } else if (ctype == SQLITE_FLOAT) {
                char num[64];
                int n = snprintf(num, sizeof(num), "%g", sqlite3_column_double(stmt, c));
                ds_sb_append(&sb, num, (size_t)n);
            } else if (ctype == SQLITE_NULL) {
                ds_sb_append(&sb, "null", 4);
            } else {
                const char *txt = (const char *)sqlite3_column_text(stmt, c);
                ds_sb_append_json_str(&sb, txt ? txt : "");
            }
        }
        ds_sb_append(&sb, "}", 1);
    }
    ds_sb_append(&sb, "]", 1);
    sqlite3_finalize(stmt);
    LeaveCriticalSection(&srv->db_lock);

    ds_res_send(res, 200, "application/json; charset=utf-8", sb.data ? sb.data : "[]", sb.len);
    free(sb.data);
}

static void ds_handle_db_exec(ds_server_t *srv, const char *sql, const ds_req_t *req, ds_res_t *res) {
    if (!srv->db || !sql) {
        ds_res_json(res, 500, "{\"error\":\"Database not opened\"}");
        return;
    }

    EnterCriticalSection(&srv->db_lock);
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(srv->db, sql, -1, &stmt, NULL) != SQLITE_OK) {
        const char *err = sqlite3_errmsg(srv->db);
        ds_strbuf_t eb = {0};
        ds_sb_append(&eb, "{\"error\":", 9);
        ds_sb_append_json_str(&eb, err);
        ds_sb_append(&eb, "}", 1);
        LeaveCriticalSection(&srv->db_lock);
        ds_res_send(res, 500, "application/json; charset=utf-8", eb.data ? eb.data : "{}", eb.len);
        free(eb.data);
        return;
    }

    int param_count = sqlite3_bind_parameter_count(stmt);
    if (param_count > 0 && req->body && req->body_len > 0) {
        /* Bind string values extracted from simple JSON object/array or raw body */
        const char *p = req->body;
        const char *end = req->body + req->body_len;
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;

        if (p < end && (*p == '{' || *p == '[')) {
            int bind_idx = 1;
            int is_obj = (*p == '{');
            int expect_val = !is_obj;
            p++;
            while (p < end && bind_idx <= param_count) {
                if (*p == '"') {
                    p++;
                    const char *sstart = p;
                    while (p < end && !(*p == '"' && *(p - 1) != '\\')) p++;
                    size_t slen = (size_t)(p - sstart);
                    if (p < end) p++;
                    if (expect_val) {
                        sqlite3_bind_text(stmt, bind_idx++, sstart, (int)slen, SQLITE_TRANSIENT);
                        if (is_obj) expect_val = 0;
                    } else if (is_obj) {
                        while (p < end && *p != ':') p++;
                        if (p < end && *p == ':') {
                            p++;
                            expect_val = 1;
                        }
                    }
                } else {
                    if (is_obj && *p == ',') expect_val = 0;
                    p++;
                }
            }
        } else {
            sqlite3_bind_text(stmt, 1, req->body, (int)req->body_len, SQLITE_TRANSIENT);
        }
    }

    int rc = sqlite3_step(stmt);
    sqlite3_int64 last_id = sqlite3_last_insert_rowid(srv->db);
    int changes = sqlite3_changes(srv->db);
    const char *err = (rc != SQLITE_DONE && rc != SQLITE_ROW) ? sqlite3_errmsg(srv->db) : NULL;
    sqlite3_finalize(stmt);
    LeaveCriticalSection(&srv->db_lock);

    if (err) {
        ds_strbuf_t eb = {0};
        ds_sb_append(&eb, "{\"error\":", 9);
        ds_sb_append_json_str(&eb, err);
        ds_sb_append(&eb, "}", 1);
        ds_res_send(res, 500, "application/json; charset=utf-8", eb.data ? eb.data : "{}", eb.len);
        free(eb.data);
        return;
    }

    char okbuf[128];
    snprintf(okbuf, sizeof(okbuf), "{\"ok\":true,\"changes\":%d,\"last_id\":%lld}", changes, (long long)last_id);
    ds_res_json(res, 200, okbuf);
}

static int ds_try_proxy(ds_server_t *srv, const ds_req_t *req, ds_res_t *res) {
    for (int i = 0; i < srv->proxy_count; i++) {
        ds_proxy_entry_t *px = &srv->proxies[i];
        if (strncmp(req->path, px->url_prefix, px->prefix_len) != 0) continue;
        char next_ch = req->path[px->prefix_len];
        if (next_ch != '\0' && next_ch != '/') continue;

        const char *sub_path = req->path + px->prefix_len;
        if (*sub_path == '\0') sub_path = "/";

        SOCKET ups = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (ups == INVALID_SOCKET) {
            ds_res_json(res, 502, "{\"error\":\"Proxy socket creation failed\"}");
            return 1;
        }

        DWORD timeout_ms = 5000;
        setsockopt(ups, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout_ms, sizeof(timeout_ms));
        setsockopt(ups, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout_ms, sizeof(timeout_ms));

        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_port = htons(px->target_port);
        if (inet_pton(AF_INET, px->target_host, &addr.sin_addr) != 1 ||
            connect(ups, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR) {
            closesocket(ups);
            char errbuf[256];
            snprintf(
                errbuf, sizeof(errbuf),
                "{\"error\":\"Upstream unreachable\",\"host\":\"%s\",\"port\":%u}",
                px->target_host, (unsigned)px->target_port
            );
            ds_res_json(res, 502, errbuf);
            return 1;
        }

        ds_strbuf_t reqbuf = {0};
        char top[1024];
        int n = snprintf(
            top, sizeof(top),
            "%s %s%s%s HTTP/1.1\r\n"
            "Host: %s:%u\r\n"
            "Connection: close\r\n"
            "Content-Length: %zu\r\n",
            req->method, sub_path,
            (req->query && *req->query) ? "?" : "",
            (req->query && *req->query) ? req->query : "",
            px->target_host, (unsigned)px->target_port,
            req->body_len
        );
        if (n > 0) {
            if ((size_t)n >= sizeof(top)) n = (int)(sizeof(top) - 1);
            ds_sb_append(&reqbuf, top, (size_t)n);
        }
        for (int h = 0; h < req->header_count; h++) {
            if (ds_stricmp_ascii(req->headers[h].name, "Host") == 0 ||
                ds_stricmp_ascii(req->headers[h].name, "Connection") == 0 ||
                ds_stricmp_ascii(req->headers[h].name, "Content-Length") == 0) {
                continue;
            }
            ds_sb_append(&reqbuf, req->headers[h].name, strlen(req->headers[h].name));
            ds_sb_append(&reqbuf, ": ", 2);
            ds_sb_append(&reqbuf, req->headers[h].value, strlen(req->headers[h].value));
            ds_sb_append(&reqbuf, "\r\n", 2);
        }
        ds_sb_append(&reqbuf, "\r\n", 2);
        if (req->body && req->body_len > 0) {
            ds_sb_append(&reqbuf, req->body, req->body_len);
        }

        size_t sent_tot = 0;
        while (sent_tot < reqbuf.len) {
            int s = send(ups, reqbuf.data + sent_tot, (int)(reqbuf.len - sent_tot), 0);
            if (s <= 0) break;
            sent_tot += (size_t)s;
        }
        free(reqbuf.data);

        ds_strbuf_t resp = {0};
        char tmp[8192];
        int rcv = 0;
        while ((rcv = recv(ups, tmp, sizeof(tmp), 0)) > 0) {
            ds_sb_append(&resp, tmp, (size_t)rcv);
        }
        closesocket(ups);

        if (!resp.data || resp.len == 0) {
            free(resp.data);
            ds_res_json(res, 502, "{\"error\":\"Empty response from upstream\"}");
            return 1;
        }

        char *hdr_end = NULL;
        for (size_t k = 0; k + 4 <= resp.len; k++) {
            if (resp.data[k] == '\r' && resp.data[k+1] == '\n' &&
                resp.data[k+2] == '\r' && resp.data[k+3] == '\n') {
                hdr_end = resp.data + k;
                break;
            }
        }
        if (!hdr_end) {
            free(resp.data);
            ds_res_json(res, 502, "{\"error\":\"Invalid HTTP response from upstream\"}");
            return 1;
        }

        int up_status = 200;
        char *sp = strchr(resp.data, ' ');
        if (sp && sp < hdr_end) up_status = atoi(sp + 1);

        const char *up_ct = "application/octet-stream";
        char ct_buf[128] = {0};
        *hdr_end = '\0';
        char *line = strstr(resp.data, "\r\n");
        if (line) {
            line += 2;
            while (line < hdr_end) {
                char *eol = strstr(line, "\r\n");
                if (!eol) eol = hdr_end;
                if ((size_t)(eol - line) > 13 && _strnicmp(line, "Content-Type:", 13) == 0) {
                    const char *v = line + 13;
                    while (v < eol && (*v == ' ' || *v == '\t')) v++;
                    size_t clen = (size_t)(eol - v);
                    if (clen >= sizeof(ct_buf)) clen = sizeof(ct_buf) - 1;
                    memcpy(ct_buf, v, clen);
                    ct_buf[clen] = '\0';
                    up_ct = ct_buf;
                    break;
                }
                if (eol == hdr_end) break;
                line = eol + 2;
            }
        }

        char *body_start = hdr_end + 4;
        size_t body_len = resp.len - (size_t)(body_start - resp.data);
        ds_res_send(res, up_status, up_ct, body_start, body_len);
        free(resp.data);
        return 1;
    }
    return 0;
}

static int ds_get_lan_ips(char ips[][64], int max_ips) {
    char hostname[256];
    if (gethostname(hostname, sizeof(hostname)) != 0) return 0;

    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    if (getaddrinfo(hostname, NULL, &hints, &res) != 0 || !res) return 0;

    int count = 0;
    for (struct addrinfo *p = res; p && count < max_ips; p = p->ai_next) {
        struct sockaddr_in *sa = (struct sockaddr_in *)p->ai_addr;
        char ipbuf[64] = {0};
        if (inet_ntop(AF_INET, &sa->sin_addr, ipbuf, sizeof(ipbuf))) {
            if (strncmp(ipbuf, "127.", 4) != 0) {
                snprintf(ips[count++], 64, "%s", ipbuf);
            }
        }
    }
    freeaddrinfo(res);
    return count;
}

static void ds_handle_network(ds_server_t *srv, ds_res_t *res) {
    char ips[16][64];
    int count = ds_get_lan_ips(ips, 16);
    uint16_t port = srv->listen_port ? srv->listen_port : 8080;

    ds_strbuf_t sb = {0};
    char head[128];
    int hn = snprintf(head, sizeof(head), "{\"port\":%u,\"localhost\":\"http://127.0.0.1:%u\",\"urls\":[",
                        (unsigned)port, (unsigned)port);
    if (hn > 0) ds_sb_append(&sb, head, (size_t)hn);

    for (int i = 0; i < count; i++) {
        if (i > 0) ds_sb_append(&sb, ",", 1);
        char url[160];
        int un = snprintf(url, sizeof(url), "http://%s:%u", ips[i], (unsigned)port);
        if (un > 0) ds_sb_append_json_str(&sb, url);
    }
    ds_sb_append(&sb, "]}", 2);
    ds_res_send(res, 200, "application/json; charset=utf-8", sb.data ? sb.data : "{}", sb.len);
    free(sb.data);
}

/* ------------------------------------------------------------------------- */
/* HTTP Request Parser & Dispatcher                                          */
/* ------------------------------------------------------------------------- */

static char *ds_find_header_end(char *buf, size_t len) {
    if (len < 4) return NULL;
    for (size_t i = 0; i <= len - 4; i++) {
        if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') {
            return buf + i;
        }
    }
    return NULL;
}

/* Non-destructive Content-Length scan before full body arrives */
static size_t ds_peek_content_length(const char *buf, const char *hdr_end) {
    const char *cur = buf;
    while (cur < hdr_end) {
        const char *eol = strstr(cur, "\r\n");
        if (!eol || eol > hdr_end) break;
        if ((size_t)(eol - cur) > 15 &&
            (cur[0] == 'C' || cur[0] == 'c') &&
            _strnicmp(cur, "Content-Length:", 15) == 0) {
            const char *val = cur + 15;
            while (val < eol && (*val == ' ' || *val == '\t')) val++;
            return (size_t)strtoull(val, NULL, 10);
        }
        cur = eol + 2;
    }
    return 0;
}

/* Returns: 1 = complete request handled, 0 = need more data, -1 = bad request */
static int ds_process_http_buffer(ds_conn_t *conn) {
    ds_server_t *srv = conn->srv;
    conn->recv_buf[conn->recv_len] = '\0';

    char *hdr_end = ds_find_header_end(conn->recv_buf, conn->recv_len);
    if (!hdr_end) {
        if (conn->recv_len >= DS_RECV_BUF_SIZE - 1) {
            return -1;
        }
        return 0;
    }

    size_t head_bytes = (size_t)(hdr_end - conn->recv_buf) + 4;
    size_t peek_cl = ds_peek_content_length(conn->recv_buf, hdr_end);
    if (head_bytes + peek_cl > DS_RECV_BUF_SIZE - 1) {
        return -1;
    }
    if (conn->recv_len < head_bytes + peek_cl) {
        /* Wait for remaining body bytes without mutating recv_buf */
        return 0;
    }

    /* Full request is present; safe to parse and null-terminate in-place */
    char *line_start = conn->recv_buf;
    char *line_end = strstr(line_start, "\r\n");
    if (!line_end || line_end > hdr_end) return -1;
    *line_end = '\0';

    char *sp1 = strchr(line_start, ' ');
    if (!sp1) return -1;
    *sp1 = '\0';

    char *url_start = sp1 + 1;
    char *sp2 = strchr(url_start, ' ');
    if (!sp2) return -1;
    *sp2 = '\0';
    char *ver_start = sp2 + 1;

    ds_req_t req;
    memset(&req, 0, sizeof(req));
    req.method = line_start;
    req.path = url_start;
    req.query = "";

    char *qmark = strchr(url_start, '?');
    if (qmark) {
        *qmark = '\0';
        req.query = qmark + 1;
    }

    int is_http_10 = (strcmp(ver_start, "HTTP/1.0") == 0);
    req.keep_alive = is_http_10 ? 0 : 1;

    /* Parse headers */
    size_t content_length = 0;
    char *cur = line_end + 2;
    while (cur < hdr_end) {
        char *next_eol = strstr(cur, "\r\n");
        if (!next_eol || next_eol > hdr_end) break;
        *next_eol = '\0';

        char *colon = strchr(cur, ':');
        if (colon && req.header_count < DS_MAX_HEADERS) {
            *colon = '\0';
            char *val = colon + 1;
            while (*val == ' ' || *val == '\t') val++;
            req.headers[req.header_count].name = cur;
            req.headers[req.header_count].value = val;
            req.header_count++;

            if (ds_stricmp_ascii(cur, "Content-Length") == 0) {
                content_length = (size_t)strtoull(val, NULL, 10);
            } else if (ds_stricmp_ascii(cur, "Connection") == 0) {
                if (ds_stricmp_ascii(val, "close") == 0) {
                    req.keep_alive = 0;
                } else if (ds_stricmp_ascii(val, "keep-alive") == 0) {
                    req.keep_alive = 1;
                }
            }
        }
        cur = next_eol + 2;
    }

    if (head_bytes + content_length > DS_RECV_BUF_SIZE - 1) {
        return -1;
    }
    if (conn->recv_len < head_bytes + content_length) {
        /* Wait for remaining body bytes */
        return 0;
    }

    req.body = conn->recv_buf + head_bytes;
    req.body_len = content_length;
    conn->recv_buf[head_bytes + content_length] = '\0';
    conn->keep_alive = req.keep_alive;

    InterlockedIncrement64(&srv->total_requests);

    /* Fast route lookup */
    ds_route_entry_t *matched = NULL;
    for (int i = 0; i < srv->route_count; i++) {
        ds_route_entry_t *r = &srv->routes[i];
        if ((r->method[0] == '*' && r->method[1] == '\0') || strcmp(r->method, req.method) == 0) {
            if (strcmp(r->path, req.path) == 0) {
                matched = r;
                break;
            }
        }
    }

    if (matched && matched->is_static) {
        /* Ultra-fast zero-copy static response */
        if (conn->send_heap) {
            free(conn->send_heap);
            conn->send_heap = NULL;
        }
        if (conn->keep_alive) {
            conn->send_ptr = matched->prebuilt_ka;
            conn->send_len = matched->prebuilt_ka_len;
        } else {
            conn->send_ptr = matched->prebuilt_close;
            conn->send_len = matched->prebuilt_close_len;
        }
        conn->send_pos = 0;
        conn->recv_len = 0;
        return 1;
    }

    ds_res_t res;
    memset(&res, 0, sizeof(res));
    res.status_code = 200;
    snprintf(res.content_type, sizeof(res.content_type), "text/plain; charset=utf-8");

    if (matched && matched->kind == 1) {
        ds_stats_t st;
        ds_get_stats(srv, &st);
        char sbuf[512];
        snprintf(
            sbuf, sizeof(sbuf),
            "{\"total_requests\":%llu,\"active_connections\":%llu,"
            "\"total_connections\":%llu,\"bytes_received\":%llu,\"bytes_sent\":%llu,"
            "\"version\":\"%s\"}",
            (unsigned long long)st.total_requests,
            (unsigned long long)st.active_connections,
            (unsigned long long)st.total_connections,
            (unsigned long long)st.bytes_received,
            (unsigned long long)st.bytes_sent,
            DS_VERSION_STR
        );
        ds_res_json(&res, 200, sbuf);
    } else if (matched && matched->kind == 2) {
        /* SQLite SELECT -> JSON array */
        ds_handle_db_query(srv, matched->sql, &res);
    } else if (matched && matched->kind == 3) {
        /* SQLite POST exec */
        ds_handle_db_exec(srv, matched->sql, &req, &res);
    } else if (matched && matched->kind == 4) {
        /* LAN / Network URLs JSON */
        ds_handle_network(srv, &res);
    } else if (matched && matched->handler) {
        matched->handler(&req, &res, matched->user_data);
    } else if (!ds_try_proxy(srv, &req, &res) && !ds_try_serve_static_dir(srv, &req, &res)) {
        if (srv->fallback) {
            srv->fallback(&req, &res, srv->fallback_user_data);
        } else {
            ds_res_text(&res, 404, "404 Not Found");
        }
    }

    if (!res.sent) {
        ds_res_text(&res, res.status_code, "");
    }

    if (conn->send_heap) {
        free(conn->send_heap);
        conn->send_heap = NULL;
    }

    conn->send_ptr = ds_build_raw_response(
        res.status_code,
        res.content_type,
        res.extra_headers,
        res.extra_headers_len,
        res.body,
        res.body_len,
        conn->keep_alive,
        conn->inline_send,
        sizeof(conn->inline_send),
        &conn->send_heap,
        &conn->send_len
    );

    if (res.owned_body) {
        free(res.owned_body);
    }

    if (!conn->send_ptr) {
        return -1;
    }

    conn->send_pos = 0;
    conn->recv_len = 0;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* IOCP Worker & Acceptor Threads                                            */
/* ------------------------------------------------------------------------- */

static DWORD WINAPI ds_worker_thread(LPVOID param) {
    ds_server_t *srv = (ds_server_t *)param;
    DWORD bytes = 0;
    ULONG_PTR key = 0;
    LPOVERLAPPED ov = NULL;

    while (1) {
        BOOL ok = GetQueuedCompletionStatus(srv->iocp, &bytes, &key, &ov, INFINITE);
        if (key == DS_SHUTDOWN_KEY) {
            break;
        }
        if (!ov) {
            continue;
        }

        ds_conn_t *conn = (ds_conn_t *)ov;
        if (!ok || (conn->state == CONN_RECV && bytes == 0)) {
            ds_conn_close(conn);
            continue;
        }

        if (conn->state == CONN_RECV) {
            InterlockedExchangeAdd64(&srv->bytes_received, (LONGLONG)bytes);
            conn->recv_len += (size_t)bytes;

            int res = ds_process_http_buffer(conn);
            if (res < 0) {
                ds_conn_close(conn);
                continue;
            } else if (res == 0) {
                if (ds_conn_post_recv(conn) != 0) {
                    ds_conn_close(conn);
                }
                continue;
            } else {
                if (ds_conn_post_send(conn) != 0) {
                    ds_conn_close(conn);
                }
                continue;
            }
        } else if (conn->state == CONN_SEND) {
            InterlockedExchangeAdd64(&srv->bytes_sent, (LONGLONG)bytes);
            conn->send_pos += (size_t)bytes;

            if (conn->send_pos < conn->send_len) {
                if (ds_conn_post_send(conn) != 0) {
                    ds_conn_close(conn);
                }
                continue;
            }

            if (conn->send_heap) {
                free(conn->send_heap);
                conn->send_heap = NULL;
            }

            if (conn->keep_alive && InterlockedCompareExchange(&srv->running, 1, 1) == 1) {
                conn->recv_len = 0;
                if (ds_conn_post_recv(conn) != 0) {
                    ds_conn_close(conn);
                }
            } else {
                ds_conn_close(conn);
            }
        }
    }
    return 0;
}

static DWORD WINAPI ds_accept_thread(LPVOID param) {
    ds_server_t *srv = (ds_server_t *)param;

    while (InterlockedCompareExchange(&srv->running, 1, 1) == 1) {
        SOCKET client = accept(srv->listen_sock, NULL, NULL);
        if (client == INVALID_SOCKET) {
            if (InterlockedCompareExchange(&srv->running, 1, 1) == 0) {
                break;
            }
            continue;
        }

        int nodelay = 1;
        setsockopt(client, IPPROTO_TCP, TCP_NODELAY, (const char *)&nodelay, sizeof(nodelay));

        ds_conn_t *conn = (ds_conn_t *)calloc(1, sizeof(ds_conn_t));
        if (!conn) {
            closesocket(client);
            continue;
        }
        conn->sock = client;
        conn->srv = srv;

        if (CreateIoCompletionPort((HANDLE)client, srv->iocp, (ULONG_PTR)conn, 0) == NULL) {
            closesocket(client);
            free(conn);
            continue;
        }

        InterlockedIncrement64(&srv->total_connections);
        InterlockedIncrement64(&srv->active_connections);

        if (ds_conn_post_recv(conn) != 0) {
            ds_conn_close(conn);
        }
    }
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Public DLL API                                                            */
/* ------------------------------------------------------------------------- */

DS_API ds_server_t * DS_CALL ds_create(void) {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return NULL;
    }
    ds_server_t *srv = (ds_server_t *)calloc(1, sizeof(ds_server_t));
    if (!srv) {
        WSACleanup();
        return NULL;
    }
    srv->listen_sock = INVALID_SOCKET;
    InitializeCriticalSection(&srv->lock);
    InitializeCriticalSection(&srv->db_lock);
    return srv;
}

DS_API void DS_CALL ds_destroy(ds_server_t *srv) {
    if (!srv) return;
    ds_stop(srv);
    for (int i = 0; i < srv->route_count; i++) {
        if (srv->routes[i].prebuilt_ka) free(srv->routes[i].prebuilt_ka);
        if (srv->routes[i].prebuilt_close) free(srv->routes[i].prebuilt_close);
        if (srv->routes[i].sql) free(srv->routes[i].sql);
    }
    if (srv->db) {
        sqlite3_close(srv->db);
        srv->db = NULL;
    }
    DeleteCriticalSection(&srv->db_lock);
    DeleteCriticalSection(&srv->lock);
    free(srv);
    WSACleanup();
}

DS_API int DS_CALL ds_route(
    ds_server_t *srv,
    const char *method,
    const char *path,
    ds_handler_fn handler,
    void *user_data
) {
    if (!srv || !method || !path || !handler) return -1;
    EnterCriticalSection(&srv->lock);
    if (srv->route_count >= DS_MAX_ROUTES) {
        LeaveCriticalSection(&srv->lock);
        return -1;
    }
    ds_route_entry_t *r = &srv->routes[srv->route_count++];
    memset(r, 0, sizeof(*r));
    r->is_static = 0;
    snprintf(r->method, sizeof(r->method), "%s", method);
    snprintf(r->path, sizeof(r->path), "%s", path);
    r->handler = handler;
    r->user_data = user_data;
    LeaveCriticalSection(&srv->lock);
    return 0;
}

DS_API int DS_CALL ds_route_static(
    ds_server_t *srv,
    const char *method,
    const char *path,
    int status_code,
    const char *content_type,
    const char *body,
    size_t body_len
) {
    if (!srv || !method || !path) return -1;
    if (!body) body = "";

    char *ka_buf = NULL, *cl_buf = NULL;
    size_t ka_len = 0, cl_len = 0;

    ds_build_raw_response(status_code, content_type, NULL, 0, body, body_len, 1, NULL, 0, &ka_buf, &ka_len);
    ds_build_raw_response(status_code, content_type, NULL, 0, body, body_len, 0, NULL, 0, &cl_buf, &cl_len);
    if (!ka_buf || !cl_buf) {
        if (ka_buf) free(ka_buf);
        if (cl_buf) free(cl_buf);
        return -1;
    }

    EnterCriticalSection(&srv->lock);
    if (srv->route_count >= DS_MAX_ROUTES) {
        LeaveCriticalSection(&srv->lock);
        free(ka_buf);
        free(cl_buf);
        return -1;
    }
    ds_route_entry_t *r = &srv->routes[srv->route_count++];
    memset(r, 0, sizeof(*r));
    r->is_static = 1;
    snprintf(r->method, sizeof(r->method), "%s", method);
    snprintf(r->path, sizeof(r->path), "%s", path);
    r->prebuilt_ka = ka_buf;
    r->prebuilt_ka_len = ka_len;
    r->prebuilt_close = cl_buf;
    r->prebuilt_close_len = cl_len;
    LeaveCriticalSection(&srv->lock);
    return 0;
}

DS_API int DS_CALL ds_serve_dir(ds_server_t *srv, const char *url_prefix, const char *local_dir) {
    if (!srv || !url_prefix || !local_dir) return -1;
    EnterCriticalSection(&srv->lock);
    if (srv->static_dir_count >= DS_MAX_STATIC_DIRS) {
        LeaveCriticalSection(&srv->lock);
        return -1;
    }
    ds_static_dir_t *sd = &srv->static_dirs[srv->static_dir_count++];
    snprintf(sd->url_prefix, sizeof(sd->url_prefix), "%s", url_prefix);
    sd->prefix_len = strlen(sd->url_prefix);
    snprintf(sd->local_dir, sizeof(sd->local_dir), "%s", local_dir);
    LeaveCriticalSection(&srv->lock);
    return 0;
}

DS_API void DS_CALL ds_set_fallback(ds_server_t *srv, ds_handler_fn handler, void *user_data) {
    if (!srv) return;
    EnterCriticalSection(&srv->lock);
    srv->fallback = handler;
    srv->fallback_user_data = user_data;
    LeaveCriticalSection(&srv->lock);
}

DS_API int DS_CALL ds_listen(
    ds_server_t *srv,
    const char *host,
    uint16_t port,
    int workers,
    int block
) {
    if (!srv) return -1;
    if (!host || !*host) host = "0.0.0.0";

    if (workers <= 0) {
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        workers = (int)si.dwNumberOfProcessors * 2;
        if (workers < 2) workers = 2;
    }

    SOCKET ls = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, NULL, 0, WSA_FLAG_OVERLAPPED);
    if (ls == INVALID_SOCKET) return -2;

    int reuse = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, sizeof(reuse));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, host, &addr.sin_addr) != 1) {
        closesocket(ls);
        return -3;
    }

    if (bind(ls, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR) {
        closesocket(ls);
        return -4;
    }

    if (listen(ls, SOMAXCONN) == SOCKET_ERROR) {
        closesocket(ls);
        return -5;
    }

    HANDLE iocp = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, (DWORD)workers);
    if (!iocp) {
        closesocket(ls);
        return -6;
    }

    srv->listen_sock = ls;
    srv->listen_port = port;
    srv->iocp = iocp;
    srv->worker_count = workers;
    srv->worker_threads = (HANDLE *)calloc((size_t)workers, sizeof(HANDLE));
    if (!srv->worker_threads) {
        CloseHandle(iocp);
        closesocket(ls);
        return -7;
    }

    InterlockedExchange(&srv->running, 1);

    for (int i = 0; i < workers; i++) {
        srv->worker_threads[i] = CreateThread(NULL, 0, ds_worker_thread, srv, 0, NULL);
    }

    if (block) {
        ds_accept_thread(srv);
        return 0;
    } else {
        srv->accept_thread = CreateThread(NULL, 0, ds_accept_thread, srv, 0, NULL);
        return srv->accept_thread ? 0 : -8;
    }
}

DS_API void DS_CALL ds_stop(ds_server_t *srv) {
    if (!srv) return;
    if (InterlockedExchange(&srv->running, 0) == 0 && srv->listen_sock == INVALID_SOCKET) {
        return;
    }

    if (srv->listen_sock != INVALID_SOCKET) {
        closesocket(srv->listen_sock);
        srv->listen_sock = INVALID_SOCKET;
    }

    if (srv->accept_thread) {
        WaitForSingleObject(srv->accept_thread, 5000);
        CloseHandle(srv->accept_thread);
        srv->accept_thread = NULL;
    }

    if (srv->iocp) {
        for (int i = 0; i < srv->worker_count; i++) {
            PostQueuedCompletionStatus(srv->iocp, 0, DS_SHUTDOWN_KEY, NULL);
        }
    }

    if (srv->worker_threads) {
        for (int i = 0; i < srv->worker_count; i++) {
            if (srv->worker_threads[i]) {
                WaitForSingleObject(srv->worker_threads[i], 5000);
                CloseHandle(srv->worker_threads[i]);
            }
        }
        free(srv->worker_threads);
        srv->worker_threads = NULL;
        srv->worker_count = 0;
    }

    if (srv->iocp) {
        CloseHandle(srv->iocp);
        srv->iocp = NULL;
    }

    for (int i = 0; i < srv->child_count; i++) {
        if (srv->child_procs[i]) {
            TerminateProcess(srv->child_procs[i], 0);
            CloseHandle(srv->child_procs[i]);
            srv->child_procs[i] = NULL;
        }
    }
    srv->child_count = 0;
}

DS_API void DS_CALL ds_get_stats(ds_server_t *srv, ds_stats_t *out_stats) {
    if (!srv || !out_stats) return;
    out_stats->total_requests     = (uint64_t)InterlockedCompareExchange64(&srv->total_requests, 0, 0);
    out_stats->active_connections = (uint64_t)InterlockedCompareExchange64(&srv->active_connections, 0, 0);
    out_stats->total_connections  = (uint64_t)InterlockedCompareExchange64(&srv->total_connections, 0, 0);
    out_stats->bytes_received     = (uint64_t)InterlockedCompareExchange64(&srv->bytes_received, 0, 0);
    out_stats->bytes_sent         = (uint64_t)InterlockedCompareExchange64(&srv->bytes_sent, 0, 0);
}

DS_API const char * DS_CALL ds_version(void) {
    return DS_VERSION_STR;
}

/* ------------------------------------------------------------------------- */
/* Request & Response Accessors                                              */
/* ------------------------------------------------------------------------- */

DS_API const char * DS_CALL ds_req_method(const ds_req_t *req) {
    return req ? req->method : "";
}

DS_API const char * DS_CALL ds_req_path(const ds_req_t *req) {
    return req ? req->path : "";
}

DS_API const char * DS_CALL ds_req_query(const ds_req_t *req) {
    return req ? req->query : "";
}

DS_API const char * DS_CALL ds_req_body(const ds_req_t *req, size_t *out_len) {
    if (!req) {
        if (out_len) *out_len = 0;
        return "";
    }
    if (out_len) *out_len = req->body_len;
    return req->body ? req->body : "";
}

DS_API const char * DS_CALL ds_req_header(const ds_req_t *req, const char *name) {
    if (!req || !name) return NULL;
    for (int i = 0; i < req->header_count; i++) {
        if (ds_stricmp_ascii(req->headers[i].name, name) == 0) {
            return req->headers[i].value;
        }
    }
    return NULL;
}

DS_API int DS_CALL ds_req_keep_alive(const ds_req_t *req) {
    return req ? req->keep_alive : 0;
}

DS_API void DS_CALL ds_res_status(ds_res_t *res, int status_code) {
    if (res) res->status_code = status_code;
}

DS_API int DS_CALL ds_res_header(ds_res_t *res, const char *name, const char *value) {
    if (!res || !name || !value) return -1;
    size_t need = strlen(name) + strlen(value) + 5;
    if (res->extra_headers_len + need >= sizeof(res->extra_headers)) return -1;
    int n = snprintf(
        res->extra_headers + res->extra_headers_len,
        sizeof(res->extra_headers) - res->extra_headers_len,
        "%s: %s\r\n", name, value
    );
    if (n > 0) res->extra_headers_len += (size_t)n;
    return 0;
}

DS_API int DS_CALL ds_res_send(
    ds_res_t *res,
    int status_code,
    const char *content_type,
    const char *body,
    size_t body_len
) {
    if (!res) return -1;
    res->status_code = status_code;
    if (content_type && *content_type) {
        snprintf(res->content_type, sizeof(res->content_type), "%s", content_type);
    }
    if (res->owned_body) {
        free(res->owned_body);
        res->owned_body = NULL;
    }
    if (body && body_len > 0) {
        res->owned_body = (char *)malloc(body_len + 1);
        if (!res->owned_body) return -1;
        memcpy(res->owned_body, body, body_len);
        res->owned_body[body_len] = '\0';
        res->body = res->owned_body;
        res->body_len = body_len;
    } else {
        res->body = "";
        res->body_len = 0;
    }
    res->sent = 1;
    return 0;
}

DS_API int DS_CALL ds_res_text(ds_res_t *res, int status_code, const char *text) {
    const char *s = text ? text : "";
    return ds_res_send(res, status_code, "text/plain; charset=utf-8", s, strlen(s));
}

DS_API int DS_CALL ds_res_json(ds_res_t *res, int status_code, const char *json_str) {
    const char *s = json_str ? json_str : "{}";
    return ds_res_send(res, status_code, "application/json; charset=utf-8", s, strlen(s));
}

DS_API int DS_CALL ds_res_html(ds_res_t *res, int status_code, const char *html_str) {
    const char *s = html_str ? html_str : "";
    return ds_res_send(res, status_code, "text/html; charset=utf-8", s, strlen(s));
}

/* ------------------------------------------------------------------------- */
/* Proxy, Stats, SQLite & Process Runner APIs                                */
/* ------------------------------------------------------------------------- */

DS_API int DS_CALL ds_proxy(
    ds_server_t *srv,
    const char *url_prefix,
    const char *target_host,
    uint16_t target_port
) {
    if (!srv || !url_prefix || !target_host) return -1;
    EnterCriticalSection(&srv->lock);
    if (srv->proxy_count >= DS_MAX_PROXIES) {
        LeaveCriticalSection(&srv->lock);
        return -1;
    }
    ds_proxy_entry_t *px = &srv->proxies[srv->proxy_count++];
    snprintf(px->url_prefix, sizeof(px->url_prefix), "%s", url_prefix);
    px->prefix_len = strlen(px->url_prefix);
    snprintf(px->target_host, sizeof(px->target_host), "%s", target_host);
    px->target_port = target_port;
    LeaveCriticalSection(&srv->lock);
    return 0;
}

DS_API int DS_CALL ds_route_stats(ds_server_t *srv, const char *path) {
    if (!srv || !path) return -1;
    EnterCriticalSection(&srv->lock);
    if (srv->route_count >= DS_MAX_ROUTES) {
        LeaveCriticalSection(&srv->lock);
        return -1;
    }
    ds_route_entry_t *r = &srv->routes[srv->route_count++];
    memset(r, 0, sizeof(*r));
    r->kind = 1;
    snprintf(r->method, sizeof(r->method), "GET");
    snprintf(r->path, sizeof(r->path), "%s", path);
    LeaveCriticalSection(&srv->lock);
    return 0;
}

static void ds_ensure_dir(const char *path);

DS_API int DS_CALL ds_db_open(ds_server_t *srv, const char *db_path) {
    if (!srv || !db_path) return -1;
    /* Auto-create parent folder (e.g. data/ for data/app.sqlite) */
    char dir_buf[MAX_PATH];
    snprintf(dir_buf, sizeof(dir_buf), "%s", db_path);
    char *slash = strrchr(dir_buf, '/');
    char *bslash = strrchr(dir_buf, '\\');
    char *sep = (slash > bslash) ? slash : bslash;
    if (sep && sep != dir_buf) {
        *sep = '\0';
        ds_ensure_dir(dir_buf);
    }

    EnterCriticalSection(&srv->db_lock);
    if (srv->db) {
        sqlite3_close(srv->db);
        srv->db = NULL;
    }
    int rc = sqlite3_open_v2(
        db_path, &srv->db,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
        NULL
    );
    LeaveCriticalSection(&srv->db_lock);
    return (rc == SQLITE_OK) ? 0 : -1;
}

DS_API int DS_CALL ds_db_exec(ds_server_t *srv, const char *sql) {
    if (!srv || !srv->db || !sql) return -1;
    EnterCriticalSection(&srv->db_lock);
    char *errmsg = NULL;
    int rc = sqlite3_exec(srv->db, sql, NULL, NULL, &errmsg);
    if (errmsg) sqlite3_free(errmsg);
    LeaveCriticalSection(&srv->db_lock);
    return (rc == SQLITE_OK) ? 0 : -1;
}

DS_API int DS_CALL ds_route_db_query(ds_server_t *srv, const char *path, const char *sql) {
    if (!srv || !path || !sql) return -1;
    EnterCriticalSection(&srv->lock);
    if (srv->route_count >= DS_MAX_ROUTES) {
        LeaveCriticalSection(&srv->lock);
        return -1;
    }
    ds_route_entry_t *r = &srv->routes[srv->route_count++];
    memset(r, 0, sizeof(*r));
    r->kind = 2;
    snprintf(r->method, sizeof(r->method), "GET");
    snprintf(r->path, sizeof(r->path), "%s", path);
    r->sql = _strdup(sql);
    LeaveCriticalSection(&srv->lock);
    return 0;
}

DS_API int DS_CALL ds_route_db_exec(ds_server_t *srv, const char *path, const char *sql) {
    if (!srv || !path || !sql) return -1;
    EnterCriticalSection(&srv->lock);
    if (srv->route_count >= DS_MAX_ROUTES) {
        LeaveCriticalSection(&srv->lock);
        return -1;
    }
    ds_route_entry_t *r = &srv->routes[srv->route_count++];
    memset(r, 0, sizeof(*r));
    r->kind = 3;
    snprintf(r->method, sizeof(r->method), "POST");
    snprintf(r->path, sizeof(r->path), "%s", path);
    r->sql = _strdup(sql);
    LeaveCriticalSection(&srv->lock);
    return 0;
}

DS_API int DS_CALL ds_sys(const char *cmd) {
    if (!cmd) return -1;
    char full_cmd[2048];
    snprintf(full_cmd, sizeof(full_cmd), "cmd.exe /c %s", cmd);
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcessA(NULL, full_cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        return -1;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exit_code = 0;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)exit_code;
}

DS_API int DS_CALL ds_spawn(ds_server_t *srv, const char *cmd) {
    if (!cmd) return -1;
    char full_cmd[2048];
    snprintf(full_cmd, sizeof(full_cmd), "cmd.exe /c %s", cmd);
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcessA(NULL, full_cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
        return -1;
    }
    CloseHandle(pi.hThread);
    if (srv && srv->child_count < DS_MAX_CHILDREN) {
        EnterCriticalSection(&srv->lock);
        if (srv->child_count < DS_MAX_CHILDREN) {
            srv->child_procs[srv->child_count++] = pi.hProcess;
        } else {
            CloseHandle(pi.hProcess);
        }
        LeaveCriticalSection(&srv->lock);
    } else {
        CloseHandle(pi.hProcess);
    }
    return 0;
}

/* ------------------------------------------------------------------------- */
/* LAN / Public Router & Network Diagnostics                                 */
/* ------------------------------------------------------------------------- */

static int ds_run_capture(const char *cmd, char *out, size_t out_cap) {
    if (!cmd || !out || out_cap == 0) return -1;
    FILE *fp = _popen(cmd, "r");
    if (!fp) return -1;
    size_t total = 0;
    while (total + 1 < out_cap) {
        size_t n = fread(out + total, 1, out_cap - 1 - total, fp);
        if (n == 0) break;
        total += n;
    }
    out[total] = '\0';
    return _pclose(fp);
}

static void ds_query_param(const char *query, const char *key, char *out, size_t out_cap) {
    out[0] = '\0';
    if (!query || !key) return;
    size_t klen = strlen(key);
    const char *p = query;
    while (*p) {
        if (strncmp(p, key, klen) == 0 && p[klen] == '=') {
            const char *v = p + klen + 1;
            size_t i = 0;
            while (v[i] && v[i] != '&' && i + 1 < out_cap) {
                if (v[i] == '%' && isxdigit((unsigned char)v[i+1]) && isxdigit((unsigned char)v[i+2])) {
                    char hex[3] = { v[i+1], v[i+2], 0 };
                    out[i++] = (char)strtol(hex, NULL, 16);
                    v += 2;
                    /* adjust loop by advancing v? simpler: just copy non-encoded or basic */
                } else {
                    out[i] = (v[i] == '+') ? ' ' : v[i];
                    i++;
                }
            }
            out[i] = '\0';
            return;
        }
        const char *amp = strchr(p, '&');
        if (!amp) break;
        p = amp + 1;
    }
}

static int ds_is_safe_host(const char *h) {
    if (!h || !*h) return 0;
    for (const char *p = h; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (!(isalnum(c) || c == '.' || c == '-' || c == ':')) return 0;
    }
    return 1;
}

DS_API void DS_CALL ds_print_lan_urls(uint16_t port) {
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    char ips[16][64];
    int count = ds_get_lan_ips(ips, 16);
    printf("==================================================\n");
    printf("DayaServer Public/LAN Mode (0.0.0.0:%u)\n", (unsigned)port);
    printf("  Localhost : http://127.0.0.1:%u\n", (unsigned)port);
    for (int i = 0; i < count; i++) {
        printf("  LAN / HP  : http://%s:%u\n", ips[i], (unsigned)port);
    }
    if (count == 0) {
        printf("  LAN / HP  : (No external LAN IPv4 detected)\n");
    }
    printf("==================================================\n");
    fflush(stdout);
}

DS_API int DS_CALL ds_route_network(ds_server_t *srv, const char *path) {
    if (!srv || !path) return -1;
    EnterCriticalSection(&srv->lock);
    if (srv->route_count >= DS_MAX_ROUTES) {
        LeaveCriticalSection(&srv->lock);
        return -1;
    }
    ds_route_entry_t *r = &srv->routes[srv->route_count++];
    memset(r, 0, sizeof(*r));
    r->kind = 4;
    snprintf(r->method, sizeof(r->method), "GET");
    snprintf(r->path, sizeof(r->path), "%s", path);
    LeaveCriticalSection(&srv->lock);
    return 0;
}

DS_API int DS_CALL ds_net_ping(const char *host) {
    if (!ds_is_safe_host(host)) return -1;
    char cmd[256], out[2048];
    snprintf(cmd, sizeof(cmd), "ping -n 2 -w 1000 %s", host);
    int rc = ds_run_capture(cmd, out, sizeof(out));
    printf("[PING %s] exit=%d\n%s\n", host, rc, out);
    fflush(stdout);
    return rc;
}

DS_API int DS_CALL ds_net_tcp_check(const char *host, uint16_t port, int timeout_ms) {
    if (!ds_is_safe_host(host)) return -1;
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);

    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%u", (unsigned)port);
    if (getaddrinfo(host, port_str, &hints, &res) != 0 || !res) {
        return -1;
    }

    SOCKET s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (s == INVALID_SOCKET) {
        freeaddrinfo(res);
        return -1;
    }

    u_long nonblock = 1;
    ioctlsocket(s, FIONBIO, &nonblock);

    LARGE_INTEGER freq, t0, t1;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);

    int rc = connect(s, res->ai_addr, (int)res->ai_addrlen);
    int connected = 0;
    if (rc == 0) {
        connected = 1;
    } else if (WSAGetLastError() == WSAEWOULDBLOCK) {
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(s, &wfds);
        struct timeval tv;
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        if (select(0, NULL, &wfds, NULL, &tv) > 0) {
            int err = 0;
            int len = sizeof(err);
            getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&err, &len);
            if (err == 0) connected = 1;
        }
    }

    QueryPerformanceCounter(&t1);
    closesocket(s);
    freeaddrinfo(res);

    if (!connected) return -1;
    int ms = (int)(((t1.QuadPart - t0.QuadPart) * 1000) / freq.QuadPart);
    return ms;
}

DS_API int DS_CALL ds_fw_status(uint16_t port) {
    char cmd[256], out[4096];
    snprintf(cmd, sizeof(cmd), "netsh advfirewall firewall show rule name=\"DayaServer_%u\"", (unsigned)port);
    int rc = ds_run_capture(cmd, out, sizeof(out));
    printf("[FIREWALL PORT %u]\n%s\n", (unsigned)port, out);
    fflush(stdout);
    return rc;
}

DS_API int DS_CALL ds_fw_allow(uint16_t port) {
    char cmd[256], out[2048];
    snprintf(
        cmd, sizeof(cmd),
        "netsh advfirewall firewall add rule name=\"DayaServer_%u\" dir=in action=allow protocol=TCP localport=%u",
        (unsigned)port, (unsigned)port
    );
    int rc = ds_run_capture(cmd, out, sizeof(out));
    printf("[FIREWALL ALLOW %u] exit=%d\n%s\n", (unsigned)port, rc, out);
    fflush(stdout);
    return rc;
}

static void DS_CALL ds_api_ping_handler(ds_req_t *req, ds_res_t *res, void *ud) {
    (void)ud;
    char host[128];
    ds_query_param(ds_req_query(req), "host", host, sizeof(host));
    if (!host[0]) snprintf(host, sizeof(host), "127.0.0.1");
    if (!ds_is_safe_host(host)) {
        ds_res_json(res, 400, "{\"ok\":false,\"error\":\"Invalid host\"}");
        return;
    }
    char cmd[256], out[2048];
    snprintf(cmd, sizeof(cmd), "ping -n 2 -w 1000 %s", host);
    int rc = ds_run_capture(cmd, out, sizeof(out));

    ds_strbuf_t sb = {0};
    char head[256];
    int hn = snprintf(head, sizeof(head), "{\"ok\":%s,\"host\":", (rc == 0) ? "true" : "false");
    ds_sb_append(&sb, head, (size_t)hn);
    ds_sb_append_json_str(&sb, host);
    ds_sb_append(&sb, ",\"output\":", 10);
    ds_sb_append_json_str(&sb, out);
    ds_sb_append(&sb, "}", 1);
    ds_res_send(res, 200, "application/json; charset=utf-8", sb.data ? sb.data : "{}", sb.len);
    free(sb.data);
}

static void DS_CALL ds_api_check_handler(ds_req_t *req, ds_res_t *res, void *ud) {
    (void)ud;
    char host[128], port_s[16];
    ds_query_param(ds_req_query(req), "host", host, sizeof(host));
    ds_query_param(ds_req_query(req), "port", port_s, sizeof(port_s));
    if (!host[0]) snprintf(host, sizeof(host), "127.0.0.1");
    int port = atoi(port_s);
    if (!ds_is_safe_host(host) || port <= 0 || port > 65535) {
        ds_res_json(res, 400, "{\"ok\":false,\"error\":\"Invalid host or port\"}");
        return;
    }
    int ms = ds_net_tcp_check(host, (uint16_t)port, 1500);
    char buf[256];
    snprintf(
        buf, sizeof(buf),
        "{\"ok\":%s,\"host\":\"%s\",\"port\":%d,\"latency_ms\":%d}",
        (ms >= 0) ? "true" : "false", host, port, ms
    );
    ds_res_json(res, 200, buf);
}

static void DS_CALL ds_api_fw_handler(ds_req_t *req, ds_res_t *res, void *ud) {
    ds_server_t *srv = (ds_server_t *)ud;
    char port_s[16];
    ds_query_param(ds_req_query(req), "port", port_s, sizeof(port_s));
    int port = atoi(port_s);
    if (port <= 0 || port > 65535) port = srv->listen_port ? srv->listen_port : 18081;

    char cmd[256], out[4096];
    snprintf(cmd, sizeof(cmd), "netsh advfirewall firewall show rule name=\"DayaServer_%d\"", port);
    int rule_rc = ds_run_capture(cmd, out, sizeof(out));

    char state_out[2048];
    ds_run_capture("netsh advfirewall show allprofiles state", state_out, sizeof(state_out));

    ds_strbuf_t sb = {0};
    char head[256];
    int hn = snprintf(head, sizeof(head), "{\"port\":%d,\"rule_exists\":%s,\"rule_output\":",
                      port, (rule_rc == 0) ? "true" : "false");
    ds_sb_append(&sb, head, (size_t)hn);
    ds_sb_append_json_str(&sb, out);
    ds_sb_append(&sb, ",\"profiles\":", 12);
    ds_sb_append_json_str(&sb, state_out);
    ds_sb_append(&sb, "}", 1);
    ds_res_send(res, 200, "application/json; charset=utf-8", sb.data ? sb.data : "{}", sb.len);
    free(sb.data);
}

static void DS_CALL ds_api_pkg_list_handler(ds_req_t *req, ds_res_t *res, void *ud) {
    (void)req;
    (void)ud;
    ds_ensure_dir("package/pack");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA("package\\pack\\*", &fd);
    ds_strbuf_t sb = {0};
    ds_sb_append(&sb, "[", 1);
    int first = 1;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!first) ds_sb_append(&sb, ",", 1);
                first = 0;
                ds_sb_append_json_str(&sb, fd.cFileName);
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    ds_sb_append(&sb, "]", 1);
    ds_res_send(res, 200, "application/json; charset=utf-8", sb.data ? sb.data : "[]", sb.len);
    free(sb.data);
}

static void ds_extract_json_field(const char *body, size_t len, const char *key, char *out, size_t out_cap) {
    out[0] = '\0';
    if (!body || len == 0 || !key) return;
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(body, pat);
    if (!p) return;
    p += strlen(pat);
    while (*p && *p != ':') p++;
    if (*p != ':') return;
    p++;
    while (*p && (*p == ' ' || *p == '\t')) p++;
    if (*p != '"') return;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < out_cap) {
        if (*p == '\\' && *(p + 1)) p++;
        out[i++] = *p++;
    }
    out[i] = '\0';
}

static void DS_CALL ds_api_pkg_install_handler(ds_req_t *req, ds_res_t *res, void *ud) {
    (void)ud;
    size_t blen = 0;
    const char *body = ds_req_body(req, &blen);
    char url[1024], name[256];
    ds_extract_json_field(body, blen, "url", url, sizeof(url));
    ds_extract_json_field(body, blen, "name", name, sizeof(name));
    if (!url[0]) {
        ds_res_json(res, 400, "{\"ok\":false,\"error\":\"Missing url\"}");
        return;
    }
    int rc = ds_install_pkg(url, name[0] ? name : NULL);
    if (rc == 0) {
        ds_res_json(res, 200, "{\"ok\":true,\"message\":\"Installed into package/pack/\"}");
    } else {
        ds_res_json(res, 500, "{\"ok\":false,\"error\":\"Install failed\"}");
    }
}

static void DS_CALL ds_api_sys_run_handler(ds_req_t *req, ds_res_t *res, void *ud) {
    (void)ud;
    size_t blen = 0;
    const char *body = ds_req_body(req, &blen);
    char cmd[1024];
    ds_extract_json_field(body, blen, "cmd", cmd, sizeof(cmd));
    if (!cmd[0]) {
        ds_res_json(res, 400, "{\"ok\":false,\"error\":\"Missing cmd\"}");
        return;
    }
    char out[4096];
    out[0] = '\0';
    int rc = ds_run_capture(cmd, out, sizeof(out));
    ds_strbuf_t sb = {0};
    char head[128];
    int hn = snprintf(head, sizeof(head), "{\"ok\":%s,\"exit_code\":%d,\"output\":", (rc == 0) ? "true" : "false", rc);
    ds_sb_append(&sb, head, (size_t)hn);
    ds_sb_append_json_str(&sb, out);
    ds_sb_append(&sb, "}", 1);
    ds_res_send(res, 200, "application/json; charset=utf-8", sb.data ? sb.data : "{}", sb.len);
    free(sb.data);
}

DS_API int DS_CALL ds_route_net_tools(ds_server_t *srv) {
    if (!srv) return -1;
    ds_route(srv, "GET", "/api/net/ping", ds_api_ping_handler, srv);
    ds_route(srv, "GET", "/api/net/check", ds_api_check_handler, srv);
    ds_route(srv, "GET", "/api/net/firewall", ds_api_fw_handler, srv);
    ds_route(srv, "GET", "/api/pkg/list", ds_api_pkg_list_handler, srv);
    ds_route(srv, "POST", "/api/pkg/install", ds_api_pkg_install_handler, srv);
    ds_route(srv, "POST", "/api/sys/run", ds_api_sys_run_handler, srv);
    return 0;
}

DS_API int DS_CALL ds_wget(const char *url, const char *out_path) {
    if (!url || !*url || !out_path || !*out_path) return -1;

    /* Enable ANSI color escape sequences in Windows Console */
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD cmode = 0;
    if (GetConsoleMode(hOut, &cmode)) {
        SetConsoleMode(hOut, cmode | 0x0004); /* ENABLE_VIRTUAL_TERMINAL_PROCESSING */
    }

    const char *spinner = "|/-\\";
    for (int p = 0; p < 8; p++) {
        const char *col = (p < 3) ? "\x1b[91m" : ((p < 6) ? "\x1b[93m" : "\x1b[92m");
        printf("\r  %s[%c] Connecting & preloading...\x1b[0m", col, spinner[p & 3]);
        fflush(stdout);
        Sleep(35);
    }

    wchar_t wurl[2048];
    if (MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, 2048) == 0) return -1;

    URL_COMPONENTSW uc;
    wchar_t host[256] = {0}, path[1536] = {0};
    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 1536;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) return -2;

    HINTERNET hSession = WinHttpOpen(L"DayaCLI/2.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return -3;

    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hSession, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

    HINTERNET hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return -4;
    }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path, NULL,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return -5;
    }

    BOOL ok = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                 WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
              WinHttpReceiveResponse(hRequest, NULL);
    if (!ok) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return -6;
    }

    DWORD status = 0, slen = sizeof(status);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &slen, WINHTTP_NO_HEADER_INDEX);
    if (status >= 400) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return -7;
    }

    ULONGLONG total_size = 0;
    wchar_t cl_buf[64] = {0};
    DWORD cl_len = sizeof(cl_buf);
    if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CONTENT_LENGTH,
                            WINHTTP_HEADER_NAME_BY_INDEX, cl_buf, &cl_len, WINHTTP_NO_HEADER_INDEX)) {
        total_size = _wcstoui64(cl_buf, NULL, 10);
    }

    FILE *fp = fopen(out_path, "wb");
    if (!fp) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return -8;
    }

    char buf[16384];
    ULONGLONG downloaded = 0;
    DWORD avail = 0;
    int spin_idx = 0;

    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
        DWORD to_read = (avail > sizeof(buf)) ? (DWORD)sizeof(buf) : avail;
        DWORD nread = 0;
        if (!WinHttpReadData(hRequest, buf, to_read, &nread) || nread == 0) break;
        fwrite(buf, 1, nread, fp);
        downloaded += nread;

        if (total_size > 0) {
            int pct = (int)((downloaded * 100ULL) / total_size);
            if (pct > 100) pct = 100;
            int filled = (pct * 24) / 100;
            char bar[25];
            for (int i = 0; i < 24; i++) bar[i] = (i < filled) ? '#' : '-';
            bar[24] = '\0';
            const char *col = (pct < 35) ? "\x1b[91m" : ((pct < 75) ? "\x1b[93m" : "\x1b[92m");
            printf("\r  %s%c [%s] %3d%% (%llu KB / %llu KB)\x1b[0m",
                   col, spinner[spin_idx++ & 3], bar, pct,
                   (unsigned long long)(downloaded / 1024),
                   (unsigned long long)(total_size / 1024));
        } else {
            const char *pal[3] = { "\x1b[92m", "\x1b[93m", "\x1b[91m" };
            printf("\r  %s%c Downloading... %llu KB\x1b[0m",
                   pal[spin_idx % 3], spinner[spin_idx & 3],
                   (unsigned long long)(downloaded / 1024));
            spin_idx++;
        }
        fflush(stdout);
        Sleep(25);
    }

    fclose(fp);
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    /* Smooth animated finish through Red -> Yellow -> Green */
    const char *fin_cols[3] = { "\x1b[91m", "\x1b[93m", "\x1b[92m" };
    int fin_pcts[3] = { 33, 68, 100 };
    for (int f = 0; f < 3; f++) {
        int filled = (fin_pcts[f] * 24) / 100;
        char bar[25];
        for (int i = 0; i < 24; i++) bar[i] = (i < filled) ? '#' : '-';
        bar[24] = '\0';
        printf("\r  %s%c [%s] %3d%% (%llu KB)\x1b[0m",
               fin_cols[f], spinner[(spin_idx + f) & 3], bar, fin_pcts[f],
               (unsigned long long)(downloaded / 1024));
        fflush(stdout);
        Sleep(45);
    }
    printf("\n");
    fflush(stdout);
    return 0;
}

static void ds_ensure_dir(const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char old = *p;
            *p = '\0';
            CreateDirectoryA(tmp, NULL);
            *p = old;
        }
    }
    CreateDirectoryA(tmp, NULL);
}

static void ds_list_dir_recursive(const char *dir, const char *prefix, int depth) {
    if (depth > 4) return;
    char pattern[600];
    snprintf(pattern, sizeof(pattern), "%s\\*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
        char full[600], rel[600];
        snprintf(full, sizeof(full), "%s\\%s", dir, fd.cFileName);
        snprintf(rel, sizeof(rel), "%s%s%s", prefix, prefix[0] ? "/" : "", fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            printf("  [DIR]  %s/\n", rel);
            ds_list_dir_recursive(full, rel, depth + 1);
        } else {
            printf("  [FILE] %s (%lu bytes)\n", rel, (unsigned long)fd.nFileSizeLow);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

DS_API int DS_CALL ds_install_pkg(const char *url, const char *custom_name) {
    if (!url || !*url) return -1;

    char clean_url[1024];
    snprintf(clean_url, sizeof(clean_url), "%s", url);
    char *q = strchr(clean_url, '?');
    if (q) *q = '\0';
    size_t ulen = strlen(clean_url);
    while (ulen > 0 && clean_url[ulen - 1] == '/') {
        clean_url[--ulen] = '\0';
    }

    const char *slash = strrchr(clean_url, '/');
    const char *raw_name = (slash && slash[1]) ? (slash + 1) : "downloaded_pkg";

    char pkg_name[256];
    if (custom_name && *custom_name) {
        snprintf(pkg_name, sizeof(pkg_name), "%s", custom_name);
    } else {
        snprintf(pkg_name, sizeof(pkg_name), "%s", raw_name);
        size_t plen = strlen(pkg_name);
        if (plen > 4 && ds_stricmp_ascii(pkg_name + plen - 4, ".git") == 0) {
            pkg_name[plen - 4] = '\0';
        } else if (plen > 4 && ds_stricmp_ascii(pkg_name + plen - 4, ".zip") == 0) {
            pkg_name[plen - 4] = '\0';
        } else {
            char *dot = strrchr(pkg_name, '.');
            if (dot && dot != pkg_name) *dot = '\0';
        }
    }

    char target_dir[512];
    snprintf(target_dir, sizeof(target_dir), "package/pack/%s", pkg_name);
    ds_ensure_dir(target_dir);

    /* Detect GitHub repo URL: https://github.com/<user>/<repo>[.git] */
    const char *gh = strstr(clean_url, "github.com/");
    int is_github_repo = 0;
    char gh_user[128] = {0}, gh_repo[128] = {0};
    if (gh) {
        const char *rest = gh + 11;
        const char *s1 = strchr(rest, '/');
        if (s1 && s1[1] && !strchr(s1 + 1, '/')) {
            size_t ul = (size_t)(s1 - rest);
            if (ul < sizeof(gh_user)) {
                memcpy(gh_user, rest, ul);
                gh_user[ul] = '\0';
                snprintf(gh_repo, sizeof(gh_repo), "%s", s1 + 1);
                size_t rl = strlen(gh_repo);
                if (rl > 4 && ds_stricmp_ascii(gh_repo + rl - 4, ".git") == 0) {
                    gh_repo[rl - 4] = '\0';
                }
                is_github_repo = 1;
            }
        }
    }

    size_t rlen = strlen(raw_name);
    int is_zip = (rlen > 4 && ds_stricmp_ascii(raw_name + rlen - 4, ".zip") == 0);

    if (is_github_repo) {
        char zip_url[1024], tmp_zip[512];
        snprintf(tmp_zip, sizeof(tmp_zip), "package/pack/_%s.zip", pkg_name);
        snprintf(zip_url, sizeof(zip_url), "https://github.com/%s/%s/archive/refs/heads/main.zip", gh_user, gh_repo);
        printf("[daya] Cloning %s -> %s/ ...\n", url, target_dir);
        fflush(stdout);
        if (ds_wget(zip_url, tmp_zip) != 0) {
            snprintf(zip_url, sizeof(zip_url), "https://github.com/%s/%s/archive/refs/heads/master.zip", gh_user, gh_repo);
            if (ds_wget(zip_url, tmp_zip) != 0) {
                printf("[daya] Error: Failed to clone %s\n", url);
                return -1;
            }
        }
        char cmd[1024];
        snprintf(cmd, sizeof(cmd), "tar -xf \"%s\" --strip-components=1 -C \"%s\"", tmp_zip, target_dir);
        int rc = ds_sys(cmd);
        DeleteFileA(tmp_zip);
        if (rc != 0) {
            printf("[daya] Error: Failed to extract archive into %s\n", target_dir);
            return -1;
        }
    } else if (is_zip) {
        char tmp_zip[512];
        snprintf(tmp_zip, sizeof(tmp_zip), "package/pack/_%s.zip", pkg_name);
        printf("[daya] Downloading archive %s -> %s/ ...\n", url, target_dir);
        fflush(stdout);
        if (ds_wget(url, tmp_zip) != 0) {
            printf("[daya] Error: Failed to download %s\n", url);
            return -1;
        }
        char cmd[1024];
        snprintf(cmd, sizeof(cmd), "tar -xf \"%s\" -C \"%s\"", tmp_zip, target_dir);
        int rc = ds_sys(cmd);
        DeleteFileA(tmp_zip);
        if (rc != 0) {
            printf("[daya] Error: Failed to extract archive into %s\n", target_dir);
            return -1;
        }
    } else {
        char out_file[640];
        snprintf(out_file, sizeof(out_file), "%s/%s", target_dir, raw_name);
        printf("[daya] Downloading %s -> %s ...\n", url, out_file);
        fflush(stdout);
        if (ds_wget(url, out_file) != 0) {
            printf("[daya] Error: Failed to download %s\n", url);
            return -1;
        }
    }

    printf("[daya] Installed into %s/:\n", target_dir);
    ds_list_dir_recursive(target_dir, target_dir, 0);
    fflush(stdout);
    return 0;
}

static int ds_file_exists_non_dir(const char *path) {
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
}

DS_API int DS_CALL ds_resolve_import(const char *name, char *out_path, size_t out_cap) {
    if (!name || !*name || !out_path || out_cap == 0) return -1;

    char exe_dir[MAX_PATH] = {0};
    DWORD n = GetModuleFileNameA(NULL, exe_dir, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        char *slash = strrchr(exe_dir, '\\');
        char *fslash = strrchr(exe_dir, '/');
        char *sep = (slash && fslash) ? (slash > fslash ? slash : fslash) : (slash ? slash : fslash);
        if (sep) *sep = '\0';
        else exe_dir[0] = '\0';
    } else {
        exe_dir[0] = '\0';
    }

    const char *bases[2] = { "", exe_dir };
    for (int b = 0; b < 2; b++) {
        if (b == 1 && !bases[1][0]) continue;
        char prefix[MAX_PATH + 2];
        if (bases[b][0]) snprintf(prefix, sizeof(prefix), "%s/", bases[b]);
        else prefix[0] = '\0';

        char candidates[11][768];
        snprintf(candidates[0], 768, "%spackage/pack/%s/main.dya", prefix, name);
        snprintf(candidates[1], 768, "%spackage/pack/%s/index.dya", prefix, name);
        snprintf(candidates[2], 768, "%spackage/pack/%s/%s.dya", prefix, name, name);
        snprintf(candidates[3], 768, "%spackage/pack/%s.dya", prefix, name);
        snprintf(candidates[4], 768, "%spackage/pack/%s", prefix, name);
        snprintf(candidates[5], 768, "%spackage/pak/%s/main.dya", prefix, name);
        snprintf(candidates[6], 768, "%spackage/pak/%s/index.dya", prefix, name);
        snprintf(candidates[7], 768, "%spackage/pak/%s/%s.dya", prefix, name, name);
        snprintf(candidates[8], 768, "%spackage/pak/%s.dya", prefix, name);
        snprintf(candidates[9], 768, "%s%s.dya", prefix, name);
        snprintf(candidates[10], 768, "%s%s", prefix, name);

        for (int i = 0; i < 11; i++) {
            if (ds_file_exists_non_dir(candidates[i])) {
                snprintf(out_path, out_cap, "%s", candidates[i]);
                return 0;
            }
        }
    }
    return -1;
}


/* ------------------------------------------------------------------------- */
/* SQLite Terminal Table Viewer                                              */
/* ------------------------------------------------------------------------- */

static int ds_print_sqlite_table(sqlite3 *db, const char *sql) {
    if (!db || !sql) return -1;
    const char *actual_sql = sql;
    if (ds_stricmp_ascii(sql, "TABLES") == 0) {
        actual_sql = "SELECT name AS table_name, type FROM sqlite_master WHERE type IN ('table','view') ORDER BY name";
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, actual_sql, -1, &stmt, NULL) != SQLITE_OK) {
        printf("[SQLite Error] %s\n", sqlite3_errmsg(db));
        fflush(stdout);
        return -1;
    }

    int ncols = sqlite3_column_count(stmt);
    if (ncols <= 0) {
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        return 0;
    }

    int widths[64];
    char *headers[64];
    if (ncols > 64) ncols = 64;
    for (int c = 0; c < ncols; c++) {
        const char *cn = sqlite3_column_name(stmt, c);
        headers[c] = _strdup(cn ? cn : "col");
        widths[c] = (int)strlen(headers[c]);
        if (widths[c] < 3) widths[c] = 3;
    }

    /* Collect up to 200 rows for column-width calculation */
    char *cells[200][64];
    int nrows = 0;
    while (nrows < 200 && sqlite3_step(stmt) == SQLITE_ROW) {
        for (int c = 0; c < ncols; c++) {
            const unsigned char *txt = sqlite3_column_text(stmt, c);
            const char *val = txt ? (const char *)txt : "NULL";
            cells[nrows][c] = _strdup(val);
            int len = (int)strlen(val);
            if (len > 40) len = 40;
            if (len > widths[c]) widths[c] = len;
        }
        nrows++;
    }
    sqlite3_finalize(stmt);

    /* Print border */
    for (int c = 0; c < ncols; c++) {
        putchar('+');
        for (int w = 0; w < widths[c] + 2; w++) putchar('-');
    }
    puts("+");

    /* Print header */
    for (int c = 0; c < ncols; c++) {
        printf("| %-*s ", widths[c], headers[c]);
        free(headers[c]);
    }
    puts("|");

    for (int c = 0; c < ncols; c++) {
        putchar('+');
        for (int w = 0; w < widths[c] + 2; w++) putchar('-');
    }
    puts("+");

    /* Print rows */
    for (int r = 0; r < nrows; r++) {
        for (int c = 0; c < ncols; c++) {
            printf("| %-*.*s ", widths[c], widths[c], cells[r][c] ? cells[r][c] : "");
            free(cells[r][c]);
        }
        puts("|");
    }

    for (int c = 0; c < ncols; c++) {
        putchar('+');
        for (int w = 0; w < widths[c] + 2; w++) putchar('-');
    }
    puts("+");
    printf("(%d row%s)\n", nrows, (nrows == 1) ? "" : "s");
    fflush(stdout);
    return 0;
}

DS_API int DS_CALL ds_db_show(ds_server_t *srv, const char *sql) {
    if (!srv || !srv->db || !sql) {
        printf("[SQLite Error] Database not opened. Use db_open \"path.sqlite\" first.\n");
        fflush(stdout);
        return -1;
    }
    EnterCriticalSection(&srv->db_lock);
    int rc = ds_print_sqlite_table(srv->db, sql);
    LeaveCriticalSection(&srv->db_lock);
    return rc;
}

DS_API int DS_CALL ds_db_cli(const char *db_path, const char *sql) {
    if (!db_path || !*db_path) return -1;
    sqlite3 *db = NULL;
    if (sqlite3_open_v2(db_path, &db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK) {
        printf("[SQLite Error] Cannot open %s\n", db_path);
        if (db) sqlite3_close(db);
        return -1;
    }
    int rc = ds_print_sqlite_table(db, (sql && *sql) ? sql : "TABLES");
    sqlite3_close(db);
    return rc;
}

/* ------------------------------------------------------------------------- */
/* Terminal UI (TUI) Helpers                                                 */
/* ------------------------------------------------------------------------- */

DS_API void DS_CALL ds_tui_cls(void) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    DWORD written = 0;
    if (GetConsoleScreenBufferInfo(hOut, &csbi)) {
        DWORD size = (DWORD)csbi.dwSize.X * (DWORD)csbi.dwSize.Y;
        COORD home = {0, 0};
        FillConsoleOutputCharacterA(hOut, ' ', size, home, &written);
        FillConsoleOutputAttribute(hOut, csbi.wAttributes, size, home, &written);
        SetConsoleCursorPosition(hOut, home);
    } else {
        printf("\x1b[2J\x1b[H");
    }
    fflush(stdout);
}

DS_API void DS_CALL ds_tui_color(int fg) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTextAttribute(hOut, (WORD)(fg & 0xFF));
}

DS_API void DS_CALL ds_tui_box(const char *title, const char *text) {
    const char *t = title ? title : "Daya";
    const char *b = text ? text : "";
    int tlen = (int)strlen(t);
    int blen = (int)strlen(b);
    int w = (tlen > blen ? tlen : blen) + 4;
    if (w < 30) w = 30;

    putchar('+');
    for (int i = 0; i < w; i++) putchar('=');
    puts("+");

    printf("| %-*s |\n", w - 2, t);

    putchar('+');
    for (int i = 0; i < w; i++) putchar('-');
    puts("+");

    printf("| %-*s |\n", w - 2, b);

    putchar('+');
    for (int i = 0; i < w; i++) putchar('=');
    puts("+");
    fflush(stdout);
}

/* ------------------------------------------------------------------------- */
/* Native Win32 GUI Builder                                                  */
/* ------------------------------------------------------------------------- */

#define DS_GUI_MAX_BTNS   32
#define DS_GUI_MAX_INPUTS 16

typedef enum {
    GUI_ACT_MSG = 0,
    GUI_ACT_SQL = 1,
    GUI_ACT_CMD = 2
} ds_gui_act_t;

static HWND g_gui_hwnd = NULL;
static HICON g_app_icon = NULL;
static char g_app_icon_path[MAX_PATH] = {0};
static HWND g_gui_list = NULL;
static HWND g_gui_inputs[DS_GUI_MAX_INPUTS];
static int g_gui_input_count = 0;
static ds_server_t *g_gui_srv = NULL;
static char g_gui_last_query[512] = {0};

static ds_gui_act_t g_gui_btn_act[DS_GUI_MAX_BTNS];
static char g_gui_btn_msgs[DS_GUI_MAX_BTNS][512];
static int g_gui_btn_count = 0;

DS_API int DS_CALL ds_gui_db_refresh(ds_server_t *srv, const char *sql) {
    if (!g_gui_list || !srv || !srv->db || !sql) return -1;
    snprintf(g_gui_last_query, sizeof(g_gui_last_query), "%s", sql);
    SendMessageA(g_gui_list, LB_RESETCONTENT, 0, 0);

    EnterCriticalSection(&srv->db_lock);
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(srv->db, sql, -1, &stmt, NULL) == SQLITE_OK) {
        int ncols = sqlite3_column_count(stmt);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            char row[512];
            row[0] = '\0';
            for (int c = 0; c < ncols; c++) {
                if (c > 0) strncat(row, "  |  ", sizeof(row) - strlen(row) - 1);
                const unsigned char *txt = sqlite3_column_text(stmt, c);
                strncat(row, txt ? (const char *)txt : "NULL", sizeof(row) - strlen(row) - 1);
            }
            SendMessageA(g_gui_list, LB_ADDSTRING, 0, (LPARAM)row);
        }
        sqlite3_finalize(stmt);
    }
    LeaveCriticalSection(&srv->db_lock);
    return 0;
}

static LRESULT CALLBACK ds_gui_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id >= 1000 && id < 1000 + g_gui_btn_count) {
                int idx = id - 1000;
                if (g_gui_btn_act[idx] == GUI_ACT_MSG) {
                    MessageBoxA(hwnd, g_gui_btn_msgs[idx], "Daya GUI", MB_OK | MB_ICONINFORMATION);
                } else if (g_gui_btn_act[idx] == GUI_ACT_CMD) {
                    ds_spawn(g_gui_srv, g_gui_btn_msgs[idx]);
                } else if (g_gui_btn_act[idx] == GUI_ACT_SQL && g_gui_srv && g_gui_srv->db) {
                    EnterCriticalSection(&g_gui_srv->db_lock);
                    sqlite3_stmt *stmt = NULL;
                    if (sqlite3_prepare_v2(g_gui_srv->db, g_gui_btn_msgs[idx], -1, &stmt, NULL) == SQLITE_OK) {
                        int pcount = sqlite3_bind_parameter_count(stmt);
                        for (int p = 0; p < pcount && p < g_gui_input_count; p++) {
                            char val[256] = {0};
                            GetWindowTextA(g_gui_inputs[p], val, sizeof(val));
                            sqlite3_bind_text(stmt, p + 1, val, -1, SQLITE_TRANSIENT);
                        }
                        sqlite3_step(stmt);
                        sqlite3_finalize(stmt);
                    }
                    LeaveCriticalSection(&g_gui_srv->db_lock);
                    for (int p = 0; p < g_gui_input_count; p++) {
                        SetWindowTextA(g_gui_inputs[p], "");
                    }
                    if (g_gui_last_query[0]) {
                        ds_gui_db_refresh(g_gui_srv, g_gui_last_query);
                    }
                }
            }
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

DS_API void DS_CALL ds_gui_msgbox(const char *title, const char *text) {
    MessageBoxA(NULL, text ? text : "", title ? title : "Daya", MB_OK | MB_ICONINFORMATION);
}

DS_API int DS_CALL ds_gui_window(const char *title, int width, int height) {
    HINSTANCE hInst = GetModuleHandleA(NULL);
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = ds_gui_wndproc;
    wc.hInstance = hInst;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "DayaGuiWindowClass";
    RegisterClassA(&wc);

    g_gui_btn_count = 0;
    g_gui_input_count = 0;
    g_gui_list = NULL;
    g_gui_last_query[0] = '\0';
    if (width <= 0) width = 560;
    if (height <= 0) height = 420;

    g_gui_hwnd = CreateWindowExA(
        0, "DayaGuiWindowClass", title ? title : "Daya App",
        WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, width, height,
        NULL, NULL, hInst, NULL
    );
    if (g_gui_hwnd) {
        if (g_app_icon_path[0]) {
            ds_gui_icon(g_app_icon_path);
        } else if (GetFileAttributesA("icon/icon.ico") != INVALID_FILE_ATTRIBUTES) {
            ds_gui_icon("icon/icon.ico");
        }
    }
    return g_gui_hwnd ? 0 : -1;
}

DS_API int DS_CALL ds_gui_panel(const char *title, int x, int y, int w, int h) {
    if (!g_gui_hwnd) return -1;
    HWND ctrl = CreateWindowExA(
        0, "BUTTON", title ? title : "",
        WS_VISIBLE | WS_CHILD | BS_GROUPBOX,
        x, y, w > 0 ? w : 300, h > 0 ? h : 120,
        g_gui_hwnd, NULL, GetModuleHandleA(NULL), NULL
    );
    if (ctrl) SendMessageA(ctrl, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return ctrl ? 0 : -1;
}

DS_API int DS_CALL ds_gui_label(const char *text, int x, int y, int w, int h) {
    if (!g_gui_hwnd) return -1;
    HWND ctrl = CreateWindowExA(
        0, "STATIC", text ? text : "",
        WS_VISIBLE | WS_CHILD,
        x, y, w > 0 ? w : 300, h > 0 ? h : 24,
        g_gui_hwnd, NULL, GetModuleHandleA(NULL), NULL
    );
    if (ctrl) SendMessageA(ctrl, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return ctrl ? 0 : -1;
}

DS_API int DS_CALL ds_gui_input(const char *placeholder, int x, int y, int w, int h) {
    if (!g_gui_hwnd || g_gui_input_count >= DS_GUI_MAX_INPUTS) return -1;
    HWND ctrl = CreateWindowExA(
        WS_EX_CLIENTEDGE, "EDIT", placeholder ? placeholder : "",
        WS_VISIBLE | WS_CHILD | ES_AUTOHSCROLL,
        x, y, w > 0 ? w : 200, h > 0 ? h : 26,
        g_gui_hwnd, NULL, GetModuleHandleA(NULL), NULL
    );
    if (!ctrl) return -1;
    SendMessageA(ctrl, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    g_gui_inputs[g_gui_input_count++] = ctrl;
    return g_gui_input_count - 1;
}

DS_API int DS_CALL ds_gui_list(int x, int y, int w, int h) {
    if (!g_gui_hwnd) return -1;
    g_gui_list = CreateWindowExA(
        WS_EX_CLIENTEDGE, "LISTBOX", "",
        WS_VISIBLE | WS_CHILD | WS_VSCROLL | LBS_NOINTEGRALHEIGHT,
        x, y, w > 0 ? w : 400, h > 0 ? h : 180,
        g_gui_hwnd, NULL, GetModuleHandleA(NULL), NULL
    );
    if (g_gui_list) SendMessageA(g_gui_list, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return g_gui_list ? 0 : -1;
}

DS_API int DS_CALL ds_gui_button(const char *text, int x, int y, int w, int h, const char *msg) {
    if (!g_gui_hwnd || g_gui_btn_count >= DS_GUI_MAX_BTNS) return -1;
    int id = 1000 + g_gui_btn_count;
    g_gui_btn_act[g_gui_btn_count] = GUI_ACT_MSG;
    snprintf(g_gui_btn_msgs[g_gui_btn_count], 512, "%s", msg ? msg : "Button clicked!");
    g_gui_btn_count++;

    HWND ctrl = CreateWindowExA(
        0, "BUTTON", text ? text : "OK",
        WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
        x, y, w > 0 ? w : 120, h > 0 ? h : 32,
        g_gui_hwnd, (HMENU)(INT_PTR)id, GetModuleHandleA(NULL), NULL
    );
    if (ctrl) SendMessageA(ctrl, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return ctrl ? 0 : -1;
}

DS_API int DS_CALL ds_gui_btn_sql(ds_server_t *srv, const char *text, int x, int y, int w, int h, const char *sql) {
    if (!g_gui_hwnd || g_gui_btn_count >= DS_GUI_MAX_BTNS) return -1;
    g_gui_srv = srv;
    int id = 1000 + g_gui_btn_count;
    g_gui_btn_act[g_gui_btn_count] = GUI_ACT_SQL;
    snprintf(g_gui_btn_msgs[g_gui_btn_count], 512, "%s", sql ? sql : "");
    g_gui_btn_count++;

    HWND ctrl = CreateWindowExA(
        0, "BUTTON", text ? text : "Save",
        WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
        x, y, w > 0 ? w : 120, h > 0 ? h : 32,
        g_gui_hwnd, (HMENU)(INT_PTR)id, GetModuleHandleA(NULL), NULL
    );
    if (ctrl) SendMessageA(ctrl, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return ctrl ? 0 : -1;
}

DS_API int DS_CALL ds_gui_btn_cmd(const char *text, int x, int y, int w, int h, const char *cmd) {
    if (!g_gui_hwnd || g_gui_btn_count >= DS_GUI_MAX_BTNS) return -1;
    int id = 1000 + g_gui_btn_count;
    g_gui_btn_act[g_gui_btn_count] = GUI_ACT_CMD;
    snprintf(g_gui_btn_msgs[g_gui_btn_count], 512, "%s", cmd ? cmd : "");
    g_gui_btn_count++;

    HWND ctrl = CreateWindowExA(
        0, "BUTTON", text ? text : "Run",
        WS_VISIBLE | WS_CHILD | BS_PUSHBUTTON,
        x, y, w > 0 ? w : 120, h > 0 ? h : 32,
        g_gui_hwnd, (HMENU)(INT_PTR)id, GetModuleHandleA(NULL), NULL
    );
    if (ctrl) SendMessageA(ctrl, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return ctrl ? 0 : -1;
}

DS_API void DS_CALL ds_auto_dev(ds_server_t *srv) {
    if (!srv) return;
    if (GetFileAttributesA("artisan") != INVALID_FILE_ATTRIBUTES) {
        ds_spawn(srv, "php artisan serve --host=127.0.0.1 --port=8000");
    }
    if (GetFileAttributesA("package.json") != INVALID_FILE_ATTRIBUTES) {
        ds_spawn(srv, "npm run dev -- --host 127.0.0.1 --port 5173");
    }
}

DS_API int DS_CALL ds_gui_icon(const char *icon_path) {
    if (!icon_path || !*icon_path) return -1;
    snprintf(g_app_icon_path, sizeof(g_app_icon_path), "%s", icon_path);
    HICON hIcon = (HICON)LoadImageA(NULL, icon_path, IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE);
    if (!hIcon) return -2;
    g_app_icon = hIcon;
    if (g_gui_hwnd) {
        SendMessageA(g_gui_hwnd, WM_SETICON, ICON_BIG, (LPARAM)hIcon);
        SendMessageA(g_gui_hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hIcon);
    }
    return 0;
}

DS_API int DS_CALL ds_gui_show(void) {
    if (!g_gui_hwnd) return -1;
    ShowWindow(g_gui_hwnd, SW_SHOW);
    UpdateWindow(g_gui_hwnd);
    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    g_gui_hwnd = NULL;
    return 0;
}

static int ds_find_webview_browser(char *out_path, size_t cap) {
    const char *candidates[] = {
        "C:\\Program Files (x86)\\Microsoft\\Edge\\Application\\msedge.exe",
        "C:\\Program Files\\Microsoft\\Edge\\Application\\msedge.exe",
        "C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe",
        "C:\\Program Files (x86)\\Google\\Chrome\\Application\\chrome.exe"
    };
    for (int i = 0; i < 4; i++) {
        if (GetFileAttributesA(candidates[i]) != INVALID_FILE_ATTRIBUTES) {
            snprintf(out_path, cap, "%s", candidates[i]);
            return 0;
        }
    }
    return -1;
}

DS_API int DS_CALL ds_gui_webview(const char *title, const char *url, int width, int height) {
    (void)title;
    if (!url || !*url) return -1;
    if (width <= 0) width = 1024;
    if (height <= 0) height = 700;

    char browser[MAX_PATH];
    if (ds_find_webview_browser(browser, sizeof(browser)) != 0) {
        /* Fallback: open default browser */
        ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
        return 0;
    }

    char temp_dir[MAX_PATH];
    GetTempPathA(sizeof(temp_dir), temp_dir);
    char profile_dir[MAX_PATH];
    snprintf(profile_dir, sizeof(profile_dir), "%sDayaWebViewProfile", temp_dir);
    CreateDirectoryA(profile_dir, NULL);

    char cmd[2048];
    snprintf(
        cmd, sizeof(cmd),
        "\"%s\" --app=\"%s\" --window-size=%d,%d --user-data-dir=\"%s\" --no-first-run --no-default-browser-check",
        browser, url, width, height, profile_dir
    );

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        return -2;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Standalone .dya -> .exe Builder                                           */
/* ------------------------------------------------------------------------- */

#pragma pack(push, 1)
typedef struct {
    WORD idReserved;
    WORD idType;
    WORD idCount;
} DS_ICONDIR;

typedef struct {
    BYTE bWidth;
    BYTE bHeight;
    BYTE bColorCount;
    BYTE bReserved;
    WORD wPlanes;
    WORD wBitCount;
    DWORD dwBytesInRes;
    DWORD dwImageOffset;
} DS_ICONDIRENTRY;

typedef struct {
    BYTE bWidth;
    BYTE bHeight;
    BYTE bColorCount;
    BYTE bReserved;
    WORD wPlanes;
    WORD wBitCount;
    DWORD dwBytesInRes;
    WORD nID;
} DS_GRPICONDIRENTRY;
#pragma pack(pop)

static int ds_embed_exe_icon(const char *exe_path, const char *ico_path) {
    if (GetFileAttributesA(ico_path) == INVALID_FILE_ATTRIBUTES) return -1;
    FILE *fp = fopen(ico_path, "rb");
    if (!fp) return -2;
    fseek(fp, 0, SEEK_END);
    long fsz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsz <= (long)sizeof(DS_ICONDIR) || fsz > 1048576) {
        fclose(fp);
        return -3;
    }
    BYTE *buf = (BYTE *)malloc((size_t)fsz);
    if (!buf) { fclose(fp); return -4; }
    fread(buf, 1, (size_t)fsz, fp);
    fclose(fp);

    DS_ICONDIR *dir = (DS_ICONDIR *)buf;
    if (dir->idReserved != 0 || dir->idType != 1 || dir->idCount == 0) {
        free(buf);
        return -5;
    }
    WORD count = dir->idCount;
    if (count > 16) count = 16;
    DS_ICONDIRENTRY *entries = (DS_ICONDIRENTRY *)(buf + sizeof(DS_ICONDIR));

    HANDLE hRes = BeginUpdateResourceA(exe_path, FALSE);
    if (!hRes) { free(buf); return -6; }

    size_t grp_sz = sizeof(DS_ICONDIR) + count * sizeof(DS_GRPICONDIRENTRY);
    BYTE *grp = (BYTE *)calloc(1, grp_sz);
    DS_ICONDIR *gdir = (DS_ICONDIR *)grp;
    gdir->idReserved = 0;
    gdir->idType = 1;
    gdir->idCount = count;
    DS_GRPICONDIRENTRY *gentries = (DS_GRPICONDIRENTRY *)(grp + sizeof(DS_ICONDIR));

    for (WORD i = 0; i < count; i++) {
        DWORD off = entries[i].dwImageOffset;
        DWORD rsz = entries[i].dwBytesInRes;
        if ((long)(off + rsz) > fsz) continue;
        UpdateResourceA(hRes, RT_ICON, MAKEINTRESOURCEA(i + 1), MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL), buf + off, rsz);
        gentries[i].bWidth = entries[i].bWidth;
        gentries[i].bHeight = entries[i].bHeight;
        gentries[i].bColorCount = entries[i].bColorCount;
        gentries[i].bReserved = entries[i].bReserved;
        gentries[i].wPlanes = entries[i].wPlanes;
        gentries[i].wBitCount = entries[i].wBitCount;
        gentries[i].dwBytesInRes = rsz;
        gentries[i].nID = (WORD)(i + 1);
    }

    UpdateResourceA(hRes, RT_GROUP_ICON, MAKEINTRESOURCEA(1), MAKELANGID(LANG_NEUTRAL, SUBLANG_NEUTRAL), grp, (DWORD)grp_sz);
    BOOL ok = EndUpdateResourceA(hRes, FALSE);
    free(grp);
    free(buf);
    return ok ? 0 : -7;
}

static int ds_patch_pe_subsystem(const char *exe_path, WORD subsystem) {
    FILE *fp = fopen(exe_path, "r+b");
    if (!fp) return -1;

    IMAGE_DOS_HEADER dos;
    if (fread(&dos, sizeof(dos), 1, fp) != 1 || dos.e_magic != IMAGE_DOS_SIGNATURE) {
        fclose(fp);
        return -2;
    }
    if (fseek(fp, dos.e_lfanew, SEEK_SET) != 0) {
        fclose(fp);
        return -3;
    }

    DWORD pe_sig = 0;
    IMAGE_FILE_HEADER fh;
    if (fread(&pe_sig, sizeof(pe_sig), 1, fp) != 1 || pe_sig != IMAGE_NT_SIGNATURE ||
        fread(&fh, sizeof(fh), 1, fp) != 1) {
        fclose(fp);
        return -4;
    }

    /* Offset of Subsystem inside IMAGE_OPTIONAL_HEADER64 / 32 is 68 bytes */
    long subsys_offset = dos.e_lfanew + 4 + (long)sizeof(IMAGE_FILE_HEADER) + 68;
    if (fseek(fp, subsys_offset, SEEK_SET) != 0) {
        fclose(fp);
        return -5;
    }
    if (fwrite(&subsystem, sizeof(WORD), 1, fp) != 1) {
        fclose(fp);
        return -6;
    }
    fclose(fp);
    return 0;
}

DS_API int DS_CALL ds_build_exe_full(const char *dya_path, const char *out_exe, const char *mode, const char *icon_path) {
    if (!dya_path || !*dya_path) return -1;

    char self_path[MAX_PATH];
    if (GetModuleFileNameA(NULL, self_path, MAX_PATH) == 0) return -2;

    char derived_out[MAX_PATH];
    if (!out_exe || !*out_exe) {
        snprintf(derived_out, sizeof(derived_out), "%s", dya_path);
        char *dot = strrchr(derived_out, '.');
        if (dot) *dot = '\0';
        strncat(derived_out, ".exe", sizeof(derived_out) - strlen(derived_out) - 1);
        out_exe = derived_out;
    }

    FILE *f_dya = fopen(dya_path, "rb");
    if (!f_dya) {
        printf("[build] Error: Cannot open %s\n", dya_path);
        return -3;
    }
    fseek(f_dya, 0, SEEK_END);
    long dya_len = ftell(f_dya);
    fseek(f_dya, 0, SEEK_SET);
    if (dya_len <= 0 || dya_len > 32767) {
        fclose(f_dya);
        printf("[build] Error: Invalid .dya size (%ld bytes)\n", dya_len);
        return -4;
    }
    char *dya_buf = (char *)malloc((size_t)dya_len);
    if (!dya_buf) {
        fclose(f_dya);
        return -5;
    }
    fread(dya_buf, 1, (size_t)dya_len, f_dya);
    fclose(f_dya);

    if (!CopyFileA(self_path, out_exe, FALSE)) {
        free(dya_buf);
        printf("[build] Error: Cannot create %s\n", out_exe);
        return -6;
    }

    const char *ico = (icon_path && *icon_path) ? icon_path : "icon/icon.ico";
    if (GetFileAttributesA(ico) != INVALID_FILE_ATTRIBUTES) {
        if (ds_embed_exe_icon(out_exe, ico) == 0) {
            printf("[build] Embedded icon: %s\n", ico);
        }
    }

    int is_gui = 0;
    if (mode && (ds_stricmp_ascii(mode, "gui") == 0 ||
                 ds_stricmp_ascii(mode, "web") == 0 ||
                 ds_stricmp_ascii(mode, "electron") == 0)) {
        is_gui = 1;
        if (ds_patch_pe_subsystem(out_exe, IMAGE_SUBSYSTEM_WINDOWS_GUI) != 0) {
            printf("[build] Warning: Failed to patch PE GUI subsystem\n");
        }
    }

    FILE *f_out = fopen(out_exe, "ab");
    if (!f_out) {
        free(dya_buf);
        return -7;
    }
    uint64_t sz = (uint64_t)dya_len;
    fwrite(dya_buf, 1, (size_t)dya_len, f_out);
    fwrite(&sz, sizeof(uint64_t), 1, f_out);
    fwrite("DAYAEXEC", 1, 8, f_out);
    fclose(f_out);
    free(dya_buf);

    printf("[build] Success: Built %s (%s mode, %ld bytes embedded)\n",
           out_exe, is_gui ? "GUI (no console)" : "Terminal", dya_len);
    fflush(stdout);
    return 0;
}

DS_API int DS_CALL ds_build_exe_mode(const char *dya_path, const char *out_exe, const char *mode) {
    return ds_build_exe_full(dya_path, out_exe, mode, NULL);
}

DS_API int DS_CALL ds_build_exe(const char *dya_path, const char *out_exe) {
    return ds_build_exe_mode(dya_path, out_exe, "terminal");
}


/* ------------------------------------------------------------------------- */
/* Llama.cpp Server & AI Chat Response                                       */
/* ------------------------------------------------------------------------- */

static uint16_t g_llama_port = 8080;
static char g_llama_reply[8192];

DS_API int DS_CALL ds_llama_start(ds_server_t *srv, const char *model_path, uint16_t port) {
    if (port == 0) port = 8080;
    g_llama_port = port;

    char cmd[1024];
    if (model_path && *model_path) {
        snprintf(cmd, sizeof(cmd),
                 "llama-server -m \"%s\" --host 127.0.0.1 --port %u",
                 model_path, (unsigned)port);
    } else {
        snprintf(cmd, sizeof(cmd),
                 "llama-server --host 127.0.0.1 --port %u",
                 (unsigned)port);
    }

    if (srv) {
        ds_proxy(srv, "/llama", "127.0.0.1", port);
    }
    return ds_spawn(srv, cmd);
}

static void ds_unescape_json_into(const char *src, const char *end, char *dst, size_t cap) {
    size_t i = 0;
    while (src < end && i + 1 < cap) {
        if (*src == '\\' && src + 1 < end) {
            src++;
            if (*src == 'n') dst[i++] = '\n';
            else if (*src == 'r') dst[i++] = '\r';
            else if (*src == 't') dst[i++] = '\t';
            else dst[i++] = *src;
            src++;
        } else {
            dst[i++] = *src++;
        }
    }
    dst[i] = '\0';
}

DS_API const char * DS_CALL ds_llama_ask(const char *host, uint16_t port, const char *prompt) {
    if (!host || !*host) host = "127.0.0.1";
    if (port == 0) port = g_llama_port ? g_llama_port : 8080;
    if (!prompt) prompt = "";

    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        snprintf(g_llama_reply, sizeof(g_llama_reply), "[Llama Error] Socket creation failed");
        return g_llama_reply;
    }

    DWORD timeout_ms = 10000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout_ms, sizeof(timeout_ms));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout_ms, sizeof(timeout_ms));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, host, &addr.sin_addr) != 1 ||
        connect(s, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR) {
        closesocket(s);
        snprintf(
            g_llama_reply, sizeof(g_llama_reply),
            "[Llama Offline] Server not running at http://%s:%u (start with llama_start \"model.gguf\" %u)",
            host, (unsigned)port, (unsigned)port
        );
        return g_llama_reply;
    }

    ds_strbuf_t body = {0};
    const char *p1 = "{\"messages\":[{\"role\":\"user\",\"content\":";
    const char *p2 = "}],\"temperature\":0.7,\"max_tokens\":256}";
    ds_sb_append(&body, p1, strlen(p1));
    ds_sb_append_json_str(&body, prompt);
    ds_sb_append(&body, p2, strlen(p2));

    char hdr[512];
    int hlen = snprintf(
        hdr, sizeof(hdr),
        "POST /v1/chat/completions HTTP/1.1\r\n"
        "Host: %s:%u\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n\r\n",
        host, (unsigned)port, body.len
    );

    send(s, hdr, hlen, 0);
    if (body.data && body.len > 0) {
        send(s, body.data, (int)body.len, 0);
    }
    free(body.data);

    ds_strbuf_t resp = {0};
    char tmp[4096];
    int rcv = 0;
    while ((rcv = recv(s, tmp, sizeof(tmp), 0)) > 0) {
        ds_sb_append(&resp, tmp, (size_t)rcv);
    }
    closesocket(s);

    if (!resp.data || resp.len == 0) {
        free(resp.data);
        snprintf(g_llama_reply, sizeof(g_llama_reply), "[Llama Error] Empty response");
        return g_llama_reply;
    }

    char *json_start = strstr(resp.data, "\r\n\r\n");
    json_start = json_start ? (json_start + 4) : resp.data;

    const char *c_key = strstr(json_start, "\"content\"");
    if (c_key) {
        const char *p = c_key + 9;
        while (*p && *p != ':') p++;
        if (*p == ':') p++;
        while (*p && (*p == ' ' || *p == '\t')) p++;
        if (*p == '"') {
            p++;
            const char *end = p;
            while (*end && !(*end == '"' && *(end - 1) != '\\')) end++;
            ds_unescape_json_into(p, end, g_llama_reply, sizeof(g_llama_reply));
            free(resp.data);
            return g_llama_reply;
        }
    }

    snprintf(g_llama_reply, sizeof(g_llama_reply), "%.*s", (int)(sizeof(g_llama_reply) - 1), json_start);
    free(resp.data);
    return g_llama_reply;
}

typedef struct ds_llama_route_cfg {
    char host[128];
    uint16_t port;
} ds_llama_route_cfg_t;

static void DS_CALL ds_api_llama_handler(ds_req_t *req, ds_res_t *res, void *ud) {
    ds_llama_route_cfg_t *cfg = (ds_llama_route_cfg_t *)ud;
    size_t blen = 0;
    const char *body = ds_req_body(req, &blen);
    char prompt[2048];
    ds_extract_json_field(body, blen, "prompt", prompt, sizeof(prompt));
    if (!prompt[0]) {
        snprintf(prompt, sizeof(prompt), "Hello");
    }
    const char *reply = ds_llama_ask(cfg ? cfg->host : "127.0.0.1", cfg ? cfg->port : 8080, prompt);

    ds_strbuf_t sb = {0};
    ds_sb_append(&sb, "{\"ok\":true,\"reply\":", 19);
    ds_sb_append_json_str(&sb, reply);
    ds_sb_append(&sb, "}", 1);
    ds_res_send(res, 200, "application/json; charset=utf-8", sb.data ? sb.data : "{}", sb.len);
    free(sb.data);
}

DS_API int DS_CALL ds_route_llama(ds_server_t *srv, const char *path, const char *host, uint16_t port) {
    if (!srv || !path) return -1;
    ds_llama_route_cfg_t *cfg = (ds_llama_route_cfg_t *)calloc(1, sizeof(ds_llama_route_cfg_t));
    if (!cfg) return -1;
    snprintf(cfg->host, sizeof(cfg->host), "%s", (host && *host) ? host : "127.0.0.1");
    cfg->port = port ? port : 8080;
    return ds_route(srv, "POST", path, ds_api_llama_handler, cfg);
}


/* ------------------------------------------------------------------------- */
/* TUI Cursor, Non-blocking Key Poll, Chart SVG & File Preview               */
/* ------------------------------------------------------------------------- */

DS_API void DS_CALL ds_tui_at(int x, int y, const char *text) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    COORD pos = { (SHORT)(x < 0 ? 0 : x), (SHORT)(y < 0 ? 0 : y) };
    SetConsoleCursorPosition(hOut, pos);
    if (text) printf("%s", text);
    fflush(stdout);
}

DS_API int DS_CALL ds_key_poll(void) {
    if (_kbhit()) {
        int c = _getch();
        if (c == 0 || c == 224) {
            int ext = _getch();
            return 1000 + ext;
        }
        return c;
    }
    return 0;
}

DS_API int DS_CALL ds_chart_svg(const char *out_path, const char *title, const char *labels_csv, const char *values_csv) {
    if (!out_path || !*out_path || !labels_csv || !values_csv) return -1;

    char dir_buf[MAX_PATH];
    snprintf(dir_buf, sizeof(dir_buf), "%s", out_path);
    char *s1 = strrchr(dir_buf, '/');
    char *s2 = strrchr(dir_buf, '\\');
    char *sep = (s1 > s2) ? s1 : s2;
    if (sep && sep != dir_buf) {
        *sep = '\0';
        ds_ensure_dir(dir_buf);
    }

    char lbuf[1024], vbuf[1024];
    snprintf(lbuf, sizeof(lbuf), "%s", labels_csv);
    snprintf(vbuf, sizeof(vbuf), "%s", values_csv);

    char *labels[32];
    double vals[32];
    int n = 0;

    char *ctx1 = NULL, *ctx2 = NULL;
    char *tok_l = strtok_s(lbuf, ",", &ctx1);
    char *tok_v = strtok_s(vbuf, ",", &ctx2);
    double max_val = 1.0;

    while (tok_l && tok_v && n < 32) {
        while (*tok_l == ' ') tok_l++;
        while (*tok_v == ' ') tok_v++;
        labels[n] = tok_l;
        vals[n] = atof(tok_v);
        if (vals[n] > max_val) max_val = vals[n];
        n++;
        tok_l = strtok_s(NULL, ",", &ctx1);
        tok_v = strtok_s(NULL, ",", &ctx2);
    }
    if (n == 0) return -2;

    FILE *fp = fopen(out_path, "wb");
    if (!fp) return -3;

    int W = 760, H = 420;
    int pad_l = 64, pad_r = 32, pad_t = 64, pad_b = 64;
    int plot_w = W - pad_l - pad_r;
    int plot_h = H - pad_t - pad_b;
    const char *palette[] = { "#6366f1", "#22d3ee", "#10b981", "#f59e0b", "#ec4899", "#8b5cf6" };

    fprintf(fp,
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%d\" height=\"%d\" viewBox=\"0 0 %d %d\">\n"
        "  <defs>\n"
        "    <linearGradient id=\"bg\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\">\n"
        "      <stop offset=\"0%%\" stop-color=\"#0f172a\"/>\n"
        "      <stop offset=\"100%%\" stop-color=\"#1e1b4b\"/>\n"
        "    </linearGradient>\n"
        "  </defs>\n"
        "  <rect width=\"%d\" height=\"%d\" rx=\"16\" fill=\"url(#bg)\"/>\n"
        "  <text x=\"%d\" y=\"38\" fill=\"#f8fafc\" font-family=\"Segoe UI, sans-serif\" font-size=\"20\" font-weight=\"700\">%s</text>\n",
        W, H, W, H, W, H, pad_l, title ? title : "Daya Statistics Chart"
    );

    /* Horizontal grid lines */
    for (int g = 0; g <= 4; g++) {
        int gy = pad_t + (plot_h * g) / 4;
        double gval = max_val * (1.0 - (double)g / 4.0);
        fprintf(fp,
            "  <line x1=\"%d\" y1=\"%d\" x2=\"%d\" y2=\"%d\" stroke=\"#334155\" stroke-dasharray=\"4 4\"/>\n"
            "  <text x=\"%d\" y=\"%d\" text-anchor=\"end\" fill=\"#94a3b8\" font-family=\"Segoe UI, sans-serif\" font-size=\"12\">%.0f</text>\n",
            pad_l, gy, W - pad_r, gy, pad_l - 10, gy + 4, gval
        );
    }

    int slot = plot_w / n;
    int bar_w = (slot * 60) / 100;
    if (bar_w < 16) bar_w = 16;
    if (bar_w > 72) bar_w = 72;

    for (int i = 0; i < n; i++) {
        int bh = (int)((vals[i] / max_val) * (double)plot_h);
        if (bh < 2 && vals[i] > 0) bh = 2;
        int bx = pad_l + i * slot + (slot - bar_w) / 2;
        int by = pad_t + plot_h - bh;
        const char *col = palette[i % 6];

        fprintf(fp,
            "  <rect x=\"%d\" y=\"%d\" width=\"%d\" height=\"%d\" rx=\"8\" fill=\"%s\"/>\n"
            "  <text x=\"%d\" y=\"%d\" text-anchor=\"middle\" fill=\"#e2e8f0\" font-family=\"Segoe UI, sans-serif\" font-size=\"13\" font-weight=\"600\">%.0f</text>\n"
            "  <text x=\"%d\" y=\"%d\" text-anchor=\"middle\" fill=\"#cbd5e1\" font-family=\"Segoe UI, sans-serif\" font-size=\"13\">%s</text>\n",
            bx, by, bar_w, bh, col,
            bx + bar_w / 2, by - 8, vals[i],
            bx + bar_w / 2, pad_t + plot_h + 24, labels[i]
        );
    }

    fprintf(fp, "</svg>\n");
    fclose(fp);
    printf("[chart] Generated %s (%d bars)\n", out_path, n);
    fflush(stdout);
    return 0;
}

DS_API int DS_CALL ds_preview(const char *path_or_url) {
    if (!path_or_url || !*path_or_url) return -1;
    ShellExecuteA(NULL, "open", path_or_url, NULL, NULL, SW_SHOWNORMAL);
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Native Win32 2D Game Canvas (Double-Buffered GDI)                         */
/* ------------------------------------------------------------------------- */

static HWND g_game_hwnd = NULL;
static HDC g_game_memdc = NULL;
static HBITMAP g_game_bmp = NULL;
static int g_game_w = 640;
static int g_game_h = 480;
static int g_game_running = 0;
static int g_game_last_key = 0;

static LRESULT CALLBACK ds_game_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_KEYDOWN:
            g_game_last_key = (int)wp;
            return 0;
        case WM_KEYUP:
            if (g_game_last_key == (int)wp) g_game_last_key = 0;
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (g_game_memdc) {
                BitBlt(hdc, 0, 0, g_game_w, g_game_h, g_game_memdc, 0, 0, SRCCOPY);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CLOSE:
        case WM_DESTROY:
            g_game_running = 0;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

DS_API int DS_CALL ds_game_win(const char *title, int width, int height) {
    HINSTANCE hInst = GetModuleHandleA(NULL);
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = ds_game_wndproc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "DayaGameCanvasClass";
    RegisterClassA(&wc);

    g_game_w = (width > 0) ? width : 640;
    g_game_h = (height > 0) ? height : 480;
    g_game_last_key = 0;

    RECT rc = { 0, 0, g_game_w, g_game_h };
    AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX, FALSE);

    g_game_hwnd = CreateWindowExA(
        0, "DayaGameCanvasClass", title ? title : "Daya Game",
        (WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX) | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, hInst, NULL
    );
    if (!g_game_hwnd) return -1;
    const char *ico = g_app_icon_path[0] ? g_app_icon_path : "icon/icon.ico";
    if (GetFileAttributesA(ico) != INVALID_FILE_ATTRIBUTES) {
        HICON hIcon = (HICON)LoadImageA(NULL, ico, IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE);
        if (hIcon) {
            SendMessageA(g_game_hwnd, WM_SETICON, ICON_BIG, (LPARAM)hIcon);
            SendMessageA(g_game_hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hIcon);
        }
    }

    HDC hdc = GetDC(g_game_hwnd);
    g_game_memdc = CreateCompatibleDC(hdc);
    g_game_bmp = CreateCompatibleBitmap(hdc, g_game_w, g_game_h);
    SelectObject(g_game_memdc, g_game_bmp);
    ReleaseDC(g_game_hwnd, hdc);

    g_game_running = 1;
    return 0;
}

DS_API void DS_CALL ds_game_clear(int r, int g, int b) {
    if (!g_game_memdc) return;
    HBRUSH br = CreateSolidBrush(RGB(r & 255, g & 255, b & 255));
    RECT rc = { 0, 0, g_game_w, g_game_h };
    FillRect(g_game_memdc, &rc, br);
    DeleteObject(br);
}

DS_API void DS_CALL ds_game_rect(int x, int y, int w, int h, int r, int g, int b) {
    if (!g_game_memdc) return;
    HBRUSH br = CreateSolidBrush(RGB(r & 255, g & 255, b & 255));
    RECT rc = { x, y, x + w, y + h };
    FillRect(g_game_memdc, &rc, br);
    DeleteObject(br);
}

DS_API void DS_CALL ds_game_text(int x, int y, const char *text, int r, int g, int b) {
    if (!g_game_memdc || !text) return;
    SetBkMode(g_game_memdc, TRANSPARENT);
    SetTextColor(g_game_memdc, RGB(r & 255, g & 255, b & 255));
    TextOutA(g_game_memdc, x, y, text, (int)strlen(text));
}

DS_API int DS_CALL ds_game_present(void) {
    if (!g_game_hwnd) return 0;
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            g_game_running = 0;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    if (!g_game_running) {
        if (g_game_bmp) { DeleteObject(g_game_bmp); g_game_bmp = NULL; }
        if (g_game_memdc) { DeleteDC(g_game_memdc); g_game_memdc = NULL; }
        if (g_game_hwnd) { DestroyWindow(g_game_hwnd); g_game_hwnd = NULL; }
        return 0;
    }
    HDC hdc = GetDC(g_game_hwnd);
    BitBlt(hdc, 0, 0, g_game_w, g_game_h, g_game_memdc, 0, 0, SRCCOPY);
    ReleaseDC(g_game_hwnd, hdc);
    return 1;
}

DS_API int DS_CALL ds_game_key(void) {
    return g_game_last_key;
}


/* ------------------------------------------------------------------------- */
/* Multimedia: Audio, Video & GDI+ Images (PNG, JPG, JPEG, BMP, GIF, TIFF)   */
/* ------------------------------------------------------------------------- */

typedef struct {
    UINT32 GdiplusVersion;
    void *DebugEventCallback;
    BOOL SuppressBackgroundThread;
    BOOL SuppressExternalCodecs;
} DS_GdiplusStartupInput;

extern int WINAPI GdiplusStartup(ULONG_PTR *token, const DS_GdiplusStartupInput *input, void *output);
extern int WINAPI GdipCreateFromHDC(HDC hdc, void **graphics);
extern int WINAPI GdipDeleteGraphics(void *graphics);
extern int WINAPI GdipLoadImageFromFile(const WCHAR *filename, void **image);
extern int WINAPI GdipDisposeImage(void *image);
extern int WINAPI GdipDrawImageRectI(void *graphics, void *image, int x, int y, int width, int height);

static ULONG_PTR g_gdip_token = 0;

static void ds_ensure_gdiplus(void) {
    if (!g_gdip_token) {
        DS_GdiplusStartupInput in = { 1, NULL, FALSE, FALSE };
        GdiplusStartup(&g_gdip_token, &in, NULL);
    }
}

#define DS_IMG_CACHE_MAX 32
typedef struct {
    char path[MAX_PATH];
    void *gp_img;
} ds_img_cache_t;

static ds_img_cache_t g_img_cache[DS_IMG_CACHE_MAX];
static int g_img_cache_count = 0;

static void *ds_load_gp_image_cached(const char *path) {
    if (!path || !*path) return NULL;
    ds_ensure_gdiplus();
    for (int i = 0; i < g_img_cache_count; i++) {
        if (strcmp(g_img_cache[i].path, path) == 0) {
            return g_img_cache[i].gp_img;
        }
    }
    wchar_t wpath[MAX_PATH];
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, MAX_PATH) == 0) return NULL;
    void *img = NULL;
    if (GdipLoadImageFromFile(wpath, &img) != 0 || !img) return NULL;
    if (g_img_cache_count < DS_IMG_CACHE_MAX) {
        snprintf(g_img_cache[g_img_cache_count].path, MAX_PATH, "%s", path);
        g_img_cache[g_img_cache_count].gp_img = img;
        g_img_cache_count++;
    }
    return img;
}

DS_API int DS_CALL ds_game_image(const char *path, int x, int y, int w, int h) {
    if (!g_game_memdc || !path) return -1;
    void *img = ds_load_gp_image_cached(path);
    if (!img) return -2;
    void *gfx = NULL;
    if (GdipCreateFromHDC(g_game_memdc, &gfx) != 0 || !gfx) return -3;
    GdipDrawImageRectI(gfx, img, x, y, w > 0 ? w : 32, h > 0 ? h : 32);
    GdipDeleteGraphics(gfx);
    return 0;
}

static DWORD WINAPI ds_beep_thread(LPVOID param) {
    DWORD packed = (DWORD)(ULONG_PTR)param;
    DWORD freq = (packed >> 16) & 0xFFFF;
    DWORD ms = packed & 0xFFFF;
    if (freq < 37) freq = 440;
    if (ms < 10) ms = 60;
    Beep(freq, ms);
    return 0;
}

DS_API void DS_CALL ds_game_beep(int freq, int ms) {
    DWORD packed = (((DWORD)(freq & 0xFFFF)) << 16) | ((DWORD)(ms & 0xFFFF));
    HANDLE h = CreateThread(NULL, 0, ds_beep_thread, (LPVOID)(ULONG_PTR)packed, 0, NULL);
    if (h) CloseHandle(h);
}

DS_API int DS_CALL ds_audio_play(const char *path) {
    if (!path || !*path) return -1;
    mciSendStringA("close daya_bgm", NULL, 0, NULL);
    char cmd[MAX_PATH + 64];
    snprintf(cmd, sizeof(cmd), "open \"%s\" alias daya_bgm", path);
    if (mciSendStringA(cmd, NULL, 0, NULL) != 0) {
        /* Fallback to PlaySoundA for WAV */
        return PlaySoundA(path, NULL, SND_FILENAME | SND_ASYNC) ? 0 : -2;
    }
    mciSendStringA("play daya_bgm", NULL, 0, NULL);
    return 0;
}

DS_API void DS_CALL ds_audio_stop(void) {
    mciSendStringA("stop daya_bgm", NULL, 0, NULL);
    mciSendStringA("close daya_bgm", NULL, 0, NULL);
    PlaySoundA(NULL, NULL, 0);
}

DS_API int DS_CALL ds_video_play(const char *path, int width, int height) {
    if (!path || !*path) return -1;
    char tmp_dir[MAX_PATH], html_path[MAX_PATH], abs_vid[MAX_PATH];
    GetTempPathA(sizeof(tmp_dir), tmp_dir);
    snprintf(html_path, sizeof(html_path), "%sdaya_video_player.html", tmp_dir);
    if (GetFullPathNameA(path, MAX_PATH, abs_vid, NULL) == 0) {
        snprintf(abs_vid, sizeof(abs_vid), "%s", path);
    }
    for (char *p = abs_vid; *p; p++) {
        if (*p == '\\') *p = '/';
    }

    FILE *fp = fopen(html_path, "wb");
    if (!fp) return -2;
    fprintf(fp,
        "<!DOCTYPE html><html><body style=\"margin:0;background:#000;display:flex;align-items:center;justify-content:center;height:100vh;\">"
        "<video src=\"file:///%s\" controls autoplay style=\"max-width:100%%;max-height:100%%;\"></video>"
        "</body></html>",
        abs_vid
    );
    fclose(fp);

    char url[MAX_PATH + 16];
    snprintf(url, sizeof(url), "file:///%s", html_path);
    return ds_gui_webview("Daya Video Player", url, width > 0 ? width : 860, height > 0 ? height : 540);
}

DS_API int DS_CALL ds_gui_image(const char *path, int x, int y, int w, int h) {
    if (!g_gui_hwnd || !path) return -1;
    void *img = ds_load_gp_image_cached(path);
    if (!img) return -2;
    HDC hdc = GetDC(g_gui_hwnd);
    if (!hdc) return -3;
    void *gfx = NULL;
    if (GdipCreateFromHDC(hdc, &gfx) == 0 && gfx) {
        GdipDrawImageRectI(gfx, img, x, y, w > 0 ? w : 64, h > 0 ? h : 64);
        GdipDeleteGraphics(gfx);
    }
    ReleaseDC(g_gui_hwnd, hdc);
    return 0;
}


/* ------------------------------------------------------------------------- */
/* Text-to-Speech (TTS) via Windows System.Speech                            */
/* ------------------------------------------------------------------------- */

DS_API int DS_CALL ds_tts_speak(const char *text) {
    if (!text || !*text) return -1;
    char safe[1024];
    size_t j = 0;
    for (size_t i = 0; text[i] && j + 2 < sizeof(safe); i++) {
        if (text[i] == '\'' || text[i] == '"' || text[i] == '`') {
            safe[j++] = ' ';
        } else {
            safe[j++] = text[i];
        }
    }
    safe[j] = '\0';

    char cmd[1536];
    snprintf(
        cmd, sizeof(cmd),
        "powershell -NoProfile -WindowStyle Hidden -Command \"Add-Type -AssemblyName System.Speech; (New-Object System.Speech.Synthesis.SpeechSynthesizer).Speak('%s')\"",
        safe
    );

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        return -2;
    }
    WaitForSingleObject(pi.hProcess, 15000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}


/* ------------------------------------------------------------------------- */
/* Windows Explorer File Association & Icon for .dya                         */
/* ------------------------------------------------------------------------- */

static int ds_reg_set_str(HKEY root, const char *subkey, const char *val) {
    HKEY hk = NULL;
    if (RegCreateKeyExA(root, subkey, 0, NULL, 0, KEY_WRITE, NULL, &hk, NULL) != ERROR_SUCCESS) {
        return -1;
    }
    LSTATUS rc = RegSetValueExA(hk, "", 0, REG_SZ, (const BYTE *)val, (DWORD)(strlen(val) + 1));
    RegCloseKey(hk);
    return (rc == ERROR_SUCCESS) ? 0 : -2;
}

DS_API int DS_CALL ds_register_dya_assoc(void) {
    char exe_path[MAX_PATH];
    if (GetModuleFileNameA(NULL, exe_path, MAX_PATH) == 0) return -1;

    char ico_path[MAX_PATH];
    if (GetFullPathNameA("icon\\icon.ico", MAX_PATH, ico_path, NULL) == 0 ||
        GetFileAttributesA(ico_path) == INVALID_FILE_ATTRIBUTES) {
        snprintf(ico_path, sizeof(ico_path), "%s,0", exe_path);
    }

    char open_cmd[MAX_PATH + 32];
    snprintf(open_cmd, sizeof(open_cmd), "\"%s\" \"%%1\"", exe_path);

    if (ds_reg_set_str(HKEY_CURRENT_USER, "Software\\Classes\\.dya", "DayaScript") != 0) return -2;
    if (ds_reg_set_str(HKEY_CURRENT_USER, "Software\\Classes\\DayaScript", "Daya Script (.dya)") != 0) return -3;
    if (ds_reg_set_str(HKEY_CURRENT_USER, "Software\\Classes\\DayaScript\\DefaultIcon", ico_path) != 0) return -4;
    if (ds_reg_set_str(HKEY_CURRENT_USER, "Software\\Classes\\DayaScript\\shell\\open\\command", open_cmd) != 0) return -5;

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    printf("[daya] Registered .dya file icon & association:\n");
    printf("  Icon : %s\n", ico_path);
    printf("  Open : %s\n", open_cmd);
    fflush(stdout);
    return 0;
}
