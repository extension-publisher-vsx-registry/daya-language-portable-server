/* Imports and command line. */
static char g_script_dir[1024] = ".";
static char *g_imported[256]; static int g_nimported;

static int resolve_import(const char *name, char *out, size_t cap) {
    char exe[2048]; dir_of(g_self, exe, sizeof exe);
    char share[2100]; snprintf(share, sizeof share, "%s/../share/daya", exe);
    const char *bases[] = { ".", g_script_dir, exe, share, "/usr/local/share/daya" };
    static const char *pats[] = { "%s/package/pack/%s/main.dya", "%s/package/pack/%s/index.dya", "%s/package/pack/%s.dya",
        "%s/package/pak/%s/main.dya", "%s/package/pak/%s.dya", "%s/%s.dya", "%s/%s" };
    for (int b = 0; b < 5; b++) for (int i = 0; i < 7; i++) {
        snprintf(out, cap, pats[i], bases[b], name);
        if (is_file(out)) return 1;
    }
    return 0;
}
static void run_path(const char *path) {
    watch_add(path);
    char *src = read_all(path, NULL);
    if (!src) rt_error("cannot open '%s'", path);
    char prev[1024]; snprintf(prev, sizeof prev, "%s", g_script_dir);
    dir_of(path, g_script_dir, sizeof g_script_dir);
    run_source(src, path); free(src);
    snprintf(g_script_dir, sizeof g_script_dir, "%s", prev);
}
static void import_package(const char *name) {
    char f[4096];
    if (!resolve_import(name, f, sizeof f)) rt_error("cannot import '%s'", name);
    for (int i = 0; i < g_nimported; i++) if (!strcmp(g_imported[i], f)) return;
    if (g_nimported < 256) g_imported[g_nimported++] = strdup(f);
    Scope *s = g_scope; g_scope = NULL;       /* package code runs at global level */
    run_path(f);
    g_scope = s;
}
static void usage(void) {
    puts("Daya " DAYA_VERSION " (" DAYA_OS " " DAYA_ARCH ")\n"
         "  daya <file.dya> [args]                     run a script (auto-reloads server on save)\n"
         "  daya -c \"code\"                             run inline code\n"
         "  daya repl                                  interactive mode\n"
         "  daya build <file> <out> [mode] [options]   compile app + installer\n"
         "    Modes:    terminal | gui | web | webview | apk\n"
         "    Targets:  --target windows | macos | linux | apk | all\n"
         "    Package:  --installer   (builds -setup.exe / .deb / .dmg)\n"
         "    Metadata: --icon <path> --name <app> --version <ver> --publisher <name>\n"
         "  daya install <url>                         add a package to package/pack\n"
         "  daya -v                                    version");
}
static void repl(void) {
    puts("Daya " DAYA_VERSION " - type exit to quit. Finish a block with an empty line.");
    Buf block = {0};
    for (;;) {
        char *l = read_line(block.n ? "... " : ">>> ");
        if (feof(stdin) && !*l) break;
        if (!block.n && (!strcmp(l, "exit") || !strcmp(l, "quit"))) break;
        size_t n = strlen(l);
        if (block.n || (n && l[n - 1] == ':')) {
            buf_str(&block, l); buf_str(&block, "\n");
            if (*l) { free(l); continue; }
        } else { buf_str(&block, l); }
        jmp_buf jb; Scope *sc = g_scope;
        if (setjmp(jb) == 0) {
            g_catch = &jb; g_file = "repl";
            Node *p = parse_program(block.p ? block.p : "");
            Value ret = V_NIL_();
            if (p->nkid == 1 && p->kid[0]->k == N_EXPR) {
                Value v = eval(p->kid[0]->kid[0]);
                if (v.t != V_NIL) { Buf b = {0}; val_to_buf(&b, v, 0, 0); puts(b.p ? b.p : ""); free(b.p); }
            } else exec(p, &ret);
        } else { fprintf(stderr, "Daya Error: %s\n", g_errmsg); g_scope = sc; g_depth = 0; }
        g_catch = NULL; g_arena_n = 0; block.n = 0; free(l);
    }
    free(block.p);
}
int main(int argc, char **argv) {
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE); DWORD mode = 0;
    if (GetConsoleMode(h, &mode)) SetConsoleMode(h, mode | 0x0004);
    SetConsoleOutputCP(65001);
#else
    signal(SIGINT, on_signal); signal(SIGTERM, on_signal); signal(SIGHUP, on_signal);
    signal(SIGPIPE, SIG_IGN);
    atexit(kill_children);
#endif
    seed_random(); lock_init();
    g_orig_argv = argv;
    mutex_init(&g_ilock); mutex_lock(&g_ilock);
    get_self_exe(g_self, sizeof g_self);

    const char *embedded = load_embedded();
    if (embedded) {
        g_argc_user = argc - 1; g_argv_user = argv + 1;
        run_path(embedded); return 0;
    }
    if (argc < 2) {
        if (is_file("main.dya")) { run_path("main.dya"); return 0; }
        usage(); return 0;
    }
    const char *c = argv[1];
    if (!strcmp(c, "help") || !strcmp(c, "--help") || !strcmp(c, "-h")) { usage(); return 0; }
    if (!strcmp(c, "-v") || !strcmp(c, "--version")) { puts("Daya " DAYA_VERSION " (" DAYA_OS " " DAYA_ARCH ")"); return 0; }
    if (!strcmp(c, "build")) return cmd_build(argc - 2, argv + 2);
    if (!strcmp(c, "install")) {
        if (argc < 3) { puts("Usage: daya install <url> [name]"); return 2; }
        return install_package(argv[2], argc > 3 ? argv[3] : NULL) ? 1 : 0;
    }
    if (!strcmp(c, "repl")) { repl(); return 0; }
    if (!strcmp(c, "-c")) { if (argc > 2) { g_argc_user = argc - 3; g_argv_user = argv + 3; run_source(argv[2], "-c"); } return 0; }
    if (!is_file(c)) { fprintf(stderr, "daya: cannot open %s\n", c); return 1; }
    g_argc_user = argc - 2; g_argv_user = argv + 2;
    run_path(c);
    return 0;
}
