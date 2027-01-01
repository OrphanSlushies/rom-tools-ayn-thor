# Changelog

Every version of ROM Tools for Android, newest first. Each one is on the [Releases](https://github.com/OrphanSlushies/rom-tools-ayn-thor/releases) page, and [Obtainium](README.md#install) offers it as an update on your Thor.

## 1.11.1: Wi-Fi, settings and Restore all

- **Wi-Fi and Thor settings are backed up too:** Wi-Fi networks with their passwords, screen, sound, fan, joystick light and button settings, AYN's button profiles, and your home app, keyboard, accessibility, battery and overlay choices. They show on the Backups page as "Wi-Fi and Thor settings".
- **Restore all:** one button puts everything back. "Only apps that are missing" leaves the rest of the Thor alone; "Everything" is for a Thor that was reset. What is set now is kept as an older version first. Restart the Thor afterwards.
- **Backups from the PC:** ROM Tools for Windows 3.6.0 can send its copies back to the microSD card, for a new card or a reset Thor. They then show on the Backups page.
- **Firefox** and other apps that were wrongly refused are now backed up.
- Not included, because Android does not allow it or it would not work: Android itself, accounts you are signed in to, Bluetooth pairings, the wallpaper, and work or school Wi-Fi with a user name. Apps that lock their login to the device ask you to sign in again.
- Backups are not encrypted. Anyone who has the microSD card or the PC folder can read the Wi-Fi passwords and saved logins in them.

## 1.10.1: battery fix

- **Battery:** fixed a fault in the automatic backups that could leave a small program running at full speed after a backup was stopped, for example by picking the Thor up. That could drain the battery and block later backups until a restart.
- After installing this update, restart the Thor once. That ends anything the old version may have left running.

## 1.10.0: automatic backups

- **New Backups tab:** ROM Tools now backs up the Thor's apps with their saves and private data to the microSD card, by itself.
- **Automatic:** turn it on once. It runs while the Thor charges with the screen off, copies only the apps that changed, and stops as soon as you pick the Thor up.
- **Nothing gets closed:** an app is paused while it is copied, then goes on. Apps that are playing sound or working in the background wait for a later run.
- **Game saves outside apps** are included too: save files and save states that RetroArch, Azahar and others keep in shared folders.
- **Restore** one app at a time, also one that is no longer installed. Apps up to 1 GB keep up to three older versions to go back to.
- **Checked:** every backup is read back from the card and compared, and a restore checks the backup before anything on the Thor changes.
- Any app can be turned off, and its backups deleted. ROM files are not copied.
- Backups need the AYN Thor's own root service. New permissions: the list of installed apps (to show their names) and running after a restart (for the schedule).

## 1.9.4: visual fixes

- **Library:** the trash can on each game's Delete button is now centred in the button (it sat a little to the left). The same fix applies to every icon-only button.
- **Scroll bars** now sit in the margin beside a list instead of on top of the cards' right edges (Library, Sort, Settings, the storage browser and the dialogs).
- **Storage cards** (Library top) are a little taller, so the usage bar no longer crowds the "192 GB of 252 GB used" line.
- **Sort preview:** the SD card and internal storage cards' bars no longer touch the line above them.
- **Dialog buttons** now line up exactly with the dialog's text and cards on both edges.
- **Deleted files** (Activity > View all) is only as tall as its list instead of filling the screen with empty space.
- Settings: the box art caption says "Covers in the Library" (the Storage page became the Library in 1.9.0).

## 1.9.3

- Game menu: **Delete** now sits alone on the far left, and **Cancel**, Another system and Move are on the right, so reaching for Cancel never lands on Delete.

## 1.9.2: a tidier Library

- Game menu: **Move** on the far left, **Delete** on the far right, so one isn't tapped for the other.
- Opening a console folder from the storage browser opens that system's page (both storages, Move).
- Systems show "12 games" instead of file counts; the sort button says "Sort: A to Z".
- Games without box art just show the console's tag; storage cards no longer cut off on the bottom screen; Rescan is gone (the Library refreshes itself).

## 1.9.1: smoother Glass panels

- Fixed: in the Glass style, a dark band showed along the top inside every panel, card and dialog. It was the panel's own shadow showing through the see-through glass. Shadows now only fall outside the box, so the top edge is clean (the same kind of fix as the bottom edge got before).

## 1.9.0: one Library for everything

![A system's box art on top, the Library below](docs/screenshots/hero-both-screens.png)

- **Storage and Library are one tab now: Library.** The tabs are Sort, Library, Activity and Settings.
- **The Library's top** shows internal storage and the SD card: used, free and total. Tap one to look through its folders, with the size of each, as on the old Storage tab. Back brings you to the Library.
- **Below that, every system,** with its console tag, games, size and where it is. Fix still moves a system that's on the wrong storage.
- **Open a system** and its games show as box art from both storages, A to Z or biggest first. Each tile shows the game's size, and says SD card or Internal when the system is on both.
  - Tap a game to move it to the other storage, file it under another system, or delete it.
  - The trash button on a tile deletes straight away, after the same clear confirmation as before.
  - Updates, DLC, mods and game data folders come after the games. Tap one to see what's inside.
- Deleting from a system's page now follows the same safety rules as the folder browser (never a ROM or Download folder, the Android folder, or anything outside your storage), and the Library's numbers update afterwards.
- 2 new automated checks (171 in all).

## 1.8.1: Storage fixes

- Fixed: ™ and some other symbols in game names (Kirby™ Star Allies) showed as `?`. Letters such as ł, ő, œ, š and ž now show too.
- Fixed: "1 files" now says "1 file", here and in the other places it could happen.
- In a console's folder, **Updates**, DLC, mods and similar folders show as folders instead of games without box art.
- A folder named with a Switch title ID (like `01007EF00011E000`, where mods, cheats or save data go) shows as a **game data folder** instead of a game without box art.
- A console folder's header counts games (`16 games`) instead of every file inside it.
- 2 new automated checks (169 in all).

## 1.8.0: Storage, box art, and deleting files

![Box art and the Storage page on both screens](docs/screenshots/hero-both-screens.png)

- **New: a Storage tab.** Internal storage and the SD card each show what's used, what's free and the total. Tap one to open it and see every folder and file inside, with its size, biggest first or A to Z. Folder sizes fill in as they're measured, and you can keep opening folders as deep as you like.
- **New: games listed by name.** Open a console's folder (`Roms/gba`, `Roms/switch`, …) and every game shows its name and file size, with the folder's total at the top. The Library's folder view shows game names too.
- **New: box art from the [LaunchBox Games Database](https://gamesdb.launchbox-app.com).** Games in a console folder show their cover above the name. Tap **Get box art** once: ROM Tools downloads LaunchBox's game list (about 100 MB, one time), keeps a small index of it, then fetches each cover the first time you see it and saves a small copy (about 15 KB a game). Games without a match show the console's name instead. You can turn box art off, download the list again, or delete the saved covers in Settings > Game art.
- **New: delete from the Storage tab.** Every file and folder you're allowed to delete has a trash button. A confirmation shows the name, size, number of files and where it is, and warns that deleted files can't be brought back.
- **Delete only touches your own files.** It never deletes the storage itself, the `Android` folder, your Download or ROM folders (or a folder that holds them), anything reached through a link, or anything outside internal storage and the SD card. The check is done again just before deleting.
- **New: deletion history on Activity.** Every delete is logged with the name, size, where it was and when, both in the Activity log and in `Roms/sort-log.txt`. A **Deleted** card adds up what you've freed, and **View all** lists every deletion, newest first.
- Deleting from the Library now also says the size and where the file was.
- The app now asks for Internet access, used only to download box art. Nothing is uploaded.
- 32 new automated checks (167 in all).

## 1.7.1: safety fixes

- Fixed: in the Library, **Move to which system?** with the system the file or folder was already in deleted it (a folder lost every file inside). Moving something to where it already is now does nothing and says so, also when the folder name differs only in capitals (`GBA` and `gba`).
- Fixed: filing a `.zip` by hand under a system, with **Unzip** on, deleted the zip when it held only pictures, text or readmes. It's now filed as it is.
- 5 new automated checks for these (135 in all).

## 1.7.0: two looks

![The Clean and Glass styles side by side](docs/screenshots/looks-clean-vs-glass.png)

- **New: choose the style in Settings > Look.**
  - **Clean:** flat cards, the look of ROM Tools for PC (as before).
  - **Glass:** frosted glass panels over a soft colour field, pill-shaped glass buttons, a glowing blue **Sort now**, gradient switches and progress bars, and a chip-style tab bar.
- Glass dialogs blur what's behind them, so the text underneath never shows through.
- Both styles work in light and dark mode and switch instantly, still at 60 Hz.
- Fixed: a fast flick or drag could briefly scroll a list past its end.

## 1.6.1

- A release to test automatic publishing: the app is the same as 1.6.0.

## 1.6.0: preview, undo, and CHD discs

| | |
|---|---|
| ![Sort preview](docs/screenshots/07-sort-preview.png) | ![Undo the last sort](docs/screenshots/08-undo.png) |

- **New: preview before sorting.** Sort now first shows where each download goes and the space it needs on the SD card and internal storage. Anything that won't fit stays in Downloads instead of stopping the sort halfway. You can turn the preview off in Settings.
- **New: undo the last sort** from the Activity page. Downloads go back into Downloads exactly as they were. Anything that changed since is left alone, and the app says why. Auto-sort doesn't pick up what you've put back; Sort now still does.
- **New: a move journal.** Every file a sort moves is written down, and a copy cut off by closing the app is cleaned up on the next start.
- **New: `.chd` disc images are recognized from their contents:** PlayStation, PS2, PSP, Saturn, Sega CD, 3DO and Dreamcast.
- **Faster restarts:** what ROM Tools found inside big `.7z`, `.rar` and `.chd` files is remembered while the file hasn't changed.
- RAR files that use PPMd ("text") compression now say so, instead of "ended early".
- Links inside RAR files are no longer unpacked as ordinary files.
- Built with Google's official Android tools (NDK r30, build-tools 37, Android 13 SDK).
- 124 automated checks, with real RAR, 7z and CHD files and homebrew ROMs, now run before every build.

## 1.5.1 and earlier

Released before this repository. They built the app described in the [README](README.md):
- automatic sorting into ES-DE folders, Switch on internal storage and everything else on the SD card
- built-in `.7z` and `.rar` unpacking, including multi-part sets
- disc images recognized by their headers
- the Library with one-tap fixes for systems on the wrong storage
- the top screen, bottom screen or both
- crash reports, and touch and controller support
