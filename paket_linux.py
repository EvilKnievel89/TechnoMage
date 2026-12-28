#!/usr/bin/env python3
"""Baut Hauptprogramm und Installer fuer Linux: TechnoMage-Installer-Linux-AMD64.run,
auf einem Rechner mit ARM64 TechnoMage-Installer-Linux-ARM64.run

Nur fuer Entwickler. Laeuft unter Linux oder im WSL (Debian 13), siehe README
"Selbst bauen". Gebraucht wird werkzeuge/linux/download mit den dort genannten
Dateien. Gebaut wird in ~/.cache/tm-linux (--bau ORDNER), weil werkzeuge und
Ergebnis auch auf einem Windows-Laufwerk liegen koennen.

Aufbau des Installers:
  start.sh | tar.gz mit start/ (Python, SDL2, Fenster) | Bloecke (xz) |
  Verzeichnis (xz, JSON) | Fuss (32 Byte)
  Fuss:         "TMSETUP2", u64 Lage, u64 Laenge, u32 CRC-32 des Verzeichnisses, u32 0
  Verzeichnis:  dateien [Name, Laenge, Rechte], bloecke [Lage, gepackt, entpackt, CRC-32
                des Inhalts]. Die Dateien liegen aneinandergereiht in den Bloecken.

Aufruf: python3 paket_linux.py [--bau ORDNER] [--nur-programm]
"""
import argparse
import concurrent.futures as cf
import glob
import gzip
import io
import json
import lzma
import os
import platform
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import zipfile
import zlib

from paket import pruefe_huelle

HIER = os.path.dirname(os.path.abspath(__file__))
LADEN = os.path.join(HIER, 'werkzeuge', 'linux', 'download')
WINE = os.path.join(HIER, 'werkzeuge', 'linux', 'wine-include')
KHRONOS = os.path.join(HIER, 'werkzeuge', 'bibliotheken', 'khronos')
HUELLE = os.path.join(HIER, 'build', 'android', 'huelle.apk')          # paket_android.py, unter Windows gebaut
PROZESSOR = platform.machine()                                          # gebaut wird fuer den eigenen Rechner
NAME = {'x86_64': 'AMD64', 'aarch64': 'ARM64'}.get(PROZESSOR)
INSTALLER = os.path.join(HIER, 'TechnoMage-Installer-Linux-%s.run' % NAME)


def geladen(muster):
    da = glob.glob(os.path.join(LADEN, muster))
    if len(da) != 1:
        sys.exit('In %s wird genau eine Datei %s gebraucht.' % (LADEN, muster))
    return da[0]


def lauf(*args, **k):
    if subprocess.run([str(a) for a in args], **k).returncode:
        sys.exit('Fehlgeschlagen: ' + ' '.join(str(a) for a in args))


def kopie(a, b, modus=0o644):
    os.makedirs(os.path.dirname(b), exist_ok=True)
    shutil.copyfile(a, b)
    os.chmod(b, modus)


def baum(a, b, *weg):
    """Ordner kopieren, Rechte einheitlich (ein Windows-Laufwerk kennt keine)."""
    for o, ds, fs in os.walk(a):
        ohne = shutil.ignore_patterns('__pycache__', '*.pyc', *weg)(o, ds + fs)
        ds[:] = [d for d in ds if d not in ohne]
        for f in fs:
            if f not in ohne:
                kopie(os.path.join(o, f), os.path.join(b, os.path.relpath(o, a), f))


def auspacken(bau):
    """Zig, Python und die Quellen von SDL2 einmal auspacken."""
    werk = os.path.join(bau, 'werk')
    for name, muster in (('zig', 'zig-%s-linux-*.tar.xz' % PROZESSOR),
                         ('python', 'cpython-*-%s-unknown-linux-gnu-install_only_stripped.tar.gz' % PROZESSOR), ('sdl', 'SDL2-2.*.tar.gz')):
        ziel = os.path.join(werk, name)
        if os.path.isdir(ziel):
            continue
        print('packe aus:', name, flush=True)
        shutil.rmtree(ziel + '.neu', ignore_errors=True)
        with tarfile.open(geladen(muster)) as t:
            t.extractall(ziel + '.neu', filter='tar')
        oben, = os.listdir(ziel + '.neu')
        os.rename(os.path.join(ziel + '.neu', oben), ziel)
        os.rmdir(ziel + '.neu')
        if name == 'python':
            pakete = glob.glob(os.path.join(ziel, 'lib', 'python3.*', 'site-packages'))[0]
            for rad in ('pillow-*_%s.whl', 'capstone-*_%s.whl'):
                with zipfile.ZipFile(geladen(rad % PROZESSOR)) as r:
                    r.extractall(pakete)
            rein = os.path.join(HIER, 'werkzeuge', 'python-pakete')         # nur Python, fuer beide Systeme gleich
            for p in ('pefile.py', 'ordlookup'):
                a = os.path.join(rein, p)
                baum(a, os.path.join(pakete, p)) if os.path.isdir(a) else kopie(a, os.path.join(pakete, p))
    return werk


