/* daya_health.c — Laptop & PC Hardware Health Diagnostics DLL for Daya */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>

#ifdef _WIN32
  #define DH_API __declspec(dllexport)
  #define DH_CALL __cdecl
#else
  #define DH_API
  #define DH_CALL
#endif

static void dh_enable_ansi(void) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(hOut, &mode)) {
        SetConsoleMode(hOut, mode | 0x0004);
    }
}

DH_API int64_t DH_CALL dh_ram_percent(void) {
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (!GlobalMemoryStatusEx(&ms)) return -1;
    return (int64_t)ms.dwMemoryLoad;
}

DH_API int64_t DH_CALL dh_disk_free_gb(void) {
    ULARGE_INTEGER freeBytes, totalBytes, totalFree;
    if (!GetDiskFreeSpaceExA("C:\\", &freeBytes, &totalBytes, &totalFree)) return -1;
    return (int64_t)(freeBytes.QuadPart / (1024ULL * 1024ULL * 1024ULL));
}

DH_API int64_t DH_CALL dh_battery_percent(void) {
    SYSTEM_POWER_STATUS sps;
    if (!GetSystemPowerStatus(&sps)) return -1;
    if (sps.BatteryLifePercent == 255) return 100; /* Desktop / AC without battery */
    return (int64_t)sps.BatteryLifePercent;
}

DH_API int64_t DH_CALL dh_uptime_min(void) {
    return (int64_t)(GetTickCount64() / 60000ULL);
}

DH_API int DH_CALL dh_report(void) {
    dh_enable_ansi();

    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatusEx(&ms);
    DWORD ram_pct = ms.dwMemoryLoad;
    unsigned long long ram_tot_mb = ms.ullTotalPhys / (1024ULL * 1024ULL);
    unsigned long long ram_free_mb = ms.ullAvailPhys / (1024ULL * 1024ULL);

    ULARGE_INTEGER freeBytes, totalBytes, totalFree;
    GetDiskFreeSpaceExA("C:\\", &freeBytes, &totalBytes, &totalFree);
    unsigned long long disk_free_gb = freeBytes.QuadPart / (1024ULL * 1024ULL * 1024ULL);
    unsigned long long disk_tot_gb = totalBytes.QuadPart / (1024ULL * 1024ULL * 1024ULL);

    SYSTEM_POWER_STATUS sps;
    GetSystemPowerStatus(&sps);
    int bat = (sps.BatteryLifePercent == 255) ? -1 : (int)sps.BatteryLifePercent;
    const char *ac = (sps.ACLineStatus == 1) ? "Plugged In (AC)" : "On Battery";

    SYSTEM_INFO si;
    GetSystemInfo(&si);
    unsigned long long up_min = GetTickCount64() / 60000ULL;

    const char *ram_col = (ram_pct < 70) ? "\x1b[92m" : ((ram_pct < 88) ? "\x1b[93m" : "\x1b[91m");
    const char *dsk_col = (disk_free_gb > 20) ? "\x1b[92m" : ((disk_free_gb > 5) ? "\x1b[93m" : "\x1b[91m");

    printf("\x1b[96m+======================================================+\x1b[0m\n");
    printf("\x1b[96m|           DAYA LAPTOP & PC HEALTH CHECK              |\x1b[0m\n");
    printf("\x1b[96m+======================================================+\x1b[0m\n");
    printf("  CPU Cores   : %lu logical processors\n", (unsigned long)si.dwNumberOfProcessors);
    printf("  RAM Usage   : %s%lu%%\x1b[0m (%llu MB free / %llu MB total)\n",
           ram_col, (unsigned long)ram_pct, ram_free_mb, ram_tot_mb);
    printf("  Disk C:\\    : %s%llu GB free\x1b[0m / %llu GB total\n",
           dsk_col, disk_free_gb, disk_tot_gb);
    if (bat >= 0) {
        const char *bat_col = (bat > 40) ? "\x1b[92m" : ((bat > 15) ? "\x1b[93m" : "\x1b[91m");
        printf("  Battery     : %s%d%%\x1b[0m (%s)\n", bat_col, bat, ac);
    } else {
        printf("  Power       : %s (Desktop / No Battery)\n", ac);
    }
    printf("  Uptime      : %llu minutes\n", up_min);
    printf("\x1b[96m+======================================================+\x1b[0m\n");
    fflush(stdout);
    return 0;
}
