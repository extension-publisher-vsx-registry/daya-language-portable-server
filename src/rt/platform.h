/* Portability layer and shared declarations. */
#ifndef DAYA_PLATFORM_H
#define DAYA_PLATFORM_H
#ifdef _WIN32
  #ifndef _WIN32_WINNT
    #define _WIN32_WINNT 0x0601
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <windows.h>
  #include <direct.h>
  #include <io.h>
  #include <conio.h>
  #include <process.h>
  typedef SOCKET sock_t;
  #define BAD_SOCK INVALID_SOCKET
  #define close_sock closesocket
  typedef CRITICAL_SECTION mutex_t;
  #define mutex_init InitializeCriticalSection
  #define mutex_lock EnterCriticalSection
  #define mutex_unlock LeaveCriticalSection
  #define sleep_ms(ms) Sleep((DWORD)(ms))
  #define make_dir(p) _mkdir(p)
#else
  #ifndef _DEFAULT_SOURCE
    #define _DEFAULT_SOURCE 1
  #endif
  #include <unistd.h>
  #include <pthread.h>
  #include <signal.h>
  #include <fcntl.h>
  #include <termios.h>
  #include <sys/types.h>
  #include <sys/socket.h>
  #include <sys/select.h>
  #include <sys/wait.h>
  #include <sys/statvfs.h>
  #include <sys/time.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <netdb.h>
  #include <ifaddrs.h>
  typedef int sock_t;
  #define BAD_SOCK (-1)
  #define close_sock close
  typedef pthread_mutex_t mutex_t;
  #define mutex_init(m) pthread_mutex_init(m, NULL)
  #define mutex_lock pthread_mutex_lock
  #define mutex_unlock pthread_mutex_unlock
  #define sleep_ms(ms) usleep((useconds_t)(ms) * 1000)
  #define make_dir(p) mkdir(p, 0755)
#endif
#include <dirent.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <setjmp.h>
#include <errno.h>
#include "sqlite3.h"

#ifdef __APPLE__
  #include <mach-o/dyld.h>
  #include <sys/sysctl.h>
  #define DAYA_OS "macOS"
  #define DAYA_OSID "macos"
#elif defined(_WIN32)
  #define DAYA_OS "Windows"
  #define DAYA_OSID "windows"
#else
  #define DAYA_OS "Linux"
  #define DAYA_OSID "linux"
#endif
#if defined(__aarch64__) || defined(__arm64__)
  #define DAYA_ARCH "arm64"
#else
  #define DAYA_ARCH "x64"
#endif
#define DAYA_VERSION "3.0"
#ifndef M_PI
  #define M_PI 3.14159265358979323846
#endif

/* Growable byte buffer. */
typedef struct { char *p; size_t n, cap; } Buf;
static void buf_add(Buf *b, const void *d, size_t n) {
    if (b->n + n + 1 > b->cap) {
        size_t c = b->cap ? b->cap : 64;
        while (c < b->n + n + 1) c *= 2;
        b->p = (char *)realloc(b->p, c);
        if (!b->p) { fputs("daya: out of memory\n", stderr); exit(70); }
        b->cap = c;
    }
    if (n) memcpy(b->p + b->n, d, n);
    b->n += n;
    b->p[b->n] = 0;
}
static void buf_str(Buf *b, const char *s) { buf_add(b, s, strlen(s)); }
static void buf_fmt(Buf *b, const char *f, ...) {
    va_list a, c; va_start(a, f); va_copy(c, a);
    int n = vsnprintf(NULL, 0, f, a); va_end(a);
    char *t = (char *)malloc((size_t)n + 1);
    vsnprintf(t, (size_t)n + 1, f, c); va_end(c);
    buf_add(b, t, (size_t)n); free(t);
}
static void buf_json_str(Buf *b, const char *s) {
    buf_str(b, "\"");
    for (; s && *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { char e[2] = { '\\', (char)c }; buf_add(b, e, 2); }
        else if (c == '\n') buf_str(b, "\\n");
        else if (c == '\r') buf_str(b, "\\r");
        else if (c == '\t') buf_str(b, "\\t");
        else if (c < 32 || c == '<') buf_fmt(b, "\\u%04x", c);
        else buf_add(b, s, 1);
    }
    buf_str(b, "\"");
}
#endif