def programm(bau, werk):
    lib = os.path.join(bau, 'lib')
    lauf('sh', os.path.join(HIER, 'bibliotheken_linux.sh'), os.path.join(werk, 'sdl'), lib)
    b = os.path.join(bau, 'programm')
    lauf('cmake', '-S', HIER, '-B', b, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DTM_SDL=' + lib + '/sdl2',
         '-DTM_FFMPEG=' + lib + '/ffmpeg', '-DTM_WINE=' + WINE, '-DTM_KHRONOS=' + KHRONOS, stdout=subprocess.DEVNULL)
    lauf('cmake', '--build', b)
    return os.path.join(b, 'tm_recomp'), lib


def python_paket(quelle, ziel):
    """Python ohne die Teile, die der Installer nicht braucht."""
    v = os.path.basename(glob.glob(os.path.join(quelle, 'lib', 'python3.*'))[0])
    kopie(os.path.join(quelle, 'bin', v), os.path.join(ziel, 'bin', 'python3'), 0o755)
    baum(os.path.join(quelle, 'lib', v), os.path.join(ziel, 'lib', v), 'test', 'tests', 'idlelib', 'tkinter', 'turtledemo', 'ensurepip',
         'venv', 'lib2to3', 'pydoc_data', 'sqlite3', 'dbm', 'config-3.*', 'pip', 'pip-*', '_tkinter*', 'include',
         '_avif*', 'libavif*', '_imagingtk*')


def zig_paket(quelle, ziel):
    """Zig nur fuer C unter Linux mit glibc auf diesem Prozessor und fuer Android."""
    koepfe = ['any-linux-any', 'generic-glibc', 'aarch64-linux-any', 'aarch64-linux-gnu']
    if PROZESSOR == 'x86_64':
        koepfe += ['x86-linux-any', 'x86-linux-gnu']
    def weg(rel, name):
        if rel == '.':
            return name in ('docs', 'lldb', 'build-web', 'init', 'libcxx', 'libcxxabi', 'libtsan')
        if rel == 'libc':
            return name in ('darwin', 'freebsd', 'mingw', 'musl', 'netbsd', 'openbsd', 'wasi')
        return rel == 'libc/include' and name not in koepfe
    lib = os.path.join(quelle, 'lib')
    for o, ds, fs in os.walk(lib):
        rel = os.path.relpath(o, lib)
        ds[:] = [d for d in ds if not weg(rel, d)]
        for f in fs:
            kopie(os.path.join(o, f), os.path.join(ziel, 'lib', rel, f))
    kopie(os.path.join(quelle, 'zig'), os.path.join(ziel, 'zig'), 0o755)
    kopie(os.path.join(quelle, 'LICENSE'), os.path.join(ziel, 'LICENSE'))


