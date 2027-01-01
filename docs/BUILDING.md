# Building ROM Tools from source

[Back to the README](../README.md)

ROM Tools is written in C as a native Android app (one native library). Its only Java is one small class, `app/java/BackupJob.java`, because Android starts scheduled work through a class. The compiled `app/java/classes.dex` is in the repository; run `tools/mkdex.sh` after changing the `.java` file. The backup itself is a shell script, `app/thor-backup.sh`, built into the library. It builds on Linux with `clang`, `ld.lld`, `llvm-strip`, a C compiler with AddressSanitizer for the tests (gcc works), and Python 3 with Pillow, fontTools and cryptography. The Inter font comes from the `fonts-inter` package.

```
./build_android.sh     # runs ./test.sh, then builds build/rom-tools-android-v<version>.apk
./test.sh              # the test gate on its own
./build.sh             # desktop build (renders the screens, runs the sorter on a mock storage tree)
```

**Google's official toolchain.** Download these from `https://dl.google.com/android/repository/` and unpack them with `python3 tools/get_toolchain.py <zip> ...`:

| Download | Used for |
|---|---|
| `android-ndk-r<version>-linux.zip` (or a zip of just its `sysroot` folder) | Headers and system libraries (API 30 stubs) |
| `build-tools_r33.x.x-linux.zip` (or newer) | `aapt2` (manifest and icon), `zipalign`, `apksigner` |
| `platform-33_r0x.zip` | `android.jar` for API 33 |

`build_android.sh` uses whichever of them it finds in `toolchain/` (or under `$ANDROID_NDK_HOME` / `$ANDROID_HOME`) and says which at the start. Without them it uses the built-in equivalents: the system declarations written out in `app/plat.h` and `app/android_main.c`, link stubs from `tools/mkstubs.py`, and `tools/mkapk.py`'s own APK writer and v2 signer. With the NDK present, the test gate also checks that every handwritten declaration matches the NDK's headers (`test/abi_probe.c`).

**The test gate.** `./test.sh` runs before every build, and nothing is built if a check fails. It builds the test programs with AddressSanitizer and UndefinedBehaviorSanitizer, and checks:
- the RAR and 7z unpackers against real archives made by rar 7 and 7-Zip, and against `unrar` on WinRAR-made RAR 2.x/4 archives (`test/fixtures/`), plus the synthetic edge cases (`gen7z.py`, `genrar.py`)
- the CHD reader against chdman's files (CD with several codecs, DVD, GD-ROM), byte for byte with the source disc
- the whole app on a mock Thor (Download folder, internal storage, SD card): every real download recognized from its contents, sorting, the free-space check, the move journal and undo, crash recovery, the saved archive checks, and every screen rendered
- the Library's folder browser and delete: folder sizes, and that delete refuses the storage roots, the `Android`, Download and ROM folders, links and anything outside storage
- backups: `test/test_backup.py` runs the real script on a stand-in Thor (skipped without root, `mksh` and `toybox`; toybox 0.8.6 is the Thor's version, set `TOYBOX` to its path)
- box art: reading a LaunchBox game list, matching names, and making and reusing the small saved covers (with a stand-in network).

`test/mkreal.py` remakes the real-file test set (needs `rar`, `7z`, `chdman` and `genisoimage`). The README images come from `build/host <folder> showcase` and `showcase18` (with `test/mkshowcase.py` and `test/mkshowcase18.py` data), rendered once in each style (`GLASS=1` for Glass) and put together by `test/mkpromo.py`.

Release APKs are signed with a private key that isn't in this repository (`keys/`). The build stops without it, and checks that the APK's signer is the release certificate pinned in `tools/release-cert.sha256`, so every release can update the one before it.

The test files' sources and licences are listed in `test/fixtures/README.md`.
