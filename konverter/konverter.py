"""TechnoMage-Konverter: aus der eigenen CD oder Installation ein Spiel fuer heutige PCs.

Aufruf: konverter.py QUELLE [--zweite QUELLE] [--ziel ORDNER] [--pruefen] [--android | --nur-android]
                     [--kerne N] [--arbeit-behalten] [--sprache de|en|fr|it|es]

QUELLE ist der Ordner einer Installation, ein CD-Laufwerk oder ein CD-Image
(ISO, BIN, CUE, IMG, MDF), oder ein Ordner mit mehreren Images. Fehlt dort etwas
oder ist es beschaedigt, kommt es aus den anderen Images oder der zweiten Quelle,
ebenso weitere Sprachen (katalog/sprachen.json). Quellen werden nur gelesen; nichts wird ins Internet
geschickt.

Das Installationsprogramm (src/setup) ruft mit --maschine auf. Dann kommt je
Zeile eine Meldung, Felder durch Tabulator getrennt, Zeilenumbruch als \\n:
  Q  Beschreibung der Quelle
  Z  was aus anderen Images dazukommt (Satz fuer den Spieler)
  M  Zahl fehlender oder beschaedigter Dateien, Zahl davon im Ordner Sfx, Namen
  G  Platzbedarf in Byte im Zielordner, zusaetzlich fuer die App (--android)
  S  Nummer des Schritts
  P  Fortschritt insgesamt (0..1)
  L  Bilddatei mit dem Schriftzug des Spiels
  H  Android: Hinweis, was an der App fehlt (leer: alles darin)
  W  Android: Die App liess sich nicht bauen, Grund. Das Spiel fuer den PC ist fertig.
  F  fertig
  A  Abbruch mit Erklaerung fuer den Spieler
  X  unerwarteter Fehler
"""
import argparse
import concurrent.futures as cf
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
import system                                                       # noqa: E402
from quelle import Abbruch                                          # noqa: E402
from sprache import T                                               # noqa: E402

WURZEL = os.path.dirname(HIER)
MARKE = '.tm_konverter_spiel'           # Inhalt: "neu" waehrend der ersten Installation, sonst "fertig"

# TechnoMage 1.04, deutsche Vollversion der SCREENFUN 03/2004 (UPX, ohne Kopierschutz)
EXE = 'TechnoMage.exe'
ENTPACKT = 'a1201ab89542093b3ca312840fc44c216d62cdb6146e3ca3b29925ceac68ba1a'

# Kopiert wird nur, was das Spiel braucht
SPRACHEN = {'Eng': ('Englisch', 'English'), 'Fra': ('Franz\u00f6sisch', 'French'),         # wie in katalog/sprachen.json
            'Ita': ('Italienisch', 'Italian'), 'Spa': ('Spanisch', 'Spanish')}
ORDNER = ('Gfx', 'Lev', 'Rul', 'Sfx', 'Txt', 'Mov', 'Mus', 'Spc')
EINSTELLUNG = 'TECHMAGE.CFG'            # gibt es nur, wenn der Spieler sie angelegt hat
VERZICHTBAR = ('music.cfg', 'technomage.ico', 'handbuch.pdf', 'steuerung.pdf', 'readme.rtf')
BEILAGEN = ('SDL2.dll', 'OpenAL32.dll') if system.WINDOWS else ('lib', 'TechnoMage.png')
APK = 'TechnoMage-Android.apk'          # gehoert dem Spieler: bleibt beim Aufraeumen liegen
EIGENES = ('TechnoMage_entpackt.exe', system.PROGRAMM, system.SPIELCODE, *BEILAGEN, 'hd', 'menue', 'Lizenzen', '_arbeit')
ARBEITSPLATZ = 900 * 1000 * 1000        # Zwischendateien und erzeugte Bilder (gemessen 0,8 GB)

# Deutsch, Englisch, Sekunden auf dem Entwicklungsrechner
SCHRITTE = (('Spieldateien kopieren', 'Copying game files', 5),
            ('Men\u00fcbilder und Schriften erzeugen', 'Creating menu images and fonts', 10),
            ('Spielcode \u00fcbersetzen', 'Translating the game code', 40),
            ('Programm bauen (dauert am l\u00e4ngsten)', 'Building the program (takes longest)', 65),
            ('Spiel zusammenstellen', 'Assembling the game', 1),
            ('App f\u00fcr Android bauen', 'Building the Android app', 75))        # nur mit --android
