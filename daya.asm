; daya.asm - Interpreter bahasa "Daya" (.dya) berbasis token di x86-64 NASM (Win64 + UCRT)
; Compile:
;   nasm -f win64 daya.asm -o daya.o
;   gcc daya.o -o daya.exe
; Jalankan:
;   .\daya.exe main.dya

default rel

extern fopen
extern fread
extern fwrite
extern fseek
extern fclose
extern fgets
extern printf
extern sprintf
extern strcmp
extern fflush
extern __acrt_iob_func
extern exit
extern LoadLibraryA
extern GetProcAddress
extern strlen
extern Sleep
extern GetTickCount64
extern CreateDirectoryA
extern GetModuleFileNameA

; ---------------------------------------------------------------------------
; Token (16 byte per token: [qword kind][qword val])
; ---------------------------------------------------------------------------
%define TOK_EOF                 0
%define TOK_NUM                 1
%define TOK_VAR                 2
%define TOK_OP                  3
%define TOK_PIN                 4
%define TOK_STR                 5
%define TOK_IF                  6
%define TOK_ELIF                7
%define TOK_ELSE                8
%define TOK_END                 9
%define TOK_WHILE               10
%define TOK_BREAK               11
%define TOK_CONT                12
%define TOK_MOD                 13
%define TOK_AND                 14
%define TOK_OR                  15
%define TOK_NOT                 16
%define TOK_SRV_TEXT            17
%define TOK_SRV_HTML            18
%define TOK_SRV_JSON            19
%define TOK_SRV_DIR             20
%define TOK_SRV_LISTEN          21
%define TOK_SRV_PROXY           22
%define TOK_SRV_STATS           23
%define TOK_DB_OPEN             24
%define TOK_DB_EXEC             25
%define TOK_SRV_DB              26
%define TOK_SRV_DB_POST         27
%define TOK_SYS                 28
%define TOK_SPAWN               29
%define TOK_INPUT               30
%define TOK_SRV_PUBLIC          31
%define TOK_SRV_NETWORK         32
%define TOK_SRV_NET_TOOLS       33
%define TOK_NET_PING            34
%define TOK_NET_CHECK           35
%define TOK_FW_STATUS           36
%define TOK_FW_ALLOW            37
%define TOK_SLEEP               38
%define TOK_FILE_WRITE          39
%define TOK_FILE_READ           40
%define TOK_LEN                 41
%define TOK_RAND                42
%define TOK_WGET                43
%define TOK_DB_SHOW             44
%define TOK_CLS                 45
%define TOK_COLOR               46
%define TOK_BOX                 47
%define TOK_GUI_MSG             48
%define TOK_GUI_WIN             49
%define TOK_GUI_LABEL           50
%define TOK_GUI_BTN             51
%define TOK_GUI_SHOW            52
%define TOK_GUI_WEB             53
%define TOK_SRV_LISTEN_BG       54
%define TOK_SRV_PUBLIC_BG       55
%define TOK_GUI_PANEL           56
%define TOK_GUI_INPUT           57
%define TOK_GUI_LIST            58
%define TOK_GUI_DB_REFRESH      59
%define TOK_GUI_BTN_SQL         60
%define TOK_GUI_BTN_CMD         61
%define TOK_SRV_AUTO_DEV        62
%define TOK_IMPORT              63
%define TOK_RET                 64
%define TOK_TRUE                65
%define TOK_FALSE               66
%define TOK_LLAMA_START         67
%define TOK_LLAMA_ASK           68
%define TOK_SRV_LLAMA           69
%define TOK_CHART_SVG           70
%define TOK_PREVIEW             71
%define TOK_TUI_AT              72
%define TOK_KEY_POLL            73
%define TOK_GAME_WIN            74
%define TOK_GAME_CLR            75
%define TOK_GAME_RECT           76
%define TOK_GAME_TEXT           77
%define TOK_GAME_PRES           78
%define TOK_GAME_KEY            79
%define TOK_GUI_ICON            80
%define TOK_AUDIO_PLAY          81
%define TOK_AUDIO_STOP          82
%define TOK_VIDEO_PLAY          83
%define TOK_GAME_IMG            84
%define TOK_GAME_BEEP           85
%define TOK_GUI_IMG             86
%define TOK_ARR_SET             87
%define TOK_ARR_GET             88
%define TOK_TTS_SPEAK           89
%define TOK_M_SQRT              90
%define TOK_M_SIN               91
%define TOK_M_COS               92
%define TOK_M_TAN               93
%define TOK_M_LOG               94
%define TOK_M_POW               95
%define TOK_M_FACT              96
%define TOK_PC_HEALTH           97
%define TOK_PC_RAM              98
%define TOK_PC_DISK             99
%define TOK_PC_BAT              100
%define TOK_PC_UP               101
%define TOK_ANIM_SPIN           102
%define TOK_ANIM_BAR            103
%define TOK_ANIM_TYPE           104
%define TOK_ANIM_RAIN           105
%define TOK_FS_MKDIR            106
%define TOK_FS_EXISTS           107
%define TOK_FS_COPY             108
%define TOK_FS_RM               109
%define TOK_FS_LS               110
%define TOK_SEC_HASH            111
%define TOK_SEC_UUID            112
%define TOK_SEC_B64E            113
%define TOK_SEC_B64D            114
%define TOK_TUI_RGB             115
%define TOK_TUI_BGRGB           116
%define TOK_TUI_RESET           117
%define TOK_TUI_HEADER          118
%define TOK_TUI_CARD            119
%define TOK_TUI_BADGE           120
%define TOK_TUI_LINE            121

%define VAL_INT                 0
%define VAL_STR                 1
%define MAX_VARS                256

; ---------------------------------------------------------------------------
; Operator
; ---------------------------------------------------------------------------
%define OP_NL                   10
%define OP_EQ                   101     ; ==
%define OP_NE                   102     ; !=
%define OP_LE                   103     ; <=
%define OP_GE                   104     ; >=

; ---------------------------------------------------------------------------
; Status Kontrol Loop
; ---------------------------------------------------------------------------
%define FLOW_NONE               0
%define FLOW_BREAK              1
%define FLOW_CONT               2
%define FLOW_RET                3

%define MAX_FUNCS               64
%define MAX_PARAMS              8

section .bss
    src_buf         resb 32768
    mod_buf         resb 32768
    tok_stream      resq 16384      ; maksimal 8192 token (16 byte/token)
    tok_lines       resq 8192       ; nomor baris untuk setiap token
    cur_line        resq 1
    var_names       resb 16384      ; 256 variabel * 64 byte
    var_vals        resq 256        ; nilai 256 variabel
    var_types       resq 256        ; tipe 256 variabel (VAL_INT / VAL_STR)
    var_count       resq 1
    last_type       resq 1
    str_pool        resb 65536
    tmp_str_a       resb 64
    tmp_str_b       resb 64
    in_buf          resb 1024
    h_stdin         resq 1
    h_stdout        resq 1
    h_stderr        resq 1
    saved_argc      resq 1
    saved_argv      resq 1
    src_len         resq 1
    pool_cursor     resq 1
    lex_pool_end    resq 1
    tok_cursor_end  resq 1
    flow_state      resq 1
    h_srv_dll       resq 1
    g_srv           resq 1
    fn_ds_create    resq 1
    fn_ds_route_st  resq 1
    fn_ds_serve_dir resq 1
    fn_ds_listen    resq 1
    fn_ds_destroy   resq 1
    fn_ds_proxy     resq 1
    fn_ds_stats     resq 1
    fn_ds_db_open   resq 1
    fn_ds_db_exec   resq 1
    fn_ds_db_q      resq 1
    fn_ds_db_p      resq 1
    fn_ds_sys       resq 1
    fn_ds_spawn     resq 1
    fn_ds_lan_urls  resq 1
    fn_ds_network   resq 1
    fn_ds_net_tools resq 1
    fn_ds_ping      resq 1
    fn_ds_tcp_chk   resq 1
    fn_ds_fw_stat   resq 1
    fn_ds_fw_allow  resq 1
    fn_ds_wget      resq 1
    fn_ds_install   resq 1
    fn_ds_db_show   resq 1
    fn_ds_db_cli    resq 1
    fn_ds_tui_cls   resq 1
    fn_ds_tui_color resq 1
    fn_ds_tui_box   resq 1
    fn_ds_gui_msg   resq 1
    fn_ds_gui_win   resq 1
    fn_ds_gui_lbl   resq 1
    fn_ds_gui_btn   resq 1
    fn_ds_gui_show  resq 1
    fn_ds_gui_web   resq 1
    fn_ds_build     resq 1
    fn_ds_build_m   resq 1
    fn_ds_build_f   resq 1
    fn_ds_reg_assoc resq 1
    fn_ds_destroy_p resq 1
    fn_ds_gpanel    resq 1
    fn_ds_ginput    resq 1
    fn_ds_glist     resq 1
    fn_ds_gdbref    resq 1
    fn_ds_gbsql     resq 1
    fn_ds_gbcmd     resq 1
    fn_ds_autodev   resq 1
    fn_ds_resolve   resq 1
    fn_ds_llama_st  resq 1
    fn_ds_llama_ask resq 1
    fn_ds_llama_rt  resq 1
    fn_ds_chart_svg resq 1
    fn_ds_preview   resq 1
    fn_ds_tui_at    resq 1
    fn_ds_key_poll  resq 1
    fn_ds_game_win  resq 1
    fn_ds_game_clr  resq 1
    fn_ds_game_rect resq 1
    fn_ds_game_txt  resq 1
    fn_ds_game_pres resq 1
    fn_ds_game_key  resq 1
    fn_ds_gui_icon  resq 1
    fn_ds_aud_play  resq 1
    fn_ds_aud_stop  resq 1
    fn_ds_vid_play  resq 1
    fn_ds_game_img  resq 1
    fn_ds_game_beep resq 1
    fn_ds_gui_img   resq 1
    fn_ds_tts       resq 1
    h_math_dll      resq 1
    fn_dm_sqrt      resq 1
    fn_dm_sin       resq 1
    fn_dm_cos       resq 1
    fn_dm_tan       resq 1
    fn_dm_log       resq 1
    fn_dm_pow       resq 1
    fn_dm_fact      resq 1
    h_health_dll    resq 1
    fn_dh_report    resq 1
    fn_dh_ram       resq 1
    fn_dh_disk      resq 1
    fn_dh_bat       resq 1
    fn_dh_up        resq 1
    h_anim_dll      resq 1
    fn_da_spin      resq 1
    fn_da_bar       resq 1
    fn_da_type      resq 1
    fn_da_rain      resq 1
    h_fs_dll        resq 1
    fn_df_mkdir     resq 1
    fn_df_exists    resq 1
    fn_df_copy      resq 1
    fn_df_rm        resq 1
    fn_df_ls        resq 1
    h_sec_dll       resq 1
    fn_dx_hash      resq 1
    fn_dx_uuid      resq 1
    fn_dx_b64e      resq 1
    fn_dx_b64d      resq 1
    h_tui_dll       resq 1
    fn_dt_rgb       resq 1
    fn_dt_bgrgb     resq 1
    fn_dt_reset     resq 1
    fn_dt_header    resq 1
    fn_dt_card      resq 1
    fn_dt_badge     resq 1
    fn_dt_line      resq 1
    daya_arr        resq 4096
    rng_state       resq 1
    dl_path_buf     resb 512
    self_exe_path   resb 512
    embed_tail      resb 16
    import_path_buf resb 512
    fn_count        resq 1
    fn_var_ids      resq 64
    fn_bodies       resq 64
    fn_param_cnt    resq 64
    fn_params       resq 512        ; 64 * 8
    ret_val         resq 1
    ret_type        resq 1
    arg_vals        resq 8
    arg_types       resq 8

