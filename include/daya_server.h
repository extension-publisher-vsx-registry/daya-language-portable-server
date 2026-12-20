#ifndef DAYA_SERVER_H
#define DAYA_SERVER_H

#include <stdint.h>
#include <stddef.h>

#ifdef _WIN32
  #ifdef DAYA_STATIC
    #define DS_API
  #elif defined(DAYA_SERVER_EXPORTS)
    #define DS_API __declspec(dllexport)
  #else
    #define DS_API __declspec(dllimport)
  #endif
  #define DS_CALL __cdecl
#else
  #define DS_API
  #define DS_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ds_server ds_server_t;
typedef struct ds_req ds_req_t;
typedef struct ds_res ds_res_t;

/* Callback signature for dynamic route handlers and fallback handlers. */
typedef void (DS_CALL *ds_handler_fn)(ds_req_t *req, ds_res_t *res, void *user_data);

/* Server statistics snapshot. */
typedef struct ds_stats {
    uint64_t total_requests;
    uint64_t active_connections;
    uint64_t total_connections;
    uint64_t bytes_received;
    uint64_t bytes_sent;
} ds_stats_t;

/* Lifecycle */
DS_API ds_server_t * DS_CALL ds_create(void);
DS_API void DS_CALL ds_destroy(ds_server_t *srv);

/* Configuration & Routing */
DS_API int DS_CALL ds_route(
    ds_server_t *srv,
    const char *method,
    const char *path,
    ds_handler_fn handler,
    void *user_data
);

/* Ultra-fast static in-memory route (served directly in C with zero callbacks). */
DS_API int DS_CALL ds_route_static(
    ds_server_t *srv,
    const char *method,
    const char *path,
    int status_code,
    const char *content_type,
    const char *body,
    size_t body_len
);

/* Static directory serving (e.g. prefix="/static", dir="./public"). */
DS_API int DS_CALL ds_serve_dir(
    ds_server_t *srv,
    const char *url_prefix,
    const char *local_dir
);

/* Reverse proxy to upstream server (e.g. Laravel on 127.0.0.1:8000 or npm/Vite on 127.0.0.1:5173). */
DS_API int DS_CALL ds_proxy(
    ds_server_t *srv,
    const char *url_prefix,
    const char *target_host,
    uint16_t target_port
);

/* Expose live IOCP server stats as JSON at the given path. */
DS_API int DS_CALL ds_route_stats(
    ds_server_t *srv,
    const char *path
);

/* Built-in SQLite database integration */
DS_API int DS_CALL ds_db_open(ds_server_t *srv, const char *db_path);
DS_API int DS_CALL ds_db_exec(ds_server_t *srv, const char *sql);
DS_API int DS_CALL ds_route_db_query(ds_server_t *srv, const char *path, const char *sql);
DS_API int DS_CALL ds_route_db_exec(ds_server_t *srv, const char *path, const char *sql);

/* Terminal / Process runner (blocking and non-blocking background spawn) */
DS_API int DS_CALL ds_sys(const char *cmd);
DS_API int DS_CALL ds_spawn(ds_server_t *srv, const char *cmd);

/* LAN / Public Router & Network Diagnostics */
DS_API void DS_CALL ds_print_lan_urls(uint16_t port);
DS_API int DS_CALL ds_route_network(ds_server_t *srv, const char *path);
DS_API int DS_CALL ds_route_net_tools(ds_server_t *srv);
DS_API int DS_CALL ds_net_ping(const char *host);
DS_API int DS_CALL ds_net_tcp_check(const char *host, uint16_t port, int timeout_ms);
DS_API int DS_CALL ds_fw_status(uint16_t port);
DS_API int DS_CALL ds_fw_allow(uint16_t port);
DS_API int DS_CALL ds_wget(const char *url, const char *out_path);
DS_API int DS_CALL ds_install_pkg(const char *url, const char *custom_name);
DS_API int DS_CALL ds_resolve_import(const char *name, char *out_path, size_t out_cap);

/* SQLite Terminal Table Viewer & CLI */
DS_API int DS_CALL ds_db_show(ds_server_t *srv, const char *sql);
DS_API int DS_CALL ds_db_cli(const char *db_path, const char *sql);

/* Terminal UI (TUI) Helpers */
DS_API void DS_CALL ds_tui_cls(void);
DS_API void DS_CALL ds_tui_color(int fg);
DS_API void DS_CALL ds_tui_box(const char *title, const char *text);
DS_API void DS_CALL ds_tui_at(int x, int y, const char *text);
DS_API int DS_CALL ds_key_poll(void);

/* Statistics Chart Image (SVG) & Preview */
DS_API int DS_CALL ds_chart_svg(const char *out_path, const char *title, const char *labels_csv, const char *values_csv);
DS_API int DS_CALL ds_preview(const char *path_or_url);

/* Native Win32 2D Game Canvas */
DS_API int DS_CALL ds_game_win(const char *title, int width, int height);
DS_API void DS_CALL ds_game_clear(int r, int g, int b);
DS_API void DS_CALL ds_game_rect(int x, int y, int w, int h, int r, int g, int b);
DS_API void DS_CALL ds_game_text(int x, int y, const char *text, int r, int g, int b);
DS_API int DS_CALL ds_game_present(void);
DS_API int DS_CALL ds_game_key(void);
DS_API int DS_CALL ds_game_image(const char *path, int x, int y, int w, int h);
DS_API void DS_CALL ds_game_beep(int freq, int ms);

