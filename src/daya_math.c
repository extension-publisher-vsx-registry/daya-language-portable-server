/* daya_math.c — Advanced Mathematics & Scientific Computing DLL for Daya */
#include <math.h>
#include <stdint.h>

#ifdef _WIN32
  #define DM_API __declspec(dllexport)
  #define DM_CALL __cdecl
#else
  #define DM_API
  #define DM_CALL
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Returns floor(sqrt(x)) */
DM_API int64_t DM_CALL dm_sqrt(int64_t x) {
    if (x <= 0) return 0;
    return (int64_t)llround(sqrt((double)x));
}

/* Returns sin(deg) * 1000 */
DM_API int64_t DM_CALL dm_sin(int64_t deg) {
    double rad = ((double)deg) * M_PI / 180.0;
    return (int64_t)llround(sin(rad) * 1000.0);
}

/* Returns cos(deg) * 1000 */
DM_API int64_t DM_CALL dm_cos(int64_t deg) {
    double rad = ((double)deg) * M_PI / 180.0;
    return (int64_t)llround(cos(rad) * 1000.0);
}

/* Returns tan(deg) * 1000 */
DM_API int64_t DM_CALL dm_tan(int64_t deg) {
    double rad = ((double)deg) * M_PI / 180.0;
    return (int64_t)llround(tan(rad) * 1000.0);
}

/* Returns ln(x) * 1000 */
DM_API int64_t DM_CALL dm_log(int64_t x) {
    if (x <= 0) return 0;
    return (int64_t)llround(log((double)x) * 1000.0);
}

/* Returns base^exp */
DM_API int64_t DM_CALL dm_pow(int64_t base, int64_t exp) {
    if (exp < 0) return 0;
    int64_t res = 1;
    for (int64_t i = 0; i < exp; i++) res *= base;
    return res;
}

/* Returns n! (clamped at n=20 for 64-bit) */
DM_API int64_t DM_CALL dm_fact(int64_t n) {
    if (n <= 1) return 1;
    if (n > 20) n = 20;
    int64_t res = 1;
    for (int64_t i = 2; i <= n; i++) res *= i;
    return res;
}
