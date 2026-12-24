/* Files, processes, terminal, hardware info and networking helpers. */
static char g_self[2048];
static int g_argc_user; static char **g_argv_user;

static void get_self_exe(char *out, size_t cap) {
    out[0] = 0;
#ifdef _WIN32
    GetModuleFileNameA(NULL, out, (DWORD)cap);
#elif defined(__APPLE__)
    uint32_t sz = (uint32_t)cap;
    if (_NSGetExecutablePath(out, &sz) != 0) out[0] = 0;
    else { char r[4096]; if (realpath(out, r) && strlen(r) < cap) strcpy(out, r); }
#else
    ssize_t n = readlink("/proc/self/exe", out, cap - 1);
    out[n > 0 ? n : 0] = 0;
#endif
}
static int is_dir(const char *p) { struct stat s; return stat(p, &s) == 0 && S_ISDIR(s.st_mode); }
static int is_file(const char *p) { struct stat s; return stat(p, &s) == 0 && S_ISREG(s.st_mode); }
static int path_exists(const char *p) { struct stat s; return stat(p, &s) == 0; }
static void dir_of(const char *path, char *out, size_t cap) {
    snprintf(out, cap, "%s", path);
    char *a = strrchr(out, '/'), *b = strrchr(out, '\\'), *s = a > b ? a : b;
    if (s) *s = 0; else snprintf(out, cap, ".");
}
static void make_dirs(const char *path) {
    char t[2048]; snprintf(t, sizeof t, "%s", path);
    for (char *p = t + 1; *p; p++) if (*p == '/' || *p == '\\') { char c = *p; *p = 0; make_dir(t); *p = c; }
    make_dir(t);
}
static void make_parent(const char *path) { char d[2048]; dir_of(path, d, sizeof d); make_dirs(d); }
static char *read_all(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    Buf b = {0}; buf_add(&b, "", 0); char t[65536]; size_t n;
    while ((n = fread(t, 1, sizeof t, f)) > 0) buf_add(&b, t, n);
    fclose(f); if (len) *len = b.n; return b.p;
}
static int write_all(const char *path, const void *d, size_t n, const char *mode) {
    make_parent(path);
    FILE *f = fopen(path, mode); if (!f) return 0;
    int ok = fwrite(d, 1, n, f) == n; fclose(f); return ok;
}
static void seed_random(void) {
    uint64_t s = (uint64_t)time(NULL);
#ifdef _WIN32
    LARGE_INTEGER c; QueryPerformanceCounter(&c); s ^= (uint64_t)c.QuadPart ^ GetCurrentProcessId();
#else
    s ^= (uint64_t)getpid() << 16;
#endif
    srand((unsigned)s);
}
/* Cryptographically strong bytes, for tokens and UUIDs. */
static void secure_random(unsigned char *out, size_t n) {
#ifdef _WIN32
    BOOLEAN (APIENTRY *fn)(void *, ULONG) = (void *)GetProcAddress(LoadLibraryA("advapi32.dll"), "SystemFunction036");
    if (fn && fn(out, (ULONG)n)) return;
#else
    FILE *f = fopen("/dev/urandom", "rb");
    if (f) { size_t r = fread(out, 1, n, f); fclose(f); if (r == n) return; }
#endif
    fputs("daya: no secure random source\n", stderr); exit(70);
}
static double now_seconds(void) {
#ifdef _WIN32
    return GetTickCount64() / 1000.0;
#else
    struct timeval t; gettimeofday(&t, NULL); return t.tv_sec + t.tv_usec / 1e6;
#endif
}

/* ---------------------------------------------------------------- processes */
#ifdef _WIN32
static HANDLE g_job;
static void win_quote(Buf *b, const char *a) {
    if (*a && !strpbrk(a, " \t\"")) { buf_str(b, a); return; }
    buf_str(b, "\"");
    for (;;) {
        int n = 0; while (*a == '\\') { a++; n++; }
        if (!*a) { while (n--) buf_str(b, "\\\\"); break; }
        if (*a == '"') { while (n--) buf_str(b, "\\\\"); buf_str(b, "\\\""); }
        else { while (n--) buf_str(b, "\\"); buf_add(b, a, 1); }
        a++;
    }
    buf_str(b, "\"");
}
#else
static pid_t g_children[64]; static volatile int g_nchildren;
static void kill_children(void) { for (int i = 0; i < g_nchildren; i++) kill(-g_children[i], SIGTERM); }
static void on_signal(int s) { kill_children(); _exit(128 + s); }
#endif