def zusammenstellen(bau, werk, prog, lib):
    """bau/paket/start (sofort ausgepackt) und bau/paket/daten"""
    paket = os.path.join(bau, 'paket')
    shutil.rmtree(paket, ignore_errors=True)
    start, daten = os.path.join(paket, 'start'), os.path.join(paket, 'daten')
    python_paket(os.path.join(werk, 'python'), os.path.join(start, 'python'))
    py = os.path.join(start, 'python', 'bin', 'python3')
    setup = os.path.join(HIER, 'src', 'setup')
    kopie(os.path.join(setup, 'linux', 'fenster.py'), os.path.join(start, 'fenster.py'))
    kopie(os.path.join(setup, 'texte.h'), os.path.join(start, 'texte.h'))
    kopie(os.path.join(HIER, 'konverter', 'system.py'), os.path.join(start, 'gemeinsam', 'system.py'))
    sdl = os.path.join(lib, 'sdl2', 'lib', 'libSDL2-2.0.so.0')
    kopie(sdl, os.path.join(start, 'lib', 'libSDL2-2.0.so.0'))
    kopie(geladen('DejaVuSerifCondensed.ttf'), os.path.join(start, 'lese.ttf'))
    lauf(py, '-B', '-c', 'import sys; sys.path.insert(0, %r); import paket; paket.setup_bilder(%r)' % (HIER, start))
    os.remove(os.path.join(start, 'setup.ico'))

    kern = os.path.join(daten, 'konverter')
    baum(os.path.join(HIER, 'konverter'), kern, 'pruefe_texte.py')
    baum(os.path.join(HIER, 'pcrecomp', 'tools'), os.path.join(kern, 'pcrecomp', 'tools'), 'audit_repo.py')
    for f in ('runtime/recomp32/recomp_types.h', 'LICENSE', 'NOTICE'):
        kopie(os.path.join(HIER, 'pcrecomp', f), os.path.join(kern, 'pcrecomp', f))
    kopie(prog, os.path.join(kern, 'programm', 'tm_recomp'), 0o755)
    kopie(sdl, os.path.join(kern, 'programm', 'lib', 'libSDL2-2.0.so.0'))
    kopie('/usr/lib/%s-linux-gnu/libopenal.so.1' % PROZESSOR, os.path.join(kern, 'programm', 'lib', 'libopenal.so.1'))
    kopie(os.path.join(start, 'symbol.png'), os.path.join(kern, 'programm', 'TechnoMage.png'))
    kopie(HUELLE, os.path.join(kern, 'programm', 'huelle.apk'))
    zig_paket(os.path.join(werk, 'zig'), os.path.join(kern, 'zig'))

    liz = os.path.join(daten, 'Lizenzen')
    baum(os.path.join(HIER, 'Lizenzen'), liz)
    version = subprocess.run(['dpkg-query', '-W', '-f', '${Version}', 'libopenal1'], capture_output=True, text=True).stdout
    with open(os.path.join(lib, 'ffmpeg', 'include', 'libavutil', 'ffversion.h')) as f:
        ffmpeg = 'ffmpeg ' + re.search(r'"(.*)"', f.read())[1]
    with open('/usr/share/common-licenses/LGPL-2.1', encoding='utf-8') as f:
        lgpl21 = f.read()
    with open('/usr/share/doc/libopenal1/copyright', encoding='utf-8') as f:
        openal = f.read()
    with open('/usr/share/common-licenses/LGPL-2', encoding='utf-8') as f:
        openal += '\n\n' + f.read()
    with open(os.path.join(liz, 'FFmpeg-LGPL.txt'), 'w', encoding='utf-8') as f:
        f.write('tm_recomp enthaelt Teile von %s (Demuxer und Decoder fuer Bink), LGPL 2.1 oder neuer.\n'
                'Quellen: Debian-Paket ffmpeg (https://sources.debian.org/src/ffmpeg/), unveraendert.\n'
                'Optionen und der uebrige Code, um tm_recomp mit einem anderen ffmpeg neu zu bauen:\n'
                'bibliotheken_linux.sh und cmake/Linux.cmake in https://github.com/EvilKnievel89/TechnoMage\n\n%s' % (ffmpeg, lgpl21))
    with open(os.path.join(liz, 'OpenAL-Soft-LGPL.txt'), 'w', encoding='utf-8') as f:
        f.write('lib/libopenal.so.1: OpenAL Soft, unveraendert aus dem Debian-Paket libopenal1 %s.\n'
                'Quellen: https://sources.debian.org/src/openal-soft/ - die Datei darf durch eine andere Fassung ersetzt werden.\n\n%s' % (version, openal))
    for a, b in ((os.path.join(HIER, 'LICENSE'), 'TechnoMage-Installer.txt'), (os.path.join(werk, 'sdl', 'LICENSE.txt'), 'SDL2.txt'),
                 (os.path.join(HIER, 'werkzeuge', 'bibliotheken', 'openal', 'LICENSE-pffft'), 'OpenAL-Soft-pffft.txt'),
                 (os.path.join(HIER, 'pcrecomp', 'LICENSE'), 'pcrecomp.txt'), (os.path.join(werk, 'zig', 'LICENSE'), 'Zig.txt'),
                 (os.path.join(HIER, 'konverter', 'bilder', 'IMFell_OFL.txt'), 'IM-Fell-English-SC.txt'),
                 (os.path.join(HIER, 'konverter', 'schriften', 'DejaVu-Lizenz.txt'), 'DejaVu.txt'),
                 (os.path.join(HIER, 'konverter', 'schriften', 'Anton-OFL.txt'), 'Anton.txt'),
                 (glob.glob(os.path.join(werk, 'python', 'lib', 'python3.*', 'LICENSE.txt'))[0], 'Python.txt')):
        kopie(a, os.path.join(liz, b))
    return paket


