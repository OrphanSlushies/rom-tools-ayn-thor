#!/usr/bin/env python3
"""Turns app/thor-backup.sh into a C string (build/backup_sh.c), so it travels inside the library.
usage: mkscript.py <script> <out.c>"""
import sys

data = open(sys.argv[1], "rb").read()
with open(sys.argv[2], "w") as f:
    f.write("/* made by tools/mkscript.py from %s */\nconst unsigned char k_backup_sh[] = {" % sys.argv[1])
    for i, b in enumerate(data):
        f.write(("\n" if i % 24 == 0 else "") + "%d," % b)
    f.write("\n0};\nconst int k_backup_sh_len = %d;\n" % len(data))
