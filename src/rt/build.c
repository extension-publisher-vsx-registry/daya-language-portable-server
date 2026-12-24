/*
 * `daya build`: runtime stub + payload = standalone app.
 * Payload: entries [u8 type][u32 pathlen][path][u64 size][data], then
 * trailer [u64 payload bytes][u64 hash]["DAYAPAK3"].
 */
#define PAK_MAGIC "DAYAPAK3"
typedef struct { Buf b; int files; const char *skip_out; int node_modules, env; } Pak;

static uint64_t fnv64(const void *d, size_t n, uint64_t h) {
    const unsigned char *p = (const unsigned char *)d;
    while (n--) h = (h ^ *p++) * 1099511628211ULL;
    return h;
}
static void put_le(Buf *b, uint64_t v, int n) { for (int i = 0; i < n; i++) { char c = (char)(v >> (8 * i)); buf_add(b, &c, 1); } }
static uint64_t get_le(const unsigned char *p, int n) { uint64_t v = 0; for (int i = n - 1; i >= 0; i--) v = (v << 8) | p[i]; return v; }
static int safe_rel(const char *p) {
    if (!*p || *p == '/' || *p == '\\' || strchr(p, ':') || strchr(p, '\\')) return 0;
    for (const char *s = p; s; s = strchr(s, '/'), s = s ? s + 1 : NULL)
        if (!strncmp(s, "..", 2) && (s[2] == '/' || !s[2])) return 0;
    return 1;
}
static void pak_entry(Pak *k, int type, const char *path, const void *d, size_t n) {
    char t = (char)type; buf_add(&k->b, &t, 1);
    put_le(&k->b, strlen(path), 4); buf_str(&k->b, path);
    put_le(&k->b, n, 8); buf_add(&k->b, d, n); k->files++;
}
/* Add a file or folder under its relative name. */
static int pak_add(Pak *k, const char *path) {
    struct stat st;
#ifdef _WIN32
    if (stat(path, &st)) return 0;
#else
    if (lstat(path, &st)) return 0;
    if (S_ISLNK(st.st_mode)) {      /* node_modules/.bin, storage links */
        char t[1024]; ssize_t n = readlink(path, t, sizeof t - 1);
        if (n > 0 && t[0] != '/') { pak_entry(k, 2, path, t, (size_t)n); return 1; }
        if (stat(path, &st)) return 0;
        if (S_ISDIR(st.st_mode)) return 0;
    }
#endif
    const char *base = strrchr(path, '/'); base = base ? base + 1 : path;
    if (S_ISDIR(st.st_mode)) {
        if (!strcmp(base, ".git") || (!k->node_modules && !strcmp(base, "node_modules")) || !strcmp(base, ".daya-build")) return 1;
        DIR *d = opendir(path); if (!d) return 0;
        struct dirent *e;
        while ((e = readdir(d))) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            char c[2048]; snprintf(c, sizeof c, "%s%s%s", strcmp(path, ".") ? path : "", strcmp(path, ".") ? "/" : "", e->d_name);
            pak_add(k, c);
        }
        closedir(d); return 1;
    }
    if (!S_ISREG(st.st_mode)) return 0;
    if (!k->env && !strncmp(base, ".env", 4) && strcmp(base, ".env.example")) { printf("[build] skipped %s (secrets; use --with-env to include)\n", path); return 1; }
    if (k->skip_out && !strcmp(path, k->skip_out)) return 1;
    size_t n; char *d = read_all(path, &n);
    if (!d) return 0;
    int exec_bit = 0;
#ifndef _WIN32
    exec_bit = (st.st_mode & 0100) != 0;
#endif
    pak_entry(k, exec_bit ? 1 : 0, path, d, n); free(d); return 1;
}

