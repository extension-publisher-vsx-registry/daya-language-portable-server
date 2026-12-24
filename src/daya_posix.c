/*
 * Daya runtime for Linux, macOS and Windows (single translation unit).
 *
 *   cc -O2 src/daya_posix.c third_party/sqlite/sqlite3.c -Ithird_party/sqlite -o daya -lpthread -lm
 *   (or simply: ./build.sh)
 */
#include "rt/platform.h"
#include "rt/lang.c"
#include "rt/system.c"
#include "rt/server.c"
#include "rt/gui.c"
#include "rt/build.c"
#include "rt/builtins.c"
#include "rt/api.c"
#include "rt/main.c"
