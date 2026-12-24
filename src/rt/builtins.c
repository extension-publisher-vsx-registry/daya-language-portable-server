/* Built-in functions, command keywords and value methods. */
static int64_t g_arr[4096];

/* X(name, min args, max args, flags) */
#define C BI_COMMAND
#define V (BI_COMMAND | BI_VALUE)
#define BUILTINS(X) \
  /* classic Daya commands */ \
  X(input,0,1,V) X(len,1,1,V) X(rand,1,1,V) X(file_read,1,1,V) X(llama_ask,3,3,V) X(arr_get,1,1,V) \
  X(key_poll,0,0,V) X(game_present,0,0,V) X(game_key,0,0,V) X(m_sqrt,1,1,V) X(m_sin,1,1,V) X(m_cos,1,1,V) \
  X(m_tan,1,1,V) X(m_log,1,1,V) X(m_pow,2,2,V) X(m_fact,1,1,V) X(pc_ram,0,0,V) X(pc_disk,0,0,V) X(pc_battery,0,0,V) \
  X(pc_uptime,0,0,V) X(fs_exists,1,1,V) X(sec_hash,1,1,V) X(sec_uuid,0,0,V) X(sec_b64e,1,1,V) X(sec_b64d,1,1,V) \
  X(file_write,2,2,C) X(sys,1,1,C) X(spawn,1,1,C) X(sleep,1,1,C) X(arr_set,2,2,C) \
  X(srv_html,2,2,C) X(srv_text,2,2,C) X(srv_json,2,2,C) X(srv_dir,2,2,C) X(srv_stats,0,1,C) X(srv_listen,1,1,C) \
  X(srv_listen_bg,1,1,C) X(srv_public,1,1,C) X(srv_public_bg,1,1,C) X(srv_proxy,3,3,C) X(srv_db,2,2,C) X(srv_db_post,2,2,C) \
  X(srv_network,0,1,C) X(srv_net_tools,0,0,C) X(srv_auto_dev,0,0,C) X(srv_llama,3,3,C) \
  X(db_open,1,1,C) X(db_exec,1,1,C) X(db_show,1,2,C) X(net_ping,1,1,C) X(net_check,2,2,C) X(fw_status,1,1,C) X(fw_allow,1,1,C) \
  X(wget,2,2,C) X(cls,0,0,C) X(color,1,1,C) X(box,2,2,C) X(gui_msg,2,2,C) X(gui_win,3,3,C) X(gui_label,5,5,C) \
  X(gui_btn,6,6,C) X(gui_show,0,0,C) X(gui_web,4,4,C) X(gui_panel,5,5,C) X(gui_input,5,5,C) X(gui_list,4,4,C) \
  X(gui_db_refresh,1,1,C) X(gui_btn_sql,6,6,C) X(gui_btn_cmd,6,6,C) X(gui_icon,1,1,C) X(gui_image,5,5,C) \
  X(llama_start,2,2,C) X(chart_svg,4,4,C) X(preview,1,1,C) X(tui_at,3,3,C) X(game_win,3,3,C) X(game_clear,3,3,C) \
  X(game_rect,7,7,C) X(game_text,6,6,C) X(game_image,5,5,C) X(game_beep,2,2,C) X(audio_play,1,1,C) X(audio_stop,0,0,C) \
  X(video_play,3,3,C) X(tts_speak,1,1,C) X(pc_health,0,0,C) X(anim_spin,2,2,C) X(anim_bar,2,2,C) X(anim_type,2,2,C) \
  X(anim_rainbow,1,1,C) X(fs_mkdir,1,1,C) X(fs_copy,2,2,C) X(fs_rm,1,1,C) X(fs_ls,1,1,C) \
  X(tui_rgb,3,3,C) X(tui_bgrgb,3,3,C) X(tui_reset,0,0,C) X(tui_header,5,5,C) X(tui_card,5,5,C) X(tui_badge,4,4,C) X(tui_line,3,3,C) \
  /* Python-style functions (call with parentheses) */ \
  X(str,0,1,0) X(int,0,1,0) X(float,0,1,0) X(bool,0,1,0) X(type,1,1,0) X(abs,1,1,0) X(min,1,64,0) X(max,1,64,0) \
  X(sum,1,1,0) X(sorted,1,2,0) X(reversed,1,1,0) X(range,1,3,0) X(enumerate,1,2,0) X(zip,2,8,0) X(list,0,1,0) X(dict,0,1,0) \
  X(round,1,2,0) X(ord,1,1,0) X(chr,1,1,0) X(any,1,1,0) X(all,1,1,0) X(map,2,2,0) X(filter,2,2,0) \
  X(sqrt,1,1,0) X(pow,2,2,0) X(sin,1,1,0) X(cos,1,1,0) X(tan,1,1,0) X(log,1,2,0) X(floor,1,1,0) X(ceil,1,1,0) X(pi,0,0,0) \
  X(random,0,0,0) X(randint,2,2,0) X(choice,1,1,0) X(shuffle,1,1,0) \
  X(time,0,0,0) X(now,0,1,0) X(exit,0,1,0) X(args,0,0,0) X(getenv,1,2,0) X(setenv,2,2,0) X(platform,0,0,0) X(daya_exe,0,0,0) \
  X(read_file,1,1,0) X(write_file,2,2,0) X(append_file,2,2,0) X(exists,1,1,0) X(isdir,1,1,0) X(listdir,0,1,0) \
  X(mkdir,1,1,0) X(remove,1,1,0) X(rename,2,2,0) X(cwd,0,0,0) X(chdir,1,1,0) \
  X(json_parse,1,1,0) X(json_dump,1,1,0) X(http_get,1,1,0) X(http_post,2,2,0) X(shell,1,1,0) \
  X(db_query,1,2,0) X(db_run,1,2,0) X(artisan,1,1,0) X(npm_install,0,1,0) X(npm_run,1,2,0) X(npm_patch,0,1,0) \
  /* Daya 3.0: API, HTTP client, security */ \
  X(api_get,2,2,0) X(api_post,2,2,0) X(api_put,2,2,0) X(api_patch,2,2,0) X(api_delete,2,2,0) X(api_route,3,3,0) X(api_cors,0,1,0) \
  X(reply,1,3,0) X(http_request,2,4,0) X(url_encode,1,1,0) X(sha256,1,1,0) X(hmac_sha256,2,2,0) X(random_token,0,1,0) \
  X(secure_randint,2,2,0) X(password_hash,1,1,0) X(password_verify,2,2,0) X(jwt_sign,2,3,0) X(jwt_verify,2,2,0)

enum {
#define X(n, a, b, f) B_##n,
    BUILTINS(X)
#undef X
    B__COUNT
};
static const struct { const char *name; int min, max, flags; } g_bi[] = {
#define X(n, a, b, f) { #n, a, b, f },
    BUILTINS(X)
#undef X
};
#undef C
#undef V
static int bi_lookup(const char *name, int *min, int *max, int *flags) {
    if (!name) return -1;
    Sym *s = intern(name);
    if (s->builtin == -1) {
        s->builtin = -2;
        for (int i = 0; i < B__COUNT; i++) if (!strcmp(g_bi[i].name, name)) { s->builtin = i; break; }
    }
    if (s->builtin < 0) return -1;
    *min = g_bi[s->builtin].min; *max = g_bi[s->builtin].max; *flags = g_bi[s->builtin].flags;
    return s->builtin;
}

