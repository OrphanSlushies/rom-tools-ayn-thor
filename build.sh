#!/bin/sh
# host test build
set -e
cd "$(dirname "$0")"
python3 tools/mkscript.py app/thor-backup.sh build/backup_sh.c
clang -O2 -g -DHOST -D_GNU_SOURCE '-DSTORAGE_ROOT="/tmp/rt/storage"' -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers -Iapp app/gfx.c app/engine.c app/art.c app/backup.c app/ui.c app/unarc.c app/un7z.c app/unrar.c app/chd.c app/glass.c app/romui.c build/font_data.c build/backup_sh.c test/host_main.c -o build/host -lz -lpthread -lm
