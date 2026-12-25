"""TechnoMage-Konverter: aus der eigenen CD oder Installation ein Spiel fuer heutige PCs.

Aufruf: konverter.py QUELLE [--zweite QUELLE] [--ziel ORDNER] [--pruefen] [--kerne N] [--arbeit-behalten]
                     [--sprache de|en]

QUELLE ist der Ordner einer Installation, ein CD-Laufwerk oder ein CD-Image
(ISO, BIN, CUE, IMG, MDF). Fehlt dort etwas oder ist es beschaedigt, kommt es
aus der zweiten Quelle. Quellen werden nur gelesen; nichts wird ins Internet
geschickt.

Das Installationsprogramm (src/setup) ruft mit --maschine auf. Dann kommt je
Zeile eine Meldung, Felder durch Tabulator getrennt, Zeilenumbruch als \\n:
  Q  Beschreibung der Quelle
  M  Zahl fehlender oder beschaedigter Dateien, Zahl davon im Ordner Sfx, Namen
  G  Platzbedarf in Byte im Zielordner
  S  Nummer des Schritts
  P  Fortschritt insgesamt (0..1)
  L  Bilddatei mit dem Schriftzug des Spiels
  F  fertig
  A  Abbruch mit Erklaerung fuer den Spieler
  X  unerwarteter Fehler
"""
import argparse
import concurrent.futures as cf
import ctypes
import hashlib
import multiprocessing as mp
import os
import shutil
import subprocess
import sys
import time

HIER = os.path.dirname(os.path.abspath(__file__))
if HIER not in sys.path:                # das beiliegende Python hat einen festen Suchpfad
    sys.path.insert(0, HIER)
import quelle as q                                                  # noqa: E402
import sprache                                                      # noqa: E402
from quelle import Abbruch                                          # noqa: E402
from sprache import T                                               # noqa: E402

WURZEL = os.path.dirname(HIER)
MARKE = '.tm_konverter_spiel'           # Inhalt: "neu" waehrend der ersten Installation, sonst "fertig"

# TechnoMage 1.04, deutsche Vollversion der SCREENFUN 03/2004 (UPX, ohne Kopierschutz)
EXE = 'TechnoMage.exe'
ENTPACKT = 'a1201ab89542093b3ca312840fc44c216d62cdb6146e3ca3b29925ceac68ba1a'

# Kopiert wird nur, was das Spiel braucht
ORDNER = ('Gfx', 'Lev', 'Rul', 'Sfx', 'Txt', 'Mov', 'Mus', 'Spc')
EINSTELLUNG = 'TECHMAGE.CFG'            # gibt es nur, wenn der Spieler sie angelegt hat
VERZICHTBAR = ('music.cfg', 'technomage.ico', 'handbuch.pdf', 'steuerung.pdf', 'readme.rtf')
EIGENES = ('TechnoMage_entpackt.exe', 'tm_recomp.exe', 'spielcode.dll', 'SDL2.dll', 'OpenAL32.dll',
           'hd', 'menue', 'Lizenzen', '_arbeit')
ARBEITSPLATZ = 900 * 1000 * 1000        # Zwischendateien und erzeugte Bilder (gemessen 0,8 GB)

# Deutsch, Englisch, Sekunden auf dem Entwicklungsrechner
SCHRITTE = (('Spieldateien kopieren', 'Copying game files', 5),
            ('Men\u00fcbilder und Schriften erzeugen', 'Creating menu images and fonts', 10),
            ('Spielcode \u00fcbersetzen', 'Translating the game code', 40),
            ('Programm bauen (dauert am l\u00e4ngsten)', 'Building the program (takes longest)', 65),
            ('Spiel zusammenstellen', 'Assembling the game', 1))


def finde(ordner, name):
    """Eintrag ohne Ruecksicht auf Gross- und Kleinschreibung."""
    try:
        return next((os.path.join(ordner, f) for f in os.listdir(ordner) if f.lower() == name.lower()), None)
    except OSError:
        return None


# ------------------------------------------------------------ Ausgabe

class Anzeige:
    """Fuer das Eingabefenster."""

    def __init__(self):
        self.nr, self.start = 0, time.time()

    def melde(self, art, *felder):
        if art in 'QM':
            print(' '.join(str(f) for f in felder[:1 if art == 'Q' else None]))

    def schritt(self):
        self.nr += 1
        self.alt, self.t = -1, time.time()
        self.zeige(0)

    def zeige(self, anteil):
        p = int(anteil * 100)
        if p != self.alt:
            self.alt = p
            print('\r[%d/%d] %-44s %3d %%' % (self.nr, len(SCHRITTE), T(*SCHRITTE[self.nr - 1][:2]), p), end='', flush=True)

    def fertig(self):
        print('\r[%d/%d] %-44s %s (%.0f s)' % (self.nr, len(SCHRITTE), T(*SCHRITTE[self.nr - 1][:2]),
                                              T('fertig', 'done'), time.time() - self.t), flush=True)