/* ---------------------------------------------------------------- JSON */
static void json_dump_value(Buf *b, Value v, int depth) {
    if (depth > 64) rt_error("json_dump: structure is too deep");
    if (v.t == V_NIL) buf_str(b, "null");
    else if (v.t == V_STR) buf_json_str(b, v.u.o->s);
    else if (v.t == V_LIST || v.t == V_DICT) {
        buf_str(b, v.t == V_LIST ? "[" : "{");
        for (size_t i = 0; i < v.u.o->n; i++) {
            if (i) buf_str(b, ",");
            if (v.t == V_DICT) { buf_json_str(b, cstr(v.u.o->keys[i])); buf_str(b, ":"); }
            json_dump_value(b, v.u.o->items[i], depth + 1);
        }
        buf_str(b, v.t == V_LIST ? "]" : "}");
    } else if (v.t == V_FLT && !isfinite(v.u.f)) buf_str(b, "null");
    else val_to_buf(b, v, 0, 0);
}
static void jws(const char **p) { while (isspace((unsigned char)**p)) (*p)++; }
static void utf8_put(Buf *b, unsigned c) {
    char t[4]; int n;
    if (c < 0x80) t[0] = (char)c, n = 1;
    else if (c < 0x800) t[0] = (char)(0xC0 | c >> 6), t[1] = (char)(0x80 | (c & 63)), n = 2;
    else if (c < 0x10000) t[0] = (char)(0xE0 | c >> 12), t[1] = (char)(0x80 | ((c >> 6) & 63)), t[2] = (char)(0x80 | (c & 63)), n = 3;
    else t[0] = (char)(0xF0 | c >> 18), t[1] = (char)(0x80 | ((c >> 12) & 63)), t[2] = (char)(0x80 | ((c >> 6) & 63)), t[3] = (char)(0x80 | (c & 63)), n = 4;
    buf_add(b, t, (size_t)n);
}
static int hex4(const char *p, unsigned *out) {
    unsigned v = 0;
    for (int i = 0; i < 4; i++) { int h = hexv((unsigned char)p[i]); if (h < 0) return 0; v = v * 16 + (unsigned)h; }
    *out = v; return 1;
}
static Value json_read(const char **p, int depth) {
    jws(p);
    if (depth > 64) rt_error("json_parse: too deep");
    if (**p == '"') {
        Buf b = {0}; buf_add(&b, "", 0); (*p)++;
        while (**p && **p != '"') {
            if (**p == '\\' && (*p)[1]) {
                (*p)++; char e = *(*p)++;
                if (e == 'u') {
                    unsigned c, lo;
                    if (!hex4(*p, &c)) { free(b.p); rt_error("json_parse: bad \\u escape"); }
                    *p += 4;
                    if (c >= 0xD800 && c < 0xDC00 && (*p)[0] == '\\' && (*p)[1] == 'u' && hex4(*p + 2, &lo)) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); *p += 6; }
                    utf8_put(&b, c);
                } else {
                    char c = e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == 'b' ? '\b' : e == 'f' ? '\f' : e;
                    buf_add(&b, &c, 1);
                }
            } else buf_add(&b, (*p)++, 1);
        }
        if (**p != '"') { free(b.p); rt_error("json_parse: unterminated string"); }
        (*p)++;
        Value r = V_STRN_(b.p, b.n); free(b.p); return r;
    }
    if (**p == '[' || **p == '{') {
        int obj = **p == '{'; char close = obj ? '}' : ']'; (*p)++;
        Value r = obj ? V_DICT_() : V_LIST_();
        jws(p);
        if (**p == close) { (*p)++; return r; }
        for (;;) {
            if (obj) {
                Value k = json_read(p, depth + 1); jws(p);
                if (**p != ':') rt_error("json_parse: expected ':'");
                (*p)++; dict_set(r, k, json_read(p, depth + 1));
            } else list_push(r, json_read(p, depth + 1));
            jws(p);
            if (**p == ',') { (*p)++; continue; }
            if (**p == close) { (*p)++; return r; }
            rt_error("json_parse: expected ',' or '%c'", close);
        }
    }
    if (!strncmp(*p, "true", 4)) { *p += 4; return V_INT_(1); }
    if (!strncmp(*p, "false", 5)) { *p += 5; return V_INT_(0); }
    if (!strncmp(*p, "null", 4)) { *p += 4; return V_NIL_(); }
    char *e; double d = strtod(*p, &e);
    if (e == *p) rt_error("json_parse: invalid JSON");
    int flt = 0; for (const char *q = *p; q < e; q++) if (strchr(".eE", *q)) flt = 1;
    Value r = flt ? V_FLT_(d) : V_INT_((int64_t)strtoll(*p, NULL, 10));
    *p = e; return r;
}

