**English** | [Deutsch](README.de.md)

# TechnoMage Installer

[![Listed on Decomp Buddy](https://decompbuddy.com/badge.svg)](https://decompbuddy.com/games/technomage-die-r-ckkehr-der-ewigkeit-pc-windows)

Turns your own CD or installation of “TechnoMage – Die Rückkehr der Ewigkeit”
(TechnoMage: Return of Eternity, Sunflowers, 2000) into a game that runs on
current Windows and Linux: high resolution, widescreen, crisp text, gamepad, new menus.
If you like, the installer also builds an app for Android phones from it.

![The main menu](doku/bilder/hauptmenue.en.jpg)

**No game data is included here.** You need your own copy of TechnoMage.
Status: version 1.8 for Windows, Linux and Android.

> **Android:** The app has no on-screen controls. You need a controller to play; only the menus can be tapped.

> **Language:** The installer speaks English, French, German, Italian or Spanish,
> depending on the language of the system. The game itself is based on a German edition.
> To play it in another language, you also need an image of that retail version, see
> [Playing in another language](#playing-in-another-language).

[What it adds](#what-the-new-version-adds) · [For players](#for-players) · [For developers](#for-developers) · [AI](#use-of-ai) · [License](#license)

## What the new version adds

- **Native:** no emulator and no CD in the drive. Runs on Windows and Linux, and as an app on Android phones.
- **60 FPS and more:** runs at 60 FPS and, depending on your screen and computer, at 120, 144 or more. The frame rate can be set, and the game keeps its speed.
- **New renderer with better performance:** the landscape is prepared when a level loads and then drawn by the graphics card, instead of being calculated again tile by tile for every frame. Only what moves, such as water, is still updated. On a Samsung Galaxy A52s the camera flight behind the main menu runs at 120 instead of about 25 frames per second in version 1.5.
- **Clear view:** thanks to the new renderer the landscape reaches the edge of the picture instead of fading out after a few tiles.
- **Widescreen:** 16:9, 21:9 and phone displays, with the status display at the edges of the screen.
- **High resolution:** runs at the resolution of your screen, for example 1080p or 1440p, with crisp text and smoothed edges (optional on the phone).
- **Controllers:** Xbox and PlayStation controllers with matching button symbols; keys and buttons can be changed.
- **New menus:** main menu, pause menu, settings, and saving and loading, all usable with mouse, keyboard or controller.
- **Five languages:** German, English, French, Italian and Spanish can be switched during the game if you have the matching retail version.
- **Bugs fixed:** several bugs of the original game are corrected.
- **Retro mode:** if you prefer the look of the original, switch back to 640×480 at any time.

**Status:** The game is playable, but a complete playthrough from start to finish has not been confirmed yet.

---

# For players

## Download

**[Go to the download page](https://github.com/EvilKnievel89/TechnoMage/releases)**
and get only one file, listed under “Assets” of the newest entry:

- Windows: **`TechnoMage-Installer-Windows-AMD64.exe`**
- Linux on a PC (x86_64): **`TechnoMage-Installer-Linux-AMD64.run`**
- Linux on ARM64 (`aarch64`): **`TechnoMage-Installer-Linux-ARM64.run`**

You do not need “Source code”. Nothing else has to be installed.

## What you need

- **TechnoMage 1.04**, the German full version from the SCREENFUN CD 03/2004: the
  CD, an image of it (`.iso`, `.bin`/`.cue`, `.img`, `.mdf`) or an installation.
  Other editions are detected and are not enough on their own.
- **For English, French, Italian or Spanish: an image of that retail version**. The
  installer takes its text and speech. Retail versions (the German one too) also
  provide replacements for damaged files. Their copy-protected EXE is not used.
- **Windows 10 or 11** (64-bit) and a graphics card with OpenGL 3.3. So far only
  Windows 11 has been tested.
- **Or a recent Linux** (64-bit) on a PC (x86_64) or on ARM64 with glibc 2.38 or newer, such
  as Debian 13, Ubuntu 24.04 or Fedora 39, with an X11 or Wayland desktop and OpenGL 3.3 or
  OpenGL ES 3.0. So far only Debian 13 has been tested: for the PC on Windows (WSL), for
  ARM64 in a virtual machine without a graphics card and without sound. `uname -m` shows
  which processor you have.
- **About 2 GB of free space** at the destination (2.6 GB with all five languages), plus
  0.4 GB on the drive with the temp folder during installation. The Android app needs
  about 1.3 GB more.
- **For the app:** an Android phone with Android 8 or newer (64-bit, OpenGL ES 3.0) and a
  controller, see [On an Android phone](#on-an-android-phone).

## Installing

1. **Start the installer.**
   - Windows: `TechnoMage-Installer-Windows-AMD64.exe`. The file is not signed,
     so Windows may show a warning on first start. The checksum (SHA-256) is on
     the download page.
   - Linux: run `sh TechnoMage-Installer-Linux-AMD64.run` in a terminal, without
     `sudo` (on ARM64 the file with `ARM64` in its name). Or make the file executable in its properties and run it as a program.
2. **Choose the source:** “CD image …” or “Folder or CD …”, or drag the file or
   folder onto the window. The installer finds an inserted or mounted CD by itself.
   A check mark shows that the edition fits.
   If you have several images, put them into one folder and choose that folder: the
   installer finds the SCREENFUN CD by its checksum and takes whatever is missing or
   damaged from the others, plus the other languages.
3. **Choose the destination** and tick what you want: “Game for this PC”, “App for
   Android phones (APK)” or both. Then press “Install”; if only the app is ticked, the
   button reads “Build app”.
4. **Wait.** The game's code is translated on your computer. This takes 2 to
   3 minutes on the development machine, up to 5 with the app. Older computers need longer;
   the slow ARM64 virtual machine took almost an hour.
5. **Play:** use the shortcut on the desktop or in the Start or application menu.

| Choosing source and destination | Installation in progress |
|---|---|
| ![Installer: choosing source and destination](doku/bilder/installer-auswahl.en.jpg) | ![Installer: progress](doku/bilder/installer-fortschritt.en.jpg) |

The CD, image or original folder is only read, never changed.

## On an Android phone

> **Controller required:** There are no on-screen buttons or sticks. Only the menus work by touch.

![The pause menu on the phone](doku/bilder/handy.en.jpg)

1. **Build the app:** tick “App for Android phones (APK)” in the installer. At the end the destination folder
   contains `TechnoMage-Android.apk`, 1 to 1.3 GB in size depending on the languages.
2. **Copy it to the phone**, for example with a USB cable, and tap it in the file manager.
   Android asks whether apps from this source may be installed.
3. **Connect a controller** and start.

On the phone “Settings” → “Display” has entries of its own: render resolution, battery and
temperatures on screen, and the brightness of the display. FPS offers the refresh rates of
your phone, such as 60, 90 and 120. Higher values use more power. VSync is always on there
and not offered as a setting.

“Anti-aliasing” softens the jagged look of slanted edges in Modern. It is off by default on
the phone because it costs performance. The game uses MSAA with four samples if your phone’s
graphics chip supports it directly, otherwise the simpler FXAA. With MSAA on the Galaxy A52s
the levels tested kept about 95 to 115 of 120 frames per second, the main menu with Dreamertown about 65.

**The APK contains the whole game from your CD. It is only for you, do not pass it on.**
It has been tested on the Nothing Phone (2) and the Samsung Galaxy A52s.

**New version of the app:** build it with the installer again, on the same computer, and
install it over the old one. Settings and saved games are kept. The phone does not accept
an APK from another computer as an update because it is signed with a different key.
**If you uninstall the app, its saved games are gone too.**

## Modern or Retro

Switch the graphics under “Settings” → “Display”, even in the middle of the game.
Changes apply after “Save”, without a restart. Without the English version the menus
are in German: “Einstellungen” → “Anzeige”, then “Speichern”.

| Modern (default) | Retro |
|---|---|
| ![Game scene in Modern](doku/bilder/spiel-modern.jpg) | ![The same scene in Retro](doku/bilder/spiel-retro.jpg) |
| Full resolution, widescreen, view to the edge of the picture, steady picture, crisp text | Like the original: 640×480 in 4:3 with coarse pixels, no improvements |

The same page has window or fullscreen, resolution, VSync, frame rate and brightness.
In Modern the landscape reaches the edge of the picture, with characters and objects in
the distance. Enemies still wake up only as close as in the original. Edges are smoothed too on the PC, and on the phone with “Anti-aliasing”.
On Linux this needs a graphics card and OpenGL 3.3; it does not happen with OpenGL ES.
“FPS display” shows frames per second and the time needed per frame at the top.
In the main menu the dagger from the original turns in front of the selected entry. If you want its
steel as dark as it was then, change `MenueDolch=Hell` to `MenueDolch=Original` in
`TechnoMage.ini`, next to the saves.

![Settings: the “Display” page](doku/bilder/einstellungen-anzeige.en.jpg)

Besides the language, the “Game” page has these settings:

- **Blood effects:** None, Original or More. A small cloud on hits remains even with “None”.
- **Startup videos:** With “Off” the game skips the logo videos and starts straight in the main menu. The intro at “New game” and the story videos still play.
- **Menu background:** Behind the main menu the camera travels through Dreamertown, or there is a still picture. On the phone the picture is the default, it is less work for the device.

## Playing in another language

If the English, French, Italian or Spanish retail version was among the images when
installing, the game starts in the language of the system. If that one is not installed,
it starts in English, or in German without the English version. You can change it under
“Settings” → “Game” → “Language” (German: “Einstellungen” → “Spiel” → “Sprache”).
This also works in the middle of the game: menus, texts and voices change immediately.
If you have already started an older version of the game, it keeps its language.

French and Spanish have not been tested with real CDs yet, only with recreated
images. If you own one of them, feedback is welcome.

## Controls

Keys and buttons can be changed under “Settings” → “Controls” (German: “Einstellungen” → “Steuerung”),
those of the controller while it is in use. Sticks and D-pad are fixed. The game shows the matching keys or buttons and
switches between keyboard, Xbox and PlayStation by itself.

| Action | Keyboard and mouse | Xbox | PlayStation |
|---|---|---|---|
| Walk | arrow keys, or hold the right mouse button | left stick, D-pad | left stick, D-pad |
| Action | left Ctrl, left mouse button | X | Square |
| Jump | left Alt, middle mouse button | A | Cross |
| Spell | C | B | Circle |
| Tool | V | Y | Triangle |
| Turn camera | Z / X (Y / X on German keyboards), Page Up / Down, mouse wheel | right stick, LB / RB | right stick, L1 / R1 |
| Backpack | I | Back | Create |
| Map | M, Tab | LT | L2 |
| Quest log | Q | RT | R2 |
| Pause menu | Esc | Start | Options |
| Save and load | F11 or in the pause menu | in the pause menu | in the pause menu |

| Bindings for keyboard and mouse (German keyboard, so Y instead of Z) | Bindings for the controller (Xbox shown) |
|---|---|
| ![Settings: the “Controls” page with keyboard and mouse](doku/bilder/steuerung-tastatur.en.jpg) | ![Settings: the “Controls” page with an Xbox controller](doku/bilder/steuerung-xbox.en.jpg) |

The pause menu:

![The pause menu](doku/bilder/pausemenue.en.jpg)

The pause menu reads, from top to bottom: resume, save and load, settings, back
to the main menu.

## If something goes wrong

- **The installer asks for a second source:** Every file is checked against a
  checksum. If something is damaged or missing (some images have read errors),
  provide a second CD, image or installation. Only the affected files are then
  taken from there.
- **Which version do I have?** From 1.7 on it is shown in small print at the bottom right, below the logo in the main menu.
- **The game does not start or misbehaves:** Messages are in
  `Saved Games\TechnoMage\TechnoMage.log`, rewritten on every start. Attach that
  file when you [report a problem](https://github.com/EvilKnievel89/TechnoMage/issues).
  On Linux the messages appear in the terminal if you start `tm_recomp` in the game folder there.
- **Modern is too slow on your PC:** Quit the game and change `Kantenglaettung=1` to
  `Kantenglaettung=0` in `TechnoMage.ini`, next to the saves. Add the line `RuhigeTexturen=0` below it.
  A lower resolution helps too.
- **Uninstalling:** Delete the game folder and the shortcuts. Saved games and
  settings are kept separately in `Saved Games\TechnoMage`, on Linux in
  `~/.local/share/TechnoMage`.

---

# For developers

## How it works

The game is statically recompiled: the converter reads the user's own
`TechnoMage.exe`, translates its machine code to C with
[pcrecomp](https://github.com/sp00nznet/pcrecomp) and builds `spielcode.dll`
(“game code”) from it on the player's computer. The main program `tm_recomp.exe`
comes prebuilt, contains no code from the game and provides graphics, sound,
input and menus.

Steps: verify checksums → copy files → create menu images and fonts from the game
files → unpack `TechnoMage.exe` and translate it to C → build `spielcode.dll`.
On Linux it is called `spielcode.so`, and the main program is a 64-bit program there
(pcrecomp's `win32hle` runtime).

For Android the installer includes an app shell without game code or game data. The
converter compiles the game code a second time (arm64), packs it into the shell together
with the game data and signs the APK with a key of its own. The key is stored with the
saved games (`Android-Schluessel.json`); without it the phone will not accept a rebuilt
APK as an update. The app reads the data straight from the APK. If everything does not
fit below 2 GB, languages are left out.

Source comments are in German.

## Layout

| Folder | Contents |
|---|---|
| `src/host` | main program: graphics, sound, input, menus |
| `src/getrennt` | interface between main program and game code |
| `src/host/lin`, `src/getrennt/linux` | the Linux-only parts of these |
| `android` | manifest, Java part and style of the Android app |
| `src/setup` | the installer for Windows (window and unpacker) |
| `src/setup/linux` | the same for Linux: start script and window (Python, SDL2) |
| `konverter` | the converter (Python), started invisibly by the installer |
| `konverter/katalog` | addresses of the functions in `TechnoMage.exe`, names and checksums of the game files and the files for other languages |
| `konverter/bilder` | background image (AI-generated) and menu font |
| `konverter/schriften` | free fonts, used on Linux in place of Tahoma, Verdana and Impact |
| `pcrecomp` | the required parts of pcrecomp |
| `Lizenzen` | licenses of third-party components |
| `doku/bilder` | images for this page |

## Building it yourself

### App shell for Android

Both installers need `build/android/huelle.apk`. It is built on Windows with the Android
SDK (`build-tools`, `platforms`, `cmake`, NDK r28c), a JDK 17 or newer and these folders, in
addition to those under “Windows” and `werkzeuge/linux/wine-include` from “Linux”:

| Path | Contents |
|---|---|
| `werkzeuge/android/download` | `SDL2-2.32.10.tar.gz`, `openal-soft-1.25.2.tar.bz2`, `ffmpeg-7.1.3.tar.xz` |
| `werkzeuge/android/arm64` | built from these by `bibliotheken_android.sh` (once, in Git Bash) |

`ANDROID_SDK_ROOT` and `JAVA_HOME` point to the SDK and the JDK:

```powershell
python paket_android.py
```

### Windows

You need Visual Studio 2022 or newer (C++ for x86, CMake), Python 3.14 (64-bit,
from python.org) and this `werkzeuge` (“tools”) folder, which is not in the
repository:

| Path | Contents |
|---|---|
| `werkzeuge/zig` | Zig 0.17.1, `x86_64-windows` |
| `werkzeuge/python-pakete` | `pip install --target werkzeuge/python-pakete capstone==5.0.9 pefile==2024.8.26 pillow==13.0.0` |
| `werkzeuge/bibliotheken/SDL2` | from `SDL2-devel-2.32.10-VC`: `include`, `LICENSE.txt`, `lib/x86` |
| `werkzeuge/bibliotheken/openal` | from `openal-soft-1.25.2-bin`: `include`, `COPYING`, `LICENSE-pffft`, `bin/Win32/soft_oal.dll` as `bin/soft_oal.dll` |
| `werkzeuge/bibliotheken/khronos` | `GL/glcorearb.h`, `GL/wglext.h`, `KHR/khrplatform.h` from khronos.org |

```powershell
python paket.py
```

The result is `TechnoMage-Installer-Windows-AMD64.exe`. The converter, Python and Zig are
attached to the file in compressed form and unpacked to the temp folder on start.
The language follows Windows; `--sprache de|en|fr|it|es` sets it.
The French, Italian and Spanish texts are in `src/setup/texte.h` and
`konverter/texte.py`; `python konverter/pruefe_texte.py` checks for missing ones.

### Linux

`paket_linux.py` builds for the processor it runs on, x86_64 or ARM64 (`aarch64`).
Build on Debian 13 (WSL works too) with `build-essential cmake ninja-build nasm pkg-config
dpkg-dev libsdl2-dev libopenal-dev`. In addition to `werkzeuge/python-pakete`,
`werkzeuge/bibliotheken/khronos` and `werkzeuge/bibliotheken/openal/LICENSE-pffft` from above you need:

| Path | Contents |
|---|---|
| `werkzeuge/linux/download` | `zig-x86_64-linux-0.17.1.tar.xz`, `cpython-3.14.*-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz` (python-build-standalone), each with `aarch64` in the name for ARM64, `SDL2-2.32.10.tar.gz`, the Linux wheels of `pillow==13.0.0` and `capstone==5.0.9` for that processor, `DejaVuSerifCondensed.ttf` |
| `werkzeuge/linux/wine-include` | `include/windows` of Wine 10.0 (headers for building only) |

```sh
python3 paket_linux.py
```

The result is `TechnoMage-Installer-Linux-AMD64.run` or, on ARM64, `TechnoMage-Installer-Linux-ARM64.run`, a shell script with an archive attached. It unpacks
itself to `~/.cache` and cleans up when it ends. On the first run `bibliotheken_linux.sh`
downloads the Debian source package of ffmpeg and builds it (Bink only). Texts used only on
Linux are in `src/setup/linux/fenster.py`.

## Converter without a window

```powershell
python konverter/konverter.py SOURCE --zweite SOURCE --ziel FOLDER
```

`SOURCE` may also be a folder with several images. `--zweite` (second source) is only
needed for damaged sources, `--ziel` is the
destination, `--pruefen` only checks, `--android` also builds the
APK, `--nur-android` builds only the APK. `--sprache de|en|fr|it|es` works here too. On Linux
the finished installer can do this as well, for example on a computer without a desktop (on ARM64 the file with `ARM64` in its name):

```sh
sh TechnoMage-Installer-Linux-AMD64.run --konsole SOURCE --ziel FOLDER
```

---

# Use of AI

The code of this project was written with AI: Claude (Anthropic) in Claude Code, directed and tested by EvilKnievel89.
The background picture of the main menu is AI-generated as well, and the texts of the new menus and
the installer were written and translated with AI. Characters, worlds, dialogues, music and voices come unchanged
from your own copy of TechnoMage.

---

# License

The project's own code is under the [MIT License](LICENSE). Third-party components
keep their licenses, see [Lizenzen/UEBERSICHT.txt](Lizenzen/UEBERSICHT.txt) (in
German). TechnoMage itself belongs to its rights holders and is not included. This
also applies to the game content shown in the images.

# Thanks

pcrecomp and gunman by sp00nz; TechnoMageRecomp by GameRecomp, from which the
unpackers for the EXE and the installation archive were ported.
