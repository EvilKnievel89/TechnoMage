"""Was sich zwischen Windows und Linux unterscheidet."""
import ctypes
import os
import platform
import subprocess
import uuid

WINDOWS = os.name == 'nt'
ARM = not WINDOWS and platform.machine() == 'aarch64'
PROGRAMM = 'tm_recomp.exe' if WINDOWS else 'tm_recomp'
SPIELCODE = 'spielcode.dll' if WINDOWS else 'spielcode.so'
ZIG = 'zig.exe' if WINDOWS else 'zig'
# Rechenarbeit mit niedriger Prioritaet, damit der Rechner benutzbar bleibt
RUHIG = {'creationflags': subprocess.BELOW_NORMAL_PRIORITY_CLASS} if WINDOWS else {}


def sprache():
    """Sprache der Oberflaeche: de, en, fr, it, es (sonst en)."""
    if WINDOWS:
        # winnt.h: LANG_GERMAN, LANG_FRENCH, LANG_ITALIAN, LANG_SPANISH; die unteren 10 Bit sind die Hauptsprache
        nr = ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3ff
        return {0x07: 'de', 0x0c: 'fr', 0x10: 'it', 0x0a: 'es'}.get(nr, 'en')
    wert = next((v for v in (os.environ.get(n) for n in ('LC_ALL', 'LC_MESSAGES', 'LANG')) if v), '')   # wie gettext
    kurz = wert.split('.')[0].split('@')[0].split('_')[0]
    return kurz if kurz in ('de', 'fr', 'it', 'es') else 'en'


def einhaengepunkte():
    """Linux: (Geraet, Ordner, Dateisystem) aus /proc/mounts."""
    aus = []
    try:
        with open('/proc/mounts', encoding='utf-8', errors='surrogateescape') as f:
            for z in f:
                g, o, a = z.split(' ')[:3]
                for alt, neu in ((r'\040', ' '), (r'\011', '\t'), (r'\012', '\n'), (r'\134', '\\')):
                    o = o.replace(alt, neu)
                aus.append((g, o, a))
    except OSError:
        pass
    return aus


def optisch(pfad):
    """Liegt der Pfad auf einer CD im Laufwerk? (Nicht: auf einem eingebundenen Image)"""
    if WINDOWS:
        d = os.path.splitdrive(os.path.abspath(pfad))[0]
        return bool(d) and ctypes.windll.kernel32.GetDriveTypeW(d + '\\') == 5
    pfad = os.path.realpath(pfad)
    if pfad.startswith('/dev/sr'):
        return True
    treffer = [(len(o), g) for g, o, _ in einhaengepunkte() if pfad == o or pfad.startswith(o.rstrip('/') + '/')]
    return bool(treffer) and max(treffer)[1].startswith('/dev/sr')


def freier_speicher():
    """Freier Arbeitsspeicher in Byte."""
    if WINDOWS:
        class Speicher(ctypes.Structure):
            _fields_ = [('laenge', ctypes.c_ulong), ('last', ctypes.c_ulong)] + \
                       [(n, ctypes.c_ulonglong) for n in ('ges', 'frei', 'a', 'b', 'c', 'd', 'e')]
        s = Speicher(laenge=ctypes.sizeof(Speicher))
        ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(s))
        return s.frei
    try:
        with open('/proc/meminfo') as f:
            return next(int(z.split()[1]) * 1024 for z in f if z.startswith('MemAvailable:'))
    except (OSError, StopIteration):
        return 4e9


def spielstaende():
    """Ordner fuer Spielstaende und Einstellungen, wie im Hauptprogramm (savedir.c, plat_lin.c)."""
    if not WINDOWS:
        xdg = os.environ.get('XDG_DATA_HOME', '')
        return os.path.join(xdg if xdg.startswith('/') else os.path.expanduser('~/.local/share'), 'TechnoMage')
    if os.environ.get('TM_DATEN'):          # Testhilfe
        return os.environ['TM_DATEN']
    # KnownFolders.h: FOLDERID_SavedGames {4c5c32ff-bb9d-43b0-b5b4-2d72e54eaaa4}, KF_FLAG_CREATE
    nr = (ctypes.c_ubyte * 16).from_buffer_copy(uuid.UUID('4c5c32ff-bb9d-43b0-b5b4-2d72e54eaaa4').bytes_le)
    p = ctypes.c_wchar_p()
    if ctypes.windll.shell32.SHGetKnownFolderPath(ctypes.byref(nr), 0x8000, None, ctypes.byref(p)):
        raise OSError('SavedGames')
    ordner = os.path.join(p.value, 'TechnoMage')
    ctypes.windll.ole32.CoTaskMemFree(p)
    return ordner


def ort(ordner, name):
    """Pfad einer Datei im Zielordner. Unter Linux gilt die Schreibweise schon vorhandener
    Ordner und Dateien, sonst stuenden etwa Gfx und gfx nebeneinander."""
    if WINDOWS:
        return os.path.join(ordner, name)
    for teil in name.split('/'):
        p = os.path.join(ordner, teil)
        if not os.path.lexists(p):
            try:
                teil = next((f for f in os.listdir(ordner) if f.lower() == teil.lower()), teil)
            except OSError:
                pass
        ordner = os.path.join(ordner, teil)
    return ordner