NUR_APP = SCHRITTE[:3] + SCHRITTE[-1:]                                  # --nur-android


def finde(ordner, name):
    """Eintrag ohne Ruecksicht auf Gross- und Kleinschreibung."""
    try:
        return next((os.path.join(ordner, f) for f in os.listdir(ordner) if f.lower() == name.lower()), None)
    except OSError:
        return None


# ------------------------------------------------------------ Ausgabe

class Anzeige:
    """Fuer das Eingabefenster."""

    def __init__(self, schritte):
        self.nr, self.start = 0, time.time()
        self.schritte = schritte

    def melde(self, art, *felder):
        if art in 'QZMHW':
            print(' '.join(str(f) for f in felder))

    def schritt(self):
        self.nr += 1
        self.alt, self.t = -1, time.time()
        self.zeige(0)

    def zeige(self, anteil):
        p = int(anteil * 100)
        if p != self.alt:
            self.alt = p
            print('\r[%d/%d] %-44s %3d %%' % (self.nr, len(self.schritte), T(*self.schritte[self.nr - 1][:2]), p), end='', flush=True)

    def fertig(self):
        print('\r[%d/%d] %-44s %s (%.0f s)' % (self.nr, len(self.schritte), T(*self.schritte[self.nr - 1][:2]),
                                              T('fertig', 'done'), time.time() - self.t), flush=True)