/* Run a program without a shell; captures stdout. Returns exit code, -1 if it cannot start. */
static int run_argv(const char *const *argv, const char *input, Buf *out) {
#ifdef _WIN32
    Buf cmd = {0};
    for (int i = 0; argv[i]; i++) { if (i) buf_str(&cmd, " "); win_quote(&cmd, argv[i]); }
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE rd, wr; if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOA si = {0}; PROCESS_INFORMATION pi = {0};
    si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = out ? wr : GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE); si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    BOOL ok = CreateProcessA(NULL, cmd.p, NULL, NULL, TRUE, out ? CREATE_NO_WINDOW : 0, NULL, NULL, &si, &pi);
    CloseHandle(wr); free(cmd.p);
    if (!ok) { CloseHandle(rd); return -1; }
    char t[4096]; DWORD n;
    while (ReadFile(rd, t, sizeof t, &n, NULL) && n) if (out) buf_add(out, t, n);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread); CloseHandle(rd);
    (void)input; return (int)code;
#else
    int op[2], ip[2];
    if (pipe(op)) return -1;
    if (pipe(ip)) { close(op[0]); close(op[1]); return -1; }
    fflush(stdout);
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (!pid) {
        if (input) dup2(ip[0], 0);
        if (out) dup2(op[1], 1);
        close(op[0]); close(op[1]); close(ip[0]); close(ip[1]);
        execvp(argv[0], (char *const *)argv); _exit(127);
    }
    close(op[1]); close(ip[0]);
    if (input) { size_t l = strlen(input); if (write(ip[1], input, l) < 0) {} }
    close(ip[1]);
    char t[4096]; ssize_t n;
    while ((n = read(op[0], t, sizeof t)) > 0) if (out) buf_add(out, t, (size_t)n);
    close(op[0]);
    int st = 0; waitpid(pid, &st, 0);
    int code = WIFEXITED(st) ? WEXITSTATUS(st) : 1;
    return code == 127 ? -1 : code;
#endif
}
static int program_exists(const char *name) {
    const char *path = getenv("PATH"); if (!path) return 0;
#ifdef _WIN32
    const char sep = ';'; const char *ext[] = { ".exe", ".cmd", ".bat", "" };
#else
    const char sep = ':'; const char *ext[] = { "" };
#endif
    while (*path) {
        const char *e = strchr(path, sep); size_t n = e ? (size_t)(e - path) : strlen(path);
        for (size_t i = 0; i < sizeof ext / sizeof *ext; i++) {
            char f[2048]; snprintf(f, sizeof f, "%.*s/%s%s", (int)n, path, name, ext[i]);
            if (is_file(f)) return 1;
        }
        path += n + (e != NULL);
    }
    return 0;
}
/* `sys` keeps working for scripts written for Windows that call .\daya.exe */
static int shell_run(const char *cmd) {
    Buf b = {0}; const char *rest = NULL;
    static const char *alias[] = { ".\\daya.exe ", "./daya.exe ", "daya.exe ", "./daya ", "daya ", NULL };
    for (int i = 0; alias[i]; i++) if (!strncmp(cmd, alias[i], strlen(alias[i]))) { rest = cmd + strlen(alias[i]); break; }
    if (rest) buf_fmt(&b, "\"%s\" %s", g_self, rest); else buf_str(&b, cmd);
#ifdef _WIN32
    if (rest) { Buf q = {0}; buf_fmt(&q, "\"%s\"", b.p); free(b.p); b = q; }
#endif
    fflush(stdout);
    int rc = system(b.p); free(b.p);
#ifndef _WIN32
    if (rc != -1 && WIFEXITED(rc)) rc = WEXITSTATUS(rc);
#endif
    return rc;
}
/* Start a shell command in the background; it is stopped when the app exits. */
static int spawn_bg(const char *cmd, const char *cwd) {
#ifdef _WIN32
    if (!g_job) {
        g_job = CreateJobObjectA(NULL, NULL);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; memset(&li, 0, sizeof li);
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &li, sizeof li);
    }
    Buf c = {0}; buf_fmt(&c, "cmd.exe /s /c \"%s\"", cmd);
    STARTUPINFOA si = {0}; PROCESS_INFORMATION pi = {0}; si.cb = sizeof si;
    BOOL ok = CreateProcessA(NULL, c.p, NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, cwd, &si, &pi);
    free(c.p); if (!ok) return 0;
    AssignProcessToJobObject(g_job, pi.hProcess); ResumeThread(pi.hThread);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return 1;
