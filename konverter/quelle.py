"""Woher die Spieldateien kommen: Installation, CD oder CD-Image.

Alle Quellen sehen gleich aus: dateien() nennt Pfad (klein geschrieben, mit /)
und Groesse, lies(pfad) liefert den Inhalt. katalog/dateien.json nennt zu jeder
Datei der Heft-CD Groesse und SHA-256; damit faellt jede Beschaedigung auf.
katalog/sprachen.json nennt ebenso Texte und Sprachausgabe anderer Sprachen; fuer
Franzoesisch, Italienisch und Spanisch auch die Bilddateien der internationalen CDs (Gfx/Hi/Int), denn den
Schriften der Heft-CD fehlen die Buchstaben mit Akzent. Von der franzoesischen und
der spanischen CD sind keine Pruefsummen bekannt (null): Dort zaehlt der Aufbau
der Dateien (brauchbar). Verkaufsversionen dienen nur als Ersatz und fuer Sprachen; ihre
geschuetzte TechnoMage.exe wird nie gelesen.

Der Leser fuer die InstallShield-Archive folgt TechnoMageRecomp,
recomp/crates/rc-media/src/iscab.rs (MIT, Copyright (c) 2026 GameRecomp, siehe
Lizenzen/TechnoMageRecomp.txt).
"""
import hashlib
import json
import os
import re
import struct
import threading
import zlib

from sprache import T

HIER = os.path.dirname(os.path.abspath(__file__))
IMAGES = ('.iso', '.bin', '.img', '.mdf', '.cue')


class Abbruch(Exception):
    """Fehler mit einer Erklaerung fuer den Spieler."""


class Defekt(Exception):
    """Diese Datei laesst sich nicht lesen."""


def le16(b, o):
    return struct.unpack_from('<H', b, o)[0]


def le32(b, o):
    return struct.unpack_from('<I', b, o)[0]


def le64(b, o):
    return struct.unpack_from('<Q', b, o)[0]


# ------------------------------------------------------------ Dateisysteme

class Ordner:
    """Dateien unter einem Ordner."""

    def __init__(self, pfad):
        self.wurzel, self.d = pfad, {}

        def fehler(e):
            if os.path.normcase(e.filename or '') == os.path.normcase(pfad):
                raise e
        for o, _, fs in os.walk(pfad, onerror=fehler):
            for f in fs:
                p = os.path.join(o, f)
                try:
                    self.d[os.path.relpath(p, pfad).replace('\\', '/').lower()] = (p, os.path.getsize(p))
                except OSError:
                    pass

    def dateien(self):
        return {n: g for n, (_, g) in self.d.items()}

    def lies(self, name):
        try:
            with open(self.d[name][0], 'rb') as f:
                return f.read()
        except OSError as e:
            raise Defekt(str(e))