class Maschine(Anzeige):
    """Fuer das Installationsprogramm."""

    def __init__(self, schritte):
        super().__init__(schritte)
        self.aus = sys.stdout

    def melde(self, art, *felder):
        self.aus.write('\t'.join([art] + [str(f).replace('\t', ' ').replace('\n', '\\n') for f in felder]) + '\n')
        self.aus.flush()

    def schritt(self):
        self.nr += 1
        self.alt = -1
        self.melde('S', self.nr)

    def zeige(self, anteil):
        zeiten = [s for _, _, s in self.schritte]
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
        self.quellen = [k for p in pfade for k in q.oeffnen(p)]
        self.soll = q.katalog()
        self.gut = {}                   # Name -> Quelle, deren Inhalt geprueft ist
        if not any(EXE.lower() in k.namen for k in self.quellen):
            raise Abbruch(T('Auf dieser CD ist TechnoMage nicht zu finden.', 'TechnoMage was not found on this CD.'))
        # Weitere Sprachen, von denen alle Dateien da zu sein scheinen
        sprachen = q.sprachen()
        self.katalog = {**self.soll, **{n: v for d in sprachen.values() for n, v in d.items()}}
        self.bekannt = {s for _, s in self.katalog.values() if s}
        self.sprachen = {}
        for s, d in sprachen.items():
            da = {n: next(self.orte(n), None) for n in d}
            if all(da.values()):        # Groesse, wo der Katalog keine nennt: wie gefunden
                self.sprachen[s] = {n: (g or da[n][0].namen[da[n][1]], h) for n, (g, h) in d.items()}

    def orte(self, name):
        """(Quelle, Name dort) fuer alle Stellen, an denen die Datei liegen kann."""
        klein = name.lower()
        groesse, summe = self.katalog[name]
        for k in ([self.gut[name]] if name in self.gut else self.quellen):
            if klein in k.namen and (k.namen[klein] == groesse or k.art == 'ordner' or not summe):
                yield k, klein
            # Auf einer CD liegen Sprachausgabe und Bilder ihrer eigenen Sprache direkt in Spc und Gfx/Hi
            *ordner, kuerzel, datei = klein.split('/') if '/' in klein else ('', '', klein)
            dort = '/'.join([*ordner, datei])
            if ordner in (['spc'], ['gfx', 'hi']) and dort in k.namen and (
                    k.namen[dort] == groesse if summe else 'txt/%s/globals.dlg' % kuerzel in k.namen):
                yield k, dort

    def lies(self, name):
        """Inhalt aus der ersten Quelle, die ihn unbeschaedigt hat; sonst None."""
        summe, ersatz = self.katalog[name][1], None
        for k, dort in self.orte(name):
            try:
                d = k.fs.lies(dort)
            except q.Defekt:
                continue
            ist = q.summe(d)            # ohne Pruefsumme: Aufbau richtig und nicht aus einer anderen Ausgabe
            if ist == summe if summe else q.brauchbar(name, d) and ist not in self.bekannt:
                self.gut[name] = k
                return d
            if summe and k.art == 'ordner' and name != EXE and dort == name.lower() and ersatz is None:
                ersatz = d              # in der Installation geaendert: so uebernehmen
        return ersatz

    def alle(self):
        """Katalog des Spiels und der gefundenen Sprachen."""
        return {**self.soll, **{n: v for d in self.sprachen.values() for n, v in d.items()}}

    def programm(self):
        """Falsche Ausgabe gleich melden, vor allem anderen. Danach steht die Quelle mit der
        passenden TechnoMage.exe vorn; an der Groesse scheiden die anderen aus, ohne dass die EXE gelesen wird."""
        if self.lies(EXE) is None:
            raise Abbruch(T(
                'Diese Ausgabe von TechnoMage wird nicht unterst\u00fctzt.\n'
                'Gebraucht wird Version 1.04 der Vollversion von der SCREENFUN-CD 03/2004. '
                'Verkaufsversionen liefern nur Ersatz f\u00fcr besch\u00e4digte Dateien und weitere Sprachen.',
                'This edition of TechnoMage is not supported.\n'
                'You need version 1.04, the German full version from the SCREENFUN CD 03/2004. '
                'Retail versions only provide replacements for damaged files and further languages.'))
        if EXE in self.gut:
            erste = self.gut[EXE]
            self.quellen = [erste] + [k for k in self.quellen if k is not erste]

    def fehlend(self, melde=lambda v: None, lesen=True):
        """Dateien, die in keiner Quelle brauchbar sind. Sprachen mit Luecken fallen weg."""
        alle = self.alle()
        fehlt, fertig, gesamt = [], 0, sum(g for g, _ in alle.values())

        def eine(name):
            if not lesen:
                return any(True for _ in self.orte(name))
            return self.lies(name) is not None
        with cf.ThreadPoolExecutor(4) as pool:
            for name, da in zip(alle, pool.map(eine, alle)):
                if not da and name.lower() not in VERZICHTBAR:
                    fehlt.append(name)
                fertig += alle[name][0]
                melde(fertig / gesamt)
        self.sprachen = {s: d for s, d in self.sprachen.items() if not set(d) & set(fehlt)}
        return [n for n in fehlt if n in self.soll]

    def zusatz(self, ersatz):
        """Satz fuer den Spieler: was ausser der ersten Quelle beitraegt."""
        aus = []
        n = sum(k is not self.quellen[0] for name, k in self.gut.items() if name in self.soll) if ersatz else 0
        if n:
            aus.append(T('Eine besch\u00e4digte Datei wird aus einem anderen Image ersetzt.',
                         'One damaged file is replaced from another image.') if n == 1 else
                       T('%d besch\u00e4digte Dateien werden aus den anderen Images ersetzt.',
                         '%d damaged files are replaced from the other images.') % n)
        namen = [T(*SPRACHEN[s]) for s in self.sprachen]
        if namen:
            und = T(' und ', ' and ')
            if sprache.aktuell == 'es' and namen[-1].startswith('i'):
                und = ' e '             # y wird vor i zu e
            liste = ', '.join(namen[:-1]) + und + namen[-1] if len(namen) > 1 else namen[0]
            aus.append(T('Auch auf %s spielbar.', 'Also playable in %s.') % liste)
        return ' '.join(aus)

    def weitere(self):
        """Dateien einer Installation, die nicht von der CD stammen (z. B. eine andere Sprache).
        Nur aus der ersten Quelle: die zweite fuellt Luecken."""
        k = self.quellen[0]
        if k.art != 'ordner':
            return
        bekannt = {n.lower() for n in self.alle()}
        for n in k.namen:
            if n not in bekannt and (n == EINSTELLUNG.lower() or n.split('/')[0] in [o.lower() for o in ORDNER]):
                yield os.path.relpath(k.fs.d[n][0], k.fs.wurzel).replace('\\', '/'), k, n


