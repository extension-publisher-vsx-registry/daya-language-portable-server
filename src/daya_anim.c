/* daya_anim.c — Terminal Animation & Color Palette Engine DLL for Daya */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#ifdef _WIN32
  #define DA_API __declspec(dllexport)
  #define DA_CALL __cdecl
#else
  #define DA_API
  #define DA_CALL
#endif

static void da_enable_ansi(void) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(hOut, &mode)) {
        SetConsoleMode(hOut, mode | 0x0004);
    }
}

DA_API void DA_CALL da_spinner(const char *label, int64_t duration_ms) {
    da_enable_ansi();
    if (!label) label = "Loading";
    if (duration_ms <= 0) duration_ms = 600;
    const char *spin = "|/-\\";
    const char *cols[3] = { "\x1b[91m", "\x1b[93m", "\x1b[92m" };
    int frames = (int)(duration_ms / 50);
    if (frames < 6) frames = 6;
    for (int i = 0; i < frames; i++) {
        const char *c = cols[(i * 3) / frames];
        printf("\r  %s[%c] %s...\x1b[0m", c, spin[i & 3], label);
        fflush(stdout);
        Sleep(50);
    }
    printf("\r  \x1b[92m[OK] %s\x1b[0m\n", label);
    fflush(stdout);
}

DA_API void DA_CALL da_progress(const char *label, int64_t delay_ms) {
    da_enable_ansi();
    if (!label) label = "Processing";
    if (delay_ms <= 0) delay_ms = 25;
    const char *spin = "|/-\\";
    for (int pct = 0; pct <= 100; pct += 5) {
        int filled = (pct * 24) / 100;
        char bar[25];
        for (int i = 0; i < 24; i++) bar[i] = (i < filled) ? '#' : '-';
        bar[24] = '\0';
        const char *c = (pct < 35) ? "\x1b[91m" : ((pct < 75) ? "\x1b[93m" : "\x1b[92m");
        printf("\r  %s%c [%s] %3d%% %s\x1b[0m", c, spin[(pct / 5) & 3], bar, pct, label);
        fflush(stdout);
        Sleep((DWORD)delay_ms);
    }
    printf("\n");
    fflush(stdout);
}

DA_API void DA_CALL da_typewriter(const char *text, int64_t delay_ms) {
    da_enable_ansi();
    if (!text) return;
    if (delay_ms <= 0) delay_ms = 20;
    for (const char *p = text; *p; p++) {
        putchar(*p);
        fflush(stdout);
        Sleep((DWORD)delay_ms);
    }
    putchar('\n');
    fflush(stdout);
}

DA_API void DA_CALL da_rainbow(const char *text) {
    da_enable_ansi();
    if (!text) return;
    const char *pal[6] = { "\x1b[91m", "\x1b[93m", "\x1b[92m", "\x1b[96m", "\x1b[94m", "\x1b[95m" };
    int idx = 0;
    for (const char *p = text; *p; p++) {
        printf("%s%c", pal[idx % 6], *p);
        idx++;
    }
    printf("\x1b[0m\n");
    fflush(stdout);
}