/* Multimedia: Audio, Video & Image (PNG, JPG, JPEG, BMP, GIF, TIFF) */
DS_API int DS_CALL ds_audio_play(const char *path);
DS_API void DS_CALL ds_audio_stop(void);
DS_API int DS_CALL ds_video_play(const char *path, int width, int height);
DS_API int DS_CALL ds_gui_image(const char *path, int x, int y, int w, int h);
DS_API int DS_CALL ds_tts_speak(const char *text);

/* Native Win32 GUI Helpers */
DS_API void DS_CALL ds_gui_msgbox(const char *title, const char *text);
DS_API int DS_CALL ds_gui_window(const char *title, int width, int height);
DS_API int DS_CALL ds_gui_panel(const char *title, int x, int y, int w, int h);
DS_API int DS_CALL ds_gui_label(const char *text, int x, int y, int w, int h);
DS_API int DS_CALL ds_gui_input(const char *placeholder, int x, int y, int w, int h);
DS_API int DS_CALL ds_gui_list(int x, int y, int w, int h);
DS_API int DS_CALL ds_gui_db_refresh(ds_server_t *srv, const char *sql);
DS_API int DS_CALL ds_gui_button(const char *text, int x, int y, int w, int h, const char *msg);
DS_API int DS_CALL ds_gui_btn_sql(ds_server_t *srv, const char *text, int x, int y, int w, int h, const char *sql);
DS_API int DS_CALL ds_gui_btn_cmd(const char *text, int x, int y, int w, int h, const char *cmd);
DS_API int DS_CALL ds_gui_show(void);
DS_API int DS_CALL ds_gui_icon(const char *icon_path);
DS_API int DS_CALL ds_gui_webview(const char *title, const char *url, int width, int height);

/* Auto-detect & spawn Laravel (artisan) / npm (package.json) dev servers */
DS_API void DS_CALL ds_auto_dev(ds_server_t *srv);

/* Llama.cpp Server & AI Chat Response */
DS_API int DS_CALL ds_llama_start(ds_server_t *srv, const char *model_path, uint16_t port);
DS_API const char * DS_CALL ds_llama_ask(const char *host, uint16_t port, const char *prompt);
DS_API int DS_CALL ds_route_llama(ds_server_t *srv, const char *path, const char *host, uint16_t port);

/* Standalone .dya -> .exe builder (mode: "terminal", "gui", or "web") */
DS_API int DS_CALL ds_build_exe(const char *dya_path, const char *out_exe);
DS_API int DS_CALL ds_build_exe_mode(const char *dya_path, const char *out_exe, const char *mode);
DS_API int DS_CALL ds_build_exe_full(const char *dya_path, const char *out_exe, const char *mode, const char *icon_path);
DS_API int DS_CALL ds_register_dya_assoc(void);

/* Fallback handler when no route matches (optional; defaults to 404). */
DS_API void DS_CALL ds_set_fallback(
    ds_server_t *srv,
    ds_handler_fn handler,
    void *user_data
);

/* Start listening.
 * If workers <= 0, auto-detects CPU core count * 2.
 * If block != 0, blocks until ds_stop() is called.
 * If block == 0, runs in background threads and returns immediately.
 * Returns 0 on success, non-zero on error.
 */
DS_API int DS_CALL ds_listen(
    ds_server_t *srv,
    const char *host,
    uint16_t port,
    int workers,
    int block
);

DS_API void DS_CALL ds_stop(ds_server_t *srv);
DS_API void DS_CALL ds_get_stats(ds_server_t *srv, ds_stats_t *out_stats);
DS_API const char * DS_CALL ds_version(void);

/* Request inspection */
DS_API const char * DS_CALL ds_req_method(const ds_req_t *req);
DS_API const char * DS_CALL ds_req_path(const ds_req_t *req);
DS_API const char * DS_CALL ds_req_query(const ds_req_t *req);
DS_API const char * DS_CALL ds_req_body(const ds_req_t *req, size_t *out_len);
DS_API const char * DS_CALL ds_req_header(const ds_req_t *req, const char *name);
DS_API int DS_CALL ds_req_keep_alive(const ds_req_t *req);

/* Response building */
DS_API void DS_CALL ds_res_status(ds_res_t *res, int status_code);
DS_API int DS_CALL ds_res_header(ds_res_t *res, const char *name, const char *value);
DS_API int DS_CALL ds_res_send(
    ds_res_t *res,
    int status_code,
    const char *content_type,
    const char *body,
    size_t body_len
);
DS_API int DS_CALL ds_res_text(ds_res_t *res, int status_code, const char *text);
DS_API int DS_CALL ds_res_json(ds_res_t *res, int status_code, const char *json_str);
DS_API int DS_CALL ds_res_html(ds_res_t *res, int status_code, const char *html_str);

#ifdef __cplusplus
}
#endif

#endif /* DAYA_SERVER_H */
