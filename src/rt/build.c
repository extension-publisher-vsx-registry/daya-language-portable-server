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
    /* 2. Auto-download runtimes from GitHub Releases if curl + tar are available */
    char rt_dir[2100];
    snprintf(rt_dir, sizeof rt_dir, "%s/runtimes", d);
    make_dirs(rt_dir);
    if (program_exists("curl") && program_exists("tar")) {
        char tgz[2200], cmd[4096];
        snprintf(tgz, sizeof tgz, "%s/runtimes/daya-3.0-linux.tar.gz", d);
        printf("[build] Downloading cross-platform runtimes into %s...\n", rt_dir);
        snprintf(cmd, sizeof cmd,
            "curl -fsSL \"https://github.com/extension-publisher-vsx-registry/daya-language-portable-server/releases/download/latest/daya-3.0-linux.tar.gz\" -o \"%s\" && "
            "tar -xzf \"%s\" -C \"%s\" --strip-components=2 daya-3.0-linux/runtimes",
            tgz, tgz, rt_dir);
        if (system(cmd) == 0) {
            remove(tgz);
            snprintf(out, cap, "%s/runtimes/daya-%s%s", d, target, ext);
            if (is_file(out)) return 1;
        }
    }
    /* 3. Local cross-compile fallback: zig cc -> WSL -> Docker */
    if (is_file("src/daya_posix.c")) {
        char cmd[4096];
        if (program_exists("zig")) {
            const char *zig_t = !strcmp(target, "windows-x64") ? "x86_64-windows-gnu"
                              : !strcmp(target, "linux-x64")   ? "x86_64-linux-musl"
                              : !strcmp(target, "linux-arm64") ? "aarch64-linux-musl"
                              : !strcmp(target, "macos-x64")   ? "x86_64-macos.11.0"
                              : "aarch64-macos.11.0";
            const char *libs = !strcmp(target, "windows-x64") ? "-lws2_32 -ladvapi32"
                             : !strncmp(target, "linux", 5)   ? "-static -lpthread -lm" : "";
            snprintf(out, cap, "%s/runtimes/daya-%s%s", d, target, ext);
            printf("[build] Cross-compiling runtime %s via zig...\n", target);
            snprintf(cmd, sizeof cmd, "zig cc -target %s -O2 -s -DSQLITE_OMIT_LOAD_EXTENSION -Ithird_party/sqlite src/daya_posix.c third_party/sqlite/sqlite3.c -o \"%s\" %s", zig_t, out, libs);
            if (system(cmd) == 0 && is_file(out)) return 1;
        }
        if (program_exists("wsl") && is_file("build-all.sh")) {
            puts("[build] Attempting cross-compile via WSL (./build-all.sh)...");
            if (system("wsl sh ./build-all.sh") == 0) {
                snprintf(out, cap, "%s/runtimes/daya-%s%s", d, target, ext);
                if (is_file(out)) return 1;
            }
        }
        if (program_exists("docker") && is_file("build-all.sh")) {
            puts("[build] Attempting cross-compile via Docker...");
            if (system("docker run --rm -v \"%CD%:/work\" -w /work alpine sh -c \"apk add --no-cache zig && sh ./build-all.sh\"") == 0) {
                snprintf(out, cap, "%s/runtimes/daya-%s%s", d, target, ext);
                if (is_file(out)) return 1;
            }
        }
    }
    return 0;
}
static void patch_gui_subsystem(Buf *exe) {
    if (exe->n < 0x100 || exe->p[0] != 'M' || exe->p[1] != 'Z') return;
    size_t pe = (size_t)get_le((unsigned char *)exe->p + 0x3c, 4);
    if (pe + 24 + 70 > exe->n || memcmp(exe->p + pe, "PE\0\0", 4)) return;
    exe->p[pe + 24 + 68] = 2; exe->p[pe + 24 + 69] = 0;
}
static int write_mac_app(const char *out, const Buf *rt, const Buf *payload, const char *exec_name, const char *app_name, const char *version, const char *publisher, const char *bundle_id, const char *icon) {
    char p[2300];
    snprintf(p, sizeof p, "%s/Contents/MacOS/%s", out, exec_name);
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
        "<key>CFBundleDisplayName</key><string>%s</string>\n<key>CFBundleIdentifier</key><string>%s</string>\n"
        "<key>CFBundlePackageType</key><string>APPL</string>\n<key>CFBundleShortVersionString</key><string>%s</string>\n"
        "<key>CFBundleVersion</key><string>%s</string>\n<key>NSHumanReadableCopyright</key><string>Copyright (c) %s</string>\n"
        "%s</dict></plist>\n",
        exec_name, app_name, app_name, bundle_id, version, version, publisher,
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
static int copy_file(const char *a, const char *b);
static void copy_dir_rec(const char *src, const char *dst) {
    DIR *d = opendir(src);
    if (!d) return;
    make_dirs(dst);
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char s[2048], t[2048];
        snprintf(s, sizeof s, "%s/%s", src, e->d_name);
        snprintf(t, sizeof t, "%s/%s", dst, e->d_name);
        if (is_dir(s)) copy_dir_rec(s, t);
        else copy_file(s, t);
    }
    closedir(d);
}
static int write_text_file(const char *path, const char *text) {
    make_parent(path);
    return write_all(path, text, strlen(text), "wb");
}
static int has_ext_ci(const char *s, const char *ext) {
    size_t sl = strlen(s), el = strlen(ext);
    if (sl < el) return 0;
#ifdef _WIN32
    return _stricmp(s + sl - el, ext) == 0;
#else
    return strcasecmp(s + sl - el, ext) == 0;
#endif
}
static int build_android_apk(const char *name, const char *app_name, const char *version, const char *publisher, const char *bundle_id, const char *script, const char *out, const char *icon) {
    char stem[128];
    snprintf(stem, sizeof stem, "%s", name);
    char pkg_id[128];
    int pi = 0;
    for (int i = 0; stem[i] && pi < 60; i++) {
        char c = (char)tolower((unsigned char)stem[i]);
        if (isalnum((unsigned char)c)) pkg_id[pi++] = c;
    }
    if (pi == 0) strcpy(pkg_id, "app");
    else pkg_id[pi] = 0;

    char proj[1024], p[2048];
    snprintf(proj, sizeof proj, "%s-android", stem);
    make_dirs(proj);

    /* Copy web assets & script into assets/ */
    snprintf(p, sizeof p, "%s/app/src/main/assets", proj);
    make_dirs(p);
    if (is_dir("public")) {
        snprintf(p, sizeof p, "%s/app/src/main/assets/public", proj);
        copy_dir_rec("public", p);
    }
    snprintf(p, sizeof p, "%s/app/src/main/assets/main.dya", proj);
    copy_file(script, p);

    snprintf(p, sizeof p, "%s/app/src/main/assets/public/index.html", proj);
    int has_public_index = is_file(p);
    if (!has_public_index) {
        snprintf(p, sizeof p, "%s/app/src/main/assets/index.html", proj);
        Buf h = {0};
        buf_fmt(&h,
            "<!doctype html><html><head><meta charset='utf-8'>"
            "<meta name='viewport' content='width=device-width,initial-scale=1'>"
            "<title>%s</title>"
            "<style>body{font-family:system-ui,sans-serif;background:#0f172a;color:#e2e8f0;display:grid;place-items:center;min-height:100vh;margin:0;text-align:center}"
            ".card{background:#1e293b;padding:24px 32px;border-radius:16px;border:1px solid #334155;max-width:420px}"
            "h1{margin:0 0 8px;font-size:22px}p{margin:0;color:#94a3b8;font-size:14px}</style></head>"
            "<body><div class='card'><h1>%s</h1><p>Daya Native WebView App (%s)</p></div></body></html>",
            name, name, script);
        write_text_file(p, h.p);
        free(h.p);
    }

    /* Icon */
    int have_icon = 0;
    const char *ic = icon && *icon ? icon : (is_file("icon/icon.png") ? "icon/icon.png" : NULL);
    if (ic && is_file(ic) && has_ext_ci(ic, ".png")) {
        snprintf(p, sizeof p, "%s/app/src/main/res/mipmap-xxxhdpi/ic_launcher.png", proj);
        make_parent(p);
        have_icon = copy_file(ic, p);
    }

    /* Gradle & Manifest files */
    Buf b = {0};
    snprintf(p, sizeof p, "%s/settings.gradle", proj);
    buf_fmt(&b, "pluginManagement {\n    repositories {\n        google()\n        mavenCentral()\n        gradlePluginPortal()\n    }\n}\n"
                "dependencyResolutionManagement {\n    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)\n    repositories {\n        google()\n        mavenCentral()\n    }\n}\n"
                "rootProject.name = \"%s\"\ninclude ':app'\n", stem);
    write_text_file(p, b.p); free(b.p); memset(&b, 0, sizeof b);

    snprintf(p, sizeof p, "%s/gradle.properties", proj);
    write_text_file(p, "org.gradle.jvmargs=-Xmx1536m\nandroid.useAndroidX=true\nandroid.enableJetifier=true\n");

    snprintf(p, sizeof p, "%s/build.gradle", proj);
    write_text_file(p, "plugins {\n    id 'com.android.application' version '8.5.2' apply false\n}\n");

    snprintf(p, sizeof p, "%s/app/build.gradle", proj);
    buf_fmt(&b,
        "plugins {\n    id 'com.android.application'\n}\n\n"
        "android {\n"
        "    namespace 'id.daya.%s'\n"
        "    compileSdk 34\n\n"
        "    defaultConfig {\n"
        "        applicationId '%s'\n"
        "        minSdk 24\n"
        "        targetSdk 34\n"
        "        versionCode 1\n"
        "        versionName '%s'\n"
        "    }\n\n"
        "    buildTypes {\n"
        "        release {\n"
        "            minifyEnabled false\n"
        "        }\n"
        "    }\n"
        "    compileOptions {\n"
        "        sourceCompatibility JavaVersion.VERSION_1_8\n"
        "        targetCompatibility JavaVersion.VERSION_1_8\n"
        "    }\n"
        "}\n", pkg_id, bundle_id, version);
    write_text_file(p, b.p); free(b.p); memset(&b, 0, sizeof b);

    snprintf(p, sizeof p, "%s/app/src/main/AndroidManifest.xml", proj);
    buf_fmt(&b,
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\">\n"
        "    <uses-permission android:name=\"android.permission.INTERNET\" />\n"
        "    <application\n"
        "        android:label=\"%s\"\n"
        "%s"
        "        android:usesCleartextTraffic=\"true\">\n"
        "        <meta-data android:name=\"daya.publisher\" android:value=\"%s\" />\n"
        "        <meta-data android:name=\"daya.version\" android:value=\"%s\" />\n"
        "        <activity\n"
        "            android:name=\".MainActivity\"\n"
        "            android:exported=\"true\">\n"
        "            <intent-filter>\n"
        "                <action android:name=\"android.intent.action.MAIN\" />\n"
        "                <category android:name=\"android.intent.category.LAUNCHER\" />\n"
        "            </intent-filter>\n"
        "        </activity>\n"
        "    </application>\n"
        "</manifest>\n",
        app_name, have_icon ? "        android:icon=\"@mipmap/ic_launcher\"\n" : "", publisher, version);
    write_text_file(p, b.p); free(b.p); memset(&b, 0, sizeof b);

    snprintf(p, sizeof p, "%s/app/src/main/java/id/daya/%s/MainActivity.java", proj, pkg_id);
    const char *start_url = has_public_index ? "file:///android_asset/public/index.html" : "file:///android_asset/index.html";
    buf_fmt(&b,
        "package id.daya.%s;\n\n"
        "import android.app.Activity;\n"
        "import android.os.Bundle;\n"
        "import android.webkit.WebSettings;\n"
        "import android.webkit.WebView;\n"
        "import android.webkit.WebViewClient;\n\n"
        "public class MainActivity extends Activity {\n"
        "    private WebView webView;\n\n"
        "    @Override\n"
        "    protected void onCreate(Bundle savedInstanceState) {\n"
        "        super.onCreate(savedInstanceState);\n"
        "        webView = new WebView(this);\n"
        "        WebSettings ws = webView.getSettings();\n"
        "        ws.setJavaScriptEnabled(true);\n"
        "        ws.setDomStorageEnabled(true);\n"
        "        ws.setAllowFileAccess(true);\n"
        "        ws.setAllowContentAccess(true);\n"
        "        webView.setWebViewClient(new WebViewClient());\n"
        "        webView.loadUrl(\"%s\");\n"
        "        setContentView(webView);\n"
        "    }\n\n"
        "    @Override\n"
        "    public void onBackPressed() {\n"
        "        if (webView != null && webView.canGoBack()) {\n"
        "            webView.goBack();\n"
        "        } else {\n"
        "            super.onBackPressed();\n"
        "        }\n"
        "    }\n"
        "}\n", pkg_id, start_url);
    write_text_file(p, b.p); free(b.p); memset(&b, 0, sizeof b);

    /* Point local.properties to Android SDK if detected */
    char sdk[1024] = "";
    const char *ah = getenv("ANDROID_HOME");
    if (ah && is_dir(ah)) snprintf(sdk, sizeof sdk, "%s", ah);
    else {
#ifdef _WIN32
        const char *la = getenv("LOCALAPPDATA");
        if (la) {
            snprintf(sdk, sizeof sdk, "%s\\Android\\Sdk", la);
            if (!is_dir(sdk)) sdk[0] = 0;
        }
#else
        const char *hm = getenv("HOME");
        if (hm) {
            snprintf(sdk, sizeof sdk, "%s/Android/Sdk", hm);
            if (!is_dir(sdk)) sdk[0] = 0;
        }
#endif
    }
    if (sdk[0]) {
        Buf lp = {0};
        buf_str(&lp, "sdk.dir=");
        for (int i = 0; sdk[i]; i++) {
            if (sdk[i] == '\\') buf_str(&lp, "\\\\");
            else buf_add(&lp, &sdk[i], 1);
        }
        buf_str(&lp, "\n");
        snprintf(p, sizeof p, "%s/local.properties", proj);
        write_text_file(p, lp.p); free(lp.p);
    }

    printf("[build] Android Native WebView project generated in %s/\n", proj);
    if (program_exists("gradle") && sdk[0]) {
        char cmd[2048];
        snprintf(cmd, sizeof cmd, "gradle -p \"%s\" assembleDebug", proj);
        printf("[build] Running: %s\n", cmd);
        int rc = system(cmd);
        char apk_out[2048];
        snprintf(apk_out, sizeof apk_out, "%s/app/build/outputs/apk/debug/app-debug.apk", proj);
        if (rc == 0 && is_file(apk_out)) {
            char dest[2048];
            snprintf(dest, sizeof dest, "%s%s", out, has_ext_ci(out, ".apk") ? "" : ".apk");
            if (copy_file(apk_out, dest)) {
                printf("[build] %s  (android-apk, native WebView%s)\n", dest, have_icon ? ", with icon" : "");
                return 0;
            }
        }
        printf("[build] Gradle build did not finish; inspect %s/ to build manually.\n", proj);
        return 1;
    }
    printf("[build] Install Gradle + Android SDK and run: gradle -p \"%s\" assembleDebug\n", proj);
    return 0;
}