section .data
    mode_rb         db "rb", 0
    mode_wb         db "wb", 0
    fmt_int         db "%lld", 10, 0
    fmt_int_raw     db "%lld", 0
    fmt_str         db "%s", 10, 0
    fmt_str_raw     db "%s", 0
    fmt_tcp_open    db "[TCP CHECK] %s:%lld -> OPEN (%lld ms)", 10, 0
    fmt_tcp_closed  db "[TCP CHECK] %s:%lld -> CLOSED / UNREACHABLE", 10, 0
    err_open_msg    db "Daya Error: Failed to open .dya file.", 10, "Suggestion: Check the file path or run `daya.exe help`.", 10, 0
    err_syn_msg     db "Daya Error on line %lld: Invalid syntax or unexpected token.", 10, "Suggestion: Check keyword spelling, '=', quotes '", 34, "', or ensure blocks end with 'end'.", 10, 0
    err_str_msg     db "Daya Error on line %lld: Unterminated string literal (missing closing '", 34, "').", 10, "Suggestion: Add a closing quote '", 34, "' at the end of the string.", 10, 0
    err_eq_msg      db "Daya Error on line %lld: Variable assignment must use '='.", 10, "Suggestion: Use the format 'variable_name = value' or define a function with 'mod name():'.", 10, 0
    err_end_msg     db "Daya Error on line %lld: Unclosed 'if', 'while', or 'mod' block.", 10, "Suggestion: Add a matching 'end' keyword to close the block.", 10, 0
    err_div_msg     db "Daya Error on line %lld: Division or modulo by zero.", 10, "Suggestion: Ensure the divisor is not 0 before dividing.", 10, 0
    err_paren_msg   db "Daya Error on line %lld: Missing closing parenthesis ')'.", 10, "Suggestion: Add a matching ')' to close the expression.", 10, 0
    err_dll_msg     db "Daya Error: Failed to load daya_server.dll.", 10, "Suggestion: Ensure daya_server.dll is in the same directory as daya.exe.", 10, 0

    cli_help_str    db "Daya CLI v2.2", 10
                    db "Usage:", 10
                    db "  daya.exe -v                        Show Daya version", 10
                    db "  daya.exe <file.dya>                Run a Daya script", 10
                    db "  daya.exe run <file.dya>            Run a Daya script", 10
                    db "  daya.exe install <url> [name]      Clone/download package into package/pack/", 10
                    db "  daya.exe build <dya> [exe] [mode]  Compile .dya -> .exe (mode: terminal | gui | web)", 10
                    db "  daya.exe db <file.sqlite> [sql]    View SQLite tables/rows in terminal", 10
                    db "  daya.exe help                      Show this help message", 10, 0
    cli_ver_str     db "Daya CLI v2.2", 10, 0
    cli_cmd_v       db "-v", 0
    cli_cmd_ver     db "--version", 0
    cli_cmd_help    db "help", 0
    cli_cmd_hflag   db "--help", 0
    cli_cmd_install db "install", 0
    cli_cmd_build   db "build", 0
    cli_cmd_db      db "db", 0
    cli_cmd_reg     db "register", 0
    cli_cmd_run     db "run", 0
    cli_pkg_dir     db "package", 0
    cli_def_out     db "downloaded.patch", 0
    cli_usage_inst  db "Usage: daya.exe install <http_or_https_url> [package_name]", 10, 0
    cli_usage_build db "Usage: daya.exe build <file.dya> [output.exe] [terminal|gui|web] [icon.ico]", 10, 0
    cli_usage_db    db "Usage: daya.exe db <file.sqlite> [SELECT_SQL]", 10, 0
    mode_term_str   db "terminal", 0
    magic_dayaexec  db "DAYAEXEC", 0
    cli_dl_start    db "[daya] Downloading %s -> %s ...", 10, 0
    cli_dl_ok       db "[daya] Success: Saved to %s", 10, 0
    cli_dl_fail     db "[daya] Error: Failed to download %s", 10, 0
    fmt_pkg_path    db "package/%s", 0

    dll_name        db "daya_server.dll", 0
    sym_create      db "ds_create", 0
    sym_route_st    db "ds_route_static", 0
    sym_serve_dir   db "ds_serve_dir", 0
    sym_listen      db "ds_listen", 0
    sym_destroy     db "ds_destroy", 0
    sym_proxy       db "ds_proxy", 0
    sym_stats       db "ds_route_stats", 0
    sym_db_open     db "ds_db_open", 0
    sym_db_exec     db "ds_db_exec", 0
    sym_db_q        db "ds_route_db_query", 0
    sym_db_p        db "ds_route_db_exec", 0
    sym_sys         db "ds_sys", 0
    sym_spawn       db "ds_spawn", 0
    sym_lan_urls    db "ds_print_lan_urls", 0
    sym_network     db "ds_route_network", 0
    sym_net_tools   db "ds_route_net_tools", 0
    sym_ping        db "ds_net_ping", 0
    sym_tcp_chk     db "ds_net_tcp_check", 0
    sym_fw_stat     db "ds_fw_status", 0
    sym_fw_allow    db "ds_fw_allow", 0
    sym_wget        db "ds_wget", 0
    sym_install     db "ds_install_pkg", 0
    sym_db_show     db "ds_db_show", 0
    sym_db_cli      db "ds_db_cli", 0
    sym_tui_cls     db "ds_tui_cls", 0
    sym_tui_color   db "ds_tui_color", 0
    sym_tui_box     db "ds_tui_box", 0
    sym_gui_msg     db "ds_gui_msgbox", 0
    sym_gui_win     db "ds_gui_window", 0
    sym_gui_lbl     db "ds_gui_label", 0
    sym_gui_btn     db "ds_gui_button", 0
    sym_gui_show    db "ds_gui_show", 0
    sym_gui_web     db "ds_gui_webview", 0
    sym_build       db "ds_build_exe", 0
    sym_build_m     db "ds_build_exe_mode", 0
    sym_build_f     db "ds_build_exe_full", 0
    sym_reg_assoc   db "ds_register_dya_assoc", 0
    sym_gpanel      db "ds_gui_panel", 0
    sym_ginput      db "ds_gui_input", 0
    sym_glist       db "ds_gui_list", 0
    sym_gdbref      db "ds_gui_db_refresh", 0
    sym_gbsql       db "ds_gui_btn_sql", 0
    sym_gbcmd       db "ds_gui_btn_cmd", 0
    sym_autodev     db "ds_auto_dev", 0
    sym_resolve     db "ds_resolve_import", 0
    sym_llama_st    db "ds_llama_start", 0
    sym_llama_ask   db "ds_llama_ask", 0
    sym_llama_rt    db "ds_route_llama", 0
    sym_chart_svg   db "ds_chart_svg", 0
    sym_preview     db "ds_preview", 0
    sym_tui_at      db "ds_tui_at", 0
    sym_key_poll    db "ds_key_poll", 0
    sym_game_win    db "ds_game_win", 0
    sym_game_clr    db "ds_game_clear", 0
    sym_game_rect   db "ds_game_rect", 0
    sym_game_txt    db "ds_game_text", 0
    sym_game_pres   db "ds_game_present", 0
    sym_game_key    db "ds_game_key", 0
    sym_gui_icon    db "ds_gui_icon", 0
    sym_aud_play    db "ds_audio_play", 0
    sym_aud_stop    db "ds_audio_stop", 0
    sym_vid_play    db "ds_video_play", 0
    sym_game_img    db "ds_game_image", 0
    sym_game_beep   db "ds_game_beep", 0
    sym_gui_img     db "ds_gui_image", 0
    sym_tts         db "ds_tts_speak", 0
    dll_math_name   db "daya_math.dll", 0
    sym_dm_sqrt     db "dm_sqrt", 0
    sym_dm_sin      db "dm_sin", 0
    sym_dm_cos      db "dm_cos", 0
    sym_dm_tan      db "dm_tan", 0
    sym_dm_log      db "dm_log", 0
    sym_dm_pow      db "dm_pow", 0
    sym_dm_fact     db "dm_fact", 0
    dll_health_name db "daya_health.dll", 0
    sym_dh_report   db "dh_report", 0
    sym_dh_ram      db "dh_ram_percent", 0
    sym_dh_disk     db "dh_disk_free_gb", 0
    sym_dh_bat      db "dh_battery_percent", 0
    sym_dh_up       db "dh_uptime_min", 0
    dll_anim_name   db "daya_anim.dll", 0
    sym_da_spin     db "da_spinner", 0
    sym_da_bar      db "da_progress", 0
    sym_da_type     db "da_typewriter", 0
    sym_da_rain     db "da_rainbow", 0
    dll_fs_name     db "daya_fs.dll", 0
    sym_df_mkdir    db "df_mkdir", 0
    sym_df_exists   db "df_exists", 0
    sym_df_copy     db "df_copy", 0
    sym_df_rm       db "df_remove", 0
    sym_df_ls       db "df_list_dir", 0
    dll_sec_name    db "daya_sec.dll", 0
    sym_dx_hash     db "dx_hash_str", 0
    sym_dx_uuid     db "dx_uuid", 0
    sym_dx_b64e     db "dx_b64_encode", 0
    sym_dx_b64d     db "dx_b64_decode", 0
    dll_tui_name    db "daya_tui.dll", 0
    sym_dt_rgb      db "dt_rgb", 0
    sym_dt_bgrgb    db "dt_bg_rgb", 0
    sym_dt_reset    db "dt_reset", 0
    sym_dt_header   db "dt_header", 0
    sym_dt_card     db "dt_card", 0
    sym_dt_badge    db "dt_badge", 0
    sym_dt_line     db "dt_divider", 0
    str_get         db "GET", 0
    str_host_local  db "127.0.0.1", 0
    str_host_pub    db "0.0.0.0", 0
    ct_text         db "text/plain; charset=utf-8", 0
    ct_html         db "text/html; charset=utf-8", 0
    ct_json         db "application/json; charset=utf-8", 0

    kw_if           db "if", 0
    kw_or           db "or", 0
    kw_end          db "end", 0
    kw_pin          db "pin", 0
    kw_mod          db "mod", 0
    kw_and          db "and", 0
    kw_not          db "not", 0
    kw_elif         db "elif", 0
    kw_else         db "else", 0
    kw_cont         db "cont", 0
    kw_while        db "while", 0
    kw_break        db "break", 0
    kw_srv_text     db "srv_text", 0
    kw_srv_html     db "srv_html", 0
    kw_srv_json     db "srv_json", 0
    kw_srv_dir      db "srv_dir", 0
    kw_srv_listen   db "srv_listen", 0
    kw_srv_proxy    db "srv_proxy", 0
    kw_srv_stats    db "srv_stats", 0
    kw_db_open      db "db_open", 0
    kw_db_exec      db "db_exec", 0
    kw_srv_db       db "srv_db", 0
    kw_srv_db_post  db "srv_db_post", 0
    kw_sys          db "sys", 0
    kw_spawn        db "spawn", 0
    kw_input        db "input", 0
    kw_srv_public   db "srv_public", 0
    kw_srv_network  db "srv_network", 0
    kw_srv_nettools db "srv_net_tools", 0
    kw_net_ping     db "net_ping", 0
    kw_net_check    db "net_check", 0
    kw_fw_status    db "fw_status", 0
    kw_fw_allow     db "fw_allow", 0
    kw_sleep        db "sleep", 0
    kw_file_write   db "file_write", 0
    kw_file_read    db "file_read", 0
    kw_len          db "len", 0
    kw_rand         db "rand", 0
    kw_wget         db "wget", 0
    kw_db_show      db "db_show", 0
    kw_cls          db "cls", 0
    kw_color        db "color", 0
    kw_box          db "box", 0
    kw_gui_msg      db "gui_msg", 0
    kw_gui_win      db "gui_win", 0
    kw_gui_lbl      db "gui_label", 0
    kw_gui_btn      db "gui_btn", 0
    kw_gui_show     db "gui_show", 0
    kw_gui_web      db "gui_web", 0
    kw_srv_lbg      db "srv_listen_bg", 0
    kw_srv_pbg      db "srv_public_bg", 0
    kw_gpanel       db "gui_panel", 0
    kw_ginput       db "gui_input", 0
    kw_glist        db "gui_list", 0
    kw_gdbref       db "gui_db_refresh", 0
    kw_gbsql        db "gui_btn_sql", 0
    kw_gbcmd        db "gui_btn_cmd", 0
    kw_autodev      db "srv_auto_dev", 0
    kw_import       db "import", 0
    kw_ret          db "ret", 0
    kw_return       db "return", 0
    kw_print        db "print", 0
    kw_def          db "def", 0
    kw_true         db "true", 0
    kw_false        db "false", 0
    kw_llama_st     db "llama_start", 0
    kw_llama_ask    db "llama_ask", 0
    kw_srv_llama    db "srv_llama", 0
    kw_chart_svg    db "chart_svg", 0
    kw_preview      db "preview", 0
    kw_tui_at       db "tui_at", 0
    kw_key_poll     db "key_poll", 0
    kw_game_win     db "game_win", 0
    kw_game_clr     db "game_clear", 0
    kw_game_rect    db "game_rect", 0
    kw_game_txt     db "game_text", 0
    kw_game_pres    db "game_present", 0
    kw_game_key     db "game_key", 0
    kw_gui_icon     db "gui_icon", 0
    kw_aud_play     db "audio_play", 0
    kw_aud_stop     db "audio_stop", 0
    kw_vid_play     db "video_play", 0
    kw_game_img     db "game_image", 0
    kw_game_beep    db "game_beep", 0
    kw_gui_img      db "gui_image", 0
    kw_arr_set      db "arr_set", 0
    kw_arr_get      db "arr_get", 0
    kw_tts_speak    db "tts_speak", 0
    kw_m_sqrt       db "m_sqrt", 0
    kw_m_sin        db "m_sin", 0
    kw_m_cos        db "m_cos", 0
    kw_m_tan        db "m_tan", 0
    kw_m_log        db "m_log", 0
    kw_m_pow        db "m_pow", 0
    kw_m_fact       db "m_fact", 0
    kw_pc_health    db "pc_health", 0
    kw_pc_ram       db "pc_ram", 0
    kw_pc_disk      db "pc_disk", 0
    kw_pc_bat       db "pc_battery", 0
    kw_pc_up        db "pc_uptime", 0
    kw_anim_spin    db "anim_spin", 0
    kw_anim_bar     db "anim_bar", 0
    kw_anim_type    db "anim_type", 0
    kw_anim_rain    db "anim_rainbow", 0
    kw_fs_mkdir     db "fs_mkdir", 0
    kw_fs_exists    db "fs_exists", 0
    kw_fs_copy      db "fs_copy", 0
    kw_fs_rm        db "fs_rm", 0
    kw_fs_ls        db "fs_ls", 0
    kw_sec_hash     db "sec_hash", 0
    kw_sec_uuid     db "sec_uuid", 0
    kw_sec_b64e     db "sec_b64e", 0
    kw_sec_b64d     db "sec_b64d", 0
    kw_tui_rgb      db "tui_rgb", 0
    kw_tui_bgrgb    db "tui_bgrgb", 0
    kw_tui_reset    db "tui_reset", 0
    kw_tui_header   db "tui_header", 0
    kw_tui_card     db "tui_card", 0
    kw_tui_badge    db "tui_badge", 0
    kw_tui_line     db "tui_line", 0

    kw_table:
        dq TOK_IF,            kw_if
        dq TOK_OR,            kw_or
        dq TOK_END,           kw_end
        dq TOK_PIN,           kw_pin
        dq TOK_MOD,           kw_mod
        dq TOK_AND,           kw_and
        dq TOK_NOT,           kw_not
        dq TOK_ELIF,          kw_elif
        dq TOK_ELSE,          kw_else
        dq TOK_CONT,          kw_cont
        dq TOK_WHILE,         kw_while
        dq TOK_BREAK,         kw_break
        dq TOK_SRV_TEXT,      kw_srv_text
        dq TOK_SRV_HTML,      kw_srv_html
        dq TOK_SRV_JSON,      kw_srv_json
        dq TOK_SRV_DIR,       kw_srv_dir
        dq TOK_SRV_LISTEN,    kw_srv_listen
        dq TOK_SRV_PROXY,     kw_srv_proxy
        dq TOK_SRV_STATS,     kw_srv_stats
        dq TOK_DB_OPEN,       kw_db_open
        dq TOK_DB_EXEC,       kw_db_exec
        dq TOK_SRV_DB,        kw_srv_db
        dq TOK_SRV_DB_POST,   kw_srv_db_post
        dq TOK_SYS,           kw_sys
        dq TOK_SPAWN,         kw_spawn
        dq TOK_INPUT,         kw_input
        dq TOK_SRV_PUBLIC,    kw_srv_public
        dq TOK_SRV_NETWORK,   kw_srv_network
        dq TOK_SRV_NET_TOOLS, kw_srv_nettools
        dq TOK_NET_PING,      kw_net_ping
        dq TOK_NET_CHECK,     kw_net_check
        dq TOK_FW_STATUS,     kw_fw_status
        dq TOK_FW_ALLOW,      kw_fw_allow
        dq TOK_SLEEP,         kw_sleep
        dq TOK_FILE_WRITE,    kw_file_write
        dq TOK_FILE_READ,     kw_file_read
        dq TOK_LEN,           kw_len
        dq TOK_RAND,          kw_rand
        dq TOK_WGET,          kw_wget
        dq TOK_DB_SHOW,       kw_db_show
        dq TOK_CLS,           kw_cls
        dq TOK_COLOR,         kw_color
        dq TOK_BOX,           kw_box
        dq TOK_GUI_MSG,       kw_gui_msg
        dq TOK_GUI_WIN,       kw_gui_win
        dq TOK_GUI_LABEL,     kw_gui_lbl
        dq TOK_GUI_BTN,       kw_gui_btn
        dq TOK_GUI_SHOW,      kw_gui_show
        dq TOK_GUI_WEB,       kw_gui_web
        dq TOK_SRV_LISTEN_BG, kw_srv_lbg
        dq TOK_SRV_PUBLIC_BG, kw_srv_pbg
        dq TOK_GUI_PANEL,     kw_gpanel
        dq TOK_GUI_INPUT,     kw_ginput
        dq TOK_GUI_LIST,      kw_glist
        dq TOK_GUI_DB_REFRESH,kw_gdbref
        dq TOK_GUI_BTN_SQL,   kw_gbsql
        dq TOK_GUI_BTN_CMD,   kw_gbcmd
        dq TOK_SRV_AUTO_DEV,  kw_autodev
        dq TOK_IMPORT,        kw_import
        dq TOK_RET,           kw_ret
        dq TOK_RET,           kw_return
        dq TOK_PIN,           kw_print
        dq TOK_MOD,           kw_def
        dq TOK_TRUE,          kw_true
        dq TOK_FALSE,         kw_false
        dq TOK_LLAMA_START,   kw_llama_st
        dq TOK_LLAMA_ASK,     kw_llama_ask
        dq TOK_SRV_LLAMA,     kw_srv_llama
        dq TOK_CHART_SVG,     kw_chart_svg
        dq TOK_PREVIEW,       kw_preview
        dq TOK_TUI_AT,        kw_tui_at
        dq TOK_KEY_POLL,      kw_key_poll
        dq TOK_GAME_WIN,      kw_game_win
        dq TOK_GAME_CLR,      kw_game_clr
        dq TOK_GAME_RECT,     kw_game_rect
        dq TOK_GAME_TEXT,     kw_game_txt
        dq TOK_GAME_PRES,     kw_game_pres
        dq TOK_GAME_KEY,      kw_game_key
        dq TOK_GUI_ICON,      kw_gui_icon
        dq TOK_AUDIO_PLAY,    kw_aud_play
        dq TOK_AUDIO_STOP,    kw_aud_stop
        dq TOK_VIDEO_PLAY,    kw_vid_play
        dq TOK_GAME_IMG,      kw_game_img
        dq TOK_GAME_BEEP,     kw_game_beep
        dq TOK_GUI_IMG,       kw_gui_img
        dq TOK_ARR_SET,       kw_arr_set
        dq TOK_ARR_GET,       kw_arr_get
        dq TOK_TTS_SPEAK,     kw_tts_speak
        dq TOK_M_SQRT,        kw_m_sqrt
        dq TOK_M_SIN,         kw_m_sin
        dq TOK_M_COS,         kw_m_cos
        dq TOK_M_TAN,         kw_m_tan
        dq TOK_M_LOG,         kw_m_log
        dq TOK_M_POW,         kw_m_pow
        dq TOK_M_FACT,        kw_m_fact
        dq TOK_PC_HEALTH,     kw_pc_health
        dq TOK_PC_RAM,        kw_pc_ram
        dq TOK_PC_DISK,       kw_pc_disk
        dq TOK_PC_BAT,        kw_pc_bat
        dq TOK_PC_UP,         kw_pc_up
        dq TOK_ANIM_SPIN,     kw_anim_spin
        dq TOK_ANIM_BAR,      kw_anim_bar
        dq TOK_ANIM_TYPE,     kw_anim_type
        dq TOK_ANIM_RAIN,     kw_anim_rain
        dq TOK_FS_MKDIR,      kw_fs_mkdir
        dq TOK_FS_EXISTS,     kw_fs_exists
        dq TOK_FS_COPY,       kw_fs_copy
        dq TOK_FS_RM,         kw_fs_rm
        dq TOK_FS_LS,         kw_fs_ls
        dq TOK_SEC_HASH,      kw_sec_hash
        dq TOK_SEC_UUID,      kw_sec_uuid
        dq TOK_SEC_B64E,      kw_sec_b64e
        dq TOK_SEC_B64D,      kw_sec_b64d
        dq TOK_TUI_RGB,       kw_tui_rgb
        dq TOK_TUI_BGRGB,     kw_tui_bgrgb
        dq TOK_TUI_RESET,     kw_tui_reset
        dq TOK_TUI_HEADER,    kw_tui_header
        dq TOK_TUI_CARD,      kw_tui_card
        dq TOK_TUI_BADGE,     kw_tui_badge
        dq TOK_TUI_LINE,      kw_tui_line
        dq 0, 0

