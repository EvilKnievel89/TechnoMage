[Deutsch](README.md) | **English**

# TechnoMage Installer

Turns your own CD or installation of “TechnoMage – Die Rückkehr der Ewigkeit”
(TechnoMage: Return of Eternity, Sunflowers, 2000) into a game that runs on
current Windows: high resolution, widescreen, crisp text, gamepad, new menus.

![The main menu](doku/bilder/hauptmenue.en.jpg)

**No game data is included here.** You need your own copy of TechnoMage.
Status: version 1.0 for Windows.

> **Language:** The installer speaks English, French, German, Italian or Spanish,
> depending on the language of Windows. The game itself is based on a German edition.
> To play it in another language, you also need an image of that retail version, see
> [Playing in another language](#playing-in-another-language).

[For players](#for-players) · [For developers](#for-developers) · [License](#license)

---

# For players

## Download

**[Go to the download page](https://github.com/EvilKnievel89/TechnoMage/releases)**
and get only **`TechnoMage-Installer.exe`**, listed under “Assets” of the newest
entry. You do not need “Source code”. Nothing else has to be installed.

## What you need

- **TechnoMage 1.04**, the German full version from the SCREENFUN CD 03/2004: the
  CD, an image of it (`.iso`, `.bin`/`.cue`, `.img`, `.mdf`) or an installation.
  Other editions are detected and are not enough on their own.
- **For English, French, Italian or Spanish: an image of that retail version**. The
  installer takes its text and speech. Retail versions (the German one too) also
  provide replacements for damaged files. Their copy-protected EXE is not used.
- **Windows 10 or 11** (64-bit) and a graphics card with OpenGL 3.3. So far only
  Windows 11 has been tested.
- **About 2 GB of free space** at the destination (2.6 GB with all five languages), plus 0.4 GB on the drive with
  the temp folder during installation.

## Installing

1. **Start `TechnoMage-Installer.exe`.** The file is not signed, so Windows may
   show a warning on first start. The checksum (SHA-256) is on the download page.
2. **Choose the source:** “CD image …” or “Folder or CD …”, or drag the file or
   folder onto the window. The installer finds an inserted or mounted CD by itself.
   A check mark shows that the edition fits.
   If you have several images, put them into one folder and choose that folder: the
   installer finds the SCREENFUN CD by its checksum and takes whatever is missing or
   damaged from the others, plus the other languages.
3. **Choose the destination** and press “Install”.
4. **Wait.** The game's code is translated on your computer. This takes 2 minutes
   on the development machine; older computers need longer.
5. **Play:** use the shortcut on the desktop or in the Start menu.

| Choosing source and destination | Installation in progress |
|---|---|
| ![Installer: choosing source and destination](doku/bilder/installer-auswahl.en.jpg) | ![Installer: progress](doku/bilder/installer-fortschritt.en.jpg) |

The CD, image or original folder is only read, never changed.

## Modern or Retro

Switch the graphics under “Settings” → “Display”, even in the middle of the game.
Changes apply after “Save”, without a restart. Without the English version the menus
are in German: “Einstellungen” → “Anzeige”, then “Speichern”.

| Modern (default) | Retro |
|---|---|
| ![Game scene in Modern](doku/bilder/spiel-modern.jpg) | ![The same scene in Retro](doku/bilder/spiel-retro.jpg) |
| Full resolution, widescreen, larger view distance, steady picture, crisp text | Like the original: 640×480 in 4:3 with coarse pixels, no improvements |

The same page has window or fullscreen, resolution, VSync, frame rate and
brightness:

![Settings: the “Display” page](doku/bilder/einstellungen-anzeige.en.jpg)

## Playing in another language

If the English, French, Italian or Spanish retail version was among the images when
installing, the game starts in the language of Windows. If that one is not installed,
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
- **The game does not start or misbehaves:** Messages are in
  `Saved Games\TechnoMage\TechnoMage.log`, rewritten on every start. Attach that
  file when you [report a problem](https://github.com/EvilKnievel89/TechnoMage/issues).
- **Uninstalling:** Delete the game folder and the shortcuts. Saved games and
  settings are kept separately in `Saved Games\TechnoMage`.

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

Source comments are in German.

## Layout

| Folder | Contents |
|---|---|
| `src/host` | main program: graphics, sound, input, menus |
| `src/getrennt` | interface between main program and game code |
| `src/setup` | the installer (window and unpacker) |
| `konverter` | the converter (Python), started invisibly by the installer |
| `konverter/katalog` | addresses of the functions in `TechnoMage.exe`, names and checksums of the game files and the files for other languages |
| `konverter/bilder` | background image (AI-generated) and menu font |
| `pcrecomp` | the required parts of pcrecomp |
| `Lizenzen` | licenses of third-party components |
| `doku/bilder` | images for this page |

## Building it yourself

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

The result is `TechnoMage-Installer.exe`. The converter, Python and Zig are
attached to the file in compressed form and unpacked to the temp folder on start.
The language follows Windows; `--sprache de|en|fr|it|es` sets it.
The French, Italian and Spanish texts are in `src/setup/texte.h` and
`konverter/texte.py`; `python konverter/pruefe_texte.py` checks for missing ones.

## Converter without a window

```powershell
python konverter/konverter.py SOURCE --zweite SOURCE --ziel FOLDER
```

`SOURCE` may also be a folder with several images. `--zweite` (second source) is only
needed for damaged sources, `--ziel` is the
destination, `--pruefen` only checks. `--sprache de|en|fr|it|es` works here too.

---

# License

The project's own code is under the [MIT License](LICENSE). Third-party components
keep their licenses, see [Lizenzen/UEBERSICHT.txt](Lizenzen/UEBERSICHT.txt) (in
German). TechnoMage itself belongs to its rights holders and is not included. This
also applies to the game content shown in the images.

# Thanks

pcrecomp and gunman by sp00nz; TechnoMageRecomp by GameRecomp, from which the
unpackers for the EXE and the installation archive were ported.