class Maschine(Anzeige):
    """Fuer das Installationsprogramm."""

    def __init__(self):
        super().__init__()
        self.aus = sys.stdout

    def melde(self, art, *felder):
        self.aus.write('\t'.join([art] + [str(f).replace('\t', ' ').replace('\n', '\\n') for f in felder]) + '\n')
        self.aus.flush()

    def schritt(self):
        self.nr += 1
        self.alt = -1
        self.melde('S', self.nr)

    def zeige(self, anteil):
        zeiten = [s for _, _, s in SCHRITTE]
        p = (sum(zeiten[:self.nr - 1]) + zeiten[self.nr - 1] * min(1, max(0, anteil))) / sum(zeiten)
        if p - self.alt >= 0.002:
            self.alt = p
            self.melde('P', '%.4f' % p)

    def fertig(self):
        self.zeige(1)


# ------------------------------------------------------------ Quellen

class Bestand:
    """Woher jede Datei kommt. Quellen in der Reihenfolge, in der sie genannt wurden."""

    def __init__(self, pfade):
        self.quellen = [q.Quelle(p) for p in pfade]
        self.soll = q.katalog()
        self.gut = {}                   # Name -> Quelle, deren Inhalt geprueft ist
        erste = self.quellen[0]
        if EXE.lower() not in erste.namen:
            raise Abbruch(T('Auf dieser CD ist TechnoMage nicht zu finden.', 'TechnoMage was not found on this CD.'))

    def lies(self, name):
        """Inhalt aus der ersten Quelle, die ihn unbeschaedigt hat; sonst None."""
        klein, (groesse, summe) = name.lower(), self.soll[name]
        ersatz = None
        for k in ([self.gut[name]] if name in self.gut else self.quellen):
            if klein not in k.namen:
                continue
            if k.namen[klein] != groesse and k.art != 'ordner':
                continue
            try:
                d = k.fs.lies(klein)
            except q.Defekt:
                continue
            if q.summe(d) == summe:
                self.gut[name] = k
                return d
            if k.art == 'ordner' and name != EXE and ersatz is None:
                ersatz = d              # in der Installation geaendert: so uebernehmen
        return ersatz

    def programm(self):
        """Falsche Ausgabe gleich melden, vor allem anderen."""
        if self.lies(EXE) is None:
            raise Abbruch(T(
                'Diese Ausgabe von TechnoMage wird nicht unterst\u00fctzt.\n'
                'Gebraucht wird Version 1.04 der Vollversion von der SCREENFUN-CD 03/2004. '
                'Verkaufsversionen mit Kopierschutz verarbeitet der Installer nicht.',
                'This edition of TechnoMage is not supported.\n'
                'You need version 1.04, the German full version from the SCREENFUN CD 03/2004. '
                'The installer does not process retail versions with copy protection.'))

    def fehlend(self, melde=lambda v: None, lesen=True):
        """Dateien, die in keiner Quelle brauchbar sind."""
        fehlt, fertig, gesamt = [], 0, sum(g for g, _ in self.soll.values())

        def eine(name):
            if not lesen:
                return any(name.lower() in k.namen for k in self.quellen)
            return self.lies(name) is not None
        with cf.ThreadPoolExecutor(4) as pool:
            for name, da in zip(self.soll, pool.map(eine, self.soll)):
                if not da and name.lower() not in VERZICHTBAR:
                    fehlt.append(name)
                fertig += self.soll[name][0]
                melde(fertig / gesamt)
        return fehlt

    def weitere(self):
        """Dateien einer Installation, die nicht von der CD stammen (z. B. eine andere Sprache).
        Nur aus der ersten Quelle: die zweite fuellt Luecken."""
        k = self.quellen[0]
        if k.art != 'ordner':
            return
        bekannt = {n.lower() for n in self.soll}
        for n in k.namen:
            if n not in bekannt and (n == EINSTELLUNG.lower() or n.split('/')[0] in [o.lower() for o in ORDNER]):
                yield os.path.relpath(k.fs.d[n][0], k.fs.wurzel).replace('\\', '/'), k, n


def maengel(fehlt):
    return 'M', len(fehlt), sum(n.lower().startswith('sfx/') for n in fehlt), ', '.join(fehlt)


