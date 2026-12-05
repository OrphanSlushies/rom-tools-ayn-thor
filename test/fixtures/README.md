# Test files

Everything here is freely redistributable. The tests run from these files alone; the tools that made
them are only needed to make them again (`python3 test/mkreal.py`).

## roms/ — homebrew and test ROMs (real ROM headers, real programs)

| File | System | Author | Terms |
|---|---|---|---|
| `nestest.nes` | NES | Kevin Horton | Freely distributed CPU test ROM (nes-test-roms collection) |
| `cpu_instrs.gb` | Game Boy | Shay Green (blargg) | Freely distributed test ROM (gb-test-roms collection) |
| `arm.gba`, `thumb.gba` | Game Boy Advance | Julian Smolka | MIT licence, see `LICENSE-gba-tests` |
| `CPUADD.N64` | Nintendo 64 | Peter Lemon | Public domain (Unlicense) |

## real/ — downloads made with the real tools

`real/Download/` is a mock Download folder: archives made with RARLAB `rar` 7.00 (RAR5: plain,
solid, store, many-part sets, password) and 7-Zip (LZMA, LZMA2, ZIP, split `.7z.001` sets), and CHD
disc images made with MAME `chdman` 0.264 (CD with its default codecs, Deflate only, uncompressed and
Zstandard; DVD; GD-ROM; an audio CD) from ISO 9660 images made with `genisoimage`. Names are neutral
(Alpha, Bravo...) so the system has to be worked out from the contents. `expected.json` lists where each
one belongs and the SHA-256 of what must come out of it.

## rar4/ — RAR 2.x/4 archives made by WinRAR

From libarchive's test suite (BSD licence, https://github.com/libarchive/libarchive). rar 7 can't make
RAR4 archives any more, so these cover it: a RAR 2.0 archive with a symbolic link, best compression,
the x86/delta/RGB/audio filters, many LZSS blocks, a four-part volume set, and PPMd ("text") blocks,
which ROM Tools refuses with that reason. `expected.json` holds what `unrar` 7.00 unpacks from each.
