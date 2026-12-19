#!/usr/bin/env bash
set -e

OS="$(uname -s)"
echo "[Daya] Building for $OS..."

SQLITE_FLAG=""
if printf '#include <sqlite3.h>\nint main(){return 0;}' | cc -x c - -lsqlite3 -o /tmp/_daya_sq_chk 2>/dev/null; then
  rm -f /tmp/_daya_sq_chk
  SQLITE_FLAG="-lsqlite3"
fi

cc -O3 src/daya_posix.c -o daya -lpthread -lm $SQLITE_FLAG
chmod +x daya

echo "[Daya] Built ./daya successfully for $OS!"
./daya -v