#else
    fflush(stdout);
    pid_t pid = fork();
    if (pid < 0) return 0;
    if (!pid) {
        setpgid(0, 0);
        if (cwd && chdir(cwd)) _exit(1);
        int nul = open("/dev/null", O_RDONLY); if (nul >= 0) dup2(nul, 0);
        execl("/bin/sh", "sh", "-c", cmd, (char *)NULL); _exit(127);
    }
    setpgid(pid, pid);
    if (g_nchildren < 64) g_children[g_nchildren++] = pid;
    return 1;
#endif
}

/* ---------------------------------------------------------------- terminal */
#ifndef _WIN32
static struct termios g_old_term; static int g_raw;
static void term_restore(void) { if (g_raw) { tcsetattr(0, TCSANOW, &g_old_term); g_raw = 0; } }
#endif
static int key_poll(void) {
#ifdef _WIN32
    if (!_kbhit()) return 0;
    int c = _getch(); if (c == 0 || c == 224) { _getch(); return 0; } return c;
#else
    if (!isatty(0)) return 0;
    if (!g_raw) {
        tcgetattr(0, &g_old_term);
        struct termios t = g_old_term; t.c_lflag &= (tcflag_t)~(ICANON | ECHO); t.c_cc[VMIN] = 0; t.c_cc[VTIME] = 0;
        tcsetattr(0, TCSANOW, &t); g_raw = 1; atexit(term_restore);
    }
    unsigned char c; return read(0, &c, 1) == 1 ? c : 0;
#endif
}
static char *read_line(const char *prompt) {
    if (prompt) { fputs(prompt, stdout); fflush(stdout); }
#ifndef _WIN32
    term_restore();
#endif
    Buf b = {0}; buf_add(&b, "", 0); int c;
    while ((c = getchar()) != EOF && c != '\n') { char ch = (char)c; if (ch != '\r') buf_add(&b, &ch, 1); }
    return b.p;
}
/* Windows console colour number (0-15) to ANSI. */
static void set_console_color(int c) {
    static const int map[16] = { 30, 34, 32, 36, 31, 35, 33, 37, 90, 94, 92, 96, 91, 95, 93, 97 };
    if (c == 7) fputs("\x1b[0m", stdout); else printf("\x1b[%dm", map[c & 15]);
}