def mangel(fehlt):
    n = len(fehlt)
    namen = ', '.join(fehlt[:6]) + (' \u2026' if n > 6 else '')
    if sprache.englisch:
        return ('%s missing or damaged: %s\n'
                'Please provide a second source that has %s intact: an installation, the CD or another image.' % (
                    'One file is' if n == 1 else '%d files are' % n, namen, 'it' if n == 1 else 'them'))
    return ('%s oder besch\u00e4digt: %s\n'
            'Bitte eine zweite Quelle angeben, in der %s heil %s: eine Installation, die CD oder ein anderes Image.' % (
                'Eine Datei fehlt' if n == 1 else '%d Dateien fehlen' % n, namen,
                'sie', 'ist' if n == 1 else 'sind'))


def laufwerk_optisch(pfad):
    d = os.path.splitdrive(os.path.abspath(pfad))[0]
    return bool(d) and ctypes.windll.kernel32.GetDriveTypeW(d + '\\') == 5


def pruefen(a, z):
    b = Bestand(a.quellen)
    b.programm()
    z.melde('Q', b.quellen[0].text())
    # Von einer echten CD dauert das Lesen Minuten: dort erst beim Kopieren pruefen
    lesen = not any(laufwerk_optisch(k.pfad) for k in b.quellen)
    fehlt = b.fehlend((lambda v: z.melde('P', '%.3f' % v)) if a.maschine else (lambda v: None), lesen)
    if fehlt:
        z.melde(*maengel(fehlt))
    z.melde('G', sum(g for g, _ in b.soll.values()) + ARBEITSPLATZ)
    z.melde('F')


# ------------------------------------------------------------ Schritte

def zielordner(ziel, quellen):
    a = os.path.normcase(os.path.realpath(ziel))
    for k in quellen:
        b = os.path.normcase(os.path.realpath(k.pfad if os.path.isdir(k.pfad) else os.path.dirname(k.pfad)))
        if a == b or b.startswith(a + os.sep) or (k.art == 'ordner' and a.startswith(b + os.sep)):
            raise Abbruch(T('Das Ziel muss ein anderer Ordner als die Quelle sein.', 'The destination must be a different folder from the source.'))
    marke = os.path.join(ziel, MARKE)
    if os.path.isdir(ziel) and os.listdir(ziel) and not os.path.exists(marke):
        raise Abbruch(T('Der Zielordner enth\u00e4lt schon andere Dateien:\n%s\nBitte einen leeren Ordner w\u00e4hlen.',
                        'The destination folder already contains other files:\n%s\nPlease choose an empty folder.') % ziel)
    try:
        os.makedirs(ziel, exist_ok=True)
        if not os.path.exists(marke):
            with open(marke, 'w') as f:
                f.write('neu')
        with open(os.path.join(ziel, '_test'), 'w'):
            pass
        os.remove(os.path.join(ziel, '_test'))
    except OSError:
        raise Abbruch(T('In diesen Ordner darf nicht geschrieben werden:\n%s\nBitte einen anderen w\u00e4hlen.',
                        'This folder cannot be written to:\n%s\nPlease choose another one.') % ziel)


def aufraeumen(ziel):
    """Nach einem Abbruch: Zwischendateien weg, bei einer neuen Installation alles, was sie angelegt hat."""
    marke = os.path.join(ziel, MARKE)
    if not os.path.exists(marke):
        return
    shutil.rmtree(os.path.join(ziel, '_arbeit'), ignore_errors=True)
    with open(marke) as f:
        if f.read() != 'neu':
            return
    for name in {n.split('/')[0] for n in q.katalog()} | set(EIGENES) | {EINSTELLUNG}:
        p = os.path.join(ziel, name)
        if os.path.isdir(p):
            shutil.rmtree(p, ignore_errors=True)
        elif os.path.exists(p):
            os.remove(p)
    os.remove(marke)
    try:
        os.rmdir(ziel)
    except OSError:
        pass                            # noch etwas Fremdes darin