def maengel(fehlt):
    return 'M', len(fehlt), sum(n.lower().startswith('sfx/') for n in fehlt), ', '.join(fehlt)


def mangel(fehlt):
    n = len(fehlt)
    namen = ', '.join(fehlt[:6]) + (' \u2026' if n > 6 else '')
    if n == 1:
        return T('Eine Datei fehlt oder ist besch\u00e4digt: %s\n'
                 'Bitte eine zweite Quelle angeben, in der sie heil ist: eine Installation, die CD oder ein anderes Image.',
                 'One file is missing or damaged: %s\n'
                 'Please provide a second source that has it intact: an installation, the CD or another image.') % namen
    return T('%d Dateien fehlen oder sind besch\u00e4digt: %s\n'
             'Bitte eine zweite Quelle angeben, in der sie heil sind: eine Installation, die CD oder ein anderes Image.',
             '%d files are missing or damaged: %s\n'
             'Please provide a second source that has them intact: an installation, the CD or another image.') % (n, namen)


def android_platz(gesamt):
    """APK (gemessen 0,69 der Spieldaten) und Zwischendateien"""
    return gesamt * 8 // 10 + 300 * 1000 * 1000


def pruefen(a, z):
    b = Bestand(a.quellen)
    b.programm()
    z.melde('Q', b.quellen[0].text())
    # Von einer echten CD dauert das Lesen Minuten: dort erst beim Kopieren pruefen
    lesen = not any(system.optisch(k.pfad) for k in b.quellen)
    fehlt = b.fehlend((lambda v: z.melde('P', '%.3f' % v)) if a.maschine else (lambda v: None), lesen)
    if fehlt:
        z.melde(*maengel(fehlt))
    zusatz = b.zusatz(len(a.quellen) == 1)
    if zusatz and not fehlt:
        z.melde('Z', zusatz)
    gesamt = sum(g for g, _ in b.alle().values())
    z.melde('G', gesamt + ARBEITSPLATZ, android_platz(gesamt))
    z.melde('F')


# ------------------------------------------------------------ Schritte

def zielordner(ziel, quellen):
    a = os.path.normcase(os.path.realpath(ziel))
    for k in quellen:
        b = os.path.normcase(os.path.realpath(k.pfad if os.path.isdir(k.pfad) else os.path.dirname(k.pfad)))
        if a == b or b.startswith(a + os.sep) or (k.art == 'ordner' and a.startswith(b + os.sep)):
            raise Abbruch(T('Das Ziel muss ein anderer Ordner als die Quelle sein.', 'The destination must be a different folder from the source.'))
    marke = os.path.join(ziel, MARKE)
    if os.path.isdir(ziel) and set(os.listdir(ziel)) - {APK} and not os.path.exists(marke):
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
    if os.path.exists(os.path.join(ziel, '_arbeit')):
        return                          # noch etwas gesperrt: Der Ordner bleibt als unserer erkennbar
    os.remove(marke)
    try:
        os.rmdir(ziel)
    except OSError:
        pass                            # noch etwas Fremdes darin


