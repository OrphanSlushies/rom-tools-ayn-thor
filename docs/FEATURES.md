# ROM Tools: features in detail

[Back to the README](../README.md)

## Everything it does

**Automatic sorting.** ROM Tools watches your Download folder while it's open. When a download finishes, it recognizes the system from the file type, from what's inside the archive, or from the name ("Pokemon Emerald (USA).zip" goes to `gba`). It then moves the file into that system's folder. Files it can't identify stay in your Download folder, and you can tap any of them to pick its system yourself (or turn on **Move unrecognized files to _Unsorted** in Settings).

**Recognizes disc images by their header.** `.iso`, `.ciso`, `.cso`, `.bin` and `.chd` files are shared by several consoles, so the name alone isn't enough. ROM Tools reads the disc's own header to tell GameCube, Wii, PSP, PlayStation, PS2, Saturn, Sega CD, 3DO, CD-i and Dreamcast games apart, even inside a `.7z` or `.rar` (it unpacks only the first 64 KB in memory to check). For a `.chd` it reads the image's track list (a GD-ROM is always Dreamcast, a DVD with a PlayStation header is PS2) and decompresses just the first sectors. If a disc still can't be identified, **Choose system** only offers the consoles that use that file type.

**Built-in unpacking for .7z and .rar.** You don't need a separate unzip app. ROM Tools unpacks 7-Zip archives and both RAR formats (RAR5 and the older RAR 2.9–4.x), including multi-part sets like `.part1.rar`, `.rar` + `.r00`, and `.7z.001`. Multi-part sets wait until every part has finished downloading. Every unpacked file's checksum is verified, and if anything is wrong, nothing is moved or deleted.

**Internal storage or SD card, automatically.** Following the same rule as the PC version of ROM Tools, Switch games stay on fast internal storage and every other system goes to the SD card. The Library tab lists every system that has ROMs (empty folders stay hidden until something lands in them), flags any system that's on the wrong storage, and fixes it with one tap. Open a system to see its games, then move a game to the other storage, file it under another system or delete it, with a Stop button for big deletes.

**Automatic backups.** The Backups tab copies the Thor's apps, with their saves and private data, to the microSD card. With **Automatic backups** on it works while the Thor charges with its screen off, at most every 6 hours, copies only what changed and stops when you wake the Thor. Apps over 1 GB go last, and one that was cut off starts again the next time. An app is paused while it is copied, not closed. Save files that emulators keep in shared folders are found by their names and kept as "Game saves outside apps". Apps up to 1 GB keep up to three older versions. **Restore** replaces an app's data with the backup (and installs the app again if it's gone). It asks AYN's own root service on the Thor for access, so this tab only works there. The backups are in `Android/data/com.romtools.backups` on the card, where Android keeps other apps out; anyone who takes the card out can read them, and they can hold saved logins. They stay on the card if ROM Tools is removed. ROM files aren't copied, and a card that breaks takes its backups with it, so keep a second copy of what matters on a PC.

**Restore all.** The Backups tab also keeps the Wi-Fi networks with their passwords, the Thor's settings, AYN's button profiles and the default apps. **Restore all** puts back either only the apps that are missing, or everything after a reset. Not included: Android itself, accounts, Bluetooth pairings, the wallpaper, and Wi-Fi with a user name. The backups are not encrypted, so keep the card and the PC folder private.

![The Backups tab](screenshots/18-backups.png)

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

## More screenshots

Shown in both styles: Glass and Clean. The covers are stand-ins drawn for the screenshots; on your Thor the real covers come from LaunchBox.

| | |
|---|---|
| ![The Library](screenshots/11-library.png) | ![A system's games with box art](screenshots/12-box-art.png) |
| **Library.** Used and free space on internal storage and the SD card, then every system with its games and size. | **A system's games.** Every game by name, with its cover and file size, from both storages. |
| ![Folder sizes](screenshots/13-folder-sizes.png) | ![Delete confirmation](screenshots/14-delete.png) |
| **Folder sizes.** Every folder and file inside, biggest first, with how much of the space each one takes. | **Delete.** A confirmation with the name, size and where it is. Deleted files can't be brought back, and it says so. |
| ![Deletion history](screenshots/15-activity-deleted.png) | ![Box art on the bottom screen](screenshots/16-box-art-bottom-screen.png) |
| **Deletion history.** Every deletion with its size, where it was and when, and the total space freed. | **Bottom screen.** The same games and covers on the Thor's small screen. |

The covers in these pictures are stand-ins drawn for the screenshots. On your Thor, the real covers come from LaunchBox.

| | |
|---|---|
| ![Sort preview](screenshots/07-sort-preview.png) | ![Undo the last sort](screenshots/08-undo.png) |
| **Sort preview.** Every download, where it goes and the space it takes, checked against what's free on the SD card and internal storage. | **Undo.** Puts the last sort back into Downloads exactly as it was, and says why if something can't be. |

![The Clean and Glass styles side by side](screenshots/looks-clean-vs-glass.png)

### Sorting, Activity and Settings

| | |
|---|---|
| ![Internal storage](screenshots/18-internal-storage.png) | ![Game art setting](screenshots/17-game-art-setting.png) |
| **Internal storage.** What's on internal storage, biggest first. The ROM and Android folders can't be deleted, so they have no trash button. | **Game art.** Turn box art on or off, download LaunchBox's game list again, or delete the saved covers. |
| ![Sorting with an unpack in progress](screenshots/01-sort-unpacking.png) | ![Library on the bottom screen](screenshots/02-library-bottom-screen.png) |
| **Sort.** Everything in your Download folder, with where each file will go. A multi-part RAR is unpacking here, with speed and time left, and an incomplete set is waiting for its missing parts. | **Library (bottom screen).** Both storages at the top, then every system with ROMs, with file counts and sizes. Game Boy Advance is flagged as partly on the wrong storage, with a Fix button. |
| ![Activity log](screenshots/03-activity.png) | ![Unpack dialog](screenshots/04-unpack-dialog.png) |
| **Activity.** A running log of every file sorted, unpacked or moved. It's also saved to `Roms/sort-log.txt`. | **Unpack dialog.** Tap any download to see what's inside, where it will go and how big it is unpacked. Unpack it now, or file it under a different system. |
| ![Screens menu](screenshots/05-screens-menu.png) | ![Settings](screenshots/06-settings.png) |
| **Screens menu.** Move ROM Tools to the other screen, or open it on both. | **Settings.** Choose your folders, the SD card rule, zip and archive handling, which screen it opens on, the style (Clean or Glass) and light or dark. |
| ![Activity with Undo](screenshots/09-activity-undo.png) | ![Style setting](screenshots/10-style-setting.png) |
| **Activity with Undo.** The last sort, ready to undo with one tap. | **Look.** Choose Clean or Glass, and light, dark or follow Android. |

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