def kopieren(b, ziel, z):
    weitere = list(b.weitere())
    gesamt = sum(g for g, _ in b.soll.values()) + sum(k.namen[n] for _, k, n in weitere)
    frei = shutil.disk_usage(ziel).free
    noetig = ARBEITSPLATZ + max(0, gesamt - sum(os.path.getsize(os.path.join(ziel, n)) for n in b.soll
                                                if os.path.exists(os.path.join(ziel, n))))
    if frei < noetig:
        raise Abbruch(T('Zu wenig Platz: %.1f GB frei, etwa %.1f GB n\u00f6tig.',
                        'Not enough space: %.1f GB free, about %.1f GB needed.') % (frei / 1e9, noetig / 1e9))
    fertig, fehlt = 0, []

    def ablegen(name, d):
        p = os.path.join(ziel, name)
        try:
            with open(p, 'rb') as f:
                if f.read() == d:
                    return
        except OSError:
            pass
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'wb') as f:
            f.write(d)

    def eine(name):
        if name == EXE:
            return True                 # gebraucht wird nur ihr entpackter Inhalt
        try:                            # schon da, etwa vom letzten Versuch
            with open(os.path.join(ziel, name), 'rb') as f:
                if q.summe(f.read()) == b.soll[name][1]:
                    return True
        except OSError:
            pass
        d = b.lies(name)
        if d is not None:
            ablegen(name, d)
        return d is not None
    # von der CD der Reihe nach, sonst springt der Lesekopf
    with cf.ThreadPoolExecutor(1 if any(laufwerk_optisch(k.pfad) for k in b.quellen) else 4) as pool:
        for name, da in zip(b.soll, pool.map(eine, b.soll)):
            if not da and name.lower() not in VERZICHTBAR:
                fehlt.append(name)
            fertig += b.soll[name][0]
            z.zeige(fertig / gesamt)
    if fehlt:
        z.melde(*maengel(fehlt))
        raise Abbruch(mangel(fehlt))
    for name, k, n in weitere:
        ablegen(name, k.fs.lies(n))
        fertig += k.namen[n]
        z.zeige(fertig / gesamt)


def bilder(ziel, arbeit, z):
    """Menuebilder, scharfe Schriften und Knopfbilder aus den kopierten Dateien."""
    teile = os.path.join(arbeit, 'menue')
    shutil.copytree(os.path.join(HIER, 'bilder'), teile, dirs_exist_ok=True)
    gfx = os.path.join(ziel, 'Gfx')
    tpl = finde(finde(gfx, 'Hi') or gfx, 'TM_SM.TPL')
    if not tpl:
        raise Abbruch(T('Im Spielordner fehlt Gfx\\Hi\\TM_SM.TPL.', 'Gfx\\Hi\\TM_SM.TPL is missing from the game folder.'))
    import logo
    logo.logo(tpl).save(os.path.join(teile, 'logo.png'))
    z.melde('L', os.path.join(teile, 'logo.png'))

    def lauf(skript, *args):
        r = subprocess.run([sys.executable, os.path.join(HIER, 'scripts', skript), ziel, *args],
                           capture_output=True, text=True, encoding='utf-8', errors='replace',
                           env=dict(os.environ, PYTHONIOENCODING='utf-8'))
        if r.returncode:
            raise RuntimeError('%s: %s' % (skript, (r.stderr or r.stdout).strip()[-1500:]))
    with cf.ThreadPoolExecutor(3) as pool:
        for l in [pool.submit(lauf, 'make_menu.py', '--quelle', teile), pool.submit(lauf, 'make_hd_fonts.py'),
                  pool.submit(lauf, 'make_knoepfe.py')]:
            l.result()