def kopieren(b, ziel, z, android):
    weitere = list(b.weitere())
    gesamt = sum(g for g, _ in b.alle().values()) + sum(k.namen[n] for _, k, n in weitere)
    frei = shutil.disk_usage(ziel).free
    noetig = ARBEITSPLATZ + (android_platz(gesamt) if android else 0) + max(0, gesamt - sum(os.path.getsize(os.path.join(ziel, n)) for n in b.alle()
                                                if os.path.exists(os.path.join(ziel, n))))
    if frei < noetig:
        raise Abbruch(T('Zu wenig Platz: %.1f GB frei, etwa %.1f GB n\u00f6tig.',
                        'Not enough space: %.1f GB free, about %.1f GB needed.') % (frei / 1e9, noetig / 1e9))
    fertig, fehlt = 0, []

    def ablegen(name, d):
        p = system.ort(ziel, name)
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
            with open(system.ort(ziel, name), 'rb') as f:
                if q.summe(f.read()) == b.soll[name][1]:
                    return True
        except OSError:
            pass
        d = b.lies(name)
        if d is not None:
            ablegen(name, d)
        return d is not None
    # von der CD der Reihe nach, sonst springt der Lesekopf
    with cf.ThreadPoolExecutor(1 if any(system.optisch(k.pfad) for k in b.quellen) else 4) as pool:
        for name, da in zip(b.soll, pool.map(eine, b.soll)):
            if not da and name.lower() not in VERZICHTBAR:
                fehlt.append(name)
            fertig += b.soll[name][0]
            z.zeige(fertig / gesamt)
    if fehlt:
        z.melde(*maengel(fehlt))
        raise Abbruch(mangel(fehlt))
    for d in b.sprachen.values():       # nur vollstaendig, sonst fehlten im Spiel einzelne Texte
        inhalt = {n: b.lies(n) for n in d}
        if all(v is not None for v in inhalt.values()):
            for n, v in inhalt.items():
                ablegen(n, v)
        fertig += sum(g for g, _ in d.values())
        z.zeige(fertig / gesamt)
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
    return max(1, min((os.cpu_count() or 2) - 1, int((system.freier_speicher() - 1.6e9) // 300e6)))


def umwandeln(a, z):
    b = Bestand(a.quellen)
    b.programm()
    haupt = ziel = os.path.abspath(a.ziel)
    zielordner(haupt, b.quellen)
    if not a.maschine:
        print(T('Quelle: %s\nZiel:   %s\n', 'Source: %s\nTarget: %s\n') % ('\n        '.join(k.pfad for k in b.quellen), ziel))
    arbeit = os.path.join(ziel, '_arbeit')
    os.makedirs(arbeit, exist_ok=True)
    for name in os.listdir(arbeit):
        p = os.path.join(arbeit, name)
        if not os.path.isdir(p):
            os.remove(p)
        elif name != 'spiel' or not a.nur_android:      # schon von der CD Kopiertes behalten
            shutil.rmtree(p, ignore_errors=True)
    if a.nur_android:                   # der Spielordner entsteht nur voruebergehend
        ziel = os.path.join(arbeit, 'spiel')
        os.makedirs(ziel, exist_ok=True)
    kerne = a.kerne or kerne_vorgabe()
    log = open(os.path.join(arbeit, 'protokoll.txt'), 'w', encoding='utf-8')
    try:
        z.schritt()
        kopieren(b, ziel, z, a.android or a.nur_android)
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

        prog = os.path.join(HIER, 'programm')

        def app():
            z.schritt()
            import android
            hinweis = android.bauen(os.path.join(HIER, 'zig', system.ZIG), arbeit, dateien, os.path.join(prog, 'huelle.apk'), ziel,
                                    os.path.join(WURZEL, 'Lizenzen'), b.sprachen, kerne, z.zeige, haupt)
            z.fertig()
            z.melde('H', hinweis)
        if a.nur_android:
            app()
            return
        z.schritt()
        dll = os.path.join(arbeit, system.SPIELCODE)
        spielcode.uebersetzen(os.path.join(HIER, 'zig', system.ZIG), arbeit, dateien,
                              os.path.join(prog, 'tm_recomp.lib') if system.WINDOWS else None, dll, kerne, z.zeige)
        z.fertig()

        z.schritt()
        for p in (dll, *(os.path.join(prog, f) for f in (system.PROGRAMM, *BEILAGEN))):
            if os.path.isdir(p):
                shutil.rmtree(os.path.join(ziel, os.path.basename(p)), ignore_errors=True)
                shutil.copytree(p, os.path.join(ziel, os.path.basename(p)))
            else:                       # erst daneben, dann tauschen: das alte Programm darf noch laufen
                neu = os.path.join(ziel, os.path.basename(p) + '.neu')
                shutil.copy2(p, neu)
                os.replace(neu, neu[:-4])
        shutil.copytree(os.path.join(WURZEL, 'Lizenzen'), os.path.join(ziel, 'Lizenzen'), dirs_exist_ok=True)
        z.fertig()

        if a.android:                   # ein Fehler hier verdirbt nicht das Spiel fuer den PC
            try:
                app()
            except Exception as e:                                  # noqa: BLE001
                z.melde('W', '%s: %s' % (type(e).__name__, e))
    finally:
        log.close()


def abschluss(a, z):
    ziel = os.path.abspath(a.ziel)
    if not a.arbeit_behalten:
        shutil.rmtree(os.path.join(ziel, '_arbeit'), ignore_errors=True)
        if a.nur_android:               # eine Installation im selben Ordner bleibt, wie sie ist
            aufraeumen(ziel)
    if not a.nur_android:
        with open(os.path.join(ziel, MARKE), 'w') as f:
            f.write('fertig')
    z.melde('F')
    if a.maschine:
        return
    if a.nur_android:
        print(T('\nFertig nach %.1f Minuten. Die App f\u00fcr Android:\n  %s', '\nDone after %.1f minutes. The Android app:\n  %s') % (
            (time.time() - z.start) / 60, os.path.join(ziel, APK)))
    else:
        print(T('\nFertig nach %.1f Minuten. Zum Spielen starten:\n  %s',
                '\nDone after %.1f minutes. To play, start:\n  %s') % (
            (time.time() - z.start) / 60, os.path.join(ziel, system.PROGRAMM)))


def main():
    ap = argparse.ArgumentParser(prog='konverter.py')
    ap.add_argument('quelle', nargs='?', help=T('Spielordner, CD-Laufwerk oder CD-Image', 'game folder, CD drive or CD image'))
    ap.add_argument('--zweite', help=T('weitere Quelle fuer fehlende oder beschaedigte Dateien', 'another source for missing or damaged files'))
    ap.add_argument('--ziel', default=os.path.join(os.path.dirname(WURZEL), 'TechnoMage-Spiel'), help=T('Vorgabe: %(default)s', 'default: %(default)s'))
    ap.add_argument('--pruefen', action='store_true', help=T('nur nachsehen, ob die Quelle vollstaendig ist', 'only check whether the source is complete'))
    ap.add_argument('--android', action='store_true', help=T('dazu eine App fuer Android bauen (APK im Zielordner, nur fuer den eigenen Gebrauch)',
                                                            'also build an app for Android (APK in the destination folder, for your own use only)'))
    ap.add_argument('--nur-android', action='store_true', help=T('nur die App fuer Android bauen, ohne das Spiel fuer den PC',
                                                                'build only the app for Android, without the game for the PC'))
    ap.add_argument('--kerne', type=int, help=T('gleichzeitige Aufgaben (Vorgabe: nach Prozessor und Speicher)', 'parallel tasks (default: by processor and memory)'))
    ap.add_argument('--arbeit-behalten', action='store_true', help=T('Zwischendateien nicht loeschen', 'keep intermediate files'))
    ap.add_argument('--sprache', choices=sprache.SPRACHEN, help=T('Vorgabe: wie das System', 'default: same as the system'))
    ap.add_argument('--maschine', action='store_true', help=argparse.SUPPRESS)
    ap.add_argument('--aufraeumen', action='store_true', help=argparse.SUPPRESS)
    a = ap.parse_args()
    if a.sprache:
        sprache.waehle(a.sprache)
    if a.maschine:
        sys.stdout.reconfigure(encoding='utf-8', newline='\n')
    if not system.WINDOWS:
        os.nice(10)
    if a.aufraeumen:
        aufraeumen(os.path.abspath(a.ziel))
        return 0
    if not a.quelle:
        ap.error(T('Es fehlt die Quelle: Spielordner, CD-Laufwerk oder CD-Image', 'The source is missing: game folder, CD drive or CD image'))
    a.quellen = [p for p in (a.quelle, a.zweite) if p]
    z = (Maschine if a.maschine else Anzeige)(NUR_APP if a.nur_android else SCHRITTE if a.android else SCHRITTE[:-1])
    try:
        if a.pruefen:
            pruefen(a, z)
        else:
            umwandeln(a, z)
            abschluss(a, z)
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
