# Windows Full Build Script (Self-contained daya.exe + 7 DLLs + Portable Binary)
$ErrorActionPreference = "Stop"

$nasmCmd = Get-Command nasm -ErrorAction SilentlyContinue
if ($nasmCmd) {
    $NASM = $nasmCmd.Source
} elseif (Test-Path "$env:LOCALAPPDATA\bin\NASM\nasm.exe") {
    $NASM = "$env:LOCALAPPDATA\bin\NASM\nasm.exe"
} else {
    throw "nasm.exe not found in PATH or $env:LOCALAPPDATA\bin\NASM"
}

Write-Host "[Daya] Compiling 7 native DLLs (static sqlite3)..." -ForegroundColor Cyan
gcc -O3 -Wall -Wextra -shared src/daya_server.c -o daya_server.dll "-Wl,--out-implib,libdaya_server.a" -static-libgcc "-Wl,-Bstatic" -lsqlite3 "-Wl,-Bdynamic" -lws2_32 -lwinhttp -luser32 -lgdi32 -lshell32 -lgdiplus -lwinmm -ladvapi32
gcc -O3 -Wall -Wextra -shared src/daya_math.c   -o daya_math.dll -static-libgcc -lm
gcc -O3 -Wall -Wextra -shared src/daya_health.c -o daya_health.dll -static-libgcc
gcc -O3 -Wall -Wextra -shared src/daya_anim.c   -o daya_anim.dll -static-libgcc
gcc -O3 -Wall -Wextra -shared src/daya_fs.c     -o daya_fs.dll -static-libgcc
gcc -O3 -Wall -Wextra -shared src/daya_sec.c    -o daya_sec.dll -static-libgcc
gcc -O3 -Wall -Wextra -shared src/daya_tui.c    -o daya_tui.dll -static-libgcc

Write-Host "[Daya] Compiling static runtime objects for standalone daya.exe..." -ForegroundColor Cyan
New-Item -ItemType Directory -Force -Path "build_obj" | Out-Null
gcc -O3 -Wall -Wextra -DDAYA_STATIC -c src/daya_server.c -o build_obj/daya_server.o
gcc -O3 -Wall -Wextra -c src/daya_math.c   -o build_obj/daya_math.o
gcc -O3 -Wall -Wextra -c src/daya_health.c -o build_obj/daya_health.o
gcc -O3 -Wall -Wextra -c src/daya_anim.c   -o build_obj/daya_anim.o
gcc -O3 -Wall -Wextra -c src/daya_fs.c     -o build_obj/daya_fs.o
gcc -O3 -Wall -Wextra -c src/daya_sec.c    -o build_obj/daya_sec.o
gcc -O3 -Wall -Wextra -c src/daya_tui.c    -o build_obj/daya_tui.o

Write-Host "[Daya] Assembling daya.asm & linking standalone daya.exe..." -ForegroundColor Cyan
& $NASM -f win64 daya.asm -o daya.o
windres daya.rc -O coff -o daya_res.o
gcc -no-pie daya.o daya_res.o build_obj/daya_server.o build_obj/daya_math.o build_obj/daya_health.o build_obj/daya_anim.o build_obj/daya_fs.o build_obj/daya_sec.o build_obj/daya_tui.o -o daya.exe -static-libgcc "-Wl,-Bstatic" -lsqlite3 "-Wl,-Bdynamic" -lws2_32 -lwinhttp -luser32 -lgdi32 -lshell32 -lgdiplus -lwinmm -ladvapi32 -lm
Remove-Item -Recurse -Force "build_obj"

Write-Host "[Daya] Compiling cross-platform daya_portable.exe..." -ForegroundColor Cyan
gcc -O3 src/daya_posix.c -o daya_portable.exe -static-libgcc -lws2_32 -lm

.\daya.exe -v
.\daya_portable.exe -v