/* ---------------------------------------------------------------- helpers */
static Value as_list(Value v) {
    Value r = V_LIST_();
    if (v.t == V_LIST) for (size_t i = 0; i < v.u.o->n; i++) list_push(r, v.u.o->items[i]);
    else if (v.t == V_DICT) for (size_t i = 0; i < v.u.o->n; i++) list_push(r, v.u.o->keys[i]);
    else if (v.t == V_STR) for (size_t i = 0; i < v.u.o->n; i++) list_push(r, V_STRN_(v.u.o->s + i, 1));
    else rt_error("value is not iterable");
    return r;
}
static int sort_cmp(const void *a, const void *b) { return val_cmp(*(const Value *)a, *(const Value *)b); }
static void sort_list(Value l, int reverse) {
    if (l.u.o->n) qsort(l.u.o->items, l.u.o->n, sizeof(Value), sort_cmp);
    if (reverse) for (size_t i = 0; i < l.u.o->n / 2; i++) { Value t = l.u.o->items[i]; l.u.o->items[i] = l.u.o->items[l.u.o->n - 1 - i]; l.u.o->items[l.u.o->n - 1 - i] = t; }
}
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static Value b64_encode(const char *s, size_t n) {
    Buf b = {0}; buf_add(&b, "", 0);
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = (unsigned)(unsigned char)s[i] << 16;
        if (i + 1 < n) v |= (unsigned)(unsigned char)s[i + 1] << 8;
        if (i + 2 < n) v |= (unsigned char)s[i + 2];
        char o[4] = { B64[v >> 18 & 63], B64[v >> 12 & 63], i + 1 < n ? B64[v >> 6 & 63] : '=', i + 2 < n ? B64[v & 63] : '=' };
        buf_add(&b, o, 4);
    }
    Value r = V_STRN_(b.p, b.n); free(b.p); return r;
}
static Value b64_decode(const char *s) {
    Buf b = {0}; buf_add(&b, "", 0); unsigned v = 0; int bits = 0;
    for (; *s && *s != '='; s++) {
        const char *q = strchr(B64, *s); if (!q) continue;
        v = v << 6 | (unsigned)(q - B64); bits += 6;
        if (bits >= 8) { bits -= 8; char c = (char)(v >> bits & 255); buf_add(&b, &c, 1); }
    }
    Value r = V_STRN_(b.p, b.n); free(b.p); return r;
}
static int copy_file(const char *a, const char *b) {
    size_t n; char *d = read_all(a, &n); if (!d) return 0;
    int ok = write_all(b, d, n, "wb"); free(d); return ok;
}
static int bind_values(sqlite3_stmt *st, Value p) {
    if (p.t == V_NIL) return 1;
    if (p.t != V_LIST) rt_error("SQL parameters must be a list");
    for (size_t i = 0; i < p.u.o->n; i++) {
        Value v = p.u.o->items[i]; int k = (int)i + 1, rc;
        if (v.t == V_INT) rc = sqlite3_bind_int64(st, k, v.u.i);
        else if (v.t == V_FLT) rc = sqlite3_bind_double(st, k, v.u.f);
        else if (v.t == V_NIL) rc = sqlite3_bind_null(st, k);
        else rc = sqlite3_bind_text(st, k, cstr(v), -1, SQLITE_TRANSIENT);
        if (rc != SQLITE_OK) return 0;
    }
    return 1;
}
static Value db_select(const char *sql, Value params, int want_rows) {
    lock_init();
    if (!g_db) rt_error("database not opened; use db_open \"file.sqlite\"");
    mutex_lock(&g_lock);
    sqlite3_stmt *st = NULL; int rc = sqlite3_prepare_v2(g_db, sql, -1, &st, NULL);
    char err[256] = {0};
    Value rows = V_LIST_();
    if (rc != SQLITE_OK || !bind_values(st, params)) snprintf(err, sizeof err, "%s", sqlite3_errmsg(g_db));
    else {
        while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
            Value d = V_DICT_();
            for (int c = 0; c < sqlite3_column_count(st); c++) {
                int t = sqlite3_column_type(st, c);
                Value v = t == SQLITE_INTEGER ? V_INT_(sqlite3_column_int64(st, c)) : t == SQLITE_FLOAT ? V_FLT_(sqlite3_column_double(st, c))
                        : t == SQLITE_NULL ? V_NIL_() : V_STR_((const char *)sqlite3_column_text(st, c));
                dict_set(d, V_STR_(sqlite3_column_name(st, c)), v);
            }
            list_push(rows, d);
        }
        if (rc != SQLITE_DONE) snprintf(err, sizeof err, "%s", sqlite3_errmsg(g_db));
    }
    int changes = sqlite3_changes(g_db);
    sqlite3_finalize(st); mutex_unlock(&g_lock);
    if (err[0]) rt_error("SQL: %s", err);
    return want_rows ? rows : V_INT_(changes);
}
static int port_arg(Value v) {
    int64_t p = to_int(v);
    if (p < 1 || p > 65535) rt_error("invalid port %lld", (long long)p);
    return (int)p;
}
static const char *npm_dir(void) { const char *d = find_project("package.json"); return d ? d : "."; }
static int run_in(const char *dir, const char *cmd) {
    char old[2048]; if (!getcwd(old, sizeof old)) return -1;
    if (chdir(dir)) return -1;
    int rc = shell_run(cmd);
    if (chdir(old)) return -1;
    return rc;
}
static int safe_word(const char *s) {
    for (; *s; s++) if (!isalnum((unsigned char)*s) && !strchr(" :-_=./", *s)) return 0;
    return 1;
}
static void rgb_seq(int layer, Value *a) { printf("\x1b[%d;2;%d;%d;%dm", layer, (int)(to_int(a[0]) & 255), (int)(to_int(a[1]) & 255), (int)(to_int(a[2]) & 255)); }