/* ---------------------------------------------------------------- run an embedded app */
static int user_data_path(const char *p) {
    const char *b = strrchr(p, '/'); b = b ? b + 1 : p;
    size_t n = strlen(b);
    return !strncmp(p, "data/", 5) || strstr(p, "storage/") || !strcmp(b, ".env") || (n > 7 && !strcmp(b + n - 7, ".sqlite"));
}
/* Returns the script name if this executable (or its sidecar) carries an app. */
static const char *load_embedded(void) {
    char side[2200], d[2048];
    dir_of(g_self, d, sizeof d);
    snprintf(side, sizeof side, "%s/../Resources/app.dayapak", d);   /* macOS .app */
    FILE *f = fopen(g_self, "rb");
    unsigned char tr[24];
    int ok = f && !fseek(f, -24, SEEK_END) && fread(tr, 1, 24, f) == 24 && !memcmp(tr + 16, PAK_MAGIC, 8);
    if (!ok) {
        if (f) fclose(f);
        f = fopen(side, "rb");
        ok = f && !fseek(f, -24, SEEK_END) && fread(tr, 1, 24, f) == 24 && !memcmp(tr + 16, PAK_MAGIC, 8);
        if (!ok) { if (f) fclose(f); return NULL; }
    }
    uint64_t sz = get_le(tr, 8), hash = get_le(tr + 8, 8);
    if (sz > (uint64_t)1 << 31 || fseek(f, -(long)(sz + 24), SEEK_END)) { fclose(f); return NULL; }
    unsigned char *p = (unsigned char *)malloc((size_t)sz);
    if (!p || fread(p, 1, (size_t)sz, f) != sz || fnv64(p, (size_t)sz, 1469598103934665603ULL) != hash) {
        fputs("daya: the embedded app is damaged\n", stderr); exit(1);
    }
    fclose(f);

    /* The first entry is the manifest: "name\nscript\n". */
    char name[128] = "app", script[1024] = "main.dya";
    size_t o = 0;
    if (sz > 13 && p[0] == 3) {
        size_t pl = (size_t)get_le(p + 1, 4); size_t dl = (size_t)get_le(p + 5 + pl, 8);
        char m[1200]; snprintf(m, sizeof m, "%.*s", (int)(dl < 1199 ? dl : 1199), (char *)p + 13 + pl);
        sscanf(m, "%127[^\n]\n%1023[^\n]", name, script);
        o = 13 + pl + dl;
    }
    const char *base = getenv("DAYA_APP_HOME");
    char home[2048];
    if (base) snprintf(home, sizeof home, "%s", base);
    else {
#ifdef _WIN32
        snprintf(home, sizeof home, "%s\\DayaApps\\%s", getenv("LOCALAPPDATA") ? getenv("LOCALAPPDATA") : ".", name);
#elif defined(__APPLE__)
        snprintf(home, sizeof home, "%s/Library/Application Support/DayaApps/%s", getenv("HOME") ? getenv("HOME") : "/tmp", name);
#else
        snprintf(home, sizeof home, "%s/.local/share/daya-apps/%s", getenv("HOME") ? getenv("HOME") : "/tmp", name);
#endif
    }
    make_dirs(home);
    if (chdir(home)) { fprintf(stderr, "daya: cannot use %s\n", home); exit(1); }
    char stamp[32], *old = read_all(".daya-stamp", NULL);
    snprintf(stamp, sizeof stamp, "%016llx", (unsigned long long)hash);
    if (!old || strcmp(old, stamp)) {
        while (o + 13 <= sz) {
            int type = p[o]; size_t pl = (size_t)get_le(p + o + 1, 4);
            if (pl >= 1024 || o + 13 + pl > sz) break;
            char path[1024]; memcpy(path, p + o + 5, pl); path[pl] = 0;
            uint64_t dl = get_le(p + o + 5 + pl, 8);
            const unsigned char *data = p + o + 13 + pl;
            if (dl > sz - (o + 13 + pl)) break;
            o += 13 + pl + (size_t)dl;
            if (!safe_rel(path) || (user_data_path(path) && path_exists(path))) continue;  /* keep user data on update */
            make_parent(path);
            if (type == 2) {
#ifndef _WIN32
                char t[1024]; snprintf(t, sizeof t, "%.*s", (int)dl, (const char *)data);
                unlink(path); if (symlink(t, path)) {}
#endif
                continue;
            }
            if (!write_all(path, data, (size_t)dl, "wb")) { fprintf(stderr, "daya: cannot write %s\n", path); exit(1); }
#ifndef _WIN32
            if (type == 1) chmod(path, 0755);
#endif
        }
        write_all(".daya-stamp", stamp, strlen(stamp), "wb");
        if (old) write_all(".daya-npm-stale", "1", 1, "wb");   /* updated app: re-run npm install */
    }
    free(old); free(p);
    return strdup(script);
}

