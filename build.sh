#!/usr/bin/env sh
# Build the Daya runtime for this computer (Linux or macOS). SQLite is compiled in.
set -e
cd "$(dirname "$0")"
CC="${CC:-cc}"
echo "[Daya] Building for $(uname -s) $(uname -m)..."
LIBS="-lpthread -lm"
[ "$(uname -s)" = "Linux" ] && LIBS="$LIBS -ldl"
"$CC" -O2 -DSQLITE_OMIT_LOAD_EXTENSION -Ithird_party/sqlite src/daya_posix.c third_party/sqlite/sqlite3.c -o daya $LIBS
./daya -v
