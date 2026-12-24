/* Daya 3.0 API layer: routes handled by Daya functions, HTTP client and crypto. */

/* ---------------------------------------------------------------- SHA-256 */
typedef struct { uint32_t h[8]; uint64_t len; unsigned char buf[64]; size_t n; } Sha;
static uint32_t ror32(uint32_t x, int n) { return x >> n | x << (32 - n); }
static void sha_block(Sha *s, const unsigned char *p) {
    static const uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
    uint32_t w[64], v[8];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4*i] << 24 | (uint32_t)p[4*i+1] << 16 | (uint32_t)p[4*i+2] << 8 | p[4*i+3];
    for (int i = 16; i < 64; i++) w[i] = w[i-16] + (ror32(w[i-15],7) ^ ror32(w[i-15],18) ^ (w[i-15] >> 3)) + w[i-7] + (ror32(w[i-2],17) ^ ror32(w[i-2],19) ^ (w[i-2] >> 10));
    memcpy(v, s->h, sizeof v);
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = v[7] + (ror32(v[4],6) ^ ror32(v[4],11) ^ ror32(v[4],25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
        uint32_t t2 = (ror32(v[0],2) ^ ror32(v[0],13) ^ ror32(v[0],22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        memmove(v + 1, v, 7 * sizeof *v); v[4] += t1; v[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) s->h[i] += v[i];
}
static void sha_init(Sha *s) {
    static const uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
    memcpy(s->h, h, sizeof h); s->len = 0; s->n = 0;
}
static void sha_add(Sha *s, const void *d, size_t n) {
    const unsigned char *p = d; s->len += n;
    while (n--) { s->buf[s->n++] = *p++; if (s->n == 64) { sha_block(s, s->buf); s->n = 0; } }
}
static void sha_end(Sha *s, unsigned char out[32]) {
    uint64_t bits = s->len * 8; unsigned char c = 0x80, l[8];
    sha_add(s, &c, 1); c = 0; while (s->n != 56) sha_add(s, &c, 1);
    for (int i = 0; i < 8; i++) l[i] = (unsigned char)(bits >> (56 - 8 * i));
    sha_add(s, l, 8);
    for (int i = 0; i < 32; i++) out[i] = (unsigned char)(s->h[i/4] >> (24 - 8 * (i % 4)));
}
static void hmac256(const void *key, size_t kl, const void *msg, size_t ml, unsigned char out[32]) {
    unsigned char k[64] = {0}, pad[64], in[32]; Sha s;
    if (kl > 64) { sha_init(&s); sha_add(&s, key, kl); sha_end(&s, k); } else memcpy(k, key, kl);
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x36;
    sha_init(&s); sha_add(&s, pad, 64); sha_add(&s, msg, ml); sha_end(&s, in);
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x5c;
    sha_init(&s); sha_add(&s, pad, 64); sha_add(&s, in, 32); sha_end(&s, out);
}
static void hex_of(const unsigned char *d, size_t n, char *out) { for (size_t i = 0; i < n; i++) snprintf(out + 2 * i, 3, "%02x", d[i]); }
static int same_secret(const char *a, const char *b) {
    size_t n = strlen(a); if (n != strlen(b)) return 0;
    unsigned char d = 0; for (size_t i = 0; i < n; i++) d |= (unsigned char)(a[i] ^ b[i]);
    return d == 0;
}
#define PW_ITER 120000
static void pbkdf2(const char *pw, const unsigned char *salt, size_t sl, int iter, unsigned char out[32]) {
    unsigned char first[80], u[32];
    memcpy(first, salt, sl); memcpy(first + sl, "\0\0\0\1", 4);
    hmac256(pw, strlen(pw), first, sl + 4, u); memcpy(out, u, 32);
    for (int i = 1; i < iter; i++) { hmac256(pw, strlen(pw), u, 32, u); for (int k = 0; k < 32; k++) out[k] ^= u[k]; }
}

/* ---------------------------------------------------------------- JWT (HS256) */
static void b64url(Buf *b, const void *d, size_t n) {
    Value v = b64_encode(d, n);
    for (const char *p = v.u.o->s; *p && *p != '='; p++) { char c = *p == '+' ? '-' : *p == '/' ? '_' : *p; buf_add(b, &c, 1); }
}
static Value dget(Value d, const char *k) { long i = dict_find(d.u.o, V_STR_(k)); return i >= 0 ? d.u.o->items[i] : V_NIL_(); }
static void dput(Value d, const char *k, Value v) { dict_set(d, V_STR_(k), v); }
static void jwt_mac(const char *data, size_t n, const char *secret, Buf *out) {
    unsigned char m[32]; hmac256(secret, strlen(secret), data, n, m); b64url(out, m, 32);
}
static Value jwt_sign(Value payload, const char *secret, int64_t ttl) {
    if (payload.t != V_DICT) rt_error("jwt_sign() needs a dict");
    Value c = V_DICT_();
    for (size_t i = 0; i < payload.u.o->n; i++) dict_set(c, payload.u.o->keys[i], payload.u.o->items[i]);
    if (ttl > 0) dput(c, "exp", V_INT_((int64_t)time(NULL) + ttl));
    Buf j = {0}, t = {0}, m = {0}; buf_add(&j, "", 0); json_dump_value(&j, c, 0);
    b64url(&t, "{\"alg\":\"HS256\",\"typ\":\"JWT\"}", 27); buf_str(&t, "."); b64url(&t, j.p, j.n);
    jwt_mac(t.p, t.n, secret, &m); buf_str(&t, "."); buf_str(&t, m.p);
    Value r = V_STRN_(t.p, t.n); free(j.p); free(t.p); free(m.p); return r;
}
static Value jwt_verify(const char *tok, const char *secret) {
    const char *a = strchr(tok, '.'), *b = a ? strchr(a + 1, '.') : NULL;
    if (!b) return V_NIL_();
    Buf m = {0}; jwt_mac(tok, (size_t)(b - tok), secret, &m);
    int ok = same_secret(m.p, b + 1); free(m.p);
    if (!ok) return V_NIL_();
    Buf s = {0};
    for (const char *p = a + 1; p < b; p++) { char c = *p == '-' ? '+' : *p == '_' ? '/' : *p; buf_add(&s, &c, 1); }
    buf_add(&s, "", 0);
    Value js = b64_decode(s.p); free(s.p);
    const char *q = js.u.o->s; Value c = json_read(&q, 0);
    if (c.t != V_DICT) return V_NIL_();
    Value e = dget(c, "exp");
    if (e.t != V_NIL && to_int(e) < (int64_t)time(NULL)) return V_NIL_();
    return c;
}

/* ---------------------------------------------------------------- interpreter lock */
/* One thread runs Daya code at a time. The script releases it while it waits. */
static mutex_t g_ilock; static int g_in_handler;
static void il_release(void) { if (!g_in_handler) mutex_unlock(&g_ilock); }
static void il_acquire(void) { if (!g_in_handler) mutex_lock(&g_ilock); }

/* ---------------------------------------------------------------- handler routes */
static char g_cors[256];
static char g_reply_mark;   /* JSON input can never produce a function value, so replies cannot be forged */

static int route_match(const char *pat, const char *path, Value *params) {
    while (*pat && *path) {
        if (*pat == ':') {
            const char *k = ++pat; while (*pat && *pat != '/') pat++;
            const char *v = path; while (*path && *path != '/') path++;
            if (path == v) return 0;
            if (params) {
                Value key = V_STRN_(k, (size_t)(pat - k)), val = V_STRN_(v, (size_t)(path - v));
                url_decode(val.u.o->s, 0); val.u.o->n = strlen(val.u.o->s);
                dict_set(*params, key, val);
            }
        } else if (*pat++ != *path++) return 0;
    }
    return !*pat && !*path;
}
static Value pairs_to_dict(const char *q) {
    Value d = V_DICT_();
    while (q && *q) {
        size_t n = strcspn(q, "&"); const char *eq = memchr(q, '=', n);
        size_t kl = eq ? (size_t)(eq - q) : n;
        if (kl) {
            Value k = V_STRN_(q, kl), v = eq ? V_STRN_(eq + 1, n - kl - 1) : V_STR_("");
            url_decode(k.u.o->s, 1); k.u.o->n = strlen(k.u.o->s);
            url_decode(v.u.o->s, 1); v.u.o->n = strlen(v.u.o->s);
            dict_set(d, k, v);
        }
        q += n; if (*q) q++;
    }
    return d;
}
static Value headers_to_dict(const char *head) {
    Value d = V_DICT_();
    for (const char *p = head; (p = strstr(p, "\r\n")) && p[2] != '\r' && p[2];) {
        p += 2; size_t n = strcspn(p, "\r\n"); const char *c = memchr(p, ':', n);
        if (!c) continue;
        Value k = V_STRN_(p, (size_t)(c - p));
        for (char *s = k.u.o->s; *s; s++) *s = (char)tolower((unsigned char)*s);
        const char *v = c + 1; while (*v == ' ') v++;
        dict_set(d, k, V_STRN_(v, (size_t)(p + n - v)));
    }
    return d;
}
static int clean_header(const char *s) { return !strpbrk(s, "\r\n"); }
static void send_result(Req *r, Value v) {
    int code = 200; Value body = v; const char *type = NULL; Buf extra = {0};
    if (g_cors[0]) buf_fmt(&extra, "Access-Control-Allow-Origin: %s\r\n", g_cors);
    if (v.t == V_DICT) {
        Value m = dget(v, "__reply");
        if (m.t == V_FUNC && m.u.fn == (Node *)&g_reply_mark) {
            code = (int)to_int(dget(v, "status")); body = dget(v, "body");
            Value h = dget(v, "headers");
            for (size_t i = 0; h.t == V_DICT && i < h.u.o->n; i++) {
                const char *k = cstr(h.u.o->keys[i]), *val = cstr(h.u.o->items[i]);
                if (!clean_header(k) || !clean_header(val)) continue;
                if (strlen(k) == 12 && ci_prefix(k, "content-type")) type = val;
                else buf_fmt(&extra, "%s: %s\r\n", k, val);
            }
        }
    }
    Buf j = {0}; buf_add(&j, "", 0); const char *out = ""; size_t len = 0;
    if (body.t == V_STR) { out = body.u.o->s; len = body.u.o->n; if (!type) type = "text/plain; charset=utf-8"; }
    else { if (body.t != V_NIL || code != 204) { json_dump_value(&j, body, 0); out = j.p; len = j.n; } if (!type) type = "application/json; charset=utf-8"; }
    r->extra = extra.p; respond(r, code, type, out, len); r->extra = NULL;
    free(j.p); free(extra.p);
}
static void api_dispatch(Req *r, Node *fn, const char *pattern) {
    mutex_lock(&g_ilock);
    Scope *volatile scope = g_scope; volatile size_t mark = g_arena_n; volatile int depth = g_depth, line = g_line;
    const char *volatile file = g_file; jmp_buf *volatile prev = g_catch;
    g_in_handler = 1;
    jmp_buf jb;
    if (setjmp(jb) == 0) {
        g_catch = &jb;
        Value q = V_DICT_(), params = V_DICT_(), headers = headers_to_dict(r->head);
        route_match(pattern, r->path, &params);
        dput(q, "method", V_STR_(r->method)); dput(q, "path", V_STR_(r->path));
        dput(q, "params", params); dput(q, "query", pairs_to_dict(r->query)); dput(q, "headers", headers);
        dput(q, "body", V_STRN_(r->body, r->body_len)); dput(q, "ip", V_STR_(r->ip));
        Value json = V_NIL_(), ct = dget(headers, "content-type");
        int bad = 0;
        if (r->body_len && ct.t == V_STR && strstr(ct.u.o->s, "json")) {
            jmp_buf pj; g_catch = &pj;
            if (setjmp(pj) == 0) { const char *p = r->body; json = json_read(&p, 0); jws(&p); if (*p) bad = 1; }
            else bad = 1;
            g_catch = &jb;
        }
        dput(q, "json", json);
        if (bad) { r->extra = NULL; reply_json(r, 400, "{\"ok\":false,\"error\":\"invalid JSON body\"}"); }
        else send_result(r, call_func(fn, &q, fn->nparams ? 1 : 0));
    } else {
        fprintf(stderr, "Daya Error in %s %s: %s\n", r->method, r->path, g_errmsg);
        reply_json(r, 500, "{\"ok\":false,\"error\":\"internal server error\"}");
    }
    g_catch = prev; g_scope = scope; g_arena_n = mark; g_depth = depth; g_line = line; g_file = file;
    fflush(stdout); g_in_handler = 0;
    mutex_unlock(&g_ilock);
}

/* ---------------------------------------------------------------- HTTP client */
static Value http_request(Value *a, int n) {
    const char *method = cstr(a[0]), *url = cstr(a[1]);
    if (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) rt_error("http_request(): URL must start with http:// or https://");
    for (const char *p = method; *p; p++) if (!isalpha((unsigned char)*p)) rt_error("http_request(): invalid method");
    const char *av[96]; char *own[40]; int k = 0, no = 0;
    av[k++] = "curl"; av[k++] = "-sSL"; av[k++] = "--max-time"; av[k++] = "60"; av[k++] = "-X"; av[k++] = method;
    av[k++] = "-w"; av[k++] = "\n%{http_code}";
    if (n > 3 && a[3].t == V_DICT) {
        if (a[3].u.o->n > 32) rt_error("http_request(): too many headers");
        for (size_t i = 0; i < a[3].u.o->n; i++) {
            const char *h = cstr(a[3].u.o->keys[i]), *v = cstr(a[3].u.o->items[i]);
            if (*h == '@' || !clean_header(h) || !clean_header(v)) rt_error("http_request(): invalid header");
            Buf b = {0}; buf_fmt(&b, "%s: %s", h, v); own[no++] = b.p; av[k++] = "-H"; av[k++] = b.p;
        }
    }
    if (n > 2 && a[2].t != V_NIL) {
        Value body = a[2];
        if (body.t != V_STR) {
            Buf j = {0}; json_dump_value(&j, body, 0); body = V_STRN_(j.p, j.n); free(j.p);
            av[k++] = "-H"; av[k++] = "Content-Type: application/json";
        }
        av[k++] = "--data-raw"; av[k++] = body.u.o->s;
    }
    av[k++] = url; av[k] = NULL;
    for (int i = 0; i < n; i++) protect(a[i]);
    Buf o = {0}; buf_add(&o, "", 0);
    il_release(); int rc = run_argv(av, NULL, &o); il_acquire();
    while (no) free(own[--no]);
    char *nl = strrchr(o.p, '\n'); int status = nl ? atoi(nl + 1) : 0;
    Value res = V_DICT_();
    dput(res, "status", V_INT_(status));
    dput(res, "ok", V_INT_(rc == 0 && status >= 200 && status < 300));
    dput(res, "body", V_STRN_(o.p, nl ? (size_t)(nl - o.p) : o.n));
    free(o.p); return res;
}

/* ---------------------------------------------------------------- built-ins */
static void api_register(const char *method, const char *path, Value f) {
    if (f.t != V_FUNC) rt_error("API route needs one of your own functions, e.g. api_get(\"/x\", my_handler)");
    if (path[0] != '/' || strlen(path) > 255) rt_error("API path must start with '/'");
    Route *r = route_add(method, path, R_HANDLER); r->fn = f.u.fn;
}
static Value api_builtin(int id, Value *a, int n) {
    switch (id) {
    case B_api_get: api_register("GET", cstr(a[0]), a[1]); return V_NIL_();
    case B_api_post: api_register("POST", cstr(a[0]), a[1]); return V_NIL_();
    case B_api_put: api_register("PUT", cstr(a[0]), a[1]); return V_NIL_();
    case B_api_patch: api_register("PATCH", cstr(a[0]), a[1]); return V_NIL_();
    case B_api_delete: api_register("DELETE", cstr(a[0]), a[1]); return V_NIL_();
    case B_api_route: api_register(cstr(a[0]), cstr(a[1]), a[2]); return V_NIL_();
    case B_api_cors: {
        const char *o = n ? cstr(a[0]) : "*";
        if (!clean_header(o)) rt_error("api_cors(): invalid origin");
        snprintf(g_cors, sizeof g_cors, "%s", o); return V_NIL_(); }
    case B_reply: {
        Value d = V_DICT_(), m; m.t = V_FUNC; m.u.fn = (Node *)&g_reply_mark;
        int64_t code = to_int(a[0]); if (code < 100 || code > 599) rt_error("reply(): invalid status");
        dput(d, "__reply", m); dput(d, "status", V_INT_(code));
        dput(d, "body", n > 1 ? a[1] : V_NIL_()); dput(d, "headers", n > 2 ? a[2] : V_NIL_());
        return d; }
    case B_http_request: return http_request(a, n);
    case B_url_encode: {
        Buf b = {0}; buf_add(&b, "", 0);
        for (const unsigned char *p = (const unsigned char *)cstr(a[0]); *p; p++)
            if (isalnum(*p) || strchr("-_.~", *p)) buf_add(&b, p, 1); else buf_fmt(&b, "%%%02X", *p);
        Value r = V_STRN_(b.p, b.n); free(b.p); return r; }
    case B_sha256: case B_hmac_sha256: {
        unsigned char h[32]; char t[65]; Value x = to_str(a[0]);
        if (id == B_sha256) { Sha s; sha_init(&s); sha_add(&s, x.u.o->s, x.u.o->n); sha_end(&s, h); }
        else { Value m = to_str(a[1]); hmac256(x.u.o->s, x.u.o->n, m.u.o->s, m.u.o->n, h); }
        hex_of(h, 32, t); return V_STR_(t); }
    case B_random_token: {
        int64_t c = n ? to_int(a[0]) : 32; if (c < 1 || c > 256) rt_error("random_token(): size must be 1..256");
        unsigned char r[256]; char t[513]; secure_random(r, (size_t)c); hex_of(r, (size_t)c, t); return V_STR_(t); }
    case B_secure_randint: {
        int64_t lo = to_int(a[0]), hi = to_int(a[1]); if (hi < lo) rt_error("secure_randint(): empty range");
        uint64_t span = (uint64_t)hi - (uint64_t)lo + 1, x, limit = span ? UINT64_MAX - UINT64_MAX % span : 0;
        do secure_random((unsigned char *)&x, sizeof x); while (limit && x >= limit);
        return V_INT_((int64_t)((uint64_t)lo + (span ? x % span : x))); }
    case B_password_hash: {
        unsigned char salt[16], h[32]; char s[33], t[65], out[128];
        secure_random(salt, 16); pbkdf2(cstr(a[0]), salt, 16, PW_ITER, h);
        hex_of(salt, 16, s); hex_of(h, 32, t); snprintf(out, sizeof out, "pbkdf2$%d$%s$%s", PW_ITER, s, t);
        return V_STR_(out); }
    case B_password_verify: {
        int iter; char s[33], t[65], got[65]; unsigned char salt[16], h[32];
        if (sscanf(cstr(a[1]), "pbkdf2$%d$%32[0-9a-f]$%64[0-9a-f]", &iter, s, t) != 3 || strlen(s) != 32 || iter < 1 || iter > 2000000) return V_INT_(0);
        for (int i = 0; i < 16; i++) salt[i] = (unsigned char)(hexv(s[2*i]) << 4 | hexv(s[2*i+1]));
        pbkdf2(cstr(a[0]), salt, 16, iter, h); hex_of(h, 32, got); return V_INT_(same_secret(got, t)); }
    case B_jwt_sign: if (!*cstr(a[1])) rt_error("jwt_sign(): secret is empty"); return jwt_sign(a[0], cstr(a[1]), n > 2 ? to_int(a[2]) : 3600);
    case B_jwt_verify: if (!*cstr(a[1])) rt_error("jwt_verify(): secret is empty"); return jwt_verify(cstr(a[0]), cstr(a[1]));
    default: rt_error("'%s' is not available", g_bi[id].name);
    }
    return V_NIL_();
}
