# ROM Tools for Android

[![Latest release](https://img.shields.io/github/v/release/OrphanSlushies/rom-tools-ayn-thor?label=latest%20release&color=0a72e8)](https://github.com/OrphanSlushies/rom-tools-ayn-thor/releases/latest)
[![Get it with Obtainium](https://img.shields.io/badge/updates-Obtainium-5aa9ff)](#install)
![For the AYN Thor](https://img.shields.io/badge/made%20for-AYN%20Thor-30d158)

**Sorts your ROM downloads on the AYN Thor itself.** Download a game, and ROM Tools works out which console it's for, unpacks it if it's in a `.zip`, `.7z` or `.rar`, and files it into the right [ES-DE](https://es-de.org) system folder. Switch games go to internal storage, and everything else goes to the SD card. It also shows what's using the space on internal storage and the SD card, lists your games by name with their box art and size, and lets you delete what you don't need. It runs on the top screen, the bottom screen, or both at once.

![ROM Tools on both of the AYN Thor's screens: box art on top, internal storage below](docs/screenshots/hero-both-screens.png)

## What's new

**1.9.3:** Delete sits alone on the left of the game menu, away from Cancel.

**1.9.2: a tidier Library.** Move and Delete sit at opposite ends of the game menu, games are counted as games, and the sort button says what it does.

**1.9.1:** the Glass style no longer has a dark band along the top of its panels.

**1.9.0: one Library for everything.** Storage and Library are now one **Library** tab. The top shows how full internal storage and the SD card are (tap one to look through its folders), and below it every system with its games, size and storage. Open a system and its games appear as box art from both storages, biggest first or A to Z. Tap a game to move it or file it under another system, or tap its trash button to delete it. Updates, DLC and mods folders sit after the games.

**1.8.1: fixes.** ™ and other symbols in game names show properly, **Updates** and Switch title-ID folders no longer show up as games, and "1 files" is now "1 file".

**1.8.0: Storage, box art, and deleting files.** A new Storage tab (now part of the Library) showed how full internal storage and the SD card are. Open either one to see every folder inside and how big it is. Open a console's folder and every game is listed by name with its file size and its box art from the [LaunchBox Games Database](https://gamesdb.launchbox-app.com). Anything you don't need can be deleted from there, after a clear confirmation, and every deletion is listed on the Activity page.

| | |
|---|---|
| ![The Library](docs/screenshots/11-library.png) | ![A system's games with box art](docs/screenshots/12-box-art.png) |
| **Library.** Used and free space on internal storage and the SD card, then every system with its games and size. | **A system's games.** Every game by name, with its cover and file size, from both storages. |
| ![Folder sizes](docs/screenshots/13-folder-sizes.png) | ![Delete confirmation](docs/screenshots/14-delete.png) |
| **Folder sizes.** Every folder and file inside, biggest first, with how much of the space each one takes. | **Delete.** A confirmation with the name, size and where it is. Deleted files can't be brought back, and it says so. |
| ![Deletion history](docs/screenshots/15-activity-deleted.png) | ![Box art on the bottom screen](docs/screenshots/16-box-art-bottom-screen.png) |
| **Deletion history.** Every deletion with its size, where it was and when, and the total space freed. | **Bottom screen.** The same games and covers on the Thor's small screen. |

The covers in these pictures are stand-ins drawn for the screenshots. On your Thor, the real covers come from LaunchBox.

**1.7.1: safety fixes.** Two ways the app could delete a file by mistake are fixed (see the [changelog](CHANGELOG.md)).

**1.7.0: two looks.** Pick **Clean** or **Glass** in Settings > Look. Both work in light and dark, and switching is instant.

![The Clean and Glass styles side by side](docs/screenshots/looks-clean-vs-glass.png)

**1.6: see it before it happens, and undo it after.** Sort now shows a preview of where everything goes and checks the space on each storage first. Every sort can be undone from Activity. `.chd` disc images are now recognized from their contents.

| | |
|---|---|
| ![Sort preview](docs/screenshots/07-sort-preview.png) | ![Undo the last sort](docs/screenshots/08-undo.png) |
| **Sort preview.** Every download, where it goes and the space it takes, checked against what's free on the SD card and internal storage. | **Undo.** Puts the last sort back into Downloads exactly as it was, and says why if something can't be. |

Every version's changes are in the **[changelog](CHANGELOG.md)**, and each one is published on the **[Releases](https://github.com/OrphanSlushies/rom-tools-ayn-thor/releases)** page.

## Features

**Automatic sorting.** ROM Tools watches your Download folder while it's open. When a download finishes, it recognizes the system from the file type, from what's inside the archive, or from the name ("Pokemon Emerald (USA).zip" goes to `gba`). It then moves the file into that system's folder. Files it can't identify stay in your Download folder, and you can tap any of them to pick its system yourself (or turn on **Move unrecognized files to _Unsorted** in Settings).

**Recognizes disc images by their header.** `.iso`, `.ciso`, `.cso`, `.bin` and `.chd` files are shared by several consoles, so the name alone isn't enough. ROM Tools reads the disc's own header to tell GameCube, Wii, PSP, PlayStation, PS2, Saturn, Sega CD, 3DO, CD-i and Dreamcast games apart, even inside a `.7z` or `.rar` (it unpacks only the first 64 KB in memory to check). For a `.chd` it reads the image's track list (a GD-ROM is always Dreamcast, a DVD with a PlayStation header is PS2) and decompresses just the first sectors. If a disc still can't be identified, **Choose system** only offers the consoles that use that file type.

**Built-in unpacking for .7z and .rar.** You don't need a separate unzip app. ROM Tools unpacks 7-Zip archives and both RAR formats (RAR5 and the older RAR 2.9–4.x), including multi-part sets like `.part1.rar`, `.rar` + `.r00`, and `.7z.001`. Multi-part sets wait until every part has finished downloading. Every unpacked file's checksum is verified, and if anything is wrong, nothing is moved or deleted.

**Internal storage or SD card, automatically.** Following the same rule as the PC version of ROM Tools, Switch games stay on fast internal storage and every other system goes to the SD card. The Library tab lists every system that has ROMs (empty folders stay hidden until something lands in them), flags any system that's on the wrong storage, and fixes it with one tap. Open a system to see its games, then move a game to the other storage, file it under another system or delete it, with a Stop button for big deletes.

**Made for two screens.** On the big top screen (1920×1080) you get a sidebar layout, and on the small bottom screen (1240×1080) you get tabs. Move the app between screens with the Screens menu or the **Select** button, or open it on both, with a different page on each, like watching a big unpack on top while browsing your library below.

**See what's using the space.** The top of the Library shows the used, free and total space of internal storage and the SD card. Tap one to open it: every folder and file inside is listed with its size (biggest first, or A to Z), and folder sizes fill in as they're measured. Keep opening folders to see what's in them.

**Your games by name, with box art.** Open a system in the Library and every game is listed by its name (from both storages), with its file size and the cover from the [LaunchBox Games Database](https://gamesdb.launchbox-app.com). Tap **Get box art** once and ROM Tools downloads LaunchBox's game list (about 100 MB, one time) and keeps a small index of it. Each cover is fetched the first time you see that game and saved as a small copy (about 15 KB). A game with no match shows its console's name instead. Box art can be turned off, refreshed or cleared in Settings > Game art.

**Delete what you don't need, safely.** Every file and folder you're allowed to delete has a trash button. You always get a confirmation with its name, size, number of files and where it is. Deleting never touches the storage itself, the `Android` folder, your Download or ROM folders, anything reached through a link, or anything outside internal storage and the SD card. Every deletion (name, size, where, when) is logged on the Activity page, with the total space freed, and in `Roms/sort-log.txt`.

**Only touches ROMs.** Photos, videos, music, documents and app installers in your Download folder are never moved. `.apk` files stay put so you can install them, unless you turn on sorting them into `Roms/android` for ES-DE.

**See it before it happens.** **Sort now** first shows where every download goes and the space it needs on the SD card and internal storage, checked against what's free. A download that wouldn't fit is marked and stays in Downloads (auto-sort skips it too), so a sort never stops halfway with a full card. You can turn the preview off in Settings.

**Undo the last sort.** Every file a sort moves, unpacks or deletes is written to a move journal. The Activity page offers to undo the last sort: each download goes back into Downloads exactly as it was, and files unpacked from an archive are removed once the archive itself is back. Anything that changed since is left alone and says why. Auto-sort doesn't pick up what you've put back; Sort now still does. If the app is ever closed in the middle of a move, the half-copied file is cleaned up on the next start (the original is never touched until its copy is complete).

**Remembers what it checked.** Looking inside a big `.7z`, `.rar` or `.chd` takes a moment, so the result is saved and reused after a restart, as long as the file hasn't changed.

**Safe with your files.** Nothing is ever overwritten. A move between internal storage and the SD card only deletes the original after the copy has been checked. Downloads that are still in progress are left alone until they finish.

**Tells you what went wrong.** If ROM Tools ever crashes, it shows the details on the next launch and saves them to `Documents/ROM Tools crash report.txt`, ready to attach to an issue. Archives it skips say why, too: tap one to see what's inside.

**Two looks.** Choose the style in Settings > Look: **Clean** (flat cards, the look of ROM Tools for PC) or **Glass** (the Glass UI kit: frosted glass panels over a soft colour field, glass buttons and glowing progress bars). Both come in light and dark, and switching is instant.

**Easy on the battery.** ROM Tools only draws when something on screen changes. It runs at 60 Hz by default, even on the 120 Hz top screen (you can turn on 120 Hz scrolling in Settings).

**Touch or controller.** Everything works with touch or the Thor's buttons: D-pad to move, A to select, B to go back, L1/R1 to switch tabs, Y to sort now, and Select to switch screens.

## Screenshots

Shown in both styles: Glass and Clean.

| | |
|---|---|
| ![Internal storage](docs/screenshots/18-internal-storage.png) | ![Game art setting](docs/screenshots/17-game-art-setting.png) |
| **Internal storage.** What's on internal storage, biggest first. The ROM and Android folders can't be deleted, so they have no trash button. | **Game art.** Turn box art on or off, download LaunchBox's game list again, or delete the saved covers. |
| ![Sorting with an unpack in progress](docs/screenshots/01-sort-unpacking.png) | ![Library on the bottom screen](docs/screenshots/02-library-bottom-screen.png) |
| **Sort.** Everything in your Download folder, with where each file will go. A multi-part RAR is unpacking here, with speed and time left, and an incomplete set is waiting for its missing parts. | **Library (bottom screen).** Both storages at the top, then every system with ROMs, with file counts and sizes. Game Boy Advance is flagged as partly on the wrong storage, with a Fix button. |
| ![Activity log](docs/screenshots/03-activity.png) | ![Unpack dialog](docs/screenshots/04-unpack-dialog.png) |
| **Activity.** A running log of every file sorted, unpacked or moved. It's also saved to `Roms/sort-log.txt`. | **Unpack dialog.** Tap any download to see what's inside, where it will go and how big it is unpacked. Unpack it now, or file it under a different system. |
| ![Screens menu](docs/screenshots/05-screens-menu.png) | ![Settings](docs/screenshots/06-settings.png) |
| **Screens menu.** Move ROM Tools to the other screen, or open it on both. | **Settings.** Choose your folders, the SD card rule, zip and archive handling, which screen it opens on, the style (Clean or Glass) and light or dark. |
| ![Activity with Undo](docs/screenshots/09-activity-undo.png) | ![Style setting](docs/screenshots/10-style-setting.png) |
| **Activity with Undo.** The last sort, ready to undo with one tap. | **Look.** Choose Clean or Glass, and light, dark or follow Android. |

## Install

**With [Obtainium](https://github.com/ImranR98/Obtainium) (recommended: you get every update automatically):**
1. Install Obtainium on your Thor.
2. In Obtainium, tap **Add App**, paste `https://github.com/OrphanSlushies/rom-tools-ayn-thor` and tap **Add**.
3. Tap **Install**. From then on, Obtainium shows each new version as an update: tap **Update** (pull down to refresh if it hasn't checked yet).

**Manually:** download the `.apk` from the [latest release](https://github.com/OrphanSlushies/rom-tools-ayn-thor/releases/latest) and open it on your Thor. Each version installs over the last one and keeps your settings.

**First launch:** ROM Tools asks for access to manage all files. Tap **Open settings**, switch on **Allow access to manage all files**, then go back to the app. It needs this to move files between your Download folder, internal storage and the SD card, and to measure and delete folders in the Library.

**Internet access** is used only to download box art from LaunchBox. Nothing is uploaded, and with box art off the app doesn't go online.

## Folders

| | Default |
|---|---|
| Watched downloads | `/storage/emulated/0/Download` |
| ROMs on internal storage | `/storage/emulated/0/Roms` |
| ROMs on the SD card | `<your SD card>/Roms` (found automatically) |

Folder names follow ES-DE (`gba`, `snes`, `psx`, `switch`, …). You can change any folder in Settings.

## Requirements and limits

- Built for the **AYN Thor** (Android 13). Other 64-bit ARM devices on Android 11 or newer may work, but are untested.
- Can't unpack **password-protected** archives, RAR's PPMd "text" mode, or 7z archives that use BZip2 or PPMd compression. These are listed as "Can't unpack" with the reason, and you can still file them under a system unopened.
- `.cue` files, and `.chd` files made by old versions of chdman (CHD v3/v4), with a parent CHD, or compressed with Zstandard, are identified only from their name. If the name doesn't say, pick the system yourself (the list is narrowed to consoles that use that file type). Audio CDs (track 1 is music, as on many TurboGrafx-CD games) have no header to read either.
- Box art needs Wi-Fi the first time (about 100 MB for the game list, then about 15 KB per cover). Covers are matched by game name, so a renamed file or a game LaunchBox doesn't have shows no cover.
- File names in non-Latin scripts (Japanese, for example) are handled correctly, but some characters display as `?` in the app.

## Building from source

ROM Tools is written in C as a native Android app (one native library, no Java). It builds on Linux with `clang`, `ld.lld`, `llvm-strip`, a C compiler with AddressSanitizer for the tests (gcc works), and Python 3 with Pillow, fontTools and cryptography. The Inter font comes from the `fonts-inter` package.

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
- box art: reading a LaunchBox game list, matching names, and making and reusing the small saved covers (with a stand-in network).

`test/mkreal.py` remakes the real-file test set (needs `rar`, `7z`, `chdman` and `genisoimage`). The README images come from `build/host <folder> showcase` and `showcase18` (with `test/mkshowcase.py` and `test/mkshowcase18.py` data), rendered once in each style (`GLASS=1` for Glass) and put together by `test/mkpromo.py`.

Release APKs are signed with a private key that isn't in this repository (`keys/`). The build stops without it, and checks that the APK's signer is the release certificate pinned in `tools/release-cert.sha256`, so every release can update the one before it.

## Credits

Text uses the [Inter](https://rsms.me/inter/) typeface (SIL Open Font License 1.1). Box art and the game list come from the [LaunchBox Games Database](https://gamesdb.launchbox-app.com). The test files' sources and licences are listed in `test/fixtures/README.md`.