/* ---------------------------------------------------------------- dispatch */
static Value api_builtin(int id, Value *a, int n);
static void il_acquire(void);
static Value builtin_call(int id, Value *a, int n) {
#define S(i) cstr(a[i])
#define I(i) to_int(a[i])
#define II(i) ((int)to_int(a[i]))
#define F(i) to_flt(a[i])
    switch (id) {
    case B_input: {
        char *l = read_line(n ? S(0) : NULL), *e = NULL;
        Value r;
        long long v = strtoll(l, &e, 10);
        if (*l && e && !*e && !(l[0] == '0' && l[1])) r = V_INT_(v); else r = V_STR_(l);
        free(l); return r; }
    case B_len:
        if (a[0].t == V_STR || a[0].t == V_LIST || a[0].t == V_DICT) return V_INT_((int64_t)a[0].u.o->n);
        return V_INT_((int64_t)strlen(S(0)));
    case B_rand: return V_INT_(I(0) > 0 ? (int64_t)((((uint64_t)rand() << 30) ^ ((uint64_t)rand() << 15) ^ (uint64_t)rand()) % (uint64_t)I(0)) : 0);
    case B_file_read: case B_read_file: {
        size_t len; char *d = read_all(S(0), &len);
        if (!d) { if (id == B_read_file) rt_error("cannot read '%s'", S(0)); return V_STR_(""); }
        Value r = V_STRN_(d, len); free(d); return r; }
    case B_file_write: case B_write_file: case B_append_file: {
        Value t = to_str(a[1]);
        int ok = write_all(S(0), t.u.o->s, t.u.o->n, id == B_append_file ? "ab" : "wb");
        if (!ok && id != B_file_write) rt_error("cannot write '%s'", S(0));
        return V_INT_(ok); }
    case B_llama_ask: { Buf b = {0}; llama_ask(S(0), port_arg(a[1]), S(2), &b); Value r = V_STR_(b.p); free(b.p); return r; }
    case B_arr_get: return V_INT_(g_arr[I(0) & 4095]);
    case B_arr_set: g_arr[I(0) & 4095] = I(1); return V_NIL_();
    case B_key_poll: return V_INT_(key_poll());
    case B_game_present: return V_INT_(game_present());
    case B_game_key: return V_INT_(game_key());
    case B_m_sqrt: return V_INT_(I(0) > 0 ? llround(sqrt((double)I(0))) : 0);
    case B_m_sin: return V_INT_(llround(sin(I(0) * M_PI / 180) * 1000));
    case B_m_cos: return V_INT_(llround(cos(I(0) * M_PI / 180) * 1000));
    case B_m_tan: return V_INT_(llround(tan(I(0) * M_PI / 180) * 1000));
    case B_m_log: return V_INT_(I(0) > 0 ? llround(log((double)I(0)) * 1000) : 0);
    case B_m_pow: return I(1) < 0 ? V_INT_(0) : binop("**", V_INT_(I(0)), V_INT_(I(1)));
    case B_m_fact: { int64_t r = 1; for (int64_t i = 2; i <= I(0) && i <= 20; i++) r *= i; return V_INT_(r); }
    case B_pc_ram: return V_INT_(hw_ram_percent());
    case B_pc_disk: return V_INT_(hw_disk_free_gb());
    case B_pc_battery: return V_INT_(hw_battery());
    case B_pc_uptime: return V_INT_(hw_uptime_min());
    case B_pc_health:
        printf("OS      : %s (%s)\nRAM     : %lld%% used\nDisk    : %lld GB free\nUptime  : %lld min\n", DAYA_OS, DAYA_ARCH,
               (long long)hw_ram_percent(), (long long)hw_disk_free_gb(), (long long)hw_uptime_min());
        if (hw_battery() >= 0) printf("Battery : %lld%%\n", (long long)hw_battery());
        return V_NIL_();
    case B_fs_exists: case B_exists: return V_INT_(path_exists(S(0)));
    case B_isdir: return V_INT_(is_dir(S(0)));
    case B_sec_hash: {
        const char *s = S(0); uint64_t h1 = 14695981039346656037ULL, h2 = 0x9E3779B97F4A7C15ULL;
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) { h1 = (h1 ^ *p) * 1099511628211ULL; h2 = (h2 * 131) ^ (uint64_t)(*p + 0x55); }
        char t[40]; snprintf(t, sizeof t, "%016llx%016llx", (unsigned long long)h1, (unsigned long long)h2); return V_STR_(t); }
    case B_sec_uuid: {
        unsigned char r[16]; secure_random(r, 16); r[6] = (r[6] & 15) | 64; r[8] = (r[8] & 63) | 128;
        char t[40]; int o = 0;
        for (int i = 0; i < 16; i++) { if (i == 4 || i == 6 || i == 8 || i == 10) t[o++] = '-'; o += snprintf(t + o, 3, "%02x", r[i]); }
        return V_STR_(t); }
    case B_sec_b64e: { Value t = to_str(a[0]); return b64_encode(t.u.o->s, t.u.o->n); }
    case B_sec_b64d: return b64_decode(S(0));
    case B_sys: return V_INT_(shell_run(S(0)));
    case B_shell: {
        Buf o = {0}; buf_add(&o, "", 0);
#ifdef _WIN32
        const char *av[] = { "cmd.exe", "/c", S(0), NULL };
#else
        const char *av[] = { "/bin/sh", "-c", S(0), NULL };
#endif
        run_argv(av, NULL, &o); Value r = V_STRN_(o.p, o.n); free(o.p); return r; }
    case B_spawn: return V_INT_(spawn_bg(S(0), NULL));
    case B_sleep: if (I(0) > 0) { int64_t ms = I(0); il_release(); sleep_ms(ms); il_acquire(); } return V_NIL_();

    case B_srv_html: case B_srv_text: case B_srv_json: {
        const char *path = S(0); Value body = to_str(a[1]);
        Route *r = route_add("GET", path, R_STATIC);
        snprintf(r->type, sizeof r->type, "%s; charset=utf-8", id == B_srv_html ? "text/html" : id == B_srv_json ? "application/json" : "text/plain");
        r->data = strdup(body.u.o->s); r->len = body.u.o->n; return V_NIL_(); }
    case B_srv_dir: {
        if (g_ndirs >= 32) rt_error("too many srv_dir");
        DirMap *d = &g_dirs[g_ndirs];
        snprintf(d->prefix, sizeof d->prefix, "%s", *S(0) ? S(0) : "/"); snprintf(d->dir, sizeof d->dir, "%s", S(1));
        size_t l = strlen(d->prefix); while (l > 1 && d->prefix[l - 1] == '/') d->prefix[--l] = 0;
        g_ndirs++; return V_NIL_(); }
    case B_srv_stats: route_add("GET", n ? S(0) : "/api/stats", R_STATS); return V_NIL_();
    case B_srv_network: route_add("GET", n ? S(0) : "/api/network", R_NETWORK); return V_NIL_();
    case B_srv_net_tools:
        route_add("GET", "/api/net/ping", R_PING); route_add("GET", "/api/net/check", R_CHECK); route_add("GET", "/api/net/firewall", R_FW);
        route_add("GET", "/api/pkg/list", R_PKGLIST); route_add("POST", "/api/pkg/install", R_PKGADD); route_add("POST", "/api/sys/run", R_RUN);
        return V_NIL_();
    case B_srv_db: case B_srv_db_post: {
        Route *r = route_add(id == B_srv_db ? "GET" : "POST", S(0), id == B_srv_db ? R_DBQ : R_DBX);
        r->data = strdup(S(1)); return V_NIL_(); }
    case B_srv_llama: { Route *r = route_add("POST", S(0), R_LLAMA); r->data = strdup(S(1)); r->port = port_arg(a[2]); return V_NIL_(); }
    case B_srv_proxy: {
        if (g_nproxies >= 32) rt_error("too many srv_proxy");
        Proxy *p = &g_proxies[g_nproxies];
        snprintf(p->prefix, sizeof p->prefix, "%s", S(0)); snprintf(p->host, sizeof p->host, "%s", S(1)); p->port = port_arg(a[2]);
        g_nproxies++; return V_NIL_(); }
    case B_srv_listen: server_listen("127.0.0.1", port_arg(a[0]), 1, 0); return V_NIL_();
    case B_srv_listen_bg: return V_INT_(server_listen("127.0.0.1", port_arg(a[0]), 0, 0));
    case B_srv_public: server_listen("0.0.0.0", port_arg(a[0]), 1, 0); return V_NIL_();
    case B_srv_public_bg: return V_INT_(server_listen("0.0.0.0", port_arg(a[0]), 0, 0));
    case B_srv_auto_dev: auto_dev(); return V_NIL_();

    case B_db_open: return V_INT_(db_open_path(S(0)));
    case B_db_exec: {
        lock_init();
        if (!g_db) { puts("[SQLite Error] Database not opened. Use db_open \"path.sqlite\" first."); return V_INT_(0); }
        char *err = NULL; mutex_lock(&g_lock); int rc = sqlite3_exec(g_db, S(0), NULL, NULL, &err); mutex_unlock(&g_lock);
        if (rc != SQLITE_OK) printf("[SQLite Error] %s\n", err ? err : "failed");
        sqlite3_free(err); return V_INT_(rc == SQLITE_OK); }
    case B_db_show:
        lock_init();
        if (n == 2) {
            sqlite3 *d = NULL;
            if (sqlite3_open_v2(S(0), &d, SQLITE_OPEN_READWRITE, NULL) != SQLITE_OK) printf("[SQLite Error] cannot open %s\n", S(0));
            else db_print_table(d, S(1));
            sqlite3_close(d);
        } else { mutex_lock(&g_lock); db_print_table(g_db, S(0)); mutex_unlock(&g_lock); }
        return V_NIL_();
    case B_db_query: return db_select(S(0), n > 1 ? a[1] : V_NIL_(), 1);
    case B_db_run: return db_select(S(0), n > 1 ? a[1] : V_NIL_(), 0);

    case B_net_ping: { Buf o = {0}; int rc = net_ping(S(0), &o); printf("%s[net_ping] %s: %s\n", o.p ? o.p : "", S(0), rc == 0 ? "reachable" : "no reply"); free(o.p); return V_INT_(rc == 0); }
    case B_net_check: {
        sock_t s = tcp_connect(S(0), port_arg(a[1]), 2000);
        printf("[net_check] %s:%lld is %s\n", S(0), (long long)I(1), s != BAD_SOCK ? "OPEN" : "CLOSED");
        if (s != BAD_SOCK) close_sock(s);
        return V_INT_(s != BAD_SOCK); }
    case B_fw_status: { Buf o = {0}; firewall_status(II(0), &o); printf("[fw_status]\n%s", o.p ? o.p : ""); free(o.p); return V_NIL_(); }
    case B_fw_allow: firewall_hint(port_arg(a[0])); return V_NIL_();
    case B_wget: { int rc = curl_fetch("GET", S(0), NULL, S(1), NULL); if (rc) printf("[wget] failed: %s\n", S(0)); return V_INT_(rc == 0); }
    case B_http_get: case B_http_post: {
        const char *body = NULL;
        if (id == B_http_post) { if (a[1].t == V_STR) body = a[1].u.o->s; else { Buf j = {0}; json_dump_value(&j, a[1], 0); body = cstr(V_STR_(j.p)); free(j.p); } }
        Buf o = {0}; buf_add(&o, "", 0);
        for (int i = 0; i < n; i++) protect(a[i]);
        const char *url = S(0);
        il_release(); int rc = curl_fetch(body ? "POST" : "GET", url, body, NULL, &o); il_acquire();
        if (rc) { free(o.p); rt_error("HTTP request failed: %s", S(0)); }
        Value r = V_STRN_(o.p, o.n); free(o.p); return r; }

    case B_cls: fputs("\x1b[2J\x1b[H", stdout); fflush(stdout); return V_NIL_();
    case B_color: set_console_color(II(0)); return V_NIL_();
    case B_box: {
        const char *t = S(0), *s = S(1); int w = (int)(strlen(t) > strlen(s) ? strlen(t) : strlen(s)) + 2;
        printf("+"); for (int i = 0; i < w; i++) printf("-"); printf("+\n| %-*s |\n| %-*s |\n+", w - 2, t, w - 2, s);
        for (int i = 0; i < w; i++) printf("-"); printf("+\n"); return V_NIL_(); }
    case B_tui_at: printf("\x1b[%d;%dH%s\n", II(1) + 1, II(0) + 1, S(2)); fflush(stdout); return V_NIL_();
    case B_tui_rgb: rgb_seq(38, a); return V_NIL_();
    case B_tui_bgrgb: rgb_seq(48, a); return V_NIL_();
    case B_tui_reset: fputs("\x1b[0m", stdout); return V_NIL_();
    case B_tui_header: rgb_seq(38, a + 2); printf("\x1b[1m=== %s ===\x1b[0m\n%s\n", S(0), S(1)); return V_NIL_();
    case B_tui_card: rgb_seq(38, a + 2); printf("| %s\x1b[0m\n|   %s\n", S(0), S(1)); return V_NIL_();
    case B_tui_badge: rgb_seq(48, a + 1); printf("\x1b[30m %s \x1b[0m", S(0)); fflush(stdout); return V_NIL_();
    case B_tui_line: rgb_seq(38, a); for (int i = 0; i < 60; i++) printf("\xe2\x94\x80"); printf("\x1b[0m\n"); return V_NIL_();
    case B_anim_spin: {
        const char *fr = "|/-\\"; int64_t ms = I(1) > 60000 ? 60000 : I(1);
        for (int64_t i = 0; i * 80 < ms; i++) { printf("\r%c %s", fr[i % 4], S(0)); fflush(stdout); sleep_ms(80); }
        printf("\r* %s\n", S(0)); return V_NIL_(); }
    case B_anim_bar: {
        int64_t d = I(1) < 0 ? 0 : I(1) > 1000 ? 1000 : I(1);
        for (int i = 0; i <= 30; i++) { printf("\r%s [", S(0)); for (int k = 0; k < 30; k++) putchar(k < i ? '#' : '.'); printf("] %3d%%", i * 100 / 30); fflush(stdout); sleep_ms(d); }
        putchar('\n'); return V_NIL_(); }
    case B_anim_type: {
        const char *s = S(0); int64_t d = I(1) < 0 ? 0 : I(1) > 1000 ? 1000 : I(1);
        for (; *s; s++) { putchar(*s); if (((unsigned char)s[1] & 0xC0) != 0x80) { fflush(stdout); sleep_ms(d); } }
        putchar('\n'); return V_NIL_(); }
    case B_anim_rainbow: {
        const char *s = S(0); int c = 0; static const int col[6] = { 196, 214, 226, 46, 39, 129 };
        for (; *s; s++) { if (((unsigned char)*s & 0xC0) != 0x80) printf("\x1b[38;5;%dm", col[c++ % 6]); putchar(*s); }
        printf("\x1b[0m\n"); return V_NIL_(); }

    case B_gui_msg: gui_msgbox(S(0), S(1)); return V_NIL_();
    case B_gui_win: gui_window(S(0), II(1), II(2)); return V_NIL_();
    case B_gui_label: case B_gui_panel: case B_gui_input:
        gui_widget(id == B_gui_label ? "label" : id == B_gui_panel ? "panel" : "input", S(0), II(1), II(2), II(3), II(4), -1); return V_NIL_();
    case B_gui_list: gui_widget("list", "", II(0), II(1), II(2), II(3), -1); return V_NIL_();
    case B_gui_btn: case B_gui_btn_sql: case B_gui_btn_cmd:
        gui_widget("button", S(0), II(1), II(2), II(3), II(4), gui_action(id == B_gui_btn ? 0 : id == B_gui_btn_sql ? 1 : 2, S(5))); return V_NIL_();
    case B_gui_db_refresh: snprintf(g_list_sql, sizeof g_list_sql, "%s", S(0)); return V_NIL_();
    case B_gui_image: case B_game_image: {
        image_allow(S(0));
        if (id == B_gui_image) {
            buf_fmt(&g_widgets, "<img style='left:%dpx;top:%dpx;width:%dpx;height:%dpx' src='img?p=", II(1), II(2), II(3), II(4));
            for (const unsigned char *p = (const unsigned char *)S(0); *p; p++) buf_fmt(&g_widgets, "%%%02x", *p);
            buf_str(&g_widgets, "'>");
        } else {
            Buf j = {0}; buf_json_str(&j, S(0));
            game_op("[\"i\",%s,%d,%d,%d,%d]", j.p, II(1), II(2), II(3), II(4)); free(j.p);
        }
        return V_NIL_(); }
    case B_gui_show: gui_show(); return V_NIL_();
    case B_gui_web: gui_web(S(0), S(1), II(2), II(3)); return V_NIL_();
    case B_gui_icon: snprintf(g_icon, sizeof g_icon, "%s", S(0)); return V_NIL_();
    case B_game_win: game_win(S(0), II(1), II(2)); return V_NIL_();
    case B_game_clear: game_op("[\"c\",%d,%d,%d]", II(0), II(1), II(2)); return V_NIL_();
    case B_game_rect: game_op("[\"r\",%d,%d,%d,%d,%d,%d,%d]", II(0), II(1), II(2), II(3), II(4), II(5), II(6)); return V_NIL_();
    case B_game_text: {
        Buf j = {0}; buf_json_str(&j, S(2));
        game_op("[\"t\",%d,%d,%s,%d,%d,%d]", II(0), II(1), j.p, II(3), II(4), II(5)); free(j.p); return V_NIL_(); }
    case B_game_beep: { char t[64]; snprintf(t, sizeof t, "[\"beep\",%d,%d]", II(0), II(1)); game_event(t); return V_NIL_(); }
    case B_audio_play:
        if (g_gui_port && g_is_game) { image_allow(S(0)); Buf j = {0}; buf_str(&j, "[\"audio\","); buf_json_str(&j, S(0)); buf_str(&j, "]"); game_event(j.p); free(j.p); }
        else play_file(S(0));
        return V_NIL_();
    case B_audio_stop:
#ifndef _WIN32
        kill_children(); g_nchildren = 0;
#endif
        return V_NIL_();
    case B_video_play: open_url(S(0)); return V_NIL_();
    case B_preview: open_url(S(0)); return V_NIL_();
    case B_tts_speak: speak(S(0)); return V_NIL_();
    case B_llama_start: {
        if (!program_exists("llama-server")) { puts("[llama] llama-server (llama.cpp) is not installed"); return V_INT_(0); }
        Buf c = {0}; const char *m = S(0);
        if (strpbrk(m, "\"'`$&|;<>")) rt_error("llama_start: unsupported character in model path");
        buf_fmt(&c, "llama-server -m \"%s\" --port %d", m, port_arg(a[1])); int ok = spawn_bg(c.p, NULL); free(c.p); return V_INT_(ok); }
    case B_chart_svg: return V_INT_(chart_svg(S(0), S(1), S(2), S(3)));

    case B_fs_mkdir: case B_mkdir: make_dirs(S(0)); return V_INT_(is_dir(S(0)));
    case B_fs_copy: return V_INT_(copy_file(S(0), S(1)));
    case B_fs_rm: case B_remove: return V_INT_(remove(S(0)) == 0);
    case B_rename: return V_INT_(rename(S(0), S(1)) == 0);
    case B_fs_ls: case B_listdir: {
        DIR *d = opendir(n ? S(0) : "."); struct dirent *e; Value l = V_LIST_();
        if (!d) { if (id == B_listdir) rt_error("cannot open folder"); puts("[fs_ls] cannot open folder"); return V_NIL_(); }
        while ((e = readdir(d))) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) list_push(l, V_STR_(e->d_name));
        closedir(d); sort_list(l, 0);
        if (id == B_listdir) return l;
        for (size_t i = 0; i < l.u.o->n; i++) puts(l.u.o->items[i].u.o->s);
        return V_NIL_(); }
    case B_cwd: { char t[2048]; return V_STR_(getcwd(t, sizeof t) ? t : "."); }
    case B_chdir: return V_INT_(chdir(S(0)) == 0);

    case B_str: return n ? to_str(a[0]) : V_STR_("");
    case B_int:
        if (n && a[0].t == V_STR) { char *e; long long v = strtoll(a[0].u.o->s, &e, 10); while (isspace((unsigned char)*e)) e++; if (*e || e == a[0].u.o->s) rt_error("int(): invalid number '%s'", a[0].u.o->s); return V_INT_(v); }
        return V_INT_(n ? I(0) : 0);
    case B_float:
        if (n && a[0].t == V_STR) { char *e; double v = strtod(a[0].u.o->s, &e); while (isspace((unsigned char)*e)) e++; if (*e || e == a[0].u.o->s) rt_error("float(): invalid number '%s'", a[0].u.o->s); return V_FLT_(v); }
        return V_FLT_(n ? F(0) : 0);
    case B_bool: return V_INT_(n && truthy(a[0]));
    case B_type: { static const char *t[] = { "None", "int", "float", "str", "list", "dict", "function" }; return V_STR_(t[a[0].t]); }
    case B_abs: return a[0].t == V_FLT ? V_FLT_(fabs(a[0].u.f)) : V_INT_(I(0) < 0 ? (int64_t)(0 - (uint64_t)I(0)) : I(0));
    case B_min: case B_max: {
        Value l = n == 1 ? as_list(a[0]) : V_NIL_(); Value *it = n == 1 ? l.u.o->items : a; size_t c = n == 1 ? l.u.o->n : (size_t)n;
        if (!c) rt_error("min()/max() of an empty sequence");
        Value best = it[0];
        for (size_t i = 1; i < c; i++) if (id == B_min ? val_cmp(it[i], best) < 0 : val_cmp(it[i], best) > 0) best = it[i];
        return best; }
    case B_sum: { Value l = as_list(a[0]), r = V_INT_(0); for (size_t i = 0; i < l.u.o->n; i++) r = binop("+", r, l.u.o->items[i]); return r; }
    case B_sorted: { Value l = as_list(a[0]); sort_list(l, n > 1 && truthy(a[1])); return l; }
    case B_reversed: { Value l = as_list(a[0]), r = V_LIST_(); for (size_t i = l.u.o->n; i > 0; i--) list_push(r, l.u.o->items[i - 1]); return r; }
    case B_range: {
        int64_t s = n > 1 ? I(0) : 0, e = n > 1 ? I(1) : I(0), st = n > 2 ? I(2) : 1;
        if (!st) rt_error("range() step must not be zero");
        if ((st > 0 && e > s && (e - s) / st > 5000000) || (st < 0 && s > e && (s - e) / -st > 5000000)) rt_error("range() is too large");
        Value r = V_LIST_(); for (int64_t i = s; st > 0 ? i < e : i > e; i += st) list_push(r, V_INT_(i)); return r; }
    case B_enumerate: { Value l = as_list(a[0]), r = V_LIST_(); int64_t s = n > 1 ? I(1) : 0;
        for (size_t i = 0; i < l.u.o->n; i++) { Value p = V_LIST_(); list_push(p, V_INT_(s + (int64_t)i)); list_push(p, l.u.o->items[i]); list_push(r, p); } return r; }
    case B_zip: { Value ls[8], r = V_LIST_(); size_t m = (size_t)-1;
        for (int k = 0; k < n; k++) { ls[k] = as_list(a[k]); if (ls[k].u.o->n < m) m = ls[k].u.o->n; }
        for (size_t i = 0; i < m; i++) { Value p = V_LIST_(); for (int k = 0; k < n; k++) list_push(p, ls[k].u.o->items[i]); list_push(r, p); } return r; }
    case B_list: return n ? as_list(a[0]) : V_LIST_();
    case B_dict: { Value d = V_DICT_();
        if (n) { if (a[0].t == V_DICT) for (size_t i = 0; i < a[0].u.o->n; i++) dict_set(d, a[0].u.o->keys[i], a[0].u.o->items[i]);
                 else { Value l = as_list(a[0]); for (size_t i = 0; i < l.u.o->n; i++) { Value p = l.u.o->items[i]; if (p.t != V_LIST || p.u.o->n != 2) rt_error("dict() needs pairs"); dict_set(d, p.u.o->items[0], p.u.o->items[1]); } } }
        return d; }
    case B_round: { if (n < 2) return a[0].t == V_INT ? a[0] : V_INT_(llround(F(0))); double m = pow(10, (double)I(1)); return V_FLT_(round(F(0) * m) / m); }
    case B_ord: return V_INT_((unsigned char)S(0)[0]);
    case B_chr: { Buf b = {0}; buf_add(&b, "", 0); utf8_put(&b, (unsigned)I(0)); Value r = V_STRN_(b.p, b.n); free(b.p); return r; }
    case B_any: case B_all: { Value l = as_list(a[0]); for (size_t i = 0; i < l.u.o->n; i++) if (truthy(l.u.o->items[i]) == (id == B_any)) return V_INT_(id == B_any); return V_INT_(id == B_all); }
    case B_map: case B_filter: {
        if (a[0].t != V_FUNC) rt_error("map()/filter() need one of your own functions first");
        Value l = as_list(a[1]), r = V_LIST_();
        for (size_t i = 0; i < l.u.o->n; i++) { Value v = call_func(a[0].u.fn, &l.u.o->items[i], 1); if (id == B_map) list_push(r, v); else if (truthy(v)) list_push(r, l.u.o->items[i]); }
        return r; }
    case B_sqrt: if (F(0) < 0) rt_error("sqrt() of a negative number"); return V_FLT_(sqrt(F(0)));
    case B_pow: return binop("**", a[0], a[1]);
    case B_sin: return V_FLT_(sin(F(0)));
    case B_cos: return V_FLT_(cos(F(0)));
    case B_tan: return V_FLT_(tan(F(0)));
    case B_log: return V_FLT_(n > 1 ? log(F(0)) / log(F(1)) : log(F(0)));
    case B_floor: return V_INT_((int64_t)floor(F(0)));
    case B_ceil: return V_INT_((int64_t)ceil(F(0)));
    case B_pi: return V_FLT_(M_PI);
    case B_random: return V_FLT_(rand() / (RAND_MAX + 1.0));
    case B_randint: { if (I(1) < I(0)) rt_error("randint(): empty range"); uint64_t span = (uint64_t)(I(1) - I(0)) + 1; uint64_t r = ((uint64_t)rand() << 30) ^ ((uint64_t)rand() << 15) ^ (uint64_t)rand(); return V_INT_(I(0) + (int64_t)(span ? r % span : r)); }
    case B_choice: { Value l = as_list(a[0]); if (!l.u.o->n) rt_error("choice() of an empty sequence"); return l.u.o->items[(size_t)rand() % l.u.o->n]; }
    case B_shuffle: { if (a[0].t != V_LIST) rt_error("shuffle() needs a list"); for (size_t i = a[0].u.o->n; i > 1; i--) { size_t j = (size_t)rand() % i; Value t = a[0].u.o->items[i - 1]; a[0].u.o->items[i - 1] = a[0].u.o->items[j]; a[0].u.o->items[j] = t; } return a[0]; }
    case B_time: return V_FLT_(now_seconds());
    case B_now: { char t[256]; time_t c = time(NULL); struct tm *tm = localtime(&c); const char *f = n ? S(0) : "%Y-%m-%d %H:%M:%S";
#ifdef _WIN32
        for (const char *p = f; (p = strchr(p, '%')); p += 2) if (!p[1] || !strchr("aAbBcdHIjmMpSUwWxXyYzZ%", p[1])) rt_error("now(): unsupported format");
#endif
        t[strftime(t, sizeof t, f, tm)] = 0; return V_STR_(t); }
    case B_exit: fflush(stdout); exit(n ? II(0) : 0);
    case B_args: { Value l = V_LIST_(); for (int i = 0; i < g_argc_user; i++) list_push(l, V_STR_(g_argv_user[i])); return l; }
    case B_getenv: { const char *v = getenv(S(0)); return v ? V_STR_(v) : n > 1 ? a[1] : V_STR_(""); }
    case B_setenv:
