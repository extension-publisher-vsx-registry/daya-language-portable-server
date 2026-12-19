/* daya_fs.c — Filesystem, Directory & Project Scaffolding DLL for Daya */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#ifdef _WIN32
  #define DF_API __declspec(dllexport)
  #define DF_CALL __cdecl
#else
  #define DF_API
  #define DF_CALL
#endif

DF_API int DF_CALL df_mkdir(const char *path) {
    if (!path || !*path) return -1;
    char tmp[MAX_PATH];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char old = *p;
            *p = '\0';
            CreateDirectoryA(tmp, NULL);
            *p = old;
        }
    }
    return CreateDirectoryA(tmp, NULL) ? 0 : (GetLastError() == ERROR_ALREADY_EXISTS ? 0 : -1);
}

DF_API int64_t DF_CALL df_exists(const char *path) {
    if (!path || !*path) return 0;
    return (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) ? 1 : 0;
}

DF_API int DF_CALL df_copy(const char *src, const char *dst) {
    if (!src || !dst) return -1;
    return CopyFileA(src, dst, FALSE) ? 0 : -1;
}

DF_API int DF_CALL df_remove(const char *path) {
    if (!path || !*path) return -1;
    return DeleteFileA(path) ? 0 : -1;
}

DF_API int DF_CALL df_list_dir(const char *path) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(hOut, &mode)) SetConsoleMode(hOut, mode | 0x0004);

    const char *dir = (path && *path) ? path : ".";
    char pat[MAX_PATH + 8];
    snprintf(pat, sizeof(pat), "%s\\*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return -1;

    printf("\x1b[38;2;56;189;248m[DIR] %s\x1b[0m\n", dir);
    do {
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            printf("  \x1b[38;2;250;204;21m[D]\x1b[0m %s/\n", fd.cFileName);
        } else {
            printf("  \x1b[38;2;74;222;128m[F]\x1b[0m %s (%lu bytes)\n",
                   fd.cFileName, (unsigned long)fd.nFileSizeLow);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    fflush(stdout);
    return 0;
}