/* ---------------------------------------------------------------- hardware */
static int64_t hw_ram_percent(void) {
#ifdef _WIN32
    MEMORYSTATUSEX m; m.dwLength = sizeof m; return GlobalMemoryStatusEx(&m) ? m.dwMemoryLoad : 0;
#elif defined(__APPLE__)
    int64_t total = 0; size_t l = sizeof total; sysctlbyname("hw.memsize", &total, &l, NULL, 0);
    Buf o = {0}; const char *a[] = { "vm_stat", NULL };
    if (!total || run_argv(a, NULL, &o) || !o.p) { free(o.p); return 0; }
    long long fr = 0, in = 0, sp = 0; char *p;
    if ((p = strstr(o.p, "Pages free:"))) sscanf(p + 11, "%lld", &fr);
    if ((p = strstr(o.p, "Pages inactive:"))) sscanf(p + 15, "%lld", &in);
    if ((p = strstr(o.p, "Pages speculative:"))) sscanf(p + 18, "%lld", &sp);
    free(o.p);
    return 100 - (fr + in + sp) * (int64_t)sysconf(_SC_PAGESIZE) * 100 / total;
#else
    FILE *f = fopen("/proc/meminfo", "r"); if (!f) return 0;
    char line[256]; long long t = 0, a = 0;
    while (fgets(line, sizeof line, f)) { sscanf(line, "MemTotal: %lld", &t); sscanf(line, "MemAvailable: %lld", &a); }
    fclose(f); return t ? (t - a) * 100 / t : 0;
#endif
}
static int64_t hw_disk_free_gb(void) {
#ifdef _WIN32
    ULARGE_INTEGER a; return GetDiskFreeSpaceExA(NULL, &a, NULL, NULL) ? (int64_t)(a.QuadPart >> 30) : 0;
#else
    struct statvfs s; return statvfs(".", &s) ? 0 : (int64_t)(((uint64_t)s.f_bavail * s.f_frsize) >> 30);
#endif
}
static int64_t hw_battery(void) {
#ifdef _WIN32
    SYSTEM_POWER_STATUS s; return GetSystemPowerStatus(&s) && s.BatteryLifePercent <= 100 ? s.BatteryLifePercent : -1;
#elif defined(__APPLE__)
    Buf o = {0}; const char *a[] = { "pmset", "-g", "batt", NULL }; int64_t v = -1;
    if (!run_argv(a, NULL, &o) && o.p) { char *p = strchr(o.p, '%'); if (p) { while (p > o.p && isdigit((unsigned char)p[-1])) p--; v = atoi(p); } }
    free(o.p); return v;
#else
    for (int i = 0; i < 3; i++) {
        char p[128]; snprintf(p, sizeof p, "/sys/class/power_supply/BAT%d/capacity", i);
        FILE *f = fopen(p, "r"); if (f) { int v = -1; if (fscanf(f, "%d", &v) != 1) v = -1; fclose(f); return v; }
    }
    return -1;
#endif
}
static int64_t hw_uptime_min(void) {
#ifdef _WIN32
    return (int64_t)(GetTickCount64() / 60000);
#elif defined(__APPLE__)
    struct timeval b; size_t l = sizeof b; int m[2] = { CTL_KERN, KERN_BOOTTIME };
    return sysctl(m, 2, &b, &l, NULL, 0) ? 0 : (int64_t)((time(NULL) - b.tv_sec) / 60);
#else
    FILE *f = fopen("/proc/uptime", "r"); double u = 0; if (f) { if (fscanf(f, "%lf", &u) != 1) u = 0; fclose(f); } return (int64_t)(u / 60);
#endif
}