#ifdef _WIN32
        _putenv_s(S(0), S(1));
#else
        setenv(S(0), S(1), 1);
#endif
        return V_NIL_();
    case B_platform: return V_STR_(DAYA_OSID);
    case B_daya_exe: return V_STR_(g_self);
    case B_json_parse: { const char *p = S(0); Value r = json_read(&p, 0); jws(&p); if (*p) rt_error("json_parse: extra data"); return r; }
    case B_json_dump: { Buf b = {0}; buf_add(&b, "", 0); json_dump_value(&b, a[0], 0); Value r = V_STRN_(b.p, b.n); free(b.p); return r; }
    case B_artisan: {
        const char *d = find_project("artisan");
        if (!d) rt_error("no Laravel project (artisan) found");
        if (!safe_word(S(0))) rt_error("artisan(): unsupported character in command");
        Buf c = {0}; buf_fmt(&c, "php artisan %s", S(0)); int rc = run_in(d, c.p); free(c.p); return V_INT_(rc); }
    case B_npm_install: {
        if (n && !safe_word(S(0))) rt_error("npm_install(): unsupported package name");
        Buf c = {0}; buf_fmt(&c, "npm install %s", n ? S(0) : ""); int rc = run_in(npm_dir(), c.p); free(c.p); return V_INT_(rc); }
    case B_npm_run: {
        if (!safe_word(S(0)) || (n > 1 && !safe_word(S(1)))) rt_error("npm_run(): unsupported character");
        Buf c = {0}; buf_fmt(&c, "npm run %s%s%s", S(0), n > 1 ? " -- " : "", n > 1 ? S(1) : ""); int rc = run_in(npm_dir(), c.p); free(c.p); return V_INT_(rc); }
    case B_npm_patch: {
        /* npm_patch() applies patches/; npm_patch("pkg") records your edits to node_modules/pkg */
        if (n && (!safe_word(S(0)) && !strchr(S(0), '@'))) rt_error("npm_patch(): unsupported package name");
        if (n && strpbrk(S(0), "\"'`$&|;<> ")) rt_error("npm_patch(): unsupported package name");
        Buf c = {0}; buf_fmt(&c, "npx --yes patch-package %s", n ? S(0) : ""); int rc = run_in(npm_dir(), c.p); free(c.p); return V_INT_(rc); }
    default: return api_builtin(id, a, n);
    }
    return V_NIL_();
}