class Image:
    """ISO 9660 mit Joliet: Sektoren zu 2048 Byte oder roh (2352, auch mit 96 Byte Subkanal)."""

    def __init__(self, pfad):
        if pfad.lower().endswith('.cue'):
            with open(pfad, encoding='latin-1') as f:
                m = re.search(r'FILE\s+"?(.+?)"?\s+BINARY', f.read(), re.I)
            pfad = os.path.join(os.path.dirname(pfad), m.group(1)) if m else pfad
        if not os.path.isfile(pfad):
            raise Abbruch(T('Die Image-Datei fehlt:\n%s', 'The image file is missing:\n%s') % pfad)
        self.f, self.schloss = open(pfad, 'rb'), threading.Lock()
        for self.sektor, self.kopf in ((2048, 0), (2352, 16), (2352, 24), (2448, 16), (2448, 24)):
            if self.sektoren(16, 6)[1:6] == b'CD001':
                break
        else:
            raise Abbruch(T('Das ist kein lesbares CD-Image:\n%s', 'This is not a readable CD image:\n%s') % pfad)
        self.d = {}
        self._verzeichnis()

    def sektoren(self, ab, laenge):
        """laenge Bytes ab dem Sektor ab."""
        aus = bytearray()
        zahl = -(-laenge // 2048)
        while zahl > 0:
            n = min(zahl, 4096)
            with self.schloss:
                self.f.seek(ab * self.sektor)
                b = self.f.read(n * self.sektor)
            if self.sektor == 2048:
                aus += b
            else:
                for i in range(self.kopf, len(b), self.sektor):
                    aus += b[i:i + 2048]
            if len(b) < n * self.sektor:
                break                           # Image zu kurz: faellt an der Laenge auf
            ab, zahl = ab + n, zahl - n
        return bytes(aus[:laenge])

    def _verzeichnis(self):
        wurzel, joliet = None, False
        for s in range(16, 48):
            d = self.sektoren(s, 2048)
            if d[1:6] != b'CD001' or d[0] == 255:
                break
            if d[0] == 1 and wurzel is None:
                wurzel = d[156:190]
            if d[0] == 2 and d[88:91] in (b'%/@', b'%/C', b'%/E'):
                wurzel, joliet = d[156:190], True
        if wurzel is None:
            raise Abbruch(T('Das CD-Image hat kein Inhaltsverzeichnis.', 'The CD image has no table of contents.'))
        gesehen = set()

        def lauf(ab, laenge, vor):
            if ab in gesehen or laenge > 1 << 24:
                return
            gesehen.add(ab)
            b, i = self.sektoren(ab, laenge), 0
            while i < len(b):
                n = b[i]
                if n < 34:                      # Eintraege gehen nicht ueber Sektorgrenzen
                    i = (i // 2048 + 1) * 2048
                    continue
                name = b[i + 33:i + 33 + b[i + 32]]
                if name not in (b'\0', b'\1'):
                    t = name.decode('utf-16-be' if joliet else 'latin-1', 'replace').split(';')[0].lower()
                    if b[i + 25] & 2:
                        lauf(le32(b, i + 2), le32(b, i + 10), vor + t + '/')
                    else:
                        self.d[vor + t] = (le32(b, i + 2), le32(b, i + 10))
                i += n
        lauf(le32(wurzel, 2), le32(wurzel, 10), '')

    def dateien(self):
        return {n: g for n, (_, g) in self.d.items()}

    def lies(self, name):
        ab, laenge = self.d[name]
        b = self.sektoren(ab, laenge)
        if len(b) != laenge:
            raise Defekt(T('Image zu kurz', 'Image too short'))
        return b


# ------------------------------------------------------------ InstallShield

class Archiv:
    """InstallShield 5 (Verkaufsversionen), 6 und 7 (Heft-CD): data1.hdr mit data1.cab, data2.cab, ..."""
    EINTRAG = 0x57

    def __init__(self, fs):
        self.fs, self.d, self.baende, self.schloss = fs, {}, {}, threading.Lock()
        h = self.h = fs.lies('data1.hdr')
        if len(h) < 0x200 or h[:4] != b'ISc(':
            raise Abbruch(T('Das Installationsarchiv der CD (data1.hdr) ist nicht lesbar.', "The CD's installation archive (data1.hdr) is not readable."))
        v = le32(h, 4)
        self.fassung = v >> 12 & 15 if v >> 24 == 1 else 0
        if self.fassung not in (5, 6, 7):
            raise Abbruch(T('Diese CD kennt der Installer nicht.\n'
                            'Er braucht die Heft-CD der SCREENFUN 03/2004 (TechnoMage 1.04).',
                            'The installer does not know this CD.\n'
                            'It needs the cover CD of SCREENFUN 03/2004 (German TechnoMage 1.04).'))
        try:
            self._verzeichnis()
        except (struct.error, IndexError, ValueError):
            raise Abbruch(T('Das Installationsarchiv der CD (data1.hdr) ist besch\u00e4digt.', "The CD's installation archive (data1.hdr) is damaged."))

    def _verzeichnis(self):
        h = self.h
        b = le32(h, 12)
        t = b + le32(h, b + 0x0c)
        tab = t + le32(h, b + 0x2c)

        def text(o):
            return h[t + o:h.index(b'\0', t + o)].decode('cp1252', 'replace')
        ordner = [text(le32(h, t + 4 * i)).replace('\\', '/').strip('/') for i in range(le32(h, b + 0x1c))]
        if self.fassung == 5:
            for i in range(le32(h, b + 0x28)):
                e = t + le32(h, t + 4 * (len(ordner) + i))
                name = le32(h, e)
                if le16(h, e + 8) & 8 or not name or not le32(h, e + 0x26):
                    continue
                o = ordner[le16(h, e + 4)]
                self.d.setdefault(((o + '/' if o else '') + text(name)).lower(), (i, e))
            return
        for i in range(le32(h, b + 0x28)):
            e = tab + i * self.EINTRAG
            name = le32(h, e + 0x3a)
            if le16(h, e) & 8 or not name:
                continue
            nr, q = i, e
            if h[e + 0x54] & 1:                 # Inhalt steht bei einer frueheren Datei
                nr = le32(h, e + 0x4c)
                q = tab + nr * self.EINTRAG
            if not le64(h, q + 0x12):
                continue
            o = ordner[le16(h, e + 0x3e)]
            self.d.setdefault(((o + '/' if o else '') + text(name)).lower(), (nr, q))

    def dateien(self):
        if self.fassung == 5:
            return {n: le32(self.h, q + 0xa) for n, (_, q) in self.d.items()}
        return {n: le64(self.h, q + 2) for n, (_, q) in self.d.items()}

    def _band(self, nr):
        with self.schloss:
            if nr not in self.baende:
                name = 'data%d.cab' % nr
                if name not in self.fs.dateien():
                    raise Defekt(name + T(' fehlt', ' is missing'))
                b = self.fs.lies(name)
                if b[:4] != b'ISc(':
                    raise Defekt(name + T(' ist besch\u00e4digt', ' is damaged'))
                lage = [le32(b, o) for o in (0x24, 0x2c, 0x30, 0x38)] if self.fassung == 5 else \
                    [le64(b, o) for o in (0x24, 0x34, 0x3c, 0x4c)]
                self.baende[nr] = (b, (le32(b, 0x1c), le32(b, 0x20), *lage))
            return self.baende[nr]

    def lies(self, name):
        h, (nr, q) = self.h, self.d[name]
        if self.fassung == 5:                   # ohne MD5: dort zaehlt allein die Pruefsumme im Katalog
            art, gross, klein, ab, band, md5 = (le16(h, q + 8), le32(h, q + 0xa), le32(h, q + 0xe),
                                                le32(h, q + 0x26), 1, None)
        else:
            art, gross, klein, ab, band, md5 = (le16(h, q), le64(h, q + 2), le64(h, q + 10), le64(h, q + 0x12),
                                                le16(h, q + 0x55), h[q + 0x1a:q + 0x2a])
        soll = klein if art & 4 else gross
        roh, erster = bytearray(), True
        while len(roh) < soll:                  # eine Datei kann ueber mehrere Baende gehen
            b, (von, bis, va, vk, la, lk) = self._band(max(band, 1))
            if nr == bis and la not in (0, 0x7fffffff):
                o, n = la, lk
            elif nr == von and va:
                o, n = va, vk
            elif erster:
                o, n = ab, soll
            else:
                raise Defekt(T('Fortsetzung fehlt', 'Continuation is missing'))
            stueck = b[o:o + min(n, soll - len(roh))]
            if not stueck:
                raise Defekt(T('Archiv zu kurz', 'Archive too short'))
            roh += stueck
            band, erster = band + 1, False
        if art & 2:
            roh = bytes((((c ^ 0xd5) >> 2 | (c ^ 0xd5) << 6) - i % 0x47) & 255 for i, c in enumerate(roh))
        if art & 4:
            aus, p = [], 0
            try:
                while p < len(roh):
                    n = le16(roh, p)
                    aus.append(zlib.decompressobj(-15).decompress(bytes(roh[p + 2:p + 2 + n])))
                    p += 2 + n
            except (zlib.error, struct.error):
                raise Defekt(T('Archivdaten besch\u00e4digt', 'Archive data damaged'))
            roh = b''.join(aus)
        if len(roh) != gross or md5 and hashlib.md5(roh).digest() != md5:
            raise Defekt(T('falsche Pr\u00fcfsumme im Archiv', 'wrong checksum in the archive'))
        return bytes(roh)


class HeftCD:
    """Archive des Installers und die offenen Ordner Mov, Mus und Spc."""

    def __init__(self, fs):
        self.fs, self.archiv = fs, Archiv(fs)
        self.imarchiv = self.archiv.dateien()
        self.offen = {n: g for n, g in fs.dateien().items() if n.split('/')[0] in ('mov', 'mus', 'spc')}

    def dateien(self):
        return {**self.offen, **self.imarchiv}

    def lies(self, name):
        return (self.archiv if name in self.imarchiv else self.fs).lies(name)


# ------------------------------------------------------------ Auswahl

class Quelle:
    """Eine vom Spieler genannte Quelle; art ist 'ordner', 'cd' oder 'image'."""

    def __init__(self, pfad, name=None):
        self.pfad, self.name = pfad, name
        try:
            if os.path.isfile(pfad):
                self.art, self.fs = 'image', self._cd(Image(pfad))
            elif os.path.isdir(pfad):
                self._ordner(pfad)
            else:
                raise Abbruch(T('Das gibt es nicht (mehr):\n%s', 'This does not exist (any more):\n%s') % pfad)
        except (OSError, Defekt) as e:
            raise Abbruch(T('Die Quelle ist nicht lesbar:\n%s\n%s', 'The source is not readable:\n%s\n%s') % (pfad, getattr(e, 'strerror', None) or e))
        self.namen = self.fs.dateien()

    def _ordner(self, pfad):
        namen = {f.lower(): f for f in os.listdir(pfad)}
        if 'technomage.exe' in namen:
            self.art, self.fs = 'ordner', Ordner(pfad)
        elif 'data1.hdr' in namen:
            self.art, self.fs = 'cd', self._cd(Ordner(pfad))
        else:
            # Ordner mit einem Image darin; BIN und CUE gehoeren zusammen
            images = images_in(pfad)
            if len(images) != 1:
                raise Abbruch(T('Hier liegt weder TechnoMage noch ein CD-Image:\n%s', 'There is neither TechnoMage nor a CD image here:\n%s') % pfad)
            self.pfad = os.path.join(pfad, images[0])
            self.art, self.fs = 'image', self._cd(Image(self.pfad))

    @staticmethod
    def _cd(fs):
        namen = fs.dateien()
        if 'data1.hdr' in namen:
            return HeftCD(fs)
        if 'technomage.exe' in namen:           # Image einer Installation
            return fs
        raise Abbruch(T('Auf dieser CD ist TechnoMage nicht zu finden.', 'TechnoMage was not found on this CD.'))

    def text(self):
        return self.name or {'ordner': T('Installierter Spielordner', 'installed game folder'), 'cd': 'CD', 'image': T('CD-Image', 'CD image')}[self.art]


def images_in(pfad):
    """CD-Images in einem Ordner. BIN und CUE gehoeren zusammen, deshalb ohne CUE."""
    return sorted((f for f in os.listdir(pfad) if f.lower().endswith(IMAGES[:-1])), key=str.lower)


def oeffnen(pfad):
    """Eine Angabe des Spielers -> Quellen. Aus einem Ordner mit mehreren Images kommen alle, die TechnoMage enthalten."""
    try:
        if os.path.isdir(pfad) and not {'technomage.exe', 'data1.hdr'} & {f.lower() for f in os.listdir(pfad)}:
            namen = images_in(pfad)
            if len(namen) > 1:
                aus = []
                for f in namen:
                    try:
                        aus.append(Quelle(os.path.join(pfad, f), f))
                    except Abbruch:
                        pass                    # etwas anderes oder nicht lesbar
                if not aus:
                    raise Abbruch(T('Keines der CD-Images in diesem Ordner enth\u00e4lt TechnoMage:\n%s',
                                    'None of the CD images in this folder contains TechnoMage:\n%s') % pfad)
                return aus
    except OSError as e:
        raise Abbruch(T('Die Quelle ist nicht lesbar:\n%s\n%s', 'The source is not readable:\n%s\n%s') % (pfad, e.strerror or e))
    return [Quelle(pfad)]


def brauchbar(name, d):
    """Aufbau einer Sprachdatei ohne bekannte Pruefsumme. So sind alle 25 PCK und 27 DLG der bekannten Ausgaben aufgebaut."""
    if len(d) < 8:
        return False
    if name.lower().endswith('.dlg'):           # Laenge, Anzahl, dann je Eintrag Schluessel und Text
        return le32(d, 0) == len(d) - 8 and d[-1] == 0 and d.count(b'\0', 8) == 2 * le32(d, 4)
    if name.lower().endswith('.pck'):           # Anzahl, je Eintrag Name[32], Lage, Laenge; dann lueckenlos die Klaenge
        n, lage = le32(d, 0), 0
        anfang = 4 + 40 * n
        if not n or anfang > len(d):
            return False
        for e in range(4, anfang, 40):
            if le32(d, e + 32) != lage or d[anfang + lage:anfang + lage + 4] != b'\xf8\xe2\xea\xeb':
                return False
            lage += le32(d, e + 36)
        return anfang + lage == len(d)
    seiten = le32(d, 0)                         # TPL: Anzahl, Seiten zu 256 x 256 x 2 Byte, Tabellen
    return 0 < seiten < 256 and len(d) > 4 + seiten * 0x20000


def sprachen():
    """Sprache -> {Pfad im Spielordner: (Groesse, SHA-256) oder (None, None)}"""
    with open(os.path.join(HIER, 'katalog', 'sprachen.json'), encoding='utf-8') as f:
        return {s: {n: tuple(v) for n, v in d.items()} for s, d in json.load(f).items()}


def katalog():
    """Pfad im Spielordner -> (Groesse, SHA-256)."""
    with open(os.path.join(HIER, 'katalog', 'dateien.json'), encoding='utf-8') as f:
        return {n: tuple(v) for n, v in json.load(f).items()}


def summe(daten):
    return hashlib.sha256(daten).hexdigest()