/* ---------------------------------------------------------------- sockets */
static void net_init(void) {
    static int done; if (done) return; done = 1;
#ifdef _WIN32
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
#else
    signal(SIGPIPE, SIG_IGN);
#endif
}
static void sock_timeout(sock_t s, int seconds) {
#ifdef _WIN32
    DWORD t = (DWORD)seconds * 1000;
#else
    struct timeval t = { seconds, 0 };
#endif
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&t, sizeof t);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&t, sizeof t);
}
static sock_t tcp_connect(const char *host, int port, int timeout_ms) {
    net_init();
    struct addrinfo h, *res, *a; memset(&h, 0, sizeof h); h.ai_family = AF_UNSPEC; h.ai_socktype = SOCK_STREAM;
    char p[16]; snprintf(p, sizeof p, "%d", port);
    if (getaddrinfo(host, p, &h, &res)) return BAD_SOCK;
    sock_t s = BAD_SOCK;
    for (a = res; a; a = a->ai_next) {
        s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == BAD_SOCK) continue;
#ifdef _WIN32
        u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
#else
        int fl = fcntl(s, F_GETFL, 0); fcntl(s, F_SETFL, fl | O_NONBLOCK);
#endif
        int rc = connect(s, a->ai_addr, (int)a->ai_addrlen);
        if (rc != 0) {
            fd_set w, e; FD_ZERO(&w); FD_SET(s, &w); FD_ZERO(&e); FD_SET(s, &e);
            struct timeval tv = { timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
            int err = 1; socklen_t el = sizeof err;
            if (select((int)s + 1, NULL, &w, &e, &tv) > 0 && FD_ISSET(s, &w)) getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&err, &el);
            rc = err ? -1 : 0;
        }
        if (rc == 0) {
#ifdef _WIN32
            nb = 0; ioctlsocket(s, FIONBIO, &nb);
#else
            fcntl(s, F_SETFL, fl);
#endif
            sock_timeout(s, 120); break;
        }
        close_sock(s); s = BAD_SOCK;
    }
    freeaddrinfo(res); return s;
}
static int send_all(sock_t s, const char *d, size_t n) {
    while (n) {
        int w = (int)send(s, d, (int)(n > 65536 ? 65536 : n), 0);
        if (w <= 0) return 0;
        d += w; n -= (size_t)w;
    }
    return 1;
}
static void lan_ips(Buf *json) {
    buf_str(json, "["); int first = 1;
#ifdef _WIN32
    char host[256]; struct addrinfo h, *r, *a; memset(&h, 0, sizeof h); h.ai_family = AF_INET;
    net_init();
    if (!gethostname(host, sizeof host) && !getaddrinfo(host, NULL, &h, &r)) {
        for (a = r; a; a = a->ai_next) {
            char ip[64]; inet_ntop(AF_INET, &((struct sockaddr_in *)a->ai_addr)->sin_addr, ip, sizeof ip);
            if (!first) buf_str(json, ","); first = 0; buf_json_str(json, ip);
        }
        freeaddrinfo(r);
    }
#else
    struct ifaddrs *ifs, *i;
    if (!getifaddrs(&ifs)) {
        for (i = ifs; i; i = i->ifa_next) {
            if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
            char ip[64]; inet_ntop(AF_INET, &((struct sockaddr_in *)i->ifa_addr)->sin_addr, ip, sizeof ip);
            if (!strncmp(ip, "127.", 4)) continue;
            if (!first) buf_str(json, ","); first = 0; buf_json_str(json, ip);
        }
        freeifaddrs(ifs);
    }
#endif
    buf_str(json, "]");
}
static int safe_host(const char *h) {
    if (!h || !*h || *h == '-' || strlen(h) > 253) return 0;
    for (; *h; h++) if (!isalnum((unsigned char)*h) && !strchr(".-:_", *h)) return 0;
    return 1;
}
static int net_ping(const char *host, Buf *out) {
    if (!safe_host(host)) return -1;
#ifdef _WIN32
    const char *a[] = { "ping", "-n", "2", host, NULL };
#else
    const char *a[] = { "ping", "-c", "2", host, NULL };
#endif
    return run_argv(a, NULL, out);
}
/* HTTP(S) through curl (bundled with Windows 10+, macOS and most Linux distros). */
static int curl_fetch(const char *method, const char *url, const char *body, const char *outfile, Buf *out) {
    if (strncmp(url, "http://", 7) && strncmp(url, "https://", 8)) return -1;
    const char *a[20]; int n = 0;
    a[n++] = "curl"; a[n++] = "-sSL"; a[n++] = "--fail"; a[n++] = "--max-time"; a[n++] = "120";
    a[n++] = "-X"; a[n++] = method;
    if (body) { a[n++] = "-H"; a[n++] = "Content-Type: application/json"; a[n++] = "--data-raw"; a[n++] = body; }
    if (outfile) { make_parent(outfile); a[n++] = "-o"; a[n++] = outfile; }
    a[n++] = url; a[n] = NULL;
    return run_argv(a, NULL, out);
}
static int firewall_status(int port, Buf *out) {
#ifdef _WIN32
    const char *a[] = { "netsh", "advfirewall", "show", "currentprofile", "state", NULL };
#elif defined(__APPLE__)
    const char *a[] = { "/usr/libexec/ApplicationFirewall/socketfilterfw", "--getglobalstate", NULL };
#else
    const char *a[] = { "ufw", "status", NULL };
#endif
    int rc = run_argv(a, NULL, out);
    if (rc != 0 && out) buf_str(out, "(firewall status needs administrator rights or is not installed)\n");
    if (out) buf_fmt(out, "To allow port %d: see `fw_allow %d`\n", port, port);
    return rc;
}
static void firewall_hint(int port) {
#ifdef _WIN32
    printf("Run as Administrator:\n  netsh advfirewall firewall add rule name=\"Daya %d\" dir=in action=allow protocol=TCP localport=%d\n", port, port);
#elif defined(__APPLE__)
    printf("macOS asks on first launch; allow this app under System Settings > Network > Firewall (port %d).\n", port);
#else
    printf("Run:\n  sudo ufw allow %d/tcp\n  (or) sudo firewall-cmd --add-port=%d/tcp\n", port, port);
#endif
}
static void speak(const char *text) {
#ifdef _WIN32
    Buf s = {0};
    buf_str(&s, "Add-Type -AssemblyName System.Speech; (New-Object System.Speech.Synthesis.SpeechSynthesizer).Speak('");
    for (const char *p = text; *p; p++) { if (*p == '\'') buf_str(&s, "''"); else if (*p != '"') buf_add(&s, p, 1); }
    buf_str(&s, "')");
    const char *a[] = { "powershell", "-NoProfile", "-Command", s.p, NULL }; run_argv(a, NULL, NULL); free(s.p);
#else
    while (*text == '-') text++;
  #ifdef __APPLE__
    const char *a[] = { "say", text, NULL };
  #else
    const char *a[] = { program_exists("spd-say") ? "spd-say" : program_exists("espeak-ng") ? "espeak-ng" : "espeak", text, NULL };
    if (!program_exists(a[0])) { printf("[tts] install espeak-ng or speech-dispatcher to hear: %s\n", text); return; }
  #endif
    run_argv(a, NULL, NULL);
#endif
}
static void play_file(const char *path) {
    if (!is_file(path)) { printf("[audio] file not found: %s\n", path); return; }
#ifdef _WIN32
    Buf c = {0}; buf_str(&c, "powershell -NoProfile -WindowStyle Hidden -Command \"Add-Type -AssemblyName PresentationCore; $p=New-Object System.Windows.Media.MediaPlayer; $p.Open((Resolve-Path -LiteralPath '");
    for (const char *p = path; *p; p++) if (*p != '\'' && *p != '"') buf_add(&c, p, 1);
    buf_str(&c, "').Path); $p.Play(); Start-Sleep 5\""); spawn_bg(c.p, NULL); free(c.p);
#else
    Buf c = {0};
  #ifdef __APPLE__
    buf_str(&c, "exec afplay '");
  #else
    buf_str(&c, program_exists("paplay") ? "exec paplay '" : program_exists("aplay") ? "exec aplay -q '" : "exec ffplay -nodisp -autoexit -loglevel quiet '");
  #endif
    for (const char *p = path; *p; p++) { if (*p == '\'') buf_str(&c, "'\\''"); else buf_add(&c, p, 1); }
    buf_str(&c, "' >/dev/null 2>&1"); spawn_bg(c.p, NULL); free(c.p);
#endif
}
#ifdef _WIN32
static void win_open(const char *target) {
    HINSTANCE (WINAPI *se)(HWND, LPCSTR, LPCSTR, LPCSTR, LPCSTR, INT) = (void *)GetProcAddress(LoadLibraryA("shell32.dll"), "ShellExecuteA");
    if (se) se(NULL, "open", target, NULL, NULL, 1);
}
#endif
static void open_url(const char *target) {
    if (getenv("DAYA_HEADLESS")) { printf("[preview] %s\n", target); return; }
#ifdef _WIN32
    win_open(target);
#else
  #ifdef __APPLE__
    const char *a[] = { "open", target, NULL };
  #else
    const char *a[] = { "xdg-open", target, NULL };
  #endif
    if (*target == '-') return;
    if (run_argv(a, NULL, NULL) != 0) printf("Open this in your browser: %s\n", target);
#endif
}