/* ---------------------------------------------------------------- methods */
static Value method_call(Value self, const char *m, Value *a, int n) {
#define IS(x) (!strcmp(m, x))
#define NEED(k) do { if (n < (k)) rt_error(".%s() needs %d argument(s)", m, k); } while (0)
    if (self.t == V_STR) {
        const char *s = self.u.o->s; size_t len = self.u.o->n;
        if (IS("upper") || IS("lower")) { Value r = V_STRN_(s, len); for (size_t i = 0; i < len; i++) r.u.o->s[i] = (char)(IS("upper") ? toupper((unsigned char)s[i]) : tolower((unsigned char)s[i])); return r; }
        if (IS("strip") || IS("lstrip") || IS("rstrip")) {
            size_t b = 0, e = len;
            if (!IS("rstrip")) while (b < e && isspace((unsigned char)s[b])) b++;
            if (!IS("lstrip")) while (e > b && isspace((unsigned char)s[e - 1])) e--;
            return V_STRN_(s + b, e - b); }
        if (IS("split")) {
            Value r = V_LIST_();
            if (!n) { const char *p = s; while (*p) { while (isspace((unsigned char)*p)) p++; const char *q = p; while (*q && !isspace((unsigned char)*q)) q++; if (q > p) list_push(r, V_STRN_(p, (size_t)(q - p))); p = q; } return r; }
            const char *sep = cstr(a[0]); size_t sl = strlen(sep), start = 0;
            if (!sl) rt_error("split(): empty separator");
            const char *q;
            while ((q = strstr(s + start, sep))) { list_push(r, V_STRN_(s + start, (size_t)(q - s) - start)); start = (size_t)(q - s) + sl; }
            list_push(r, V_STRN_(s + start, len - start)); return r; }
        if (IS("splitlines")) { Value r = V_LIST_(); const char *p = s; while (*p) { size_t l = strcspn(p, "\n"); list_push(r, V_STRN_(p, l && p[l - 1] == '\r' ? l - 1 : l)); p += l; if (*p) p++; } return r; }
        if (IS("join")) { NEED(1); Value l = as_list(a[0]); Buf b = {0}; buf_add(&b, "", 0);
            for (size_t i = 0; i < l.u.o->n; i++) { if (i) buf_add(&b, s, len); val_to_buf(&b, l.u.o->items[i], 0, 0); }
            Value r = V_STRN_(b.p, b.n); free(b.p); return r; }
        if (IS("replace")) { NEED(2); const char *f = cstr(a[0]), *t = cstr(a[1]); size_t fl = strlen(f); if (!fl) return self;
            Buf b = {0}; buf_add(&b, "", 0); const char *p = s, *q;
            while ((q = strstr(p, f))) { buf_add(&b, p, (size_t)(q - p)); buf_str(&b, t); p = q + fl; }
            buf_str(&b, p); Value r = V_STRN_(b.p, b.n); free(b.p); return r; }
        if (IS("find")) { NEED(1); const char *q = strstr(s, cstr(a[0])); return V_INT_(q ? q - s : -1); }
        if (IS("count")) { NEED(1); const char *f = cstr(a[0]), *p = s; int64_t c = 0; size_t fl = strlen(f); while (fl && (p = strstr(p, f))) c++, p += fl; return V_INT_(c); }
        if (IS("startswith")) { NEED(1); return V_INT_(!strncmp(s, cstr(a[0]), strlen(cstr(a[0])))); }
        if (IS("endswith")) { NEED(1); const char *e = cstr(a[0]); size_t el = strlen(e); return V_INT_(el <= len && !strcmp(s + len - el, e)); }
        if (IS("isdigit") || IS("isalpha")) { if (!len) return V_INT_(0); for (size_t i = 0; i < len; i++) if (!(IS("isdigit") ? isdigit((unsigned char)s[i]) : isalpha((unsigned char)s[i]))) return V_INT_(0); return V_INT_(1); }
        if (IS("zfill") || IS("ljust") || IS("rjust") || IS("center")) {
            NEED(1); int64_t w = to_int(a[0]); if (w > 100000) rt_error("width is too large");
            int64_t pad = w > (int64_t)len ? w - (int64_t)len : 0, left = IS("ljust") ? 0 : IS("center") ? pad / 2 : pad;
            char fill = IS("zfill") ? '0' : n > 1 ? cstr(a[1])[0] : ' ';
            Buf b = {0}; buf_add(&b, "", 0); for (int64_t i = 0; i < left; i++) buf_add(&b, &fill, 1); buf_add(&b, s, len); for (int64_t i = left; i < pad; i++) buf_add(&b, &fill, 1);
            Value r = V_STRN_(b.p, b.n); free(b.p); return r; }
        if (IS("format")) { Buf b = {0}; buf_add(&b, "", 0); int k = 0;
            for (const char *p = s; *p; p++) { if (p[0] == '{' && p[1] == '}' && k < n) { val_to_buf(&b, a[k++], 0, 0); p++; } else buf_add(&b, p, 1); }
            Value r = V_STRN_(b.p, b.n); free(b.p); return r; }
    } else if (self.t == V_LIST) {
        Obj *o = self.u.o;
        if (IS("append")) { NEED(1); list_push(self, a[0]); return V_NIL_(); }
        if (IS("extend")) { NEED(1); Value l = as_list(a[0]); for (size_t i = 0; i < l.u.o->n; i++) list_push(self, l.u.o->items[i]); return V_NIL_(); }
        if (IS("pop")) { if (!o->n) rt_error("pop from an empty list"); int64_t i = n ? norm_index(a[0], o->n) : (int64_t)o->n - 1; Value v = o->items[i]; memmove(o->items + i, o->items + i + 1, (o->n - (size_t)i - 1) * sizeof(Value)); o->n--; protect(v); return v; }
        if (IS("insert")) { NEED(2); int64_t i = to_int(a[0]); if (i < 0) i += (int64_t)o->n; if (i < 0) i = 0; if (i > (int64_t)o->n) i = (int64_t)o->n; obj_reserve(o, o->n + 1); memmove(o->items + i + 1, o->items + i, (o->n - (size_t)i) * sizeof(Value)); o->items[i] = a[1]; o->n++; return V_NIL_(); }
        if (IS("remove")) { NEED(1); for (size_t i = 0; i < o->n; i++) if (val_eq(o->items[i], a[0])) { memmove(o->items + i, o->items + i + 1, (o->n - i - 1) * sizeof(Value)); o->n--; return V_NIL_(); } rt_error("value is not in the list"); }
        if (IS("index")) { NEED(1); for (size_t i = 0; i < o->n; i++) if (val_eq(o->items[i], a[0])) return V_INT_((int64_t)i); return V_INT_(-1); }
        if (IS("count")) { NEED(1); int64_t c = 0; for (size_t i = 0; i < o->n; i++) c += val_eq(o->items[i], a[0]); return V_INT_(c); }
        if (IS("sort")) { sort_list(self, n && truthy(a[0])); return V_NIL_(); }
        if (IS("reverse")) { for (size_t i = 0; i < o->n / 2; i++) { Value t = o->items[i]; o->items[i] = o->items[o->n - 1 - i]; o->items[o->n - 1 - i] = t; } return V_NIL_(); }
        if (IS("clear")) { o->n = 0; return V_NIL_(); }
        if (IS("copy")) return as_list(self);
    } else if (self.t == V_DICT) {
        Obj *o = self.u.o;
        if (IS("get")) { NEED(1); long i = dict_find(o, a[0]); return i >= 0 ? o->items[i] : n > 1 ? a[1] : V_NIL_(); }
        if (IS("keys")) return as_list(self);
        if (IS("values") || IS("items")) { Value r = V_LIST_(); for (size_t i = 0; i < o->n; i++) { if (IS("values")) list_push(r, o->items[i]); else { Value p = V_LIST_(); list_push(p, o->keys[i]); list_push(p, o->items[i]); list_push(r, p); } } return r; }
        if (IS("pop")) { NEED(1); long i = dict_find(o, a[0]); if (i < 0) { if (n > 1) return a[1]; rt_error("key not found"); } Value v = o->items[i];
            memmove(o->items + i, o->items + i + 1, (o->n - (size_t)i - 1) * sizeof(Value)); memmove(o->keys + i, o->keys + i + 1, (o->n - (size_t)i - 1) * sizeof(Value)); o->n--; protect(v); return v; }
        if (IS("update")) { NEED(1); if (a[0].t != V_DICT) rt_error("update() needs a dict"); for (size_t i = 0; i < a[0].u.o->n; i++) dict_set(self, a[0].u.o->keys[i], a[0].u.o->items[i]); return V_NIL_(); }
        if (IS("clear")) { o->n = 0; return V_NIL_(); }
    }
    rt_error("this value has no method '%s'", m);
    return V_NIL_();
}
