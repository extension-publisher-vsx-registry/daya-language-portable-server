/* daya_sec.c — Hashing, UUID v4 & Base64 Developer Security DLL for Daya */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#ifdef _WIN32
  #define DX_API __declspec(dllexport)
  #define DX_CALL __cdecl
#else
  #define DX_API
  #define DX_CALL
#endif

static char g_hash_buf[64];
static char g_uuid_buf[64];
static char g_b64_buf[4096];

DX_API const char * DX_CALL dx_hash_str(const char *s) {
    if (!s) s = "";
    uint64_t h1 = 14695981039346656037ULL;
    uint64_t h2 = 0x9E3779B97F4A7C15ULL;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        h1 ^= *p;
        h1 *= 1099511628211ULL;
        h2 = (h2 * 131ULL) ^ (*p + 0x55);
    }
    snprintf(g_hash_buf, sizeof(g_hash_buf), "%016llx%016llx",
             (unsigned long long)h1, (unsigned long long)h2);
    return g_hash_buf;
}

static uint64_t dx_rand64(void) {
    static uint64_t st = 0;
    if (!st) {
        LARGE_INTEGER pc;
        QueryPerformanceCounter(&pc);
        st = (uint64_t)pc.QuadPart ^ (uint64_t)GetTickCount64() ^ 0xA5A5A5A55A5A5A5AULL;
    }
    st ^= st << 13;
    st ^= st >> 7;
    st ^= st << 17;
    return st;
}

DX_API const char * DX_CALL dx_uuid(void) {
    uint64_t a = dx_rand64();
    uint64_t b = dx_rand64();
    unsigned int p1 = (unsigned int)(a >> 32);
    unsigned int p2 = (unsigned int)((a >> 16) & 0xFFFF);
    unsigned int p3 = (unsigned int)(((a & 0x0FFF) | 0x4000));
    unsigned int p4 = (unsigned int)(((b >> 48) & 0x3FFF) | 0x8000);
    unsigned long long p5 = (unsigned long long)(b & 0xFFFFFFFFFFFFULL);
    snprintf(g_uuid_buf, sizeof(g_uuid_buf), "%08x-%04x-%04x-%04x-%012llx", p1, p2, p3, p4, p5);
    return g_uuid_buf;
}

static const char B64_TBL[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

DX_API const char * DX_CALL dx_b64_encode(const char *s) {
    if (!s) s = "";
    size_t len = strlen(s), out = 0;
    for (size_t i = 0; i < len && out + 5 < sizeof(g_b64_buf); i += 3) {
        unsigned int v = ((unsigned char)s[i]) << 16;
        if (i + 1 < len) v |= ((unsigned char)s[i + 1]) << 8;
        if (i + 2 < len) v |= ((unsigned char)s[i + 2]);
        g_b64_buf[out++] = B64_TBL[(v >> 18) & 63];
        g_b64_buf[out++] = B64_TBL[(v >> 12) & 63];
        g_b64_buf[out++] = (i + 1 < len) ? B64_TBL[(v >> 6) & 63] : '=';
        g_b64_buf[out++] = (i + 2 < len) ? B64_TBL[v & 63] : '=';
    }
    g_b64_buf[out] = '\0';
    return g_b64_buf;
}

static int b64_val(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

DX_API const char * DX_CALL dx_b64_decode(const char *s) {
    if (!s) s = "";
    size_t len = strlen(s), out = 0;
    for (size_t i = 0; i + 3 < len && out + 4 < sizeof(g_b64_buf); i += 4) {
        int a = b64_val((unsigned char)s[i]);
        int b = b64_val((unsigned char)s[i + 1]);
        int c = (s[i + 2] == '=') ? 0 : b64_val((unsigned char)s[i + 2]);
        int d = (s[i + 3] == '=') ? 0 : b64_val((unsigned char)s[i + 3]);
        if (a < 0 || b < 0 || c < 0 || d < 0) break;
        unsigned int v = (unsigned int)((a << 18) | (b << 12) | (c << 6) | d);
        g_b64_buf[out++] = (char)((v >> 16) & 0xFF);
        if (s[i + 2] != '=') g_b64_buf[out++] = (char)((v >> 8) & 0xFF);
        if (s[i + 3] != '=') g_b64_buf[out++] = (char)(v & 0xFF);
    }
    g_b64_buf[out] = '\0';
    return g_b64_buf;
}
