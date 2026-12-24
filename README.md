# TechnoMage-Installer

Macht aus der eigenen CD oder Installation von „TechnoMage – Die Rückkehr der
Ewigkeit“ (Sunflowers, 2000) ein Spiel, das unter heutigem Windows läuft: hohe
Auflösung, Breitbild, scharfe Schrift, Gamepad, neue Menüs.

**Hier sind keine Spieldaten enthalten.** Der Installer liest die eigene
`TechnoMage.exe`, übersetzt ihren Code auf dem eigenen Rechner und kopiert die
Spieldateien in einen neuen Ordner. CD, Image oder Originalordner werden nur
gelesen.

Stand: Prototyp für Windows (64 Bit).

## Was man braucht

- TechnoMage 1.04, deutsche Vollversion von der SCREENFUN-CD 03/2004: die CD,
  ein Image davon (`.iso`, `.bin`/`.cue`, `.img`, `.mdf`) oder eine Installation.
  Andere Ausgaben werden erkannt und abgelehnt. Fassungen mit Kopierschutz
  verarbeitet der Installer nicht.
- Windows 10 oder 11, 64 Bit, und eine Grafikkarte mit OpenGL 3.3
- etwa 2 GB freien Platz am Ziel, während der Installation dazu 0,4 GB auf dem
  Laufwerk mit dem Temp-Ordner

## Benutzen

1. `TechnoMage-Installer.exe` starten. Die Datei ist nicht signiert, Windows
   kann deshalb beim ersten Start warnen.
2. Quelle wählen oder auf das Fenster ziehen. Eine eingelegte oder eingebundene
   CD findet der Installer selbst.
3. Zielordner wählen und „Installieren“ drücken. Auf dem Entwicklungsrechner
   dauert es 2 Minuten, mit nur 6 Kernen 3,5; ältere Rechner brauchen länger.

Jede Datei wird gegen eine Prüfsumme geprüft. Ist etwas beschädigt oder fehlt es
(manche Images im Umlauf haben Lesefehler), fragt der Installer nach einer
zweiten Quelle und nimmt nur die betroffenen Dateien von dort. Ein echtes
CD-Laufwerk wird erst beim Kopieren geprüft, weil doppeltes Lesen lange dauert.

Meldungen des Spiels für die Fehlersuche stehen in `Gespeicherte Spiele\TechnoMage\TechnoMage.log`
(bei jedem Start neu).

Ohne Fenster, aus diesem Ordner heraus:
`python konverter/konverter.py QUELLE --zweite QUELLE --ziel ORDNER`,
nur prüfen mit `--pruefen`.

## Aufbau

| Ordner | Inhalt |
|---|---|
| `src/host` | Hauptprogramm: Grafik, Ton, Eingabe, Menüs |
| `src/getrennt` | Schnittstelle zwischen Hauptprogramm und Spielcode |
| `src/setup` | das Installationsprogramm (Fenster und Entpacker) |
| `konverter` | der Konverter (Python), den der Installer unsichtbar startet |
| `konverter/katalog` | Adressen der Funktionen in der `TechnoMage.exe`, Namen und Prüfsummen der Spieldateien |
| `konverter/bilder` | Hintergrundbild (mit KI erzeugt) und Menüschrift |
| `pcrecomp` | benötigte Teile von [pcrecomp](https://github.com/sp00nznet/pcrecomp) |
| `Lizenzen` | Lizenzen fremder Bestandteile |

Ablauf: Prüfsummen prüfen → Dateien kopieren → Menübilder und Schriften aus den
Spieldateien erzeugen → `TechnoMage.exe` entpacken und nach C übersetzen →
`spielcode.dll` bauen. `tm_recomp.exe` ist fertig dabei und enthält keinen Code
des Spiels.

## Selbst bauen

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

Ergebnis ist `TechnoMage-Installer.exe`. Konverter, Python und Zig hängen gepackt
an der Datei und werden beim Start in den Temp-Ordner entpackt.

## Lizenz

Der eigene Code steht unter der [MIT-Lizenz](LICENSE). Fremde Bestandteile
behalten ihre Lizenzen, siehe [Lizenzen/UEBERSICHT.txt](Lizenzen/UEBERSICHT.txt).
TechnoMage selbst gehört seinen Rechteinhabern und ist nicht enthalten.

## Dank

pcrecomp und gunman von sp00nz; TechnoMageRecomp von GameRecomp, aus dem die
Entpacker für EXE und Installationsarchiv übertragen sind.
