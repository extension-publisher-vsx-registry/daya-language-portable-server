/* daya_tui.c — Modern TrueColor (RGB) Terminal UI Engine DLL for Daya */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#ifdef _WIN32
  #define DT_API __declspec(dllexport)
  #define DT_CALL __cdecl
#else
  #define DT_API
  #define DT_CALL
#endif

static void dt_ansi(void) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(hOut, &mode)) SetConsoleMode(hOut, mode | 0x0004);
}

DT_API void DT_CALL dt_rgb(int r, int g, int b) {
    dt_ansi();
    printf("\x1b[38;2;%d;%d;%dm", r & 255, g & 255, b & 255);
    fflush(stdout);
}

DT_API void DT_CALL dt_bg_rgb(int r, int g, int b) {
    dt_ansi();
    printf("\x1b[48;2;%d;%d;%dm", r & 255, g & 255, b & 255);
    fflush(stdout);
}

DT_API void DT_CALL dt_reset(void) {
    dt_ansi();
    printf("\x1b[0m");
    fflush(stdout);
}

DT_API void DT_CALL dt_header(const char *title, const char *subtitle, int r, int g, int b) {
    dt_ansi();
    const char *t = title ? title : "Daya";
    const char *s = subtitle ? subtitle : "";
    int w = 58;
    printf("\x1b[38;2;%d;%d;%dm+", r & 255, g & 255, b & 255);
    for (int i = 0; i < w; i++) putchar('=');
    puts("+");
    printf("| \x1b[1m%-*s\x1b[0m\x1b[38;2;%d;%d;%dm |\n", w - 2, t, r & 255, g & 255, b & 255);
    if (s[0]) {
        printf("| \x1b[38;2;148;163;184m%-*s\x1b[38;2;%d;%d;%dm |\n", w - 2, s, r & 255, g & 255, b & 255);
    }
    putchar('+');
    for (int i = 0; i < w; i++) putchar('=');
    printf("+\x1b[0m\n");
    fflush(stdout);
}

DT_API void DT_CALL dt_card(const char *title, const char *body, int r, int g, int b) {
    dt_ansi();
    const char *t = title ? title : "Card";
    const char *bd = body ? body : "";
    int w = 58;
    printf("\x1b[38;2;%d;%d;%dm.", r & 255, g & 255, b & 255);
    for (int i = 0; i < w; i++) putchar('-');
    puts(".");
    printf("| \x1b[1;38;2;248;250;252m%-*s\x1b[0m\x1b[38;2;%d;%d;%dm |\n", w - 2, t, r & 255, g & 255, b & 255);
    printf("| \x1b[38;2;203;213;225m%-*.*s\x1b[38;2;%d;%d;%dm |\n", w - 2, w - 2, bd, r & 255, g & 255, b & 255);
    putchar('\'');
    for (int i = 0; i < w; i++) putchar('-');
    printf("'\x1b[0m\n");
    fflush(stdout);
}

DT_API void DT_CALL dt_badge(const char *label, int r, int g, int b) {
    dt_ansi();
    printf("\x1b[48;2;%d;%d;%dm\x1b[38;2;255;255;255m %s \x1b[0m", r & 255, g & 255, b & 255, label ? label : "OK");
    fflush(stdout);
}

DT_API void DT_CALL dt_divider(int r, int g, int b) {
    dt_ansi();
    printf("\x1b[38;2;%d;%d;%dm", r & 255, g & 255, b & 255);
    for (int i = 0; i < 60; i++) putchar('-');
    printf("\x1b[0m\n");
    fflush(stdout);
}