def kerne_vorgabe():
    """Alle bis auf einen; je Kern 300 MB Speicher, dazu 1,6 GB fuer den Konverter (gemessen)."""
    class Speicher(ctypes.Structure):
        _fields_ = [('laenge', ctypes.c_ulong), ('last', ctypes.c_ulong)] + \
                   [(n, ctypes.c_ulonglong) for n in ('ges', 'frei', 'a', 'b', 'c', 'd', 'e')]
    s = Speicher(laenge=ctypes.sizeof(Speicher))
    ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(s))
    return max(1, min((os.cpu_count() or 2) - 1, int((s.frei - 1.6e9) // 300e6)))


def umwandeln(a, z):
    b = Bestand(a.quellen)
    b.programm()
    ziel = os.path.abspath(a.ziel)
    zielordner(ziel, b.quellen)
    if not a.maschine:
        print(T('Quelle: %s\nZiel:   %s\n', 'Source: %s\nTarget: %s\n') % ('\n        '.join(k.pfad for k in b.quellen), ziel))
    arbeit = os.path.join(ziel, '_arbeit')
    shutil.rmtree(arbeit, ignore_errors=True)
    os.makedirs(arbeit)
    kerne = a.kerne or kerne_vorgabe()
    log = open(os.path.join(arbeit, 'protokoll.txt'), 'w', encoding='utf-8')
    try:
        z.schritt()
        kopieren(b, ziel, z)
        z.fertig()

        z.schritt()
        bilder(ziel, arbeit, z)
        z.fertig()

        z.schritt()
        import contextlib
        import spielcode
        import upx
        image = upx.entpacken(b.lies(EXE))
        if hashlib.sha256(image).hexdigest() != ENTPACKT:
            raise RuntimeError(T('Die entpackte TechnoMage.exe hat eine falsche Pr\u00fcfsumme.',
                                 'The unpacked TechnoMage.exe has a wrong checksum.'))
        entpackt = os.path.join(ziel, 'TechnoMage_entpackt.exe')
        with open(entpackt, 'wb') as f:
            f.write(image)
        echt = sys.stdout

        def melde(v):
            with contextlib.redirect_stdout(echt):
                z.zeige(v)
        with contextlib.redirect_stdout(log):
            dateien = spielcode.erzeugen(entpackt, arbeit, kerne, melde)
        z.fertig()

        z.schritt()
        prog = os.path.join(HIER, 'programm')
        dll = os.path.join(arbeit, 'spielcode.dll')
        spielcode.uebersetzen(os.path.join(HIER, 'zig', 'zig.exe'), arbeit, dateien,
                              os.path.join(prog, 'tm_recomp.lib'), dll, kerne, z.zeige)
        z.fertig()

        z.schritt()
        for p in (dll, *(os.path.join(prog, f) for f in ('tm_recomp.exe', 'SDL2.dll', 'OpenAL32.dll'))):
            shutil.copy2(p, ziel)
        shutil.copytree(os.path.join(WURZEL, 'Lizenzen'), os.path.join(ziel, 'Lizenzen'), dirs_exist_ok=True)
        z.fertig()
    finally:
        log.close()
    if not a.arbeit_behalten:
        shutil.rmtree(arbeit, ignore_errors=True)
    with open(os.path.join(ziel, MARKE), 'w') as f:
        f.write('fertig')
    z.melde('F')
    if not a.maschine:
        print(T('\nFertig nach %.1f Minuten. Zum Spielen starten:\n  %s',
                '\nDone after %.1f minutes. To play, start:\n  %s') % (
            (time.time() - z.start) / 60, os.path.join(ziel, 'tm_recomp.exe')))


def main():
    ap = argparse.ArgumentParser(prog='konverter.py')
    ap.add_argument('quelle', nargs='?', help=T('Spielordner, CD-Laufwerk oder CD-Image', 'game folder, CD drive or CD image'))
    ap.add_argument('--zweite', help=T('weitere Quelle fuer fehlende oder beschaedigte Dateien', 'another source for missing or damaged files'))
    ap.add_argument('--ziel', default=os.path.join(os.path.dirname(WURZEL), 'TechnoMage-Spiel'), help=T('Vorgabe: %(default)s', 'default: %(default)s'))
    ap.add_argument('--pruefen', action='store_true', help=T('nur nachsehen, ob die Quelle vollstaendig ist', 'only check whether the source is complete'))
    ap.add_argument('--kerne', type=int, help=T('gleichzeitige Aufgaben (Vorgabe: nach Prozessor und Speicher)', 'parallel tasks (default: by processor and memory)'))
    ap.add_argument('--arbeit-behalten', action='store_true', help=T('Zwischendateien nicht loeschen', 'keep intermediate files'))
    ap.add_argument('--sprache', choices=('de', 'en'), help=T('Vorgabe: wie Windows', 'default: same as Windows'))
    ap.add_argument('--maschine', action='store_true', help=argparse.SUPPRESS)
    ap.add_argument('--aufraeumen', action='store_true', help=argparse.SUPPRESS)
    a = ap.parse_args()
    if a.sprache:
        sprache.waehle(a.sprache)
    if a.maschine:
        sys.stdout.reconfigure(encoding='utf-8', newline='\n')
    if a.aufraeumen:
        aufraeumen(os.path.abspath(a.ziel))
        return 0
    if not a.quelle:
        ap.error(T('Es fehlt die Quelle: Spielordner, CD-Laufwerk oder CD-Image', 'The source is missing: game folder, CD drive or CD image'))
    a.quellen = [p for p in (a.quelle, a.zweite) if p]
    z = Maschine() if a.maschine else Anzeige()
    try:
        (pruefen if a.pruefen else umwandeln)(a, z)
        return 0
    except Abbruch as e:
        z.melde('A', e) if a.maschine else print('\n' + str(e))
    except KeyboardInterrupt:
        print(T('\nAbgebrochen.', '\nCancelled.'))
    except Exception as e:                                          # noqa: BLE001
        z.melde('X', '%s: %s' % (type(e).__name__, e)) if a.maschine else print(T('\n\nDas hat nicht geklappt: %s', '\n\nThat did not work: %s') % e)
    return 1


if __name__ == '__main__':
    mp.freeze_support()
    sys.exit(main())
