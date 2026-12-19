# Windows Full Build Script (All 7 DLLs + daya.exe with icon/icon.ico + Portable Binary)
$ErrorActionPreference = "Stop"

Write-Host "[Daya] Compiling 7 native DLLs..." -ForegroundColor Cyan
gcc -O3 -Wall -Wextra -shared src/daya_server.c -o daya_server.dll "-Wl,--out-implib,libdaya_server.a" -lws2_32 -lsqlite3 -lwinhttp -luser32 -lgdi32 -lshell32 -lgdiplus -lwinmm -ladvapi32
gcc -O3 -Wall -Wextra -shared src/daya_math.c   -o daya_math.dll -lm
gcc -O3 -Wall -Wextra -shared src/daya_health.c -o daya_health.dll
gcc -O3 -Wall -Wextra -shared src/daya_anim.c   -o daya_anim.dll
gcc -O3 -Wall -Wextra -shared src/daya_fs.c     -o daya_fs.dll
gcc -O3 -Wall -Wextra -shared src/daya_sec.c    -o daya_sec.dll
gcc -O3 -Wall -Wextra -shared src/daya_tui.c    -o daya_tui.dll

Write-Host "[Daya] Assembling daya.asm & embedding icon/icon.ico..." -ForegroundColor Cyan
nasm -f win64 daya.asm -o daya.o
windres daya.rc -O coff -o daya_res.o
gcc -no-pie daya.o daya_res.o -o daya.exe

Write-Host "[Daya] Compiling cross-platform daya_portable.exe..." -ForegroundColor Cyan
gcc -O3 src/daya_posix.c -o daya_portable.exe -lws2_32 -lm

.\daya.exe -v
.\daya_portable.exe -v