section .text
    global main

; ===========================================================================
; 1. ENTRY POINT & FILE I/O
; ===========================================================================
main:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 64

    mov [saved_argc], rcx
    mov [saved_argv], rdx

    mov ecx, 0
    call __acrt_iob_func
    mov [h_stdin], rax

    mov ecx, 1
    call __acrt_iob_func
    mov [h_stdout], rax

    mov ecx, 2
    call __acrt_iob_func
    mov [h_stderr], rax

    mov qword [flow_state], FLOW_NONE
    mov qword [cur_line], 1
    lea rax, [str_pool]
    mov [pool_cursor], rax

    call try_load_embedded_dya
    test rax, rax
    jg .start

    mov rax, [saved_argc]
    cmp rax, 2
    jl .from_stdin

    mov rdx, [saved_argv]
    mov rbx, [rdx + 8]              ; argv[1]

    mov rcx, rbx
    lea rdx, [cli_cmd_v]
    call strcmp
    test eax, eax
    jz .cli_ver

    mov rcx, rbx
    lea rdx, [cli_cmd_ver]
    call strcmp
    test eax, eax
    jz .cli_ver

    mov rcx, rbx
    lea rdx, [cli_cmd_help]
    call strcmp
    test eax, eax
    jz .cli_help

    mov rcx, rbx
    lea rdx, [cli_cmd_hflag]
    call strcmp
    test eax, eax
    jz .cli_help

    mov rcx, rbx
    lea rdx, [cli_cmd_install]
    call strcmp
    test eax, eax
    jz .cli_install

    mov rcx, rbx
    lea rdx, [cli_cmd_build]
    call strcmp
    test eax, eax
    jz .cli_build

    mov rcx, rbx
    lea rdx, [cli_cmd_db]
    call strcmp
    test eax, eax
    jz .cli_db

    mov rcx, rbx
    lea rdx, [cli_cmd_reg]
    call strcmp
    test eax, eax
    jz .cli_reg

    mov rcx, rbx
    lea rdx, [cli_cmd_run]
    call strcmp
    test eax, eax
    jnz .run_argv1
    cmp qword [saved_argc], 3
    jl .cli_help
    mov rdx, [saved_argv]
    mov rcx, [rdx + 16]
    jmp .open_dya_file

.run_argv1:
    mov rcx, rbx
.open_dya_file:
    lea rdx, [src_buf]
    mov r8d, 32767
    call io_read_file
    test rax, rax
    js die_open
    mov [src_len], rax
    jmp .start

.cli_ver:
    lea rcx, [cli_ver_str]
    call printf
    mov rcx, [h_stdout]
    call fflush
    jmp .ok_exit

.cli_help:
    lea rcx, [cli_help_str]
    call printf
    mov rcx, [h_stdout]
    call fflush
    jmp .ok_exit

.cli_install:
    cmp qword [saved_argc], 3
    jge .cli_inst_go
    lea rcx, [cli_usage_inst]
    call printf
    mov ecx, 1
    call exit
.cli_inst_go:
    mov rdx, [saved_argv]
    mov r12, [rdx + 16]             ; url
    xor rbx, rbx                    ; custom_name = NULL
    cmp qword [saved_argc], 4
    jl .cli_inst_call
    mov rbx, [rdx + 24]
.cli_inst_call:
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    call qword [fn_ds_install]
    test eax, eax
    jnz .cli_inst_err
    jmp .ok_exit
.cli_inst_err:
    mov ecx, 1
    call exit

.cli_build:
    cmp qword [saved_argc], 3
    jge .cli_build_go
    lea rcx, [cli_usage_build]
    call printf
    mov ecx, 1
    call exit
.cli_build_go:
    mov rdx, [saved_argv]
    mov r12, [rdx + 16]             ; input .dya
    xor rbx, rbx                    ; output .exe = NULL
    lea r13, [mode_term_str]        ; mode = "terminal"
    xor r14, r14                    ; icon_path = NULL
    cmp qword [saved_argc], 4
    jl .cli_build_call
    mov rbx, [rdx + 24]
    cmp qword [saved_argc], 5
    jl .cli_build_call
    mov r13, [rdx + 32]
    cmp qword [saved_argc], 6
    jl .cli_build_call
    mov r14, [rdx + 40]
.cli_build_call:
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, r13
    mov r9, r14
    call qword [fn_ds_build_f]
    test eax, eax
    jnz .cli_inst_err
    jmp .ok_exit

.cli_db:
    cmp qword [saved_argc], 3
    jge .cli_db_go
    lea rcx, [cli_usage_db]
    call printf
    mov ecx, 1
    call exit
.cli_db_go:
    mov rdx, [saved_argv]
    mov r12, [rdx + 16]             ; db path
    xor rbx, rbx                    ; sql = NULL (lists TABLES)
    cmp qword [saved_argc], 4
    jl .cli_db_call
    mov rbx, [rdx + 24]
.cli_db_call:
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    call qword [fn_ds_db_cli]
    test eax, eax
    jnz .cli_inst_err
    jmp .ok_exit

.cli_reg:
    call ensure_srv_dll
    call qword [fn_ds_reg_assoc]
    test eax, eax
    jnz .cli_inst_err
    jmp .ok_exit

.from_stdin:
    mov ecx, 0
    call __acrt_iob_func
    mov rcx, rax
    lea rdx, [src_buf]
    mov r8d, 16383
    call io_read_stream
    mov [src_len], rax

.start:
    mov rax, [src_len]
    test rax, rax
    jle .ok_exit

    lea rbx, [src_buf]
    mov byte [rbx + rax], 0

    ; Bangun token stream utama
    lea rsi, [src_buf]
    lea rdi, [tok_stream]
    mov r8, [pool_cursor]
    call lex_tokens
    mov [pool_cursor], r8
    mov [lex_pool_end], r8
    mov [tok_cursor_end], rdi

    ; Eksekusi token stream dari awal
    lea rsi, [tok_stream]
    call run_block

    mov rcx, [h_stdout]
    call fflush

.ok_exit:
    mov rcx, [g_srv]
    test rcx, rcx
    jz .exit_zero
    mov rax, [fn_ds_destroy]
    test rax, rax
    jz .exit_zero
    call rax
.exit_zero:
    xor ecx, ecx
    call exit

; Checks if this .exe has an appended .dya script ("DAYAEXEC" footer)
try_load_embedded_dya:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    and rsp, -16
    sub rsp, 32

    xor ecx, ecx
    lea rdx, [self_exe_path]
    mov r8d, 511
    call GetModuleFileNameA
    test eax, eax
    jz .embed_none

    lea rcx, [self_exe_path]
    lea rdx, [mode_rb]
    call fopen
    test rax, rax
    jz .embed_none
    mov rbx, rax                    ; FILE*

    mov rcx, rbx
    mov rdx, -16
    mov r8d, 2                      ; SEEK_END
    call fseek
    test eax, eax
    jnz .embed_close_none

    lea rcx, [embed_tail]
    mov edx, 1
    mov r8d, 16
    mov r9, rbx
    call fread
    cmp rax, 16
    jne .embed_close_none

    mov rax, [embed_tail + 8]
    mov rcx, [magic_dayaexec]
    cmp rax, rcx
    jne .embed_close_none

    mov r12, [embed_tail]           ; script len
    test r12, r12
    jle .embed_close_none
    cmp r12, 32767
    ja .embed_close_none

    mov rdx, r12
    add rdx, 16
    neg rdx
    mov rcx, rbx
    mov r8d, 2                      ; SEEK_END
    call fseek
    test eax, eax
    jnz .embed_close_none

    lea rcx, [src_buf]
    mov edx, 1
    mov r8, r12
    mov r9, rbx
    call fread
    mov [src_len], rax

    mov rcx, rbx
    call fclose
    mov rax, [src_len]
    lea rsp, [rbp - 16]
    pop r12
    pop rbx
    pop rbp
    ret

.embed_close_none:
    mov rcx, rbx
    call fclose
.embed_none:
    xor eax, eax
    lea rsp, [rbp - 16]
    pop r12
    pop rbx
    pop rbp
    ret

; Helper: RCX=url -> RAX=filename after last '/' (or cli_def_out)
extract_url_filename:
    mov rax, rcx
    xor r8, r8
.euf_loop:
    mov dl, [rax]
    test dl, dl
    jz .euf_done
    cmp dl, '/'
    jne .euf_next
    lea r8, [rax + 1]
.euf_next:
    inc rax
    jmp .euf_loop
.euf_done:
    test r8, r8
    jz .euf_def
    cmp byte [r8], 0
    je .euf_def
    mov rax, r8
    ret
.euf_def:
    lea rax, [cli_def_out]
    ret

; Helper: RAX = line number for current RSI (or cur_line)
get_err_line:
    lea rcx, [tok_stream]
    cmp rsi, rcx
    jb .gel_cur
    mov rax, rsi
    sub rax, rcx
    shr rax, 4
    cmp rax, 8192
    jae .gel_cur
    lea rcx, [tok_lines]
    mov rax, [rcx + rax * 8]
    test rax, rax
    jnz .gel_ok
.gel_cur:
    mov rax, [cur_line]
.gel_ok:
    ret

die_open:
    and rsp, -16
    sub rsp, 32
    lea rcx, [err_open_msg]
    call printf
    mov rcx, [h_stdout]
    call fflush
    mov ecx, 1
    call exit

die_syntax:
    and rsp, -16
    sub rsp, 32
    call get_err_line
    mov rdx, rax
    lea rcx, [err_syn_msg]
    call printf
    mov rcx, [h_stdout]
    call fflush
    mov ecx, 1
    call exit

die_unterm_str:
    and rsp, -16
    sub rsp, 32
    mov rdx, [cur_line]
    lea rcx, [err_str_msg]
    call printf
    mov rcx, [h_stdout]
    call fflush
    mov ecx, 1
    call exit

die_missing_eq:
    and rsp, -16
    sub rsp, 32
    call get_err_line
    mov rdx, rax
    lea rcx, [err_eq_msg]
    call printf
    mov rcx, [h_stdout]
    call fflush
    mov ecx, 1
    call exit

die_missing_end:
    and rsp, -16
    sub rsp, 32
    call get_err_line
    mov rdx, rax
    lea rcx, [err_end_msg]
    call printf
    mov rcx, [h_stdout]
    call fflush
    mov ecx, 1
    call exit

die_div_zero:
    and rsp, -16
    sub rsp, 32
    call get_err_line
    mov rdx, rax
    lea rcx, [err_div_msg]
    call printf
    mov rcx, [h_stdout]
    call fflush
    mov ecx, 1
    call exit

die_missing_paren:
    and rsp, -16
    sub rsp, 32
    call get_err_line
    mov rdx, rax
    lea rcx, [err_paren_msg]
    call printf
    mov rcx, [h_stdout]
    call fflush
    mov ecx, 1
    call exit

die_dll:
    and rsp, -16
    sub rsp, 32
    lea rcx, [err_dll_msg]
    call printf
    mov rcx, [h_stdout]
    call fflush
    mov ecx, 1
    call exit

; RCX=path, RDX=buf, R8D=max -> RAX=bytes or -1
io_read_file:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 64
    mov [rsp + 32], rdx
    mov [rsp + 40], r8d

    lea rdx, [mode_rb]
    call fopen
    test rax, rax
    jz .fail
    mov [rsp + 48], rax

    mov rcx, [rsp + 32]
    mov edx, 1
    mov r8d, [rsp + 40]
    mov r9, [rsp + 48]
    call fread
    mov [rsp + 56], rax

    mov rcx, [rsp + 48]
    call fclose
    mov rax, [rsp + 56]

    mov rsp, rbp
    pop rbp
    ret

.fail:
    mov rax, -1
    mov rsp, rbp
    pop rbp
    ret

; RCX=FILE*, RDX=buf, R8D=max -> RAX=bytes
io_read_stream:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 32
    mov r9, rcx
    mov rcx, rdx
    mov edx, 1
    call fread
    mov rsp, rbp
    pop rbp
    ret

; ===========================================================================
; 2. TOKENIZER (LEXER)
; Input : RSI=teks sumber, RDI=output token, R8=str_pool cursor
; Output: RDI=akhir token, R8=str_pool cursor terbaru
; ===========================================================================
lex_tokens:
    push rbx

.scan:
    mov al, [rsi]
    test al, al
    jz .end_tokens

    cmp al, ' '
    je .ws
    cmp al, 9
    je .ws
    cmp al, 13
    je .ws

    cmp al, ';'
    je .comment

    cmp al, '#'
    je .comment

    cmp al, 10
    je .tok_nl

    cmp al, '"'
    je .tok_str

    cmp al, '0'
    jb .word_chk
    cmp al, '9'
    ja .word_chk
    call .lex_num
    jmp .scan

.word_chk:
    cmp al, '_'
    je .is_word
    cmp al, 'A'
    jb .op_chk
    cmp al, 'Z'
    jbe .is_word
    cmp al, 'a'
    jb .op_chk
    cmp al, 'z'
    ja .op_chk
.is_word:
    call .lex_word
    jmp .scan

.op_chk:
    cmp al, '='
    jne .chk_bang
    cmp byte [rsi + 1], '='
    jne .tok_char
    add rsi, 2
    mov qword [rdi], TOK_OP
    mov qword [rdi + 8], OP_EQ
    call emit_tok_line
    add rdi, 16
    jmp .scan

