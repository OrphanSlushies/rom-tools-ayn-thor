# ROM Tools for Android

[![Latest release](https://img.shields.io/github/v/release/OrphanSlushies/rom-tools-ayn-thor?label=latest%20release&color=0a72e8)](https://github.com/OrphanSlushies/rom-tools-ayn-thor/releases/latest)
[![Get it with Obtainium](https://img.shields.io/badge/updates-Obtainium-5aa9ff)](#install)
![For the AYN Thor](https://img.shields.io/badge/made%20for-AYN%20Thor-30d158)

**Sorts your ROM downloads on the AYN Thor itself.** Download a game and ROM Tools works out which console it's for, unpacks it, and files it into the right [ES-DE](https://es-de.org) folder: Switch games on internal storage, everything else on the SD card.

![ROM Tools on both of the AYN Thor's screens](docs/screenshots/hero-both-screens.png)

## Features

- **Automatic sorting** of your Download folder, by file type, archive contents or name.
- **Built-in unpacking** for `.zip`, `.7z` and `.rar`, including multi-part sets, with checksums verified.
- **Reads disc headers** to tell GameCube, Wii, PSP, PS1, PS2, Dreamcast and more apart (`.iso`, `.bin`, `.chd`, …).
- **Library** with storage usage, every system, and your games as box art from LaunchBox.
- **Preview and undo**: see where everything goes before a sort, and undo the last one.
- **Safe deletes** with a clear confirmation and a history of everything deleted.
- **Automatic backups** of your apps with their saves and data, your Wi-Fi networks and the Thor's settings to the microSD card, and one button to restore it all.
- **Two screens**: runs on the top screen, the bottom screen, or both.
- **Two looks**: Clean or Glass, light or dark.
- **Touch or controller**, and easy on the battery (60 Hz, only redraws on change).

More detail, screenshots and limits: **[docs/FEATURES.md](docs/FEATURES.md)**

| | |
|---|---|
| ![The Library](docs/screenshots/11-library.png) | ![A system's games with box art](docs/screenshots/12-box-art.png) |
| ![Sort preview](docs/screenshots/07-sort-preview.png) | ![Sorting with an unpack in progress](docs/screenshots/01-sort-unpacking.png) |

## Install

**With [Obtainium](https://github.com/ImranR98/Obtainium)** (recommended, gets every update):
1. In Obtainium, tap **Add App**, paste `https://github.com/OrphanSlushies/rom-tools-ayn-thor` and tap **Add**.
2. Tap **Install**. New versions show up as updates.

**Manually:** download the `.apk` from the [latest release](https://github.com/OrphanSlushies/rom-tools-ayn-thor/releases/latest) and open it on your Thor.

On first launch, allow **access to manage all files** so it can move files between Downloads, internal storage and the SD card. Internet is only used for box art.

## More

- [Changelog](CHANGELOG.md): what's new in every version
- [Features in detail](docs/FEATURES.md): how everything works, all screenshots, folders and limits
- [Building from source](docs/BUILDING.md)

Text uses the [Inter](https://rsms.me/inter/) typeface (SIL OFL 1.1). Box art comes from the [LaunchBox Games Database](https://gamesdb.launchbox-app.com).