static void ar_add(Buf *ar, const char *name, const void *data, size_t len) {
    char hdr[61];
    snprintf(hdr, sizeof hdr, "%-16s%-12s%-6s%-6s%-8s%-10zu`\n",
             name, "0", "0", "0", "100644", len);
    buf_add(ar, hdr, 60);
    buf_add(ar, data, len);
    if (len & 1) buf_add(ar, "\n", 1);
}
static int build_linux_deb(const char *deb_out, const char *bin_path, const char *name, const char *app_name, const char *version, const char *publisher, const char *arch, const char *icon) {
    char pkg[128]; int pi = 0;
    for (int i = 0; name[i] && pi < 60; i++) {
        char c = (char)tolower((unsigned char)name[i]);
        if (isalnum((unsigned char)c) || c == '-' || c == '.') pkg[pi++] = c;
    }
    if (pi == 0) strcpy(pkg, "daya-app"); else pkg[pi] = 0;

    char stg[1024], p[2048];
    snprintf(stg, sizeof stg, "%s-deb", name);
    snprintf(p, sizeof p, "%s/DEBIAN", stg); make_dirs(p);
    snprintf(p, sizeof p, "%s/usr/bin", stg); make_dirs(p);
    snprintf(p, sizeof p, "%s/usr/share/applications", stg); make_dirs(p);

    snprintf(p, sizeof p, "%s/usr/bin/%s", stg, pkg);
    if (!copy_file(bin_path, p)) return 0;
#ifndef _WIN32
    chmod(p, 0755);
#endif

    int have_icon = 0;
    if (icon && is_file(icon) && has_ext_ci(icon, ".png")) {
        snprintf(p, sizeof p, "%s/usr/share/pixmaps/%s.png", stg, pkg);
        make_parent(p);
        have_icon = copy_file(icon, p);
    }

    Buf b = {0};
    buf_fmt(&b, "Package: %s\nVersion: %s\nSection: utils\nPriority: optional\nArchitecture: %s\nMaintainer: %s\nDescription: %s (Daya WebView App)\n",
            pkg, version, !strcmp(arch, "arm64") ? "arm64" : "amd64", publisher, app_name);
    snprintf(p, sizeof p, "%s/DEBIAN/control", stg);
    write_text_file(p, b.p); free(b.p); memset(&b, 0, sizeof b);

    buf_fmt(&b, "[Desktop Entry]\nType=Application\nName=%s\nComment=%s (v%s by %s)\nExec=/usr/bin/%s\n%sTerminal=false\nCategories=Utility;\n",
            app_name, app_name, version, publisher, pkg,
            have_icon ? pkg : "");
    /* Format Icon line cleanly if present */
    free(b.p); memset(&b, 0, sizeof b);
    if (have_icon)
        buf_fmt(&b, "[Desktop Entry]\nType=Application\nName=%s\nComment=%s (v%s by %s)\nExec=/usr/bin/%s\nIcon=%s\nTerminal=false\nCategories=Utility;\n",
                app_name, app_name, version, publisher, pkg, pkg);
    else
        buf_fmt(&b, "[Desktop Entry]\nType=Application\nName=%s\nComment=%s (v%s by %s)\nExec=/usr/bin/%s\nTerminal=false\nCategories=Utility;\n",
                app_name, app_name, version, publisher, pkg);
    snprintf(p, sizeof p, "%s/usr/share/applications/%s.desktop", stg, pkg);
    write_text_file(p, b.p); free(b.p);

    make_parent(deb_out);
    if (program_exists("dpkg-deb")) {
        char cmd[2200];
        snprintf(cmd, sizeof cmd, "dpkg-deb --build \"%s\" \"%s\"", stg, deb_out);
        if (system(cmd) == 0 && is_file(deb_out)) return 1;
    }
    if (program_exists("tar")) {
        char c_tgz[1200], d_tgz[1200], cmd[2400];
        snprintf(c_tgz, sizeof c_tgz, "%s/control.tar.gz", stg);
        snprintf(d_tgz, sizeof d_tgz, "%s/data.tar.gz", stg);
        snprintf(cmd, sizeof cmd, "tar -czf \"%s\" -C \"%s/DEBIAN\" .", c_tgz, stg);
        int r1 = system(cmd);
        snprintf(cmd, sizeof cmd, "tar -czf \"%s\" -C \"%s\" usr", d_tgz, stg);
        int r2 = system(cmd);
        if (r1 == 0 && r2 == 0) {
            size_t cn = 0, dn = 0;
            char *cd = read_all(c_tgz, &cn), *dd = read_all(d_tgz, &dn);
            if (cd && dd) {
                Buf ar = {0};
                buf_str(&ar, "!<arch>\n");
                ar_add(&ar, "debian-binary", "2.0\n", 4);
                ar_add(&ar, "control.tar.gz", cd, cn);
                ar_add(&ar, "data.tar.gz", dd, dn);
                int ok = write_all(deb_out, ar.p, ar.n, "wb");
                free(ar.p); free(cd); free(dd);
                remove(c_tgz); remove(d_tgz);
                if (ok) return 1;
            }
            free(cd); free(dd);
        }
    }
    return 0;
}
static int build_windows_setup(const char *setup_out, const char *exe_path, const char *name, const char *app_name, const char *version, const char *publisher, const char *icon) {
    char out_dir[1024], out_base[256], abs_exe[2048], abs_dir[2048];
    dir_of(setup_out, out_dir, sizeof out_dir);
    if (!*out_dir) strcpy(out_dir, ".");
    make_dirs(out_dir);
    const char *sl = strrchr(setup_out, '/'), *bs = strrchr(setup_out, '\\'); if (bs > sl) sl = bs;
    snprintf(out_base, sizeof out_base, "%s", sl ? sl + 1 : setup_out);
    char *dot = strrchr(out_base, '.'); if (dot) *dot = 0;

    char cwd[1024] = ".";
#ifdef _WIN32
    GetCurrentDirectoryA(sizeof cwd, cwd);
#endif
    snprintf(abs_exe, sizeof abs_exe, "%s\\%s", cwd, exe_path);
    for (char *q = abs_exe; *q; q++) if (*q == '/') *q = '\\';
    snprintf(abs_dir, sizeof abs_dir, "%s\\%s", cwd, out_dir);
    for (char *q = abs_dir; *q; q++) if (*q == '/') *q = '\\';

    char abs_ico[2048] = "";
    if (icon && is_file(icon) && has_ext_ci(icon, ".ico")) {
        snprintf(abs_ico, sizeof abs_ico, "%s\\%s", cwd, icon);
        for (char *q = abs_ico; *q; q++) if (*q == '/') *q = '\\';
    }

    char iss_path[1200];
    snprintf(iss_path, sizeof iss_path, "%s-setup.iss", name);
    Buf b = {0};
    buf_fmt(&b,
        "[Setup]\n"
        "AppName=%s\n"
        "AppVersion=%s\n"
        "AppPublisher=%s\n"
        "DefaultDirName={autopf}\\%s\n"
        "DefaultGroupName=%s\n"
        "OutputDir=%s\n"
        "OutputBaseFilename=%s\n"
        "Compression=lzma2\n"
        "SolidCompression=yes\n"
        "WizardStyle=modern\n",
        app_name, version, publisher, app_name, app_name, abs_dir, out_base);
    if (abs_ico[0]) buf_fmt(&b, "SetupIconFile=%s\nUninstallDisplayIcon={app}\\%s.exe\n", abs_ico, name);
    buf_fmt(&b,
        "\n[Files]\n"
        "Source: \"%s\"; DestDir: \"{app}\"; DestName: \"%s.exe\"; Flags: ignoreversion\n",
        abs_exe, name);
    buf_fmt(&b,
        "\n[Icons]\n"
        "Name: \"{group}\\%s\"; Filename: \"{app}\\%s.exe\"\n"
        "Name: \"{autodesktop}\\%s\"; Filename: \"{app}\\%s.exe\"\n"
        "Name: \"{group}\\Uninstall %s\"; Filename: \"{uninstallexe}\"\n"
        "\n[Run]\n"
        "Filename: \"{app}\\%s.exe\"; Description: \"{cm:LaunchProgram,%s}\"; Flags: nowait postinstall skipifsilent\n",
        app_name, name, app_name, name, app_name, name, app_name);
    write_text_file(iss_path, b.p); free(b.p);

    const char *iscc_paths[] = {
        "C:\\Program Files\\Inno Setup 7\\ISCC.exe",
        "C:\\Program Files (x86)\\Inno Setup 7\\ISCC.exe",
        "C:\\Program Files (x86)\\Inno Setup 6\\ISCC.exe",
        "C:\\Program Files\\Inno Setup 6\\ISCC.exe",
        NULL
    };
    const char *iscc = NULL;
    for (int i = 0; iscc_paths[i]; i++) if (is_file(iscc_paths[i])) { iscc = iscc_paths[i]; break; }
    if (!iscc && program_exists("ISCC")) iscc = "ISCC";
    if (iscc) {
        char cmd[2400];
        snprintf(cmd, sizeof cmd, "\"\"%s\" /Q \"%s\"\"", iscc, iss_path);
        if (system(cmd) == 0 && is_file(setup_out)) { remove(iss_path); return 1; }
    }
    printf("[build] Inno Setup script generated: %s (install Inno Setup 7 to compile %s)\n", iss_path, setup_out);
    return 0;
}
static int build_macos_dmg(const char *dmg_out, const char *app_dir, const char *app_name) {
    make_parent(dmg_out);
    char cmd[2400];
    if (program_exists("hdiutil")) {
        snprintf(cmd, sizeof cmd, "hdiutil create -volname \"%s\" -srcfolder \"%s\" -ov -format UDZO \"%s\"", app_name, app_dir, dmg_out);
        if (system(cmd) == 0 && is_file(dmg_out)) return 1;
    }
    if (program_exists("genisoimage")) {
        snprintf(cmd, sizeof cmd, "genisoimage -V \"%s\" -D -R -apple -no-pad -o \"%s\" \"%s\"", app_name, dmg_out, app_dir);
        if (system(cmd) == 0 && is_file(dmg_out)) return 1;
    }
    /* Fallback: zip the .app bundle so it can be transferred cleanly */
    char zip_out[2200]; snprintf(zip_out, sizeof zip_out, "%s.zip", app_dir);
    if (program_exists("tar")) {
        snprintf(cmd, sizeof cmd, "tar -a -cf \"%s\" \"%s\"", zip_out, app_dir);
        if (system(cmd) == 0 && is_file(zip_out)) {
            printf("[build] %s  (macOS .app bundle archive; run hdiutil on macOS for .dmg)\n", zip_out);
            return 1;
        }
    }
    return 0;
}