def packen(paket):
    # Teil 1: gzip, das kann jedes System auspacken
    roh = io.BytesIO()

    def ohne_namen(i):
        i.uid = i.gid = 0
        i.uname = i.gname = ''
        i.mtime = 0
        return i
    with gzip.GzipFile(fileobj=roh, mode='wb', compresslevel=9, mtime=0) as g, tarfile.open(fileobj=g, mode='w') as t:
        t.add(os.path.join(paket, 'start'), 'start', filter=ohne_namen)
    teil1 = roh.getvalue()
    with open(os.path.join(HIER, 'src', 'setup', 'linux', 'start.sh'), encoding='utf-8') as f:
        skript = f.read().replace('\r\n', '\n').replace('@LAENGE@', str(len(teil1)))
    skript = skript.replace('@PROZESSOR@', PROZESSOR).replace('@NAME@', NAME)
    n = len(skript.replace('@AB@', '').encode())
    ab = next(k for k in range(n, n + 20) if n + len(str(k)) + 1 == k)       # Zahl steht selbst im Skript, tail zaehlt ab 1
    kopf = skript.replace('@AB@', str(ab)).encode()

    # Teil 2: xz in Bloecken, gleichartige Dateien nebeneinander
    daten = os.path.join(paket, 'daten')
    dateien = sorted((os.path.join(o, f) for o, _, fs in os.walk(daten) for f in fs), key=lambda p: (os.path.splitext(p)[1].lower(), p))
    strom, liste = bytearray(), []
    for p in dateien:
        with open(p, 'rb') as f:
            d = f.read()
        liste.append((os.path.relpath(p, daten), len(d), os.stat(p).st_mode & 0o777))
        strom += d
    block = 16 << 20
    teile = [bytes(strom[i:i + block]) for i in range(0, len(strom), block)]
    with cf.ThreadPoolExecutor(min(12, max(1, (os.cpu_count() or 2) - 2))) as pool:
        gepackt = list(pool.map(lambda t: lzma.compress(t, preset=9), teile))
    neu = INSTALLER + '.neu'
    with open(neu, 'wb') as f:
        f.write(kopf + teil1)
        bloecke = []
        for t, g in zip(teile, gepackt):
            bloecke.append((f.tell(), len(g), len(t), zlib.crc32(t)))
            f.write(g)
        v = lzma.compress(json.dumps({'dateien': liste, 'bloecke': bloecke}).encode())
        lage = f.tell()
        f.write(v + struct.pack('<8sQQII', b'TMSETUP2', lage, len(v), zlib.crc32(v), 0))
    os.chmod(neu, 0o755)
    os.replace(neu, INSTALLER)
    print('%s: %.0f MB (Teil 1: %.0f MB), darin %d Dateien mit %.0f MB' % (
        INSTALLER, os.path.getsize(INSTALLER) / 1e6, len(teil1) / 1e6, len(liste), len(strom) / 1e6))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--bau', default=os.path.expanduser('~/.cache/tm-linux'))
    ap.add_argument('--nur-programm', action='store_true')
    a = ap.parse_args()
    if not sys.platform.startswith('linux'):
        sys.exit('paket_linux.py laeuft unter Linux, unter Windows so: wsl python3 paket_linux.py')
    if not NAME:
        sys.exit('Fuer diesen Prozessor (%s) gibt es keinen Installer.' % PROZESSOR)
    if not a.nur_programm:
        pruefe_huelle()
    werk = auspacken(a.bau)
    prog, lib = programm(a.bau, werk)
    if not a.nur_programm:
        packen(zusammenstellen(a.bau, werk, prog, lib))


if __name__ == '__main__':
    main()
