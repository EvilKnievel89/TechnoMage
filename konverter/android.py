"""App fuer Android: Huelle, Spielcode fuer arm64 und Spieldaten zu einer APK zusammensetzen.

Die Huelle (programm/huelle.apk, paket_android.py) enthaelt keinen Code des Spiels.
Die fertige APK enthaelt das ganze Spiel und ist nur fuer den eigenen Gebrauch.
"""
import io
import os
import zipfile

from PIL import Image

import apk_bauen
import spielcode
import sprache
import system
from sprache import T

NAME = 'TechnoMage-Android.apk'
ABI = 'lib/arm64-v8a/'
SYMBOL = 'res/drawable/symbol.png'       # in der Huelle das Zahnrad
# aus dem fertigen Spielordner, Ordner mit allem darin
INHALT = ('gfx', 'lev', 'rul', 'sfx', 'txt', 'mov', 'mus', 'spc', 'hd', 'menue', 'data.ovl', 'resource.cmp', 'music.cfg',
          'technomage_entpackt.exe')


def schluessel():
    """Bei den Spielstaenden: Der Schluessel muss eine Neuinstallation ueberleben."""
    ordner = system.spielstaende()
    os.makedirs(ordner, exist_ok=True)
    return os.path.join(ordner, 'Android-Schluessel.json')


def dateien(ziel, lizenzen):
    aus = {}
    for wurzel, unter, namen in ((ziel, 'assets/Spiel/', INHALT), (lizenzen, 'assets/Lizenzen/', None)):
        for name in os.listdir(wurzel):
            if namen and name.lower() not in namen:
                continue
            p = os.path.join(wurzel, name)
            alle = [os.path.join(o, f) for o, _, fs in os.walk(p) for f in fs] if os.path.isdir(p) else [p]
            aus.update((unter + os.path.relpath(f, wurzel).replace(os.sep, '/'), f) for f in alle)
    return aus


def symbol(ziel):
    """Symbol des Spiels wie bei der Verknuepfung unter Windows; None: Zahnrad der Huelle bleibt."""
    try:
        with Image.open(os.path.join(ziel, 'TechnoMage.ico')) as im:
            im.size = max(im.info['sizes'])
            aus = io.BytesIO()
            im.convert('RGBA').resize((192, 192), Image.LANCZOS).save(aus, 'PNG')
            return aus.getvalue()
    except (OSError, ValueError, KeyError, SyntaxError):      # fehlt (VERZICHTBAR) oder ist beschaedigt
        return None


def bauen(zig, arbeit, quellen, huelle, ziel, lizenzen, sprachen, kerne, melde, aus=None):
    """Aus dem Spielordner ziel die APK im Ordner aus (Vorgabe: ziel).
    Rueckgabe: Hinweis fuer den Spieler oder ''. sprachen: Kuerzel -> Dateien (Bestand.sprachen)."""
    with zipfile.ZipFile(huelle) as z, open(os.path.join(arbeit, 'libmain.so'), 'wb') as f:
        f.write(z.read(ABI + 'libmain.so'))
    so = os.path.join(arbeit, 'libspielcode.so')
    spielcode.uebersetzen(zig, arbeit, quellen, 'libmain.so', so, kerne, lambda v: melde(v * .9), android=True)
    drin = dateien(ziel, lizenzen)
    drin[ABI + 'libspielcode.so'] = so
    bild = symbol(ziel)
    if bild:
        drin[SYMBOL] = bild
    fertig = os.path.join(arbeit, NAME)
    # Passt nicht alles hinein, fallen Sprachen weg, Englisch und die des Systems zuletzt
    eigene = {'en': 'Eng', 'fr': 'Fra', 'it': 'Ita', 'es': 'Spa'}.get(sprache.aktuell)
    reihe = sorted(sprachen, key=lambda s: (s == eigene, s == 'Eng'))
    ohne = []
    while True:
        try:
            apk_bauen.bauen(huelle, drin, fertig, schluessel(), lambda v: melde(.9 + v * .1))
            break
        except apk_bauen.ZuGross:
            if not reihe:
                raise
            ohne.append(reihe.pop(0))
            weg = {'assets/spiel/' + n.lower() for n in sprachen[ohne[-1]]}
            drin = {n: p for n, p in drin.items() if n.lower() not in weg}
    os.replace(fertig, os.path.join(aus or ziel, NAME))
    if not ohne:
        return ''
    from konverter import SPRACHEN
    return T('Aus Platzgr\u00fcnden fehlt in der App: %s.', 'Left out of the app for lack of space: %s.') % ', '.join(T(*SPRACHEN[s]) for s in ohne)