.chk_bang:
    cmp al, '!'
    jne .chk_lt
    cmp byte [rsi + 1], '='
    jne .skip_ch
    add rsi, 2
    mov qword [rdi], TOK_OP
    mov qword [rdi + 8], OP_NE
    call emit_tok_line
    add rdi, 16
    jmp .scan

.chk_lt:
    cmp al, '<'
    jne .chk_gt
    cmp byte [rsi + 1], '='
    jne .tok_char
    add rsi, 2
    mov qword [rdi], TOK_OP
    mov qword [rdi + 8], OP_LE
    call emit_tok_line
    add rdi, 16
    jmp .scan

.chk_gt:
    cmp al, '>'
    jne .simple_ops
    cmp byte [rsi + 1], '='
    jne .tok_char
    add rsi, 2
    mov qword [rdi], TOK_OP
    mov qword [rdi + 8], OP_GE
    call emit_tok_line
    add rdi, 16
    jmp .scan

.simple_ops:
    cmp al, '+'
    je .tok_char
    cmp al, '-'
    je .tok_char
    cmp al, '*'
    je .tok_char
    cmp al, '/'
    je .tok_char
    cmp al, '%'
    je .tok_char
    cmp al, '='
    je .tok_char
    cmp al, '('
    je .tok_char
    cmp al, ')'
    je .tok_char
    cmp al, ','
    je .tok_char
    cmp al, ':'
    je .tok_char

.skip_ch:
    inc rsi
    jmp .scan

.tok_char:
    movzx rax, al
    mov qword [rdi], TOK_OP
    mov [rdi + 8], rax
    call emit_tok_line
    add rdi, 16
    inc rsi
    jmp .scan

.tok_nl:
    mov qword [rdi], TOK_OP
    mov qword [rdi + 8], OP_NL
    call emit_tok_line
    add rdi, 16
    inc qword [cur_line]
    inc rsi
    jmp .scan

.tok_str:
    inc rsi
    mov r9, r8
.copy_str:
    mov al, [rsi]
    test al, al
    jz die_unterm_str
    cmp al, '"'
    je .done_str
    cmp al, '\'
    je .esc_str
    mov [r8], al
    inc r8
    inc rsi
    jmp .copy_str
.esc_str:
    inc rsi
    mov al, [rsi]
    test al, al
    jz die_unterm_str
    cmp al, 'n'
    je .esc_n
    cmp al, 'r'
    je .esc_r
    cmp al, 't'
    je .esc_t
    mov [r8], al
    inc r8
    inc rsi
    jmp .copy_str
.esc_n:
    mov byte [r8], 10
    inc r8
    inc rsi
    jmp .copy_str
.esc_r:
    mov byte [r8], 13
    inc r8
    inc rsi
    jmp .copy_str
.esc_t:
    mov byte [r8], 9
    inc r8
    inc rsi
    jmp .copy_str
.done_str:
    mov byte [r8], 0
    inc r8
    inc rsi

    mov qword [rdi], TOK_STR
    mov [rdi + 8], r9
    call emit_tok_line
    add rdi, 16
    jmp .scan

.ws:
    inc rsi
    jmp .scan

.comment:
    inc rsi
    mov al, [rsi]
    test al, al
    jz .end_tokens
    cmp al, 10
    jne .comment
    jmp .scan

.lex_num:
    xor rax, rax
    xor rbx, rbx
.num_d:
    mov bl, [rsi]
    cmp bl, '0'
    jb .num_done
    cmp bl, '9'
    ja .num_done
    sub bl, '0'
    imul rax, rax, 10
    add rax, rbx
    inc rsi
    jmp .num_d
.num_done:
    mov qword [rdi], TOK_NUM
    mov [rdi + 8], rax
    call emit_tok_line
    add rdi, 16
    ret

.lex_word:
    push r9
    push r10
    push r11
    mov r9, rsi
.w_d:
    mov al, [rsi]
    cmp al, '_'
    je .w_next
    cmp al, '0'
    jb .w_chk_upper
    cmp al, '9'
    jbe .w_next
.w_chk_upper:
    cmp al, 'A'
    jb .w_done
    cmp al, 'Z'
    jbe .w_next
    cmp al, 'a'
    jb .w_done
    cmp al, 'z'
    ja .w_done
.w_next:
    inc rsi
    jmp .w_d
.w_done:
    mov rcx, rsi
    sub rcx, r9
    cmp rcx, 63
    ja .kw_err

.kw_search:
    lea r10, [kw_table]
.kw_loop:
    mov rax, [r10]
    test rax, rax
    jz .intern_var
    mov r11, [r10 + 8]
    xor rbx, rbx
.kw_cmp:
    cmp rbx, rcx
    je .kw_end_chk
    mov dl, [r9 + rbx]
    cmp dl, [r11 + rbx]
    jne .kw_next_entry
    inc rbx
    jmp .kw_cmp
.kw_end_chk:
    cmp byte [r11 + rbx], 0
    je .kw_found
.kw_next_entry:
    add r10, 16
    jmp .kw_loop

.intern_var:
    ; Cari atau buat variabel di var_names (maks MAX_VARS)
    xor r10, r10                    ; index = 0
    mov r11, [var_count]
.iv_loop:
    cmp r10, r11
    jae .iv_create
    mov rax, r10
    shl rax, 6                      ; index * 64
    lea rbx, [var_names]
    add rbx, rax
    xor rdx, rdx
.iv_cmp:
    cmp rdx, rcx
    je .iv_end_chk
    mov al, [r9 + rdx]
    cmp al, [rbx + rdx]
    jne .iv_next
    inc rdx
    jmp .iv_cmp
.iv_end_chk:
    cmp byte [rbx + rdx], 0
    je .iv_found
.iv_next:
    inc r10
    jmp .iv_loop

.iv_create:
    cmp r11, MAX_VARS
    jae .kw_err
    mov rax, r11
    shl rax, 6
    lea rbx, [var_names]
    add rbx, rax
    xor rdx, rdx
.iv_copy:
    cmp rdx, rcx
    je .iv_copy_done
    mov al, [r9 + rdx]
    mov [rbx + rdx], al
    inc rdx
    jmp .iv_copy
.iv_copy_done:
    mov byte [rbx + rdx], 0
    inc qword [var_count]
    mov r10, r11

.iv_found:
    mov qword [rdi], TOK_VAR
    mov [rdi + 8], r10
    call emit_tok_line
    add rdi, 16
    pop r11
    pop r10
    pop r9
    ret

.kw_found:
    pop r11
    pop r10
    pop r9
    mov [rdi], rax
    mov qword [rdi + 8], 0
    call emit_tok_line
    add rdi, 16
    ret

.kw_err:
    pop r11
    pop r10
    pop r9
    jmp die_syntax

.end_tokens:
    mov qword [rdi], TOK_EOF
    mov qword [rdi + 8], 0
    call emit_tok_line
    add rdi, 16
    pop rbx
    ret

emit_tok_line:
    push rax
    push rcx
    push rdx
    mov rax, rdi
    lea rcx, [tok_stream]
    sub rax, rcx
    shr rax, 4
    cmp rax, 8192
    jae .etl_done
    lea rcx, [tok_lines]
    mov rdx, [cur_line]
    mov [rcx + rax * 8], rdx
.etl_done:
    pop rdx
    pop rcx
    pop rax
    ret

; ===========================================================================
; 3. NAVIGASI TOKEN BLOK
; ===========================================================================
tok_skip_eol:
.loop:
    mov rcx, [rsi]
    cmp rcx, TOK_EOF
    je .done
    cmp rcx, TOK_OP
    jne .next
    cmp qword [rsi + 8], OP_NL
    je .eat_nl
.next:
    add rsi, 16
    jmp .loop
.eat_nl:
    add rsi, 16
.done:
    ret

; Cari TOK_ELIF, TOK_ELSE, atau TOK_END pada level bersarang saat ini
; Output: RAX = jenis token yang ditemukan
tok_to_alt_or_end:
    push rbx
    xor rbx, rbx
.loop:
    mov rax, [rsi]
    cmp rax, TOK_EOF
    je .eof

    cmp rax, TOK_IF
    je .inc_depth
    cmp rax, TOK_WHILE
    je .inc_depth
    cmp rax, TOK_MOD
    jne .chk_end
    cmp qword [rsi + 16], TOK_VAR
    je .inc_depth
.chk_end:
    cmp rax, TOK_END
    je .dec_depth

    test rbx, rbx
    jnz .next

    cmp rax, TOK_ELIF
    je .found
    cmp rax, TOK_ELSE
    je .found

.next:
    add rsi, 16
    jmp .loop

.inc_depth:
    inc rbx
    add rsi, 16
    jmp .loop

.dec_depth:
    test rbx, rbx
    jz .found
    dec rbx
    add rsi, 16
    jmp .loop

.found:
    pop rbx
    ret

.eof:
    mov rax, TOK_EOF
    pop rbx
    ret

; Maju melewati TOK_END pasangan blok
tok_past_end:
    push rbx
    xor rbx, rbx
.loop:
    mov rax, [rsi]
    cmp rax, TOK_EOF
    je die_missing_end
    cmp rax, TOK_IF
    je .inc_depth
    cmp rax, TOK_WHILE
    je .inc_depth
    cmp rax, TOK_MOD
    jne .chk_end
    cmp qword [rsi + 16], TOK_VAR
    je .inc_depth
.chk_end:
    cmp rax, TOK_END
    je .dec_depth
    add rsi, 16
    jmp .loop

.inc_depth:
    inc rbx
    add rsi, 16
    jmp .loop

.dec_depth:
    test rbx, rbx
    jz .done
    dec rbx
    add rsi, 16
    jmp .loop

.done:
    add rsi, 16
    pop rbx
    ret

; ===========================================================================
; 4. EKSEKUTOR TOKEN BLOK
; ===========================================================================
run_block:
    push rbx
    push r12
    sub rsp, 104

.loop:
    cmp qword [flow_state], FLOW_NONE
    jne .done

    mov rax, [rsi]
    cmp rax, TOK_EOF
    je .done
    cmp rax, TOK_END
    je .done
    cmp rax, TOK_ELIF
    je .done
    cmp rax, TOK_ELSE
    je .done

    cmp rax, TOK_OP
    jne .stmt
    cmp qword [rsi + 8], OP_NL
    jne .stmt
    add rsi, 16
    jmp .loop

.stmt:
    cmp rax, TOK_PIN
    je .run_pin
    cmp rax, TOK_IF
    je .run_if
    cmp rax, TOK_WHILE
    je .run_while
    cmp rax, TOK_BREAK
    je .run_break
    cmp rax, TOK_CONT
    je .run_cont
    cmp rax, TOK_MOD
    je .run_mod
    cmp rax, TOK_SRV_TEXT
    je .run_srv_text
    cmp rax, TOK_SRV_HTML
    je .run_srv_html
    cmp rax, TOK_SRV_JSON
    je .run_srv_json
    cmp rax, TOK_SRV_DIR
    je .run_srv_dir
    cmp rax, TOK_SRV_LISTEN
    je .run_srv_listen
    cmp rax, TOK_SRV_PROXY
    je .run_srv_proxy
    cmp rax, TOK_SRV_STATS
    je .run_srv_stats
    cmp rax, TOK_DB_OPEN
    je .run_db_open
    cmp rax, TOK_DB_EXEC
    je .run_db_exec
    cmp rax, TOK_SRV_DB
    je .run_srv_db
    cmp rax, TOK_SRV_DB_POST
    je .run_srv_db_post
    cmp rax, TOK_SYS
    je .run_sys
    cmp rax, TOK_SPAWN
    je .run_spawn
    cmp rax, TOK_SRV_PUBLIC
    je .run_srv_public
    cmp rax, TOK_SRV_NETWORK
    je .run_srv_network
    cmp rax, TOK_SRV_NET_TOOLS
    je .run_srv_net_tools
    cmp rax, TOK_NET_PING
    je .run_net_ping
    cmp rax, TOK_NET_CHECK
    je .run_net_check
    cmp rax, TOK_FW_STATUS
    je .run_fw_status
    cmp rax, TOK_FW_ALLOW
    je .run_fw_allow
    cmp rax, TOK_SLEEP
    je .run_sleep
    cmp rax, TOK_FILE_WRITE
    je .run_file_write
    cmp rax, TOK_WGET
    je .run_wget
    cmp rax, TOK_DB_SHOW
    je .run_db_show
    cmp rax, TOK_CLS
    je .run_cls
    cmp rax, TOK_COLOR
    je .run_color
    cmp rax, TOK_BOX
    je .run_box
    cmp rax, TOK_GUI_MSG
    je .run_gui_msg
    cmp rax, TOK_GUI_WIN
    je .run_gui_win
    cmp rax, TOK_GUI_LABEL
    je .run_gui_label
    cmp rax, TOK_GUI_BTN
    je .run_gui_btn
    cmp rax, TOK_GUI_SHOW
    je .run_gui_show
    cmp rax, TOK_GUI_WEB
    je .run_gui_web
    cmp rax, TOK_SRV_LISTEN_BG
    je .run_srv_listen_bg
    cmp rax, TOK_SRV_PUBLIC_BG
    je .run_srv_public_bg
    cmp rax, TOK_GUI_PANEL
    je .run_gui_panel
    cmp rax, TOK_GUI_INPUT
    je .run_gui_input
    cmp rax, TOK_GUI_LIST
    je .run_gui_list
    cmp rax, TOK_GUI_DB_REFRESH
    je .run_gui_db_refresh
    cmp rax, TOK_GUI_BTN_SQL
    je .run_gui_btn_sql
    cmp rax, TOK_GUI_BTN_CMD
    je .run_gui_btn_cmd
    cmp rax, TOK_SRV_AUTO_DEV
    je .run_srv_auto_dev
    cmp rax, TOK_IMPORT
    je .run_import
    cmp rax, TOK_RET
    je .run_ret
    cmp rax, TOK_LLAMA_START
    je .run_llama_start
    cmp rax, TOK_SRV_LLAMA
    je .run_srv_llama
    cmp rax, TOK_CHART_SVG
    je .run_chart_svg
    cmp rax, TOK_PREVIEW
    je .run_preview
    cmp rax, TOK_TUI_AT
    je .run_tui_at
    cmp rax, TOK_GAME_WIN
    je .run_game_win
    cmp rax, TOK_GAME_CLR
    je .run_game_clear
    cmp rax, TOK_GAME_RECT
    je .run_game_rect
    cmp rax, TOK_GAME_TEXT
    je .run_game_text
    cmp rax, TOK_GUI_ICON
    je .run_gui_icon
    cmp rax, TOK_AUDIO_PLAY
    je .run_audio_play
    cmp rax, TOK_AUDIO_STOP
    je .run_audio_stop
    cmp rax, TOK_VIDEO_PLAY
    je .run_video_play
    cmp rax, TOK_GAME_IMG
    je .run_game_img
    cmp rax, TOK_GAME_BEEP
    je .run_game_beep
    cmp rax, TOK_GUI_IMG
    je .run_gui_img
    cmp rax, TOK_ARR_SET
    je .run_arr_set
    cmp rax, TOK_TTS_SPEAK
    je .run_tts_speak
    cmp rax, TOK_PC_HEALTH
    je .run_pc_health
    cmp rax, TOK_ANIM_SPIN
    je .run_anim_spin
    cmp rax, TOK_ANIM_BAR
    je .run_anim_bar
    cmp rax, TOK_ANIM_TYPE
    je .run_anim_type
    cmp rax, TOK_ANIM_RAIN
    je .run_anim_rain
    cmp rax, TOK_FS_MKDIR
    je .run_fs_mkdir
    cmp rax, TOK_FS_COPY
    je .run_fs_copy
    cmp rax, TOK_FS_RM
    je .run_fs_rm
    cmp rax, TOK_FS_LS
    je .run_fs_ls
    cmp rax, TOK_TUI_RGB
    je .run_tui_rgb
    cmp rax, TOK_TUI_BGRGB
    je .run_tui_bgrgb
    cmp rax, TOK_TUI_RESET
    je .run_tui_reset
    cmp rax, TOK_TUI_HEADER
    je .run_tui_header
    cmp rax, TOK_TUI_CARD
    je .run_tui_card
    cmp rax, TOK_TUI_BADGE
    je .run_tui_badge
    cmp rax, TOK_TUI_LINE
    je .run_tui_line
    cmp rax, TOK_VAR
    je .run_var_stmt
    jmp die_syntax

