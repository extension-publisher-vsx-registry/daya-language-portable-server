/*
 * examples/custom_server.c - Build your own ultra-fast C server from scratch
 *
 * Compile:
 *   gcc -O3 examples/custom_server.c -L. -ldaya_server -o custom_server.exe
 * Run:
 *   .\custom_server.exe
 */

#include <stdio.h>
#include <string.h>
#include "../include/daya_server.h"

static void DS_CALL handle_root(ds_req_t *req, ds_res_t *res, void *user_data) {
    (void)user_data;
    const char *query = ds_req_query(req);
    char buf[512];
    snprintf(buf, sizeof(buf), "{\"message\":\"Hello from C!\",\"query\":\"%s\"}", query);
    ds_res_json(res, 200, buf);
}

static void DS_CALL handle_echo(ds_req_t *req, ds_res_t *res, void *user_data) {
    (void)user_data;
    size_t len = 0;
    const char *body = ds_req_body(req, &len);
    ds_res_send(res, 200, "text/plain; charset=utf-8", body, len);
}

int main(void) {
    ds_server_t *srv = ds_create();
    if (!srv) {
        fprintf(stderr, "Failed to create server\n");
        return 1;
    }

    /* Pre-built zero-copy route in C memory */
    const char *health_json = "{\"status\":\"ok\"}";
    ds_route_static(srv, "GET", "/health", 200, "application/json; charset=utf-8",
                    health_json, strlen(health_json));

    /* Dynamic C callbacks */
    ds_route(srv, "GET", "/", handle_root, NULL);
    ds_route(srv, "POST", "/echo", handle_echo, NULL);

    printf("DayaServer v%s listening on http://127.0.0.1:8080\n", ds_version());
    ds_listen(srv, "127.0.0.1", 8080, 0, 1);

    ds_destroy(srv);
    return 0;
}
