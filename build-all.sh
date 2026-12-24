#!/usr/bin/env sh
# Cross-compile the runtime for every platform into runtimes/ (needs Zig: https://ziglang.org/download).
set -e
cd "$(dirname "$0")"
ZIG="${ZIG:-zig}"
mkdir -p runtimes
build() { # target-triple output extra-libs
  echo "[Daya] $2"
  $ZIG cc -target "$1" -O2 -s -DSQLITE_OMIT_LOAD_EXTENSION -Ithird_party/sqlite \
    src/daya_posix.c third_party/sqlite/sqlite3.c -o "runtimes/$2" $3
}
build x86_64-windows-gnu   daya-windows-x64.exe "-lws2_32"
build x86_64-linux-musl    daya-linux-x64       "-static -lpthread -lm"
build aarch64-linux-musl   daya-linux-arm64     "-static -lpthread -lm"
build x86_64-macos.11.0    daya-macos-x64       ""
build aarch64-macos.11.0   daya-macos-arm64     ""
rm -f runtimes/*.pdb runtimes/*.lib