.run_pin:
    add rsi, 16
    call eval_expr
    cmp qword [last_type], VAL_STR
    je .run_pin_str_val
    mov rdx, rax
    lea rcx, [fmt_int]
    call printf
    jmp .loop

.run_pin_str_val:
    mov rdx, rax
    lea rcx, [fmt_str]
    call printf
    jmp .loop

.run_var_stmt:
    cmp qword [rsi + 16], TOK_OP
    jne die_missing_eq
    cmp qword [rsi + 24], '('
    je .run_call_stmt
.run_assign:
    mov r12, [rsi + 8]
    add rsi, 16
    cmp qword [rsi], TOK_OP
    jne die_missing_eq
    cmp qword [rsi + 8], '='
    jne die_missing_eq
    add rsi, 16
    call eval_expr
    lea rbx, [var_vals]
    mov [rbx + r12 * 8], rax
    mov rcx, [last_type]
    lea rbx, [var_types]
    mov [rbx + r12 * 8], rcx
    jmp .loop

.run_call_stmt:
    call call_user_func
    jmp .loop

.run_break:
    add rsi, 16
    mov qword [flow_state], FLOW_BREAK
    jmp .done

.run_cont:
    add rsi, 16
    mov qword [flow_state], FLOW_CONT
    jmp .done

.run_mod:
    add rsi, 16
    cmp qword [rsi], TOK_VAR
    je .run_mod_def
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov rcx, [rsi + 8]
    add rsi, 16
    call load_mod_file
    jmp .loop

.run_mod_def:
    ; mod name(p1, p2, ...) ... end
    mov r12, [fn_count]
    cmp r12, MAX_FUNCS
    jae die_syntax
    mov rax, [rsi + 8]              ; function name var_id
    lea rbx, [fn_var_ids]
    mov [rbx + r12 * 8], rax
    add rsi, 16

    xor r8, r8                      ; param_count = 0
    cmp qword [rsi], TOK_OP
    jne .mod_hdr_eol
    cmp qword [rsi + 8], '('
    jne .mod_hdr_eol
    add rsi, 16
.mod_p_loop:
    cmp qword [rsi], TOK_OP
    jne .mod_p_var
    cmp qword [rsi + 8], ')'
    je .mod_p_close
    cmp qword [rsi + 8], ','
    jne die_syntax
    add rsi, 16
    jmp .mod_p_loop
.mod_p_var:
    cmp qword [rsi], TOK_VAR
    jne die_syntax
    cmp r8, MAX_PARAMS
    jae die_syntax
    mov rax, r12
    shl rax, 3
    add rax, r8
    lea rbx, [fn_params]
    mov rcx, [rsi + 8]
    mov [rbx + rax * 8], rcx
    inc r8
    add rsi, 16
    jmp .mod_p_loop
.mod_p_close:
    add rsi, 16
.mod_hdr_eol:
    lea rbx, [fn_param_cnt]
    mov [rbx + r12 * 8], r8
    call tok_skip_eol
    lea rbx, [fn_bodies]
    mov [rbx + r12 * 8], rsi
    inc qword [fn_count]
    call tok_past_end
    jmp .loop

.run_import:
    add rsi, 16
    cmp qword [rsi], TOK_STR
    je .imp_str
    cmp qword [rsi], TOK_VAR
    jne die_syntax
    mov rax, [rsi + 8]
    shl rax, 6
    lea r12, [var_names]
    add r12, rax
    add rsi, 16
    jmp .imp_resolve
.imp_str:
    mov r12, [rsi + 8]
    add rsi, 16
.imp_resolve:
    call ensure_srv_dll
    mov rcx, r12
    lea rdx, [import_path_buf]
    mov r8d, 512
    call qword [fn_ds_resolve]
    test eax, eax
    jnz die_open
    lea rcx, [import_path_buf]
    call load_mod_file
    jmp .loop

.run_ret:
    add rsi, 16
    mov qword [ret_val], 0
    mov qword [ret_type], VAL_INT
    mov rax, [rsi]
    cmp rax, TOK_EOF
    je .ret_done
    cmp rax, TOK_END
    je .ret_done
    cmp rax, TOK_OP
    jne .ret_eval
    cmp qword [rsi + 8], OP_NL
    je .ret_done
.ret_eval:
    call eval_expr
    mov [ret_val], rax
    mov rax, [last_type]
    mov [ret_type], rax
.ret_done:
    mov qword [flow_state], FLOW_RET
    jmp .done

.run_srv_text:
    lea rbx, [ct_text]
    jmp .run_srv_route_common

.run_srv_html:
    lea rbx, [ct_html]
    jmp .run_srv_route_common

.run_srv_json:
    lea rbx, [ct_json]

.run_srv_route_common:
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov r12, [rsi + 8]              ; path
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov [rsp + 64], rbx             ; save content_type
    mov rbx, [rsi + 8]              ; body
    add rsi, 16
    call ensure_srv_dll
    mov rcx, rbx
    call strlen
    mov rcx, [g_srv]
    lea rdx, [str_get]
    mov r8, r12
    mov r9d, 200
    mov r10, [rsp + 64]
    mov [rsp + 32], r10
    mov [rsp + 40], rbx
    mov [rsp + 48], rax
    call qword [fn_ds_route_st]
    jmp .loop

.run_srv_dir:
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov r12, [rsi + 8]              ; url_prefix
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov rbx, [rsi + 8]              ; local_dir
    add rsi, 16
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    mov r8, rbx
    call qword [fn_ds_serve_dir]
    jmp .loop

.run_srv_listen:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; port
    call ensure_srv_dll
    mov rcx, [h_stdout]
    call fflush
    mov rcx, [g_srv]
    lea rdx, [str_host_local]
    mov r8, r12
    xor r9d, r9d
    mov qword [rsp + 32], 1
    call qword [fn_ds_listen]
    jmp .loop

.run_srv_proxy:
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov r12, [rsi + 8]              ; url_prefix
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov rbx, [rsi + 8]              ; target_host
    add rsi, 16
    call eval_expr
    mov [rsp + 64], rax             ; target_port
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    mov r8, rbx
    mov r9, [rsp + 64]
    call qword [fn_ds_proxy]
    jmp .loop

.run_srv_stats:
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov r12, [rsi + 8]
    add rsi, 16
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    call qword [fn_ds_stats]
    jmp .loop

.run_db_open:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    call qword [fn_ds_db_open]
    jmp .loop

.run_db_exec:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    call qword [fn_ds_db_exec]
    jmp .loop

.run_srv_db:
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov r12, [rsi + 8]              ; path
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov rbx, [rsi + 8]              ; sql
    add rsi, 16
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    mov r8, rbx
    call qword [fn_ds_db_q]
    jmp .loop

.run_srv_db_post:
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov r12, [rsi + 8]              ; path
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov rbx, [rsi + 8]              ; sql
    add rsi, 16
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    mov r8, rbx
    call qword [fn_ds_db_p]
    jmp .loop

.run_sys:
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov r12, [rsi + 8]
    add rsi, 16
    call ensure_srv_dll
    mov rcx, r12
    call qword [fn_ds_sys]
    jmp .loop

.run_spawn:
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov r12, [rsi + 8]
    add rsi, 16
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    call qword [fn_ds_spawn]
    jmp .loop

.run_srv_public:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; port
    call ensure_srv_dll
    mov rcx, r12
    call qword [fn_ds_lan_urls]
    mov rcx, [g_srv]
    lea rdx, [str_host_pub]
    mov r8, r12
    xor r9d, r9d
    mov qword [rsp + 32], 1
    call qword [fn_ds_listen]
    jmp .loop

.run_srv_network:
    add rsi, 16
    cmp qword [rsi], TOK_STR
    jne die_syntax
    mov r12, [rsi + 8]
    add rsi, 16
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    call qword [fn_ds_network]
    jmp .loop

.run_srv_net_tools:
    add rsi, 16
    call ensure_srv_dll
    mov rcx, [g_srv]
    call qword [fn_ds_net_tools]
    jmp .loop

.run_net_ping:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, r12
    call qword [fn_ds_ping]
    jmp .loop

.run_net_check:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; host
    call eval_expr
    mov rbx, rax                    ; port
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8d, 1500
    call qword [fn_ds_tcp_chk]
    movsx rax, eax
    test rax, rax
    js .nc_closed
    lea rcx, [fmt_tcp_open]
    mov rdx, r12
    mov r8, rbx
    mov r9, rax
    call printf
    jmp .loop
.nc_closed:
    lea rcx, [fmt_tcp_closed]
    mov rdx, r12
    mov r8, rbx
    call printf
    jmp .loop

.run_fw_status:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, r12
    call qword [fn_ds_fw_stat]
    jmp .loop

.run_fw_allow:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, r12
    call qword [fn_ds_fw_allow]
    jmp .loop

.run_sleep:
    add rsi, 16
    call eval_expr
    mov rcx, rax
    call Sleep
    jmp .loop

.run_file_write:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; path
    call eval_expr                  ; content
    cmp qword [last_type], VAL_STR
    je .fw_is_str
    lea rcx, [tmp_str_a]
    lea rdx, [fmt_int_raw]
    mov r8, rax
    call sprintf
    lea rax, [tmp_str_a]
.fw_is_str:
    mov rbx, rax                    ; content ptr
    mov rcx, r12
    lea rdx, [mode_wb]
    call fopen
    test rax, rax
    jz .loop
    mov r12, rax                    ; FILE*
    mov rcx, rbx
    call strlen
    mov rcx, rbx
    mov edx, 1
    mov r8, rax
    mov r9, r12
    call fwrite
    mov rcx, r12
    call fclose
    jmp .loop

.run_wget:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; url
    call eval_expr
    mov rbx, rax                    ; out_path
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    call qword [fn_ds_wget]
    jmp .loop

.run_db_show:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    call qword [fn_ds_db_show]
    jmp .loop

.run_cls:
    add rsi, 16
    call ensure_srv_dll
    call qword [fn_ds_tui_cls]
    jmp .loop

.run_color:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, r12
    call qword [fn_ds_tui_color]
    jmp .loop

.run_box:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; title
    call eval_expr
    mov rbx, rax                    ; text
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    call qword [fn_ds_tui_box]
    jmp .loop

.run_gui_msg:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; title
    call eval_expr
    mov rbx, rax                    ; text
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    call qword [fn_ds_gui_msg]
    jmp .loop

.run_gui_win:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; title
    call eval_expr
    mov rbx, rax                    ; width
    call eval_expr
    mov [rsp + 64], rax             ; height
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 64]
    call qword [fn_ds_gui_win]
    jmp .loop

.run_gui_label:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; text
    call eval_expr
    mov rbx, rax                    ; x
    call eval_expr
    mov [rsp + 56], rax             ; y
    call eval_expr
    mov [rsp + 64], rax             ; w
    call eval_expr
    mov [rsp + 48], rax             ; h
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    mov r9, [rsp + 64]
    mov rax, [rsp + 48]
    mov [rsp + 32], rax
    call qword [fn_ds_gui_lbl]
    jmp .loop

.run_gui_btn:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; text
    call eval_expr
    mov rbx, rax                    ; x
    call eval_expr
    mov [rsp + 56], rax             ; y
    call eval_expr
    mov [rsp + 64], rax             ; w
    call eval_expr
    mov [rsp + 48], rax             ; h
    call eval_expr                  ; msg in rax
    mov [rsp + 40], rax
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    mov r9, [rsp + 64]
    mov rax, [rsp + 48]
    mov [rsp + 32], rax
    mov rax, [rsp + 40]
    mov [rsp + 40], rax
    call qword [fn_ds_gui_btn]
    jmp .loop

.run_gui_show:
    add rsi, 16
    call ensure_srv_dll
    call qword [fn_ds_gui_show]
    jmp .loop

.run_gui_web:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; title
    call eval_expr
    mov rbx, rax                    ; url
    call eval_expr
    mov [rsp + 56], rax             ; width
    call eval_expr
    mov [rsp + 64], rax             ; height
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    mov r9, [rsp + 64]
    call qword [fn_ds_gui_web]
    jmp .loop

.run_srv_listen_bg:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, [g_srv]
    lea rdx, [str_host_local]
    mov r8, r12
    xor r9d, r9d
    mov qword [rsp + 32], 0         ; block = 0 (background)
    call qword [fn_ds_listen]
    jmp .loop

.run_srv_public_bg:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, r12
    call qword [fn_ds_lan_urls]
    mov rcx, [g_srv]
    lea rdx, [str_host_pub]
    mov r8, r12
    xor r9d, r9d
    mov qword [rsp + 32], 0         ; block = 0 (background)
    call qword [fn_ds_listen]
    jmp .loop

.run_gui_panel:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; title
    call eval_expr
    mov rbx, rax                    ; x
    call eval_expr
    mov [rsp + 56], rax             ; y
    call eval_expr
    mov [rsp + 64], rax             ; w
    call eval_expr
    mov [rsp + 48], rax             ; h
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    mov r9, [rsp + 64]
    mov rax, [rsp + 48]
    mov [rsp + 32], rax
    call qword [fn_ds_gpanel]
    jmp .loop

.run_gui_input:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; placeholder
    call eval_expr
    mov rbx, rax                    ; x
    call eval_expr
    mov [rsp + 56], rax             ; y
    call eval_expr
    mov [rsp + 64], rax             ; w
    call eval_expr
    mov [rsp + 48], rax             ; h
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    mov r9, [rsp + 64]
    mov rax, [rsp + 48]
    mov [rsp + 32], rax
    call qword [fn_ds_ginput]
    jmp .loop

.run_gui_list:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; x
    call eval_expr
    mov rbx, rax                    ; y
    call eval_expr
    mov [rsp + 56], rax             ; w
    call eval_expr
    mov [rsp + 64], rax             ; h
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    mov r9, [rsp + 64]
    call qword [fn_ds_glist]
    jmp .loop

.run_gui_db_refresh:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; sql
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    call qword [fn_ds_gdbref]
    jmp .loop

.run_gui_btn_sql:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; text
    call eval_expr
    mov rbx, rax                    ; x
    call eval_expr
    mov [rsp + 64], rax             ; y
    call eval_expr
    mov [rsp + 72], rax             ; w
    call eval_expr
    mov [rsp + 80], rax             ; h
    call eval_expr
    mov [rsp + 88], rax             ; sql
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    mov r8, rbx
    mov r9, [rsp + 64]
    mov rax, [rsp + 72]
    mov [rsp + 32], rax
    mov rax, [rsp + 80]
    mov [rsp + 40], rax
    mov rax, [rsp + 88]
    mov [rsp + 48], rax
    call qword [fn_ds_gbsql]
    jmp .loop

.run_gui_btn_cmd:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; text
    call eval_expr
    mov rbx, rax                    ; x
    call eval_expr
    mov [rsp + 64], rax             ; y
    call eval_expr
    mov [rsp + 72], rax             ; w
    call eval_expr
    mov [rsp + 80], rax             ; h
    call eval_expr
    mov [rsp + 88], rax             ; cmd
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 64]
    mov r9, [rsp + 72]
    mov rax, [rsp + 80]
    mov [rsp + 32], rax
    mov rax, [rsp + 88]
    mov [rsp + 40], rax
    call qword [fn_ds_gbcmd]
    jmp .loop