static void build_usage(void) {
    puts("Usage: daya build <script.dya> <output> [terminal|gui|web|webview|apk] [icon]\n"
         "  --target T          windows | macos | linux | apk | windows-x64 | linux-x64 | linux-arm64 | macos-x64 | macos-arm64 | all\n"
         "  --installer         also build installable package (-setup.exe / .deb / .dmg)\n"
         "  --icon PATH         bundle/embed app icon (.png for macOS/Linux/APK, .ico for Windows)\n"
         "  --name NAME         application display name (default: output name)\n"
         "  --version VER       application version (default: 3.0.0)\n"
         "  --publisher PUB     publisher name (default: Dwi Bakti N)\n"
         "  --id ID             bundle / package identifier (default: id.daya.<name>)\n"
         "  --add PATH          bundle an extra file or folder (repeatable)\n"
         "  --with-project      bundle the whole project folder (for Laravel / npm apps)\n"
         "  --with-node-modules bundle node_modules (only works on the same OS)\n"
         "  --with-env          bundle .env files (they contain secrets)\n"
         "Outputs ending in .app, .deb, .dmg, or .apk build the corresponding package.");
}
static int cmd_build(int argc, char **argv) {
    const char *script = NULL, *out = NULL, *mode = "terminal", *icon = NULL, *target = NULL, *adds[64];
    const char *app_name = NULL, *version = "3.0.0", *publisher = "Dwi Bakti N", *bundle_id = NULL;
    int nadd = 0, project = 0, node = 0, env = 0, installer = 0, pos = 0;
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--target") && i + 1 < argc) target = argv[++i];
        else if (!strcmp(a, "--installer") || !strcmp(a, "--package")) installer = 1;
        else if (!strcmp(a, "--icon") && i + 1 < argc) icon = argv[++i];
        else if (!strcmp(a, "--name") && i + 1 < argc) app_name = argv[++i];
        else if (!strcmp(a, "--version") && i + 1 < argc) version = argv[++i];
        else if (!strcmp(a, "--publisher") && i + 1 < argc) publisher = argv[++i];
        else if (!strcmp(a, "--id") && i + 1 < argc) bundle_id = argv[++i];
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
    if (!strcmp(mode, "webview")) mode = "web";
    if (has_ext_ci(out, ".deb")) { if (!target) target = "linux-x64"; installer = 1; }
    if (has_ext_ci(out, ".dmg")) { if (!target) target = "macos-arm64"; installer = 1; }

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
    if (!app_name) app_name = name;
    char default_id[160]; snprintf(default_id, sizeof default_id, "id.daya.%s", name);
    for (char *p = default_id + 8; *p; p++) if (!isalnum((unsigned char)*p)) *p = '.';
    if (!bundle_id) bundle_id = default_id;

    if (has_ext_ci(out, ".apk") || !strcmp(mode, "apk") || (target && (!strcmp(target, "apk") || !strcmp(target, "android")))) {
        return build_android_apk(name, app_name, version, publisher, bundle_id, s, out, icon);
    }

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
    if (icon && is_file(icon)) {
        char ip[1024]; snprintf(ip, sizeof ip, "%s", !strncmp(icon, "./", 2) ? icon + 2 : icon);
        if (safe_rel(ip)) pak_add(&k, ip);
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
        int win = !strncmp(TARGETS[t], "windows", 7), mac = !strncmp(TARGETS[t], "macos", 5), lin = !strncmp(TARGETS[t], "linux", 5);
        char dest[2048]; size_t ol = strlen(out);
        int has_exe = has_ext_ci(out, ".exe"), has_app = has_ext_ci(out, ".app"),
            has_deb = has_ext_ci(out, ".deb"), has_dmg = has_ext_ci(out, ".dmg");
        int stem = (int)(has_exe || has_app || has_deb || has_dmg ? ol - 4 : ol);
        if (all) snprintf(dest, sizeof dest, "%.*s-%s%s", stem, out, TARGETS[t], win ? ".exe" : mac ? ".app" : "");
        else if (lin && has_deb) snprintf(dest, sizeof dest, "%.*s", stem, out);
        else if (mac && has_dmg) snprintf(dest, sizeof dest, "%.*s.app", stem, out);
        else snprintf(dest, sizeof dest, "%s%s", out, win && !has_exe ? ".exe" : "");
        if (win && (!strcmp(mode, "gui") || !strcmp(mode, "web"))) patch_gui_subsystem(&rt);
        int ok;
        size_t dl = strlen(dest);
        if (mac && dl > 4 && !strcmp(dest + dl - 4, ".app")) {
            make_dirs(dest);
            ok = write_mac_app(dest, &rt, &pay, name, app_name, version, publisher, bundle_id, icon);
            if (ok && installer) {
                char dmg_out[2100];
                snprintf(dmg_out, sizeof dmg_out, "%.*s.dmg", (int)(dl - 4), dest);
                build_macos_dmg(dmg_out, dest, app_name);
            }
        } else {
            make_parent(dest);
            Buf o = {0}; buf_add(&o, rt.p, rt.n); buf_add(&o, pay.p, pay.n);
            ok = write_all(dest, o.p, o.n, "wb"); free(o.p);
#ifndef _WIN32
            if (ok) chmod(dest, 0755);
#endif
            if (ok && lin && icon && is_file(icon) && has_ext_ci(icon, ".png") && (!strcmp(mode, "gui") || !strcmp(mode, "web"))) {
                char dsk[2100], icp[2100];
                snprintf(icp, sizeof icp, "%s.png", dest); copy_file(icon, icp);
                snprintf(dsk, sizeof dsk, "%s.desktop", dest);
                Buf df = {0};
                buf_fmt(&df, "[Desktop Entry]\nType=Application\nName=%s\nComment=%s (v%s by %s)\nX-AppImage-Version=%s\nExec=%s\nIcon=%s\nTerminal=false\nCategories=Utility;\n",
                        app_name, app_name, version, publisher, version, dest, icp);
                write_text_file(dsk, df.p); free(df.p);
            }
            if (ok && installer && lin) {
                char deb_out[2100];
                snprintf(deb_out, sizeof deb_out, "%s.deb", dest);
                const char *arch = strstr(TARGETS[t], "arm64") ? "arm64" : "amd64";
                if (build_linux_deb(deb_out, dest, name, app_name, version, publisher, arch, icon))
                    printf("[build] %s  (Debian/Ubuntu .deb installer)\n", deb_out);
            }
            if (ok && installer && win) {
                char setup_out[2100];
                snprintf(setup_out, sizeof setup_out, "%.*s-setup.exe", (int)(dl - (has_ext_ci(dest, ".exe") ? 4 : 0)), dest);
                if (build_windows_setup(setup_out, dest, name, app_name, version, publisher, icon))
                    printf("[build] %s  (Windows Setup Installer)\n", setup_out);
            }
        }
        free(rd);
        if (ok) { printf("[build] %s  (%s, %d files bundled)\n", dest, TARGETS[t], k.files - 1); built++; }
        else { printf("[build] cannot write %s\n", dest); failed = 1; }
    }
    if (!built && !failed) { build_usage(); return 2; }
    free(pay.p); free(k.b.p); free(m.p);
    return failed;
}
