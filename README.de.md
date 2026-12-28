[English](README.md) | **Deutsch**

# TechnoMage-Installer

[![Listed on Decomp Buddy](https://decompbuddy.com/badge.svg)](https://decompbuddy.com/games/technomage-die-r-ckkehr-der-ewigkeit-pc-windows)

Macht aus der eigenen CD oder Installation von „TechnoMage – Die Rückkehr der
Ewigkeit“ (Sunflowers, 2000) ein Spiel, das unter heutigem Windows und Linux läuft: hohe
Auflösung, Breitbild, scharfe Schrift, Gamepad, neue Menüs. Auf Wunsch baut der
Installer daraus auch eine App für Android-Handys.

![Das Hauptmenü](doku/bilder/hauptmenue.jpg)

**Hier sind keine Spieldaten enthalten.** Du brauchst dein eigenes TechnoMage.
Stand: Version 1.8 für Windows, Linux und Android.

> **Android:** Die App hat keine Steuerung auf dem Bildschirm. Zum Spielen brauchst du einen Controller, nur die Menüs lassen sich antippen.

[Vorteile](#was-die-neue-fassung-kann) · [Für Spieler](#für-spieler) · [Für Entwickler](#für-entwickler) · [KI](#einsatz-von-ki) · [Lizenz](#lizenz)

## Was die neue Fassung kann

- **Läuft direkt:** ohne Emulator und ohne CD im Laufwerk, unter Windows und Linux und als App auf Android-Handys.
- **60 FPS und mehr:** Das Spiel läuft mit 60 FPS und je nach Bildschirm und Rechner mit 120, 144 oder mehr. Die Bildrate ist einstellbar, das Spieltempo bleibt gleich.
- **Neuer Renderer mit besserer Leistung:** Die Landschaft wird beim Laden eines Levels vorbereitet und dann von der Grafikkarte gezeichnet, statt in jedem Bild Kachel für Kachel neu berechnet zu werden. Nur was sich bewegt, etwa Wasser, wird weiter aktualisiert. Auf einem Samsung Galaxy A52s läuft die Kamerafahrt hinter dem Hauptmenü mit 120 statt rund 25 Bildern pro Sekunde in Version 1.5.
- **Freie Sicht:** Mit dem neuen Renderer reicht die Landschaft bis zum Bildrand, statt nach ein paar Kacheln im Dunst zu enden.
- **Breitbild:** 16:9, 21:9 und Handy-Displays, die Anzeigen sitzen an den Bildrändern.
- **Hohe Auflösung:** in der Auflösung deines Bildschirms, etwa 1080p oder 1440p, mit scharfer Schrift und geglätteten Kanten (auf dem Handy einschaltbar).
- **Controller:** Xbox und PlayStation mit passenden Knopfsymbolen, Tasten und Knöpfe sind änderbar.
- **Neue Menüs:** Hauptmenü, Pausemenü, Einstellungen, Speichern und Laden, bedienbar mit Maus, Tastatur oder Controller.
- **Fünf Sprachen:** Deutsch, Englisch, Französisch, Italienisch und Spanisch, im Spiel umschaltbar, wenn du die passende Verkaufsversion hast.
- **Fehler behoben:** Mehrere Fehler des Originalspiels sind korrigiert.
- **Retro:** Wer das Aussehen von damals möchte, schaltet jederzeit auf 640×480 zurück.

**Stand:** Das Spiel ist spielbar. Ein kompletter Durchgang vom Anfang bis zum Ende ist noch nicht bestätigt.

---

# Für Spieler

## Herunterladen

**[Zur Download-Seite](https://github.com/EvilKnievel89/TechnoMage/releases)** –
dort beim neuesten Eintrag unter „Assets“ nur eine Datei laden:

- Windows: **`TechnoMage-Installer-Windows-AMD64.exe`**
- Linux auf einem PC (x86_64): **`TechnoMage-Installer-Linux-AMD64.run`**
- Linux auf ARM64 (`aarch64`): **`TechnoMage-Installer-Linux-ARM64.run`**

„Source code“ brauchst du nicht. Es muss nichts weiter installiert werden.
Der Installer spricht Deutsch, Englisch, Französisch, Italienisch oder Spanisch, je
nach Sprache des Systems.

## Was du brauchst

- **TechnoMage 1.04**, die deutsche Vollversion von der SCREENFUN-CD 03/2004: die
  CD, ein Image davon (`.iso`, `.bin`/`.cue`, `.img`, `.mdf`) oder eine
  Installation. Andere Ausgaben werden erkannt und reichen allein nicht aus.
- **Wenn du hast: Images der Verkaufsversionen** (deutsch, englisch,
  französisch, italienisch, spanisch). Der Installer holt daraus Ersatz für
  beschädigte Dateien und die weiteren Sprachen. Ihre kopiergeschützte EXE
  benutzt er nicht.
- **Windows 10 oder 11** (64 Bit) und eine Grafikkarte mit OpenGL 3.3. Getestet
  ist bisher nur Windows 11.
- **Oder ein neueres Linux** (64 Bit) auf einem PC (x86_64) oder auf ARM64, mit glibc
  ab 2.38, etwa Debian 13, Ubuntu 24.04 oder Fedora 39, dazu ein Desktop mit X11 oder
  Wayland und OpenGL 3.3 oder OpenGL ES 3.0. Getestet ist bisher nur Debian 13, für den
  PC unter Windows (WSL) und für ARM64 in einer virtuellen Maschine ohne Grafikkarte
  und ohne Ton. Welchen Prozessor du hast, zeigt `uname -m`.
- **Etwa 2 GB freien Platz** am Ziel (mit allen fünf Sprachen 2,6 GB), während der
  Installation dazu 0,4 GB auf dem Laufwerk mit dem Temp-Ordner. Mit der App für
  Android sind es etwa 1,3 GB mehr.
- **Für die App:** ein Android-Handy ab Android 8 (64 Bit, OpenGL ES 3.0) und einen
  Controller, siehe [Auf dem Android-Handy](#auf-dem-android-handy).

## Installieren

1. **Installer starten.**
   - Windows: `TechnoMage-Installer-Windows-AMD64.exe`. Die Datei ist nicht
     signiert, Windows kann deshalb beim ersten Start warnen. Die Prüfsumme
     (SHA-256) steht auf der Download-Seite.
   - Linux: im Terminal `sh TechnoMage-Installer-Linux-AMD64.run`, ohne `sudo`
     (auf ARM64 die Datei mit `ARM64` im Namen).
     Oder die Datei in den Eigenschaften ausführbar machen und als Programm
     ausführen.
2. **Quelle wählen:** „CD-Image …“ oder „Ordner oder CD …“, oder die Datei bzw.
   den Ordner auf das Fenster ziehen. Eine eingelegte oder eingebundene CD findet
   der Installer selbst. Ein Haken zeigt, dass die Ausgabe passt.
   Hast du mehrere Images, lege sie in einen Ordner und wähle den Ordner: Der
   Installer findet die SCREENFUN-CD anhand der Prüfsumme und nimmt aus den anderen,
   was fehlt oder beschädigt ist, dazu die weiteren Sprachen.
3. **Ziel wählen** und ankreuzen, was du möchtest: „Spiel für diesen PC“, „App für
   Android-Handys (APK)“ oder beides. Dann „Installieren“ drücken; ist nur die App
   angekreuzt, heißt der Knopf „App bauen“.
4. **Warten.** Der Code des Spiels wird auf deinem Rechner übersetzt. Auf dem
   Entwicklungsrechner dauert das 2 bis 3 Minuten, mit der App bis zu 5. Ältere Rechner brauchen länger,
   die langsame virtuelle Maschine mit ARM64 brauchte knapp eine Stunde.
5. **Spielen:** über die Verknüpfung auf dem Desktop oder im Startmenü bzw.
   Anwendungsmenü.

| Quelle und Ziel wählen | Installation läuft |
|---|---|
| ![Installer: Quelle und Ziel wählen](doku/bilder/installer-auswahl.jpg) | ![Installer: Fortschritt](doku/bilder/installer-fortschritt.jpg) |

CD, Image oder Originalordner werden nur gelesen, nie verändert.

## Auf dem Android-Handy

> **Controller nötig:** Es gibt keine Tasten oder Sticks auf dem Bildschirm. Nur die Menüs lassen sich antippen.

![Das Pausemenü auf dem Handy](doku/bilder/handy.jpg)

1. **App bauen:** im Installer „App für Android-Handys (APK)“ ankreuzen. Am Ende liegt
   `TechnoMage-Android.apk` im Zielordner, je nach Sprachen 1 bis 1,3 GB groß.
2. **Aufs Handy kopieren**, etwa per USB-Kabel, und dort in der Dateiverwaltung
   antippen. Android fragt, ob Apps aus dieser Quelle installiert werden dürfen.
3. **Controller verbinden** und starten.

Unter „Einstellungen“ → „Anzeige“ gibt es auf dem Handy eigene Punkte: Renderauflösung,
Akku und Temperaturen im Bild und die Helligkeit des Bildschirms. Bei FPS stehen die
Bildraten deines Handys zur Wahl, etwa 60, 90 und 120. Höhere Werte brauchen mehr Strom.
VSync ist auf dem Handy immer an und steht dort nicht zur Wahl.

„Kantenglättung“ macht in Modern die Treppchen an schrägen Kanten weicher. Sie ist auf dem
Handy zuerst ausgeschaltet, weil sie Leistung kostet. Das Spiel nimmt MSAA mit vier Abtastpunkten,
wenn die Grafik deines Handys das direkt unterstützt, sonst das einfachere FXAA. Auf dem
Galaxy A52s blieben mit MSAA in den getesteten Leveln etwa 95 bis 115 von 120 Bildern pro Sekunde,
im Hauptmenü mit Dreamertown etwa 65.

**Die APK enthält das ganze Spiel aus deiner CD. Sie ist nur für dich, gib sie nicht
weiter.** Getestet ist sie auf dem Nothing Phone (2) und dem Samsung Galaxy A52s.

**Neue Version der App:** wieder mit dem Installer bauen, auf demselben Rechner, und
darüber installieren. Einstellungen und Spielstände bleiben. Eine APK von einem anderen
Rechner nimmt das Handy nicht als Update an, weil sie mit einem anderen Schlüssel
signiert ist. **Deinstallierst du die App, sind auch ihre Spielstände weg.**

## Modern oder Retro

Unter „Einstellungen“ → „Anzeige“ wechselst du die Grafik, auch mitten im Spiel.
Änderungen gelten nach „Speichern“, ohne Neustart.

| Modern (Vorgabe) | Retro |
|---|---|
| ![Spielszene in Modern](doku/bilder/spiel-modern.jpg) | ![Dieselbe Szene in Retro](doku/bilder/spiel-retro.jpg) |
| Volle Auflösung, Breitbild, Sicht bis zum Bildrand, ruhiges Bild, scharfe Schrift | Wie das Original: 640×480 in 4:3 mit groben Bildpunkten, ohne Verbesserungen |

Dort stehen auch Fenster oder Vollbild, Auflösung, VSync, Bildrate und Helligkeit.
In Modern ist die Landschaft bis zum Bildrand zu sehen, mit Figuren und Gegenständen in der
Ferne. Gegner wachen trotzdem erst so nah auf wie im Original. Am PC sind dazu die Kanten geglättet, auf dem Handy mit „Kantenglättung“.
Unter Linux geschieht das nur mit Grafikkarte und OpenGL 3.3, nicht mit OpenGL ES.
„FPS-Anzeige“ blendet oben die Bilder pro Sekunde und die Rechenzeit je Bild ein.
Vor dem gewählten Eintrag im Hauptmenü dreht sich der Dolch von damals. Soll sein Stahl so
dunkel sein wie damals, ändere in der `TechnoMage.ini` bei den Spielständen `MenueDolch=Hell`
in `MenueDolch=Original`.

![Einstellungen: Seite „Anzeige“](doku/bilder/einstellungen-anzeige.jpg)

Auf der Seite „Spiel“ stellst du außer der Sprache noch ein:

- **Bluteffekte:** Keine, Original oder Mehr. Eine kleine Wolke bei Treffern bleibt auch bei „Keine“.
- **Startvideos:** Mit „Aus“ startet das Spiel ohne die Logo-Videos direkt ins Hauptmenü. Das Intro bei „Neues Spiel“ und die Zwischenfilme laufen weiter.
- **Menühintergrund:** Hinter dem Hauptmenü fährt die Kamera durch Dreamertown, oder es steht dort ein festes Bild. Auf dem Handy ist das Bild die Vorgabe, dort hat es weniger zu rechnen.

## In einer anderen Sprache spielen

War beim Installieren die englische, französische, italienische oder spanische
Verkaufsversion dabei, startet das Spiel in der Sprache des Systems. Gehört die nicht
dazu, startet es auf Englisch, ohne Englisch auf Deutsch. Umstellen kannst du sie
unter „Einstellungen“ → „Spiel“, auch mitten im Spiel: Menüs, Texte und
Sprachausgabe wechseln sofort. Wer das Spiel schon mit einer älteren Version
gestartet hat, behält die bisherige Sprache.

Französisch und Spanisch sind noch nicht mit echten CDs getestet, nur mit
nachgebauten Images. Wenn du eine davon hast, sind Rückmeldungen willkommen.

## Steuerung

Tasten und Knöpfe lassen sich unter „Einstellungen“ → „Steuerung“ ändern, die des
Controllers, während er benutzt wird. Sticks und Steuerkreuz sind fest. Das Spiel zeigt die passenden Tasten oder Knöpfe an
und wechselt von selbst zwischen Tastatur, Xbox und PlayStation.

| Aktion | Tastatur und Maus | Xbox | PlayStation |
|---|---|---|---|
| Laufen | Pfeiltasten oder rechte Maustaste halten | linker Stick, Steuerkreuz | linker Stick, Steuerkreuz |
| Aktion | Strg links, linke Maustaste | X | Quadrat |
| Springen | Alt links, mittlere Maustaste | A | Kreuz |
| Zauberspruch | C | B | Kreis |
| Werkzeug | V | Y | Dreieck |
| Kamera drehen | Y / X, Bild auf / ab, Mausrad | rechter Stick, LB / RB | rechter Stick, L1 / R1 |
| Rucksack | I | Back | Create |
| Karte | M, Tab | LT | L2 |
| Questlog | Q | RT | R2 |
| Pausemenü | Esc | Start | Options |
| Speichern und Laden | F11 oder im Pausemenü | im Pausemenü | im Pausemenü |

| Belegung für Tastatur und Maus | Belegung für den Controller (hier Xbox) |
|---|---|
| ![Einstellungen: Seite „Steuerung“ mit Tastatur und Maus](doku/bilder/steuerung-tastatur.jpg) | ![Einstellungen: Seite „Steuerung“ mit Xbox-Controller](doku/bilder/steuerung-xbox.jpg) |

Das Pausemenü:

![Das Pausemenü](doku/bilder/pausemenue.jpg)

## Wenn etwas nicht klappt

- **Der Installer fragt nach einer zweiten Quelle:** Jede Datei wird gegen eine
  Prüfsumme geprüft. Ist etwas beschädigt oder fehlt es (manche Images haben
  Lesefehler), gib eine zweite CD, ein Image oder eine Installation an. Nur die
  betroffenen Dateien kommen dann von dort.
- **Welche Version habe ich?** Ab 1.7 steht sie klein rechts unter dem Logo im Hauptmenü.
- **Das Spiel startet nicht oder macht Fehler:** Meldungen stehen in
  `Gespeicherte Spiele\TechnoMage\TechnoMage.log`, bei jedem Start neu. Hänge die
  Datei an, wenn du ein
  [Problem meldest](https://github.com/EvilKnievel89/TechnoMage/issues). Unter Linux
  erscheinen die Meldungen im Terminal, wenn du dort `tm_recomp` im Spielordner startest.
- **Modern läuft am PC zu langsam:** Beende das Spiel und ändere in der `TechnoMage.ini`
  bei den Spielständen `Kantenglaettung=1` in `Kantenglaettung=0`. Ergänze darunter die Zeile
  `RuhigeTexturen=0`. Eine kleinere Auflösung hilft ebenfalls.
- **Deinstallieren:** Spielordner und Verknüpfungen löschen. Spielstände und
  Einstellungen liegen getrennt davon in `Gespeicherte Spiele\TechnoMage`, unter Linux in
  `~/.local/share/TechnoMage`.

---

# Für Entwickler

## So funktioniert es

Das Spiel wird statisch rekompiliert: Der Konverter liest die eigene
`TechnoMage.exe`, übersetzt ihren Maschinencode mit
[pcrecomp](https://github.com/sp00nznet/pcrecomp) nach C und baut daraus auf dem
Rechner des Spielers die `spielcode.dll`. Das Hauptprogramm `tm_recomp.exe` ist
fertig dabei, enthält keinen Code des Spiels und stellt Grafik, Ton, Eingabe und
Menüs bereit.

Ablauf: Prüfsummen prüfen → Dateien kopieren → Menübilder und Schriften aus den
Spieldateien erzeugen → `TechnoMage.exe` entpacken und nach C übersetzen →
`spielcode.dll` bauen. Unter Linux heißt sie `spielcode.so`; das Hauptprogramm ist
dort ein 64-Bit-Programm (pcrecomps Laufzeit `win32hle`).

Für Android liegt dem Installer eine App-Hülle ohne Spielcode und Spieldaten bei.
Der Konverter übersetzt den Spielcode ein zweites Mal (arm64), packt ihn mit den
Spieldaten in die Hülle und signiert die APK mit einem eigenen Schlüssel. Der liegt bei
den Spielständen (`Android-Schluessel.json`); ohne ihn nimmt das Handy eine neu gebaute
APK nicht als Update an. Die App liest die Daten direkt aus der APK. Passt nicht alles
unter 2 GB, fallen Sprachen weg.

## Aufbau

| Ordner | Inhalt |
|---|---|
| `src/host` | Hauptprogramm: Grafik, Ton, Eingabe, Menüs |
| `src/getrennt` | Schnittstelle zwischen Hauptprogramm und Spielcode |
| `src/host/lin`, `src/getrennt/linux` | die Teile davon nur für Linux |
| `android` | Manifest, Java-Teil und Stil der App für Android |
| `src/setup` | das Installationsprogramm (Fenster und Entpacker) für Windows |
| `src/setup/linux` | dasselbe für Linux: Startskript und Fenster (Python, SDL2) |
| `konverter` | der Konverter (Python), den der Installer unsichtbar startet |
| `konverter/katalog` | Adressen der Funktionen in der `TechnoMage.exe`, Namen und Prüfsummen der Spieldateien und der Dateien für weitere Sprachen |
| `konverter/bilder` | Hintergrundbild (mit KI erzeugt) und Menüschrift |
| `konverter/schriften` | freie Schriften, unter Linux statt Tahoma, Verdana und Impact |
| `pcrecomp` | benötigte Teile von pcrecomp |
| `Lizenzen` | Lizenzen fremder Bestandteile |
| `doku/bilder` | Bilder für diese Seite |

## Selbst bauen

### App-Hülle für Android

Beide Installer brauchen `build/android/huelle.apk`. Gebaut wird sie unter Windows mit dem
Android-SDK (`build-tools`, `platforms`, `cmake`, NDK r28c), einem JDK ab 17 und diesen
Ordnern, zusätzlich zu denen unter „Windows“ und `werkzeuge/linux/wine-include` von „Linux“:

| Pfad | Inhalt |
|---|---|
| `werkzeuge/android/download` | `SDL2-2.32.10.tar.gz`, `openal-soft-1.25.2.tar.bz2`, `ffmpeg-7.1.3.tar.xz` |
| `werkzeuge/android/arm64` | baut `bibliotheken_android.sh` daraus (einmal, in Git Bash) |

`ANDROID_SDK_ROOT` und `JAVA_HOME` zeigen auf SDK und JDK:

```powershell
python paket_android.py
```

### Windows

Nötig sind Visual Studio 2022 oder neuer (C++ für x86, CMake), Python 3.14
(64 Bit, von python.org) und dieser Ordner `werkzeuge` (nicht im Repository):

| Pfad | Inhalt |
|---|---|
| `werkzeuge/zig` | Zig 0.17.1, `x86_64-windows` |
| `werkzeuge/python-pakete` | `pip install --target werkzeuge/python-pakete capstone==5.0.9 pefile==2024.8.26 pillow==13.0.0` |
| `werkzeuge/bibliotheken/SDL2` | aus `SDL2-devel-2.32.10-VC`: `include`, `LICENSE.txt`, `lib/x86` |
| `werkzeuge/bibliotheken/openal` | aus `openal-soft-1.25.2-bin`: `include`, `COPYING`, `LICENSE-pffft`, `bin/Win32/soft_oal.dll` als `bin/soft_oal.dll` |
| `werkzeuge/bibliotheken/khronos` | `GL/glcorearb.h`, `GL/wglext.h`, `KHR/khrplatform.h` von khronos.org |

```powershell
python paket.py
```

Ergebnis ist `TechnoMage-Installer-Windows-AMD64.exe`. Konverter, Python und Zig hängen gepackt
an der Datei und werden beim Start in den Temp-Ordner entpackt. Die Sprache folgt
Windows; `--sprache de|en|fr|it|es` wählt sie fest. Die Texte auf Französisch,
Italienisch und Spanisch stehen in `src/setup/texte.h` und `konverter/texte.py`;
`python konverter/pruefe_texte.py` prüft, ob welche fehlen.

### Linux

`paket_linux.py` baut für den Prozessor, auf dem es läuft, x86_64 oder ARM64 (`aarch64`).
Gebaut wird unter Debian 13 (auch im WSL) mit `build-essential cmake ninja-build nasm
pkg-config dpkg-dev libsdl2-dev libopenal-dev`. Zu `werkzeuge/python-pakete`,
`werkzeuge/bibliotheken/khronos` und `werkzeuge/bibliotheken/openal/LICENSE-pffft` von oben kommen:

| Pfad | Inhalt |
|---|---|
| `werkzeuge/linux/download` | `zig-x86_64-linux-0.17.1.tar.xz`, `cpython-3.14.*-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz` (python-build-standalone), für ARM64 jeweils mit `aarch64` im Namen, `SDL2-2.32.10.tar.gz`, die Linux-Wheels von `pillow==13.0.0` und `capstone==5.0.9` für diesen Prozessor, `DejaVuSerifCondensed.ttf` |
| `werkzeuge/linux/wine-include` | `include/windows` von Wine 10.0 (nur Header zum Bauen) |

```sh
python3 paket_linux.py
```

Ergebnis ist `TechnoMage-Installer-Linux-AMD64.run`, unter ARM64 `TechnoMage-Installer-Linux-ARM64.run`: ein Shellskript mit angehängtem Archiv. Es
entpackt sich nach `~/.cache` und räumt beim Beenden auf. ffmpeg (nur Bink) lädt und baut
`bibliotheken_linux.sh` beim ersten Mal aus dem Debian-Quellpaket. Texte nur für Linux
stehen in `src/setup/linux/fenster.py`.

## Konverter ohne Fenster

```powershell
python konverter/konverter.py QUELLE --zweite QUELLE --ziel ORDNER
```

`QUELLE` darf auch ein Ordner mit mehreren Images sein. `--zweite` ist nur bei
beschädigten Quellen nötig, `--pruefen` prüft nur, `--android` baut dazu die
APK, `--nur-android` nur die APK.
`--sprache de|en|fr|it|es` gilt auch hier. Unter Linux geht das auch mit dem fertigen
Installer, etwa auf einem Rechner ohne Desktop (auf ARM64 die Datei mit `ARM64` im Namen):

```sh
sh TechnoMage-Installer-Linux-AMD64.run --konsole QUELLE --ziel ORDNER
```

---

# Einsatz von KI

Der Code dieses Projekts ist mit KI geschrieben: mit Claude (Anthropic) in Claude Code, unter Anleitung von EvilKnievel89, der die Ergebnisse auch testet.
Das Hintergrundbild des Hauptmenüs ist ebenfalls mit KI erzeugt, die Texte der neuen Menüs und des Installers sind
mit KI geschrieben und übersetzt. Figuren, Welten, Dialoge, Musik und Sprachausgabe stammen unverändert
aus deinem eigenen TechnoMage.

---

# Lizenz

Der eigene Code steht unter der [MIT-Lizenz](LICENSE). Fremde Bestandteile
behalten ihre Lizenzen, siehe [Lizenzen/UEBERSICHT.txt](Lizenzen/UEBERSICHT.txt).
TechnoMage selbst gehört seinen Rechteinhabern und ist nicht enthalten. Das gilt
auch für die auf den Bildern gezeigten Spielinhalte.

# Dank

pcrecomp und gunman von sp00nz; TechnoMageRecomp von GameRecomp, aus dem die
Entpacker für EXE und Installationsarchiv übertragen sind.