.run_srv_auto_dev:
    add rsi, 16
    call ensure_srv_dll
    mov rcx, [g_srv]
    call qword [fn_ds_autodev]
    jmp .loop

.run_llama_start:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; model_path
    call eval_expr
    mov rbx, rax                    ; port
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    mov r8, rbx
    call qword [fn_ds_llama_st]
    jmp .loop

.run_srv_llama:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; path
    call eval_expr
    mov rbx, rax                    ; host
    call eval_expr
    mov [rsp + 64], rax             ; port
    call ensure_srv_dll
    mov rcx, [g_srv]
    mov rdx, r12
    mov r8, rbx
    mov r9, [rsp + 64]
    call qword [fn_ds_llama_rt]
    jmp .loop

.run_chart_svg:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; out_path
    call eval_expr
    mov rbx, rax                    ; title
    call eval_expr
    mov [rsp + 56], rax             ; labels_csv
    call eval_expr                  ; values_csv
    mov [rsp + 64], rax
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    mov r9, [rsp + 64]
    call qword [fn_ds_chart_svg]
    jmp .loop

.run_preview:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, r12
    call qword [fn_ds_preview]
    jmp .loop

.run_tui_at:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; x
    call eval_expr
    mov rbx, rax                    ; y
    call eval_expr                  ; text
    mov [rsp + 56], rax
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    call qword [fn_ds_tui_at]
    jmp .loop

.run_game_win:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; title
    call eval_expr
    mov rbx, rax                    ; width
    call eval_expr
    mov [rsp + 56], rax             ; height
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    call qword [fn_ds_game_win]
    jmp .loop

.run_game_clear:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; r
    call eval_expr
    mov rbx, rax                    ; g
    call eval_expr
    mov [rsp + 56], rax             ; b
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    call qword [fn_ds_game_clr]
    jmp .loop

.run_game_rect:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; x
    call eval_expr
    mov rbx, rax                    ; y
    call eval_expr
    mov [rsp + 64], rax             ; w
    call eval_expr
    mov [rsp + 72], rax             ; h
    call eval_expr
    mov [rsp + 80], rax             ; r
    call eval_expr
    mov [rsp + 88], rax             ; g
    call eval_expr
    mov [rsp + 96], rax             ; b
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 64]
    mov r9, [rsp + 72]
    mov rax, [rsp + 80]
    mov [rsp + 32], rax
    mov rax, [rsp + 88]
    mov [rsp + 40], rax
    mov rax, [rsp + 96]
    mov [rsp + 48], rax
    call qword [fn_ds_game_rect]
    jmp .loop

.run_game_text:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; x
    call eval_expr
    mov rbx, rax                    ; y
    call eval_expr
    mov [rsp + 64], rax             ; text
    call eval_expr
    mov [rsp + 72], rax             ; r
    call eval_expr
    mov [rsp + 80], rax             ; g
    call eval_expr
    mov [rsp + 88], rax             ; b
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 64]
    mov r9, [rsp + 72]
    mov rax, [rsp + 80]
    mov [rsp + 32], rax
    mov rax, [rsp + 88]
    mov [rsp + 40], rax
    call qword [fn_ds_game_txt]
    jmp .loop

.run_gui_icon:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, r12
    call qword [fn_ds_gui_icon]
    jmp .loop

.run_audio_play:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, r12
    call qword [fn_ds_aud_play]
    jmp .loop

.run_audio_stop:
    add rsi, 16
    call ensure_srv_dll
    call qword [fn_ds_aud_stop]
    jmp .loop

.run_video_play:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; path
    call eval_expr
    mov rbx, rax                    ; width
    call eval_expr
    mov [rsp + 56], rax             ; height
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    call qword [fn_ds_vid_play]
    jmp .loop

.run_game_img:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; path
    call eval_expr
    mov rbx, rax                    ; x
    call eval_expr
    mov [rsp + 64], rax             ; y
    call eval_expr
    mov [rsp + 72], rax             ; w
    call eval_expr
    mov [rsp + 80], rax             ; h
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 64]
    mov r9, [rsp + 72]
    mov rax, [rsp + 80]
    mov [rsp + 32], rax
    call qword [fn_ds_game_img]
    jmp .loop

.run_game_beep:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; freq
    call eval_expr
    mov rbx, rax                    ; ms
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    call qword [fn_ds_game_beep]
    jmp .loop

.run_gui_img:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; path
    call eval_expr
    mov rbx, rax                    ; x
    call eval_expr
    mov [rsp + 64], rax             ; y
    call eval_expr
    mov [rsp + 72], rax             ; w
    call eval_expr
    mov [rsp + 80], rax             ; h
    call ensure_srv_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 64]
    mov r9, [rsp + 72]
    mov rax, [rsp + 80]
    mov [rsp + 32], rax
    call qword [fn_ds_gui_img]
    jmp .loop

.run_arr_set:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; index
    call eval_expr                  ; value
    and r12, 4095
    lea rbx, [daya_arr]
    mov [rbx + r12 * 8], rax
    jmp .loop

.run_tts_speak:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_srv_dll
    mov rcx, r12
    call qword [fn_ds_tts]
    jmp .loop

.run_pc_health:
    add rsi, 16
    call ensure_health_dll
    call qword [fn_dh_report]
    jmp .loop

.run_anim_spin:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call eval_expr
    mov rbx, rax
    call ensure_anim_dll
    mov rcx, r12
    mov rdx, rbx
    call qword [fn_da_spin]
    jmp .loop

.run_anim_bar:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call eval_expr
    mov rbx, rax
    call ensure_anim_dll
    mov rcx, r12
    mov rdx, rbx
    call qword [fn_da_bar]
    jmp .loop

.run_anim_type:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call eval_expr
    mov rbx, rax
    call ensure_anim_dll
    mov rcx, r12
    mov rdx, rbx
    call qword [fn_da_type]
    jmp .loop

.run_anim_rain:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_anim_dll
    mov rcx, r12
    call qword [fn_da_rain]
    jmp .loop

.run_fs_mkdir:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_fs_dll
    mov rcx, r12
    call qword [fn_df_mkdir]
    jmp .loop

.run_fs_copy:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call eval_expr
    mov rbx, rax
    call ensure_fs_dll
    mov rcx, r12
    mov rdx, rbx
    call qword [fn_df_copy]
    jmp .loop

.run_fs_rm:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_fs_dll
    mov rcx, r12
    call qword [fn_df_rm]
    jmp .loop

.run_fs_ls:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call ensure_fs_dll
    mov rcx, r12
    call qword [fn_df_ls]
    jmp .loop

.run_tui_rgb:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call eval_expr
    mov rbx, rax
    call eval_expr
    mov [rsp + 56], rax
    call ensure_tui_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    call qword [fn_dt_rgb]
    jmp .loop

.run_tui_bgrgb:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call eval_expr
    mov rbx, rax
    call eval_expr
    mov [rsp + 56], rax
    call ensure_tui_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    call qword [fn_dt_bgrgb]
    jmp .loop

.run_tui_reset:
    add rsi, 16
    call ensure_tui_dll
    call qword [fn_dt_reset]
    jmp .loop

.run_tui_header:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; title
    call eval_expr
    mov rbx, rax                    ; subtitle
    call eval_expr
    mov [rsp + 64], rax             ; r
    call eval_expr
    mov [rsp + 72], rax             ; g
    call eval_expr
    mov [rsp + 80], rax             ; b
    call ensure_tui_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 64]
    mov r9, [rsp + 72]
    mov rax, [rsp + 80]
    mov [rsp + 32], rax
    call qword [fn_dt_header]
    jmp .loop

.run_tui_card:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; title
    call eval_expr
    mov rbx, rax                    ; body
    call eval_expr
    mov [rsp + 64], rax             ; r
    call eval_expr
    mov [rsp + 72], rax             ; g
    call eval_expr
    mov [rsp + 80], rax             ; b
    call ensure_tui_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 64]
    mov r9, [rsp + 72]
    mov rax, [rsp + 80]
    mov [rsp + 32], rax
    call qword [fn_dt_card]
    jmp .loop

.run_tui_badge:
    add rsi, 16
    call eval_expr
    mov r12, rax                    ; label
    call eval_expr
    mov rbx, rax                    ; r
    call eval_expr
    mov [rsp + 64], rax             ; g
    call eval_expr
    mov [rsp + 72], rax             ; b
    call ensure_tui_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 64]
    mov r9, [rsp + 72]
    call qword [fn_dt_badge]
    jmp .loop

.run_tui_line:
    add rsi, 16
    call eval_expr
    mov r12, rax
    call eval_expr
    mov rbx, rax
    call eval_expr
    mov [rsp + 56], rax
    call ensure_tui_dll
    mov rcx, r12
    mov rdx, rbx
    mov r8, [rsp + 56]
    call qword [fn_dt_line]
    jmp .loop

.run_if:
    add rsi, 16
    call eval_expr
    call tok_skip_eol
    test rax, rax
    jnz .if_exec

.if_alt:
    call tok_to_alt_or_end
    cmp rax, TOK_ELIF
    je .if_elif
    cmp rax, TOK_ELSE
    je .if_else
    cmp rax, TOK_END
    je .if_end
    jmp die_missing_end

.if_elif:
    add rsi, 16
    call eval_expr
    call tok_skip_eol
    test rax, rax
    jnz .if_exec
    jmp .if_alt

.if_else:
    add rsi, 16
    call tok_skip_eol

.if_exec:
    call run_block
    cmp qword [flow_state], FLOW_NONE
    jne .done

.if_tail:
    cmp qword [rsi], TOK_END
    je .if_end
    cmp qword [rsi], TOK_ELIF
    je .if_skip_alt
    cmp qword [rsi], TOK_ELSE
    je .if_skip_alt
    jmp die_syntax

.if_skip_alt:
    add rsi, 16
    call tok_to_alt_or_end
    jmp .if_tail

.if_end:
    add rsi, 16
    jmp .loop

.run_while:
    add rsi, 16
    mov r12, rsi                    ; R12 = awal token kondisi while

.while_loop:
    mov rsi, r12
    call eval_expr
    call tok_skip_eol
    test rax, rax
    jz .while_done

    mov qword [flow_state], FLOW_NONE
    call run_block

    cmp qword [flow_state], FLOW_BREAK
    je .while_done

    mov qword [flow_state], FLOW_NONE
    jmp .while_loop

.while_done:
    mov qword [flow_state], FLOW_NONE
    mov rsi, r12
    call tok_past_end
    jmp .loop

.done:
    add rsp, 104
    pop r12
    pop rbx
    ret

ensure_srv_dll:
    cmp qword [g_srv], 0
    jne .ok
    sub rsp, 40
    lea rcx, [dll_name]
    call LoadLibraryA
    test rax, rax
    jz die_dll
    mov [h_srv_dll], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_create]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_create], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_route_st]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_route_st], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_serve_dir]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_serve_dir], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_listen]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_listen], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_destroy]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_destroy], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_proxy]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_proxy], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_stats]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_stats], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_db_open]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_db_open], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_db_exec]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_db_exec], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_db_q]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_db_q], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_db_p]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_db_p], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_sys]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_sys], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_spawn]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_spawn], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_lan_urls]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_lan_urls], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_network]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_network], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_net_tools]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_net_tools], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_ping]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_ping], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_tcp_chk]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_tcp_chk], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_fw_stat]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_fw_stat], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_fw_allow]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_fw_allow], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_wget]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_wget], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_install]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_install], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_db_show]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_db_show], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_db_cli]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_db_cli], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_tui_cls]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_tui_cls], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_tui_color]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_tui_color], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_tui_box]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_tui_box], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_gui_msg]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_gui_msg], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_gui_win]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_gui_win], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_gui_lbl]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_gui_lbl], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_gui_btn]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_gui_btn], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_gui_show]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_gui_show], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_gui_web]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_gui_web], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_build]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_build], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_build_m]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_build_m], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_build_f]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_build_f], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_reg_assoc]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_reg_assoc], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_gpanel]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_gpanel], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_ginput]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_ginput], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_glist]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_glist], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_gdbref]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_gdbref], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_gbsql]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_gbsql], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_gbcmd]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_gbcmd], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_autodev]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_autodev], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_resolve]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_resolve], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_llama_st]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_llama_st], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_llama_ask]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_llama_ask], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_llama_rt]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_llama_rt], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_chart_svg]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_chart_svg], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_preview]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_preview], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_tui_at]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_tui_at], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_key_poll]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_key_poll], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_game_win]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_game_win], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_game_clr]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_game_clr], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_game_rect]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_game_rect], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_game_txt]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_game_txt], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_game_pres]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_game_pres], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_game_key]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_game_key], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_gui_icon]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_gui_icon], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_aud_play]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_aud_play], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_aud_stop]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_aud_stop], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_vid_play]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_vid_play], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_game_img]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_game_img], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_game_beep]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_game_beep], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_gui_img]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_gui_img], rax

    mov rcx, [h_srv_dll]
    lea rdx, [sym_tts]
    call GetProcAddress
    test rax, rax
    jz die_dll
    mov [fn_ds_tts], rax

    call qword [fn_ds_create]
    test rax, rax
    jz die_dll
    mov [g_srv], rax
    add rsp, 40
.ok:
    ret

ensure_math_dll:
    cmp qword [h_math_dll], 0
    jne .m_ok
    sub rsp, 40
    lea rcx, [dll_math_name]
    call LoadLibraryA
    test rax, rax
    jz die_dll
    mov [h_math_dll], rax

    mov rcx, rax
    lea rdx, [sym_dm_sqrt]
    call GetProcAddress
    mov [fn_dm_sqrt], rax

    mov rcx, [h_math_dll]
    lea rdx, [sym_dm_sin]
    call GetProcAddress
    mov [fn_dm_sin], rax

    mov rcx, [h_math_dll]
    lea rdx, [sym_dm_cos]
    call GetProcAddress
    mov [fn_dm_cos], rax

    mov rcx, [h_math_dll]
    lea rdx, [sym_dm_tan]
    call GetProcAddress
    mov [fn_dm_tan], rax

    mov rcx, [h_math_dll]
    lea rdx, [sym_dm_log]
    call GetProcAddress
    mov [fn_dm_log], rax

    mov rcx, [h_math_dll]
    lea rdx, [sym_dm_pow]
    call GetProcAddress
    mov [fn_dm_pow], rax

    mov rcx, [h_math_dll]
    lea rdx, [sym_dm_fact]
    call GetProcAddress
    mov [fn_dm_fact], rax
    add rsp, 40
.m_ok:
    ret

ensure_health_dll:
    cmp qword [h_health_dll], 0
    jne .h_ok
    sub rsp, 40
    lea rcx, [dll_health_name]
    call LoadLibraryA
    test rax, rax
    jz die_dll
    mov [h_health_dll], rax

    mov rcx, rax
    lea rdx, [sym_dh_report]
    call GetProcAddress
    mov [fn_dh_report], rax

    mov rcx, [h_health_dll]
    lea rdx, [sym_dh_ram]
    call GetProcAddress
    mov [fn_dh_ram], rax

    mov rcx, [h_health_dll]
    lea rdx, [sym_dh_disk]
    call GetProcAddress
    mov [fn_dh_disk], rax

    mov rcx, [h_health_dll]
    lea rdx, [sym_dh_bat]
    call GetProcAddress
    mov [fn_dh_bat], rax

    mov rcx, [h_health_dll]
    lea rdx, [sym_dh_up]
    call GetProcAddress
    mov [fn_dh_up], rax
    add rsp, 40
.h_ok:
    ret