/* ---------------------------------------------------------------- build */
static const char *TARGETS[] = { "windows-x64", "linux-x64", "linux-arm64", "macos-x64", "macos-arm64" };
static int find_runtime(const char *target, char *out, size_t cap) {
    char host[64]; snprintf(host, sizeof host, "%s-%s", DAYA_OSID, DAYA_ARCH);
    if (!strcmp(target, host)) { snprintf(out, cap, "%s", g_self); return 1; }
    char d[2048]; dir_of(g_self, d, sizeof d);
    const char *ext = !strncmp(target, "windows", 7) ? ".exe" : "";
    const char *pat[] = { "%s/runtimes/daya-%s%s", "%s/../share/daya/runtimes/daya-%s%s", "%s/daya-%s%s", "%s/../runtimes/daya-%s%s" };
    for (int i = 0; i < 4; i++) { snprintf(out, cap, pat[i], d, target, ext); if (is_file(out)) return 1; }
    return 0;
}
static void patch_gui_subsystem(Buf *exe) {
    if (exe->n < 0x100 || exe->p[0] != 'M' || exe->p[1] != 'Z') return;
    size_t pe = (size_t)get_le((unsigned char *)exe->p + 0x3c, 4);
    if (pe + 24 + 70 > exe->n || memcmp(exe->p + pe, "PE\0\0", 4)) return;
    exe->p[pe + 24 + 68] = 2; exe->p[pe + 24 + 69] = 0;
}
static int write_mac_app(const char *out, const Buf *rt, const Buf *payload, const char *name, const char *icon) {
    char p[2300];
    snprintf(p, sizeof p, "%s/Contents/MacOS/%s", out, name);
    if (!write_all(p, rt->p, rt->n, "wb")) return 0;
#ifndef _WIN32
    chmod(p, 0755);
#endif
    snprintf(p, sizeof p, "%s/Contents/Resources/app.dayapak", out);
    if (!write_all(p, payload->p, payload->n, "wb")) return 0;
    int have_icon = 0; size_t n;
    char *png = icon && strlen(icon) > 4 && !strcmp(icon + strlen(icon) - 4, ".png") ? read_all(icon, &n) : NULL;
    if (png) {
        Buf ic = {0}; uint32_t total = (uint32_t)n + 16, chunk = (uint32_t)n + 8;
        buf_str(&ic, "icns");
        for (int i = 3; i >= 0; i--) { char c = (char)(total >> (8 * i)); buf_add(&ic, &c, 1); }
        buf_str(&ic, "ic08");
        for (int i = 3; i >= 0; i--) { char c = (char)(chunk >> (8 * i)); buf_add(&ic, &c, 1); }
        buf_add(&ic, png, n);
        snprintf(p, sizeof p, "%s/Contents/Resources/icon.icns", out);
        have_icon = write_all(p, ic.p, ic.n, "wb"); free(ic.p); free(png);
    }
    Buf x = {0};
    buf_fmt(&x, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\"><dict>\n<key>CFBundleExecutable</key><string>%s</string>\n<key>CFBundleName</key><string>%s</string>\n"
        "<key>CFBundleIdentifier</key><string>id.daya.%s</string>\n<key>CFBundlePackageType</key><string>APPL</string>\n"
        "<key>CFBundleShortVersionString</key><string>1.0</string>\n%s</dict></plist>\n", name, name, name,
        have_icon ? "<key>CFBundleIconFile</key><string>icon</string>\n" : "");
    snprintf(p, sizeof p, "%s/Contents/Info.plist", out);
    int ok = write_all(p, x.p, x.n, "wb"); free(x.p); return ok;
}
static int resolve_import(const char *name, char *out, size_t cap);
static void pak_imports(Pak *k, const char *file, char seen[][256], int *nseen) {
    char *src = read_all(file, NULL); if (!src) return;
    for (const char *l = src; l; l = strchr(l, '\n'), l = l ? l + 1 : NULL) {
        const char *q = l; while (*q == ' ' || *q == '\t') q++;
        if (strncmp(q, "import ", 7)) continue;
        q += 7; while (*q == ' ' || *q == '"') q++;
        char name[256]; size_t n = strcspn(q, " \t\r\n\"#;");
        if (!n || n >= sizeof name) continue;
        memcpy(name, q, n); name[n] = 0;
        int i = 0; while (i < *nseen && strcmp(seen[i], name)) i++;
        if (i < *nseen || *nseen >= 128) continue;
        snprintf(seen[(*nseen)++], 256, "%s", name);
        char f[4096];
        if (!resolve_import(name, f, sizeof f)) { printf("[build] warning: cannot find package '%s'\n", name); continue; }
        char local[600]; snprintf(local, sizeof local, "package/pack/%s/main.dya", name);
        if (!is_file(local) && strncmp(f, "./", 2) == 0 && safe_rel(f + 2)) pak_add(k, f + 2);
        else if (!is_file(local)) { size_t len; char *d = read_all(f, &len); if (d) { pak_entry(k, 0, local, d, len); free(d); } }
        pak_imports(k, f, seen, nseen);
    }
    free(src);
}
static void build_usage(void) {
    puts("Usage: daya build <script.dya> <output> [terminal|gui|web] [icon]\n"
         "  --target T          windows-x64 | linux-x64 | linux-arm64 | macos-x64 | macos-arm64 | all\n"
         "  --add PATH          bundle an extra file or folder (repeatable)\n"
         "  --with-project      bundle the whole project folder (for Laravel / npm apps)\n"
         "  --with-node-modules bundle node_modules (only works on the same OS)\n"
         "  --with-env          bundle .env files (they contain secrets)\n"
         "A macOS output ending in .app is built as an application bundle.");
}
static int cmd_build(int argc, char **argv) {
    const char *script = NULL, *out = NULL, *mode = "terminal", *icon = NULL, *target = NULL, *adds[64];
    int nadd = 0, project = 0, node = 0, env = 0, pos = 0;
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--target") && i + 1 < argc) target = argv[++i];
        else if (!strcmp(a, "--add") && i + 1 < argc) { if (nadd < 64) adds[nadd++] = argv[++i]; }
        else if (!strcmp(a, "--with-project")) project = 1;
        else if (!strcmp(a, "--with-node-modules")) node = 1;
        else if (!strcmp(a, "--with-env")) env = 1;
        else if (!strncmp(a, "--", 2)) { build_usage(); return 2; }
        else if (pos == 0) script = a, pos++;
        else if (pos == 1) out = a, pos++;
        else if (pos == 2) mode = a, pos++;
        else icon = a;
    }
    if (!script || !out) { build_usage(); return 2; }

    /* Paths are stored relative to the current (project) folder. */
    char sc[1024]; snprintf(sc, sizeof sc, "%s", script);
    for (char *p = sc; *p; p++) if (*p == '\\') *p = '/';
    const char *s = !strncmp(sc, "./", 2) ? sc + 2 : sc;
    if (!safe_rel(s)) { puts("[build] run this from your project folder and give the script a relative path"); return 2; }
    if (!is_file(s)) { printf("[build] script not found: %s\n", s); return 1; }

    char name[128]; const char *b = strrchr(out, '/'), *b2 = strrchr(out, '\\'); if (b2 > b) b = b2;
    snprintf(name, sizeof name, "%s", b ? b + 1 : out);
    char *dot = strrchr(name, '.'); if (dot) *dot = 0;
    for (char *p = name; *p; p++) if (!isalnum((unsigned char)*p) && *p != '-' && *p != '_') *p = '-';

    Pak k; memset(&k, 0, sizeof k); k.node_modules = node; k.env = env;
    Buf m = {0}; buf_fmt(&m, "%s\n%s\n", name, s);
    pak_entry(&k, 3, "manifest", m.p, m.n);
    if (project) pak_add(&k, ".");
    else {
        pak_add(&k, s);
        if (is_dir("package/pack")) pak_add(&k, "package/pack");
        if (is_dir("public")) pak_add(&k, "public");
        /* assets/, icon/ and sound/ are bundled only when the script mentions them. */
        static const char *opt[] = { "assets", "icon", "sound", NULL };
        char *src = read_all(s, NULL);
        for (int i = 0; src && opt[i]; i++) {
            char ref[32]; snprintf(ref, sizeof ref, "%s/", opt[i]);
            if (!is_dir(opt[i]) || !strstr(src, ref)) continue;
            if (strcmp(opt[i], "icon")) { pak_add(&k, opt[i]); continue; }
            DIR *d = opendir("icon"); struct dirent *e;       /* skip large installer art */
            while (d && (e = readdir(d))) {
                char f[1100]; struct stat st; snprintf(f, sizeof f, "icon/%s", e->d_name);
                if (!stat(f, &st) && S_ISREG(st.st_mode) && (st.st_size < 256 * 1024 || strstr(src, f))) pak_add(&k, f);
            }
            if (d) closedir(d);
        }
        free(src);
    }
    { static char seen[128][256]; int ns = 0; pak_imports(&k, s, seen, &ns); }
    for (int i = 0; i < nadd; i++) {
        char p[1024]; snprintf(p, sizeof p, "%s", !strncmp(adds[i], "./", 2) ? adds[i] + 2 : adds[i]);
        size_t n = strlen(p); while (n && (p[n - 1] == '/' || p[n - 1] == '\\')) p[--n] = 0;
        if (!safe_rel(p) && strcmp(p, ".")) { printf("[build] --add needs a path inside the project: %s\n", adds[i]); return 2; }
        if (!pak_add(&k, p)) { printf("[build] cannot add %s\n", adds[i]); return 1; }
    }
    Buf pay = {0}; buf_add(&pay, k.b.p, k.b.n);
    put_le(&pay, k.b.n, 8); put_le(&pay, fnv64(k.b.p, k.b.n, 1469598103934665603ULL), 8); buf_str(&pay, PAK_MAGIC);

    char host[64]; snprintf(host, sizeof host, "%s-%s", DAYA_OSID, DAYA_ARCH);
    if (!target) target = host;
    if (!strcmp(target, "windows")) target = "windows-x64";
    if (!strcmp(target, "linux")) target = "linux-x64";
    if (!strcmp(target, "macos")) target = "macos-arm64";
    int all = !strcmp(target, "all"), built = 0, failed = 0;
    for (int t = 0; t < 5; t++) {
        if (!all && strcmp(target, TARGETS[t])) continue;
        char rtp[2300];
        if (!find_runtime(TARGETS[t], rtp, sizeof rtp)) { printf("[build] no runtime for %s (put it in runtimes/daya-%s)\n", TARGETS[t], TARGETS[t]); failed = 1; continue; }
        Buf rt = {0}; size_t rn; char *rd = read_all(rtp, &rn);
        if (!rd) { failed = 1; continue; }
        rt.p = rd; rt.n = rn;
        int win = !strncmp(TARGETS[t], "windows", 7), mac = !strncmp(TARGETS[t], "macos", 5);
        char dest[2048]; size_t ol = strlen(out);
        int has_exe = ol > 4 && !strcmp(out + ol - 4, ".exe"), has_app = ol > 4 && !strcmp(out + ol - 4, ".app");
        int stem = (int)(has_exe || has_app ? ol - 4 : ol);
        if (all) snprintf(dest, sizeof dest, "%.*s-%s%s", stem, out, TARGETS[t], win ? ".exe" : mac && has_app ? ".app" : "");
        else snprintf(dest, sizeof dest, "%s%s", out, win && !has_exe ? ".exe" : "");
        if (win && (!strcmp(mode, "gui") || !strcmp(mode, "web"))) patch_gui_subsystem(&rt);
        int ok;
        size_t dl = strlen(dest);
        if (mac && dl > 4 && !strcmp(dest + dl - 4, ".app")) ok = write_mac_app(dest, &rt, &pay, name, icon);
        else {
            Buf o = {0}; buf_add(&o, rt.p, rt.n); buf_add(&o, pay.p, pay.n);
            ok = write_all(dest, o.p, o.n, "wb"); free(o.p);
#ifndef _WIN32
            if (ok) chmod(dest, 0755);
#endif
        }
        free(rd);
        if (ok) { printf("[build] %s  (%s, %d files bundled)\n", dest, TARGETS[t], k.files - 1); built++; }
        else { printf("[build] cannot write %s\n", dest); failed = 1; }
    }
    if (!built && !failed) { build_usage(); return 2; }
    free(pay.p); free(k.b.p); free(m.p);
    return failed;
}