ensure_anim_dll:
    cmp qword [h_anim_dll], 0
    jne .a_ok
    sub rsp, 40
    lea rcx, [dll_anim_name]
    call LoadLibraryA
    test rax, rax
    jz die_dll
    mov [h_anim_dll], rax

    mov rcx, rax
    lea rdx, [sym_da_spin]
    call GetProcAddress
    mov [fn_da_spin], rax

    mov rcx, [h_anim_dll]
    lea rdx, [sym_da_bar]
    call GetProcAddress
    mov [fn_da_bar], rax

    mov rcx, [h_anim_dll]
    lea rdx, [sym_da_type]
    call GetProcAddress
    mov [fn_da_type], rax

    mov rcx, [h_anim_dll]
    lea rdx, [sym_da_rain]
    call GetProcAddress
    mov [fn_da_rain], rax
    add rsp, 40
.a_ok:
    ret

ensure_fs_dll:
    cmp qword [h_fs_dll], 0
    jne .f_ok
    sub rsp, 40
    lea rcx, [dll_fs_name]
    call LoadLibraryA
    test rax, rax
    jz die_dll
    mov [h_fs_dll], rax

    mov rcx, rax
    lea rdx, [sym_df_mkdir]
    call GetProcAddress
    mov [fn_df_mkdir], rax

    mov rcx, [h_fs_dll]
    lea rdx, [sym_df_exists]
    call GetProcAddress
    mov [fn_df_exists], rax

    mov rcx, [h_fs_dll]
    lea rdx, [sym_df_copy]
    call GetProcAddress
    mov [fn_df_copy], rax

    mov rcx, [h_fs_dll]
    lea rdx, [sym_df_rm]
    call GetProcAddress
    mov [fn_df_rm], rax

    mov rcx, [h_fs_dll]
    lea rdx, [sym_df_ls]
    call GetProcAddress
    mov [fn_df_ls], rax
    add rsp, 40
.f_ok:
    ret

ensure_sec_dll:
    cmp qword [h_sec_dll], 0
    jne .s_ok
    sub rsp, 40
    lea rcx, [dll_sec_name]
    call LoadLibraryA
    test rax, rax
    jz die_dll
    mov [h_sec_dll], rax

    mov rcx, rax
    lea rdx, [sym_dx_hash]
    call GetProcAddress
    mov [fn_dx_hash], rax

    mov rcx, [h_sec_dll]
    lea rdx, [sym_dx_uuid]
    call GetProcAddress
    mov [fn_dx_uuid], rax

    mov rcx, [h_sec_dll]
    lea rdx, [sym_dx_b64e]
    call GetProcAddress
    mov [fn_dx_b64e], rax

    mov rcx, [h_sec_dll]
    lea rdx, [sym_dx_b64d]
    call GetProcAddress
    mov [fn_dx_b64d], rax
    add rsp, 40
.s_ok:
    ret

ensure_tui_dll:
    cmp qword [h_tui_dll], 0
    jne .t_ok
    sub rsp, 40
    lea rcx, [dll_tui_name]
    call LoadLibraryA
    test rax, rax
    jz die_dll
    mov [h_tui_dll], rax

    mov rcx, rax
    lea rdx, [sym_dt_rgb]
    call GetProcAddress
    mov [fn_dt_rgb], rax

    mov rcx, [h_tui_dll]
    lea rdx, [sym_dt_bgrgb]
    call GetProcAddress
    mov [fn_dt_bgrgb], rax

    mov rcx, [h_tui_dll]
    lea rdx, [sym_dt_reset]
    call GetProcAddress
    mov [fn_dt_reset], rax

    mov rcx, [h_tui_dll]
    lea rdx, [sym_dt_header]
    call GetProcAddress
    mov [fn_dt_header], rax

    mov rcx, [h_tui_dll]
    lea rdx, [sym_dt_card]
    call GetProcAddress
    mov [fn_dt_card], rax

    mov rcx, [h_tui_dll]
    lea rdx, [sym_dt_badge]
    call GetProcAddress
    mov [fn_dt_badge], rax

    mov rcx, [h_tui_dll]
    lea rdx, [sym_dt_line]
    call GetProcAddress
    mov [fn_dt_line], rax
    add rsp, 40
.t_ok:
    ret

load_mod_file:
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 64
    mov [rsp + 32], rsi

    lea rdx, [mod_buf]
    mov r8d, 16383
    call io_read_file
    test rax, rax
    js die_open
    lea rbx, [mod_buf]
    mov byte [rbx + rax], 0

    mov rdi, [tok_cursor_end]
    mov [rsp + 40], rdi
    lea rsi, [mod_buf]
    mov r8, [pool_cursor]
    call lex_tokens
    mov [pool_cursor], r8
    mov [lex_pool_end], r8
    mov [tok_cursor_end], rdi

    mov rsi, [rsp + 40]
    mov qword [flow_state], FLOW_NONE
    call run_block

    mov rsi, [rsp + 32]
    mov rsp, rbp
    pop rbp
    ret

; ===========================================================================
; 5. EVALUATOR EKSPRESI
; ===========================================================================
eval_expr:
    jmp eval_or

eval_or:
    push rbx
    call eval_and
.loop:
    cmp qword [rsi], TOK_OR
    jne .done
    add rsi, 16
    mov rbx, rax
    call eval_and
    test rbx, rbx
    jnz .t
    test rax, rax
    jnz .t
    xor rax, rax
    jmp .loop
.t:
    mov rax, 1
    jmp .loop
.done:
    pop rbx
    ret

eval_and:
    push rbx
    call eval_cmp
.loop:
    cmp qword [rsi], TOK_AND
    jne .done
    add rsi, 16
    mov rbx, rax
    call eval_cmp
    test rbx, rbx
    jz .f
    test rax, rax
    jz .f
    mov rax, 1
    jmp .loop
.f:
    xor rax, rax
    jmp .loop
.done:
    pop rbx
    ret

eval_cmp:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    and rsp, -16
    sub rsp, 32

    call eval_add
    mov r12, rax                    ; left val
    mov r13, [last_type]            ; left type
    cmp qword [rsi], TOK_OP
    jne .done_no_op
    mov rbx, [rsi + 8]
    cmp rbx, OP_EQ
    je .cmp_run
    cmp rbx, OP_NE
    je .cmp_run
    cmp rbx, '<'
    je .cmp_run
    cmp rbx, '>'
    je .cmp_run
    cmp rbx, OP_LE
    je .cmp_run
    cmp rbx, OP_GE
    je .cmp_run
.done_no_op:
    mov rax, r12
    mov [last_type], r13
    jmp .done

.cmp_run:
    add rsi, 16
    call eval_add                   ; right val in rax, right type in [last_type]
    cmp r13, VAL_STR
    jne .cmp_int
    cmp qword [last_type], VAL_STR
    jne .cmp_int

    ; String comparison via strcmp(left, right)
    mov rcx, r12
    mov rdx, rax
    call strcmp
    movsx rax, eax
    xor rcx, rcx                    ; compare against 0
    mov qword [last_type], VAL_INT
    cmp rbx, OP_EQ
    je .s_eq
    cmp rbx, OP_NE
    je .s_ne
    cmp rbx, '<'
    je .s_lt
    cmp rbx, '>'
    je .s_gt
    cmp rbx, OP_LE
    je .s_le
    jmp .s_ge
.s_eq:
    cmp rax, 0
    sete al
    movzx rax, al
    jmp .done
.s_ne:
    cmp rax, 0
    setne al
    movzx rax, al
    jmp .done
.s_lt:
    cmp rax, 0
    setl al
    movzx rax, al
    jmp .done
.s_gt:
    cmp rax, 0
    setg al
    movzx rax, al
    jmp .done
.s_le:
    cmp rax, 0
    setle al
    movzx rax, al
    jmp .done
.s_ge:
    cmp rax, 0
    setge al
    movzx rax, al
    jmp .done

.cmp_int:
    mov qword [last_type], VAL_INT
    mov rcx, r12
    cmp rbx, OP_EQ
    je .o_eq
    cmp rbx, OP_NE
    je .o_ne
    cmp rbx, '<'
    je .o_lt
    cmp rbx, '>'
    je .o_gt
    cmp rbx, OP_LE
    je .o_le
    cmp rbx, OP_GE
    je .o_ge

.o_eq:
    cmp rcx, rax
    sete al
    movzx rax, al
    jmp .done
.o_ne:
    cmp rcx, rax
    setne al
    movzx rax, al
    jmp .done
.o_lt:
    cmp rcx, rax
    setl al
    movzx rax, al
    jmp .done
.o_gt:
    cmp rcx, rax
    setg al
    movzx rax, al
    jmp .done
.o_le:
    cmp rcx, rax
    setle al
    movzx rax, al
    jmp .done
.o_ge:
    cmp rcx, rax
    setge al
    movzx rax, al

.done:
    lea rsp, [rbp - 24]
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

eval_add:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    and rsp, -16
    sub rsp, 32

    call eval_mul
.loop:
    cmp qword [rsi], TOK_OP
    jne .done
    mov rbx, [rsi + 8]
    cmp rbx, '+'
    je .a_plus
    cmp rbx, '-'
    je .a_minus
    jmp .done
.a_plus:
    mov r12, rax                    ; left val
    mov r13, [last_type]            ; left type
    add rsi, 16
    call eval_mul
    mov r14, [last_type]            ; right type
    cmp r13, VAL_STR
    je .str_concat
    cmp r14, VAL_STR
    je .str_concat
    add rax, r12
    mov qword [last_type], VAL_INT
    jmp .loop

.str_concat:
    ; Convert left (r12, r13) to string, right (r15, r14) to string
    mov r15, rax
    cmp r13, VAL_STR
    je .left_is_str
    lea rcx, [tmp_str_a]
    lea rdx, [fmt_int_raw]
    mov r8, r12
    call sprintf
    lea r12, [tmp_str_a]
.left_is_str:
    mov rax, r15
    cmp r14, VAL_STR
    je .right_is_str
    lea rcx, [tmp_str_b]
    lea rdx, [fmt_int_raw]
    mov r8, r15
    call sprintf
    lea rax, [tmp_str_b]
.right_is_str:
    ; Copy left (r12) + right (rax) into str_pool (wrap if near end)
    mov r8, [pool_cursor]
    lea r9, [str_pool + 57344]
    cmp r8, r9
    jb .cp_pool_ok
    mov r8, [lex_pool_end]
.cp_pool_ok:
    mov r9, r8                      ; start of new string
.cp_l:
    mov cl, [r12]
    test cl, cl
    jz .cp_r
    mov [r8], cl
    inc r8
    inc r12
    jmp .cp_l
.cp_r:
    mov cl, [rax]
    test cl, cl
    jz .cp_done
    mov [r8], cl
    inc r8
    inc rax
    jmp .cp_r
.cp_done:
    mov byte [r8], 0
    inc r8
    mov [pool_cursor], r8
    mov rax, r9
    mov qword [last_type], VAL_STR
    jmp .loop

.a_minus:
    mov r12, rax
    add rsi, 16
    call eval_mul
    mov rdx, rax
    mov rax, r12
    sub rax, rdx
    mov qword [last_type], VAL_INT
    jmp .loop
.done:
    lea rsp, [rbp - 40]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

eval_mul:
    push rbx
    push r12
    push rdx
    call eval_unary
.loop:
    cmp qword [rsi], TOK_OP
    jne .done
    mov rbx, [rsi + 8]
    cmp rbx, '*'
    je .m_star
    cmp rbx, '/'
    je .m_slash
    cmp rbx, '%'
    je .m_pct
    jmp .done
.m_star:
    add rsi, 16
    mov r12, rax
    call eval_unary
    imul rax, r12
    jmp .loop
.m_slash:
    add rsi, 16
    mov r12, rax
    call eval_unary
    test rax, rax
    jz die_div_zero
    mov rbx, rax
    mov rax, r12
    cqo
    idiv rbx
    jmp .loop
.m_pct:
    add rsi, 16
    mov r12, rax
    call eval_unary
    test rax, rax
    jz die_div_zero
    mov rbx, rax
    mov rax, r12
    cqo
    idiv rbx
    mov rax, rdx
    jmp .loop
.done:
    pop rdx
    pop r12
    pop rbx
    ret

eval_unary:
    cmp qword [rsi], TOK_NOT
    je .u_not
    cmp qword [rsi], TOK_OP
    jne eval_primary
    cmp qword [rsi + 8], '-'
    je .u_neg
    cmp qword [rsi + 8], '+'
    je .u_pos
    jmp eval_primary

.u_not:
    add rsi, 16
    call eval_unary
    test rax, rax
    setz al
    movzx rax, al
    ret

.u_neg:
    add rsi, 16
    call eval_unary
    neg rax
    ret

.u_pos:
    add rsi, 16
    jmp eval_unary

eval_primary:
    cmp qword [rsi], TOK_NUM
    je .p_num
    cmp qword [rsi], TOK_TRUE
    je .p_true
    cmp qword [rsi], TOK_FALSE
    je .p_false
    cmp qword [rsi], TOK_STR
    je .p_str
    cmp qword [rsi], TOK_VAR
    je .p_var
    cmp qword [rsi], TOK_INPUT
    je .p_input
    cmp qword [rsi], TOK_FILE_READ
    je .p_file_read
    cmp qword [rsi], TOK_LEN
    je .p_len
    cmp qword [rsi], TOK_RAND
    je .p_rand
    cmp qword [rsi], TOK_LLAMA_ASK
    je .p_llama_ask
    cmp qword [rsi], TOK_KEY_POLL
    je .p_key_poll
    cmp qword [rsi], TOK_GAME_PRES
    je .p_game_pres
    cmp qword [rsi], TOK_GAME_KEY
    je .p_game_key
    cmp qword [rsi], TOK_ARR_GET
    je .p_arr_get
    cmp qword [rsi], TOK_M_SQRT
    je .p_m_sqrt
    cmp qword [rsi], TOK_M_SIN
    je .p_m_sin
    cmp qword [rsi], TOK_M_COS
    je .p_m_cos
    cmp qword [rsi], TOK_M_TAN
    je .p_m_tan
    cmp qword [rsi], TOK_M_LOG
    je .p_m_log
    cmp qword [rsi], TOK_M_POW
    je .p_m_pow
    cmp qword [rsi], TOK_M_FACT
    je .p_m_fact
    cmp qword [rsi], TOK_PC_RAM
    je .p_pc_ram
    cmp qword [rsi], TOK_PC_DISK
    je .p_pc_disk
    cmp qword [rsi], TOK_PC_BAT
    je .p_pc_bat
    cmp qword [rsi], TOK_PC_UP
    je .p_pc_up
    cmp qword [rsi], TOK_FS_EXISTS
    je .p_fs_exists
    cmp qword [rsi], TOK_SEC_HASH
    je .p_sec_hash
    cmp qword [rsi], TOK_SEC_UUID
    je .p_sec_uuid
    cmp qword [rsi], TOK_SEC_B64E
    je .p_sec_b64e
    cmp qword [rsi], TOK_SEC_B64D
    je .p_sec_b64d
    cmp qword [rsi], TOK_OP
    jne die_syntax
    cmp qword [rsi + 8], '('
    jne die_syntax

    add rsi, 16
    call eval_expr
    cmp qword [rsi], TOK_OP
    jne die_missing_paren
    cmp qword [rsi + 8], ')'
    jne die_missing_paren
    add rsi, 16
    ret

.p_num:
    mov rax, [rsi + 8]
    mov qword [last_type], VAL_INT
    add rsi, 16
    ret

.p_true:
    mov rax, 1
    mov qword [last_type], VAL_INT
    add rsi, 16
    ret

.p_false:
    xor eax, eax
    mov qword [last_type], VAL_INT
    add rsi, 16
    ret

.p_str:
    mov rax, [rsi + 8]
    mov qword [last_type], VAL_STR
    add rsi, 16
    ret

.p_var:
    cmp qword [rsi + 16], TOK_OP
    jne .p_var_val
    cmp qword [rsi + 24], '('
    jne .p_var_val
    ; Only treat as function call if var_id is defined in fn_var_ids
    mov r8, [rsi + 8]
    xor r9, r9
    mov r10, [fn_count]
    lea r11, [fn_var_ids]
.pv_chk_fn:
    cmp r9, r10
    jae .p_var_val
    cmp r8, [r11 + r9 * 8]
    je call_user_func
    inc r9
    jmp .pv_chk_fn
.p_var_val:
    mov rbx, [rsi + 8]
    lea rcx, [var_vals]
    mov rax, [rcx + rbx * 8]
    lea rcx, [var_types]
    mov rdx, [rcx + rbx * 8]
    mov [last_type], rdx
    add rsi, 16
    ret

.p_input:
    add rsi, 16
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 32

    cmp qword [rsi], TOK_STR
    jne .in_read
    mov rdx, [rsi + 8]
    add rsi, 16
    lea rcx, [fmt_str_raw]
    call printf
    mov rcx, [h_stdout]
    call fflush

.in_read:
    lea rcx, [in_buf]
    mov edx, 1023
    mov r8, [h_stdin]
    call fgets
    test rax, rax
    jnz .in_trim
    mov byte [in_buf], 0

.in_trim:
    ; Hapus \r dan \n di akhir
    lea rcx, [in_buf]
.trim_l:
    mov al, [rcx]
    test al, al
    jz .in_parse
    cmp al, 10
    je .trim_z
    cmp al, 13
    je .trim_z
    inc rcx
    jmp .trim_l
.trim_z:
    mov byte [rcx], 0

.in_parse:
    ; Cek apakah semua karakter adalah angka (opsional '-' di awal)
    lea rcx, [in_buf]
    mov al, [rcx]
    test al, al
    jz .in_as_str
    xor r8d, r8d                    ; neg flag
    cmp al, '-'
    jne .in_chk_d
    mov r8d, 1
    inc rcx
    cmp byte [rcx], 0
    je .in_as_str
.in_chk_d:
    xor rax, rax
.in_d_loop:
    movzx rdx, byte [rcx]
    test dl, dl
    jz .in_is_num
    cmp dl, '0'
    jb .in_as_str
    cmp dl, '9'
    ja .in_as_str
    sub dl, '0'
    imul rax, rax, 10
    add rax, rdx
    inc rcx
    jmp .in_d_loop
.in_is_num:
    test r8d, r8d
    jz .in_num_done
    neg rax
.in_num_done:
    mov qword [last_type], VAL_INT
    mov rsp, rbp
    pop rbp
    ret

.in_as_str:
    ; Salin in_buf ke str_pool
    lea rcx, [in_buf]
    mov r8, [pool_cursor]
    mov rax, r8
.in_cp:
    mov dl, [rcx]
    mov [r8], dl
    inc r8
    inc rcx
    test dl, dl
    jnz .in_cp
    mov [pool_cursor], r8
    mov qword [last_type], VAL_STR
    mov rsp, rbp
    pop rbp
    ret

.p_file_read:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    and rsp, -16
    sub rsp, 32
    call eval_expr                  ; path in rax
    mov rcx, rax
    lea rdx, [mode_rb]
    call fopen
    test rax, rax
    jz .fr_empty
    mov rbx, rax                    ; FILE*
    mov r12, [pool_cursor]
    mov rcx, r12
    mov edx, 1
    mov r8d, 4095
    mov r9, rbx
    call fread
    mov byte [r12 + rax], 0
    lea rdx, [r12 + rax + 1]
    mov [pool_cursor], rdx
    mov rcx, rbx
    call fclose
    mov rax, r12
    mov qword [last_type], VAL_STR
    lea rsp, [rbp - 16]
    pop r12
    pop rbx
    pop rbp
    ret
.fr_empty:
    mov rax, [pool_cursor]
    mov byte [rax], 0
    inc qword [pool_cursor]
    mov qword [last_type], VAL_STR
    lea rsp, [rbp - 16]
    pop r12
    pop rbx
    pop rbp
    ret

.p_len:
    add rsi, 16
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 32
    call eval_unary
    cmp qword [last_type], VAL_STR
    jne .len_zero
    mov rcx, rax
    call strlen
    mov qword [last_type], VAL_INT
    mov rsp, rbp
    pop rbp
    ret
.len_zero:
    xor eax, eax
    mov qword [last_type], VAL_INT
    mov rsp, rbp
    pop rbp
    ret

.p_rand:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    and rsp, -16
    sub rsp, 32
    call eval_unary
    mov rbx, rax                    ; max
    test rbx, rbx
    jle .rand_zero
    mov rax, [rng_state]
    test rax, rax
    jnz .rand_step
    call GetTickCount64
    mov rcx, 0x9E3779B97F4A7C15
    xor rax, rcx
.rand_step:
    mov rcx, rax
    shl rcx, 13
    xor rax, rcx
    mov rcx, rax
    shr rcx, 7
    xor rax, rcx
    mov rcx, rax
    shl rcx, 17
    xor rax, rcx
    mov [rng_state], rax
    shr rax, 1
    xor rdx, rdx
    div rbx
    mov rax, rdx
    mov qword [last_type], VAL_INT
    lea rsp, [rbp - 8]
    pop rbx
    pop rbp
    ret
.rand_zero:
    xor eax, eax
    mov qword [last_type], VAL_INT
    lea rsp, [rbp - 8]
    pop rbx
    pop rbp
    ret

.p_llama_ask:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    and rsp, -16
    sub rsp, 32

    call eval_expr                  ; host
    mov r12, rax
    call eval_expr                  ; port
    mov rbx, rax
    call eval_expr                  ; prompt
    mov r13, rax
    call ensure_srv_dll
    mov rcx, r12                    ; host
    mov rdx, rbx                    ; port
    mov r8, r13                     ; prompt
    call qword [fn_ds_llama_ask]

    ; Copy reply into str_pool
    mov rcx, rax
    mov r8, [pool_cursor]
    mov rax, r8
.la_cp:
    mov dl, [rcx]
    mov [r8], dl
    inc r8
    inc rcx
    test dl, dl
    jnz .la_cp
    mov [pool_cursor], r8
    mov qword [last_type], VAL_STR

    lea rsp, [rbp - 24]
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret

.p_key_poll:
    add rsi, 16
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 32
    call ensure_srv_dll
    call qword [fn_ds_key_poll]
    movsx rax, eax
    mov qword [last_type], VAL_INT
    mov rsp, rbp
    pop rbp
    ret

.p_game_pres:
    add rsi, 16
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 32
    call ensure_srv_dll
    call qword [fn_ds_game_pres]
    movsx rax, eax
    mov qword [last_type], VAL_INT
    mov rsp, rbp
    pop rbp
    ret

.p_game_key:
    add rsi, 16
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 32
    call ensure_srv_dll
    call qword [fn_ds_game_key]
    movsx rax, eax
    mov qword [last_type], VAL_INT
    mov rsp, rbp
    pop rbp
    ret

.p_arr_get:
    add rsi, 16
    call eval_unary
    and rax, 4095
    lea rcx, [daya_arr]
    mov rax, [rcx + rax * 8]
    mov qword [last_type], VAL_INT
    ret

.p_m_sqrt:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    and rsp, -16
    sub rsp, 32
    call eval_unary
    mov rbx, rax
    call ensure_math_dll
    mov rcx, rbx
    call qword [fn_dm_sqrt]
    mov qword [last_type], VAL_INT
    lea rsp, [rbp - 8]
    pop rbx
    pop rbp
    ret

.p_m_sin:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    and rsp, -16
    sub rsp, 32
    call eval_unary
    mov rbx, rax
    call ensure_math_dll
    mov rcx, rbx
    call qword [fn_dm_sin]
    mov qword [last_type], VAL_INT
    lea rsp, [rbp - 8]
    pop rbx
    pop rbp
    ret

.p_m_cos:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    and rsp, -16
    sub rsp, 32
    call eval_unary
    mov rbx, rax
    call ensure_math_dll
    mov rcx, rbx
    call qword [fn_dm_cos]
    mov qword [last_type], VAL_INT
    lea rsp, [rbp - 8]
    pop rbx
    pop rbp
    ret

.p_m_tan:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    and rsp, -16
    sub rsp, 32
    call eval_unary
    mov rbx, rax
    call ensure_math_dll
    mov rcx, rbx
    call qword [fn_dm_tan]
    mov qword [last_type], VAL_INT
    lea rsp, [rbp - 8]
    pop rbx
    pop rbp
    ret

.p_m_log:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    and rsp, -16
    sub rsp, 32
    call eval_unary
    mov rbx, rax
    call ensure_math_dll
    mov rcx, rbx
    call qword [fn_dm_log]
    mov qword [last_type], VAL_INT
    lea rsp, [rbp - 8]
    pop rbx
    pop rbp
    ret

.p_m_pow:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    and rsp, -16
    sub rsp, 32
    call eval_unary
    mov rbx, rax
    call eval_unary
    mov r12, rax
    call ensure_math_dll
    mov rcx, rbx
    mov rdx, r12
    call qword [fn_dm_pow]
    mov qword [last_type], VAL_INT
    lea rsp, [rbp - 16]
    pop r12
    pop rbx
    pop rbp
    ret

.p_m_fact:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    and rsp, -16
    sub rsp, 32
    call eval_unary
    mov rbx, rax
    call ensure_math_dll
    mov rcx, rbx
    call qword [fn_dm_fact]
    mov qword [last_type], VAL_INT
    lea rsp, [rbp - 8]
    pop rbx
    pop rbp
    ret

.p_pc_ram:
    add rsi, 16
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 32
    call ensure_health_dll
    call qword [fn_dh_ram]
    mov qword [last_type], VAL_INT
    mov rsp, rbp
    pop rbp
    ret

.p_pc_disk:
    add rsi, 16
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 32
    call ensure_health_dll
    call qword [fn_dh_disk]
    mov qword [last_type], VAL_INT
    mov rsp, rbp
    pop rbp
    ret

.p_pc_bat:
    add rsi, 16
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 32
    call ensure_health_dll
    call qword [fn_dh_bat]
    mov qword [last_type], VAL_INT
    mov rsp, rbp
    pop rbp
    ret

.p_pc_up:
    add rsi, 16
    push rbp
    mov rbp, rsp
    and rsp, -16
    sub rsp, 32
    call ensure_health_dll
    call qword [fn_dh_up]
    mov qword [last_type], VAL_INT
    mov rsp, rbp
    pop rbp
    ret

.p_fs_exists:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    and rsp, -16
    sub rsp, 32
    call eval_unary
    mov rbx, rax
    call ensure_fs_dll
    mov rcx, rbx
    call qword [fn_df_exists]
    mov qword [last_type], VAL_INT
    lea rsp, [rbp - 8]
    pop rbx
    pop rbp
    ret

.p_sec_hash:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    and rsp, -16
    sub rsp, 32
    call eval_unary
    mov rbx, rax
    call ensure_sec_dll
    mov rcx, rbx
    call qword [fn_dx_hash]
    jmp .sec_copy_str

.p_sec_uuid:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    and rsp, -16
    sub rsp, 32
    call ensure_sec_dll
    call qword [fn_dx_uuid]
    jmp .sec_copy_str

.p_sec_b64e:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    and rsp, -16
    sub rsp, 32
    call eval_unary
    mov rbx, rax
    call ensure_sec_dll
    mov rcx, rbx
    call qword [fn_dx_b64e]
    jmp .sec_copy_str

.p_sec_b64d:
    add rsi, 16
    push rbp
    mov rbp, rsp
    push rbx
    and rsp, -16
    sub rsp, 32
    call eval_unary
    mov rbx, rax
    call ensure_sec_dll
    mov rcx, rbx
    call qword [fn_dx_b64d]

.sec_copy_str:
    mov rcx, rax
    mov r8, [pool_cursor]
    lea r9, [str_pool + 57344]
    cmp r8, r9
    jb .sec_pool_ok
    mov r8, [lex_pool_end]
.sec_pool_ok:
    mov rax, r8
.sec_cp:
    mov dl, [rcx]
    mov [r8], dl
    inc r8
    inc rcx
    test dl, dl
    jnz .sec_cp
    mov [pool_cursor], r8
    mov qword [last_type], VAL_STR
    lea rsp, [rbp - 8]
    pop rbx
    pop rbp
    ret

; Calls user-defined `mod name(...)` at current RSI
call_user_func:
    push rbp
    mov rbp, rsp
    push rbx
    push r12
    push r13
    push r14
    push r15
    sub rsp, 168

    mov r12, [rsi + 8]
    xor r13, r13
    mov rcx, [fn_count]
.cuf_find:
    cmp r13, rcx
    jae die_syntax
    lea rbx, [fn_var_ids]
    cmp r12, [rbx + r13 * 8]
    je .cuf_found
    inc r13
    jmp .cuf_find

.cuf_found:
    add rsi, 32
    xor r14, r14
.cuf_arg_loop:
    cmp qword [rsi], TOK_OP
    jne .cuf_eval_arg
    cmp qword [rsi + 8], ')'
    je .cuf_args_done
    cmp qword [rsi + 8], ','
    jne .cuf_eval_arg
    add rsi, 16
    jmp .cuf_arg_loop
.cuf_eval_arg:
    cmp r14, MAX_PARAMS
    jae die_syntax
    call eval_expr
    lea rbx, [arg_vals]
    mov [rbx + r14 * 8], rax
    mov rax, [last_type]
    lea rbx, [arg_types]
    mov [rbx + r14 * 8], rax
    inc r14
    jmp .cuf_arg_loop

.cuf_args_done:
    add rsi, 16
    mov r15, rsi

    lea rbx, [fn_param_cnt]
    mov rcx, [rbx + r13 * 8]

    xor r8, r8
.cuf_bind:
    cmp r8, rcx
    jae .cuf_run
    mov rax, r13
    shl rax, 3
    add rax, r8
    lea rbx, [fn_params]
    mov r9, [rbx + rax * 8]

    lea rbx, [var_vals]
    mov r10, [rbx + r9 * 8]
    mov [rsp + 32 + r8 * 8], r10
    lea rbx, [var_types]
    mov r10, [rbx + r9 * 8]
    mov [rsp + 96 + r8 * 8], r10

    xor r10, r10
    xor r11, r11
    cmp r8, r14
    jae .cuf_set_param
    lea rbx, [arg_vals]
    mov r10, [rbx + r8 * 8]
    lea rbx, [arg_types]
    mov r11, [rbx + r8 * 8]
.cuf_set_param:
    lea rbx, [var_vals]
    mov [rbx + r9 * 8], r10
    lea rbx, [var_types]
    mov [rbx + r9 * 8], r11
    inc r8
    jmp .cuf_bind

.cuf_run:
    lea rbx, [fn_bodies]
    mov rsi, [rbx + r13 * 8]
    mov qword [flow_state], FLOW_NONE
    mov qword [ret_val], 0
    mov qword [ret_type], VAL_INT
    call run_block
    mov qword [flow_state], FLOW_NONE

    lea rbx, [fn_param_cnt]
    mov rcx, [rbx + r13 * 8]
    xor r8, r8
.cuf_restore:
    cmp r8, rcx
    jae .cuf_done
    mov rax, r13
    shl rax, 3
    add rax, r8
    lea rbx, [fn_params]
    mov r9, [rbx + rax * 8]

    mov r10, [rsp + 32 + r8 * 8]
    lea rbx, [var_vals]
    mov [rbx + r9 * 8], r10
    mov r10, [rsp + 96 + r8 * 8]
    lea rbx, [var_types]
    mov [rbx + r9 * 8], r10
    inc r8
    jmp .cuf_restore

.cuf_done:
    mov rsi, r15
    mov rax, [ret_val]
    mov rdx, [ret_type]
    mov [last_type], rdx

    add rsp, 168
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbx
    pop rbp
    ret