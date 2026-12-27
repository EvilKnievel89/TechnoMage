#!/usr/bin/env python3
"""Baut Hauptprogramm und Installer fuer Windows und packt alles in eine Datei fuer Spieler.
(Linux: paket_linux.py)

Nur fuer Entwickler; Spieler bekommen das Ergebnis, TechnoMage-Installer-Windows-AMD64.exe.
Darin steckt der Konverter samt Python und Compiler (src/setup/nutzlast.h).
Braucht Visual Studio (C++ fuer x86, CMake, Ninja) und werkzeuge\\ (nicht im
Git, siehe README "Selbst bauen").

Aufruf: python paket.py [--nur-programm]
"""
import concurrent.futures as cf
import ctypes
import os
import re
import shutil
import struct
import subprocess
import sys
import zipfile
import zlib

HIER = os.path.dirname(os.path.abspath(__file__))
WERK = os.path.join(HIER, 'werkzeuge')
BAU = os.path.join(HIER, 'build')
ZIEL = os.path.join(BAU, 'paket')           # Inhalt der Nutzlast
INSTALLER = os.path.join(HIER, 'TechnoMage-Installer-Windows-AMD64.exe')
HUELLE = os.path.join(BAU, 'android', 'huelle.apk')         # paket_android.py
MARKE = '.tm_konverter'
ZIG_ANDROID = ('any-linux-any', 'aarch64-linux-any', 'aarch64-linux-gnu', 'generic-glibc')     # Header in lib/libc/include


def setup_bilder(ziel=os.path.join(BAU, 'setup')):
    """Bilder fuer den Installer, mit denselben Mitteln wie die Menuebilder."""
    os.makedirs(ziel, exist_ok=True)
    sys.dont_write_bytecode = True
    if os.name == 'nt':                 # unter Linux ist Pillow im mitgelieferten Python
        sys.path.insert(0, os.path.join(WERK, 'python-pakete'))
    sys.path.insert(0, os.path.join(HIER, 'konverter', 'scripts'))
    from PIL import Image
    import make_menu
    bilder = os.path.join(HIER, 'konverter', 'bilder')
    grund = Image.open(os.path.join(bilder, 'hintergrund.png')).convert('RGB')
    f = max(1920 / grund.width, 1080 / grund.height)
    grund = grund.resize((round(grund.width * f), round(grund.height * f)), Image.LANCZOS)
    x, y = (grund.width - 1920) // 2, (grund.height - 1080) // 2
    grund = grund.crop((x, y, x + 1920, y + 1080)).convert('RGBA')
    grund.alpha_composite(make_menu.make_shade().resize((1920, 1080), Image.BICUBIC))
    grund.convert('RGB').save(os.path.join(ziel, 'hintergrund.jpg'), quality=92, subsampling=0)
    rad, kern = make_menu.make_gear(), make_menu.make_core()
    rad.save(os.path.join(ziel, 'rad.png'))
    kern.save(os.path.join(ziel, 'kern.png'))
    symbol = rad.resize((256, 256), Image.LANCZOS)
    k = kern.resize((96, 96), Image.LANCZOS)
    symbol.alpha_composite(k, (80, 80))
    symbol.save(os.path.join(ziel, 'symbol.png'))
    symbol.save(os.path.join(ziel, 'setup.ico'), sizes=[(n, n) for n in (16, 20, 24, 32, 40, 48, 64, 128, 256)])
    shutil.copyfile(os.path.join(bilder, 'IMFeENsc28P.ttf'), os.path.join(ziel, 'schrift.ttf'))


def pruefe_version():
    """Version aus setup.rc (steht auch im Hauptmenue, cmake/Version.cmake); die App muss dieselbe nennen."""
    with open(os.path.join(HIER, 'src', 'setup', 'setup.rc'), encoding='latin-1') as f:
        rc = f.read()
    with open(os.path.join(HIER, 'android', 'AndroidManifest.xml'), encoding='utf-8') as f:
        app = re.search(r'versionName="([^"]+)"', f.read())[1]
    alle = {'.'.join(v.split(',')[:3]) for v in re.findall(r'^(?:FILE|PRODUCT)VERSION ([\d,]+)', rc, re.M)}
    alle |= set(re.findall(r'"(?:File|Product)Version", "([^"]+)"', rc))
    if alle != {app}:
        sys.exit('Versionen passen nicht zusammen: setup.rc %s, AndroidManifest.xml %s' % (', '.join(sorted(alle)), app))
    return app


def pruefe_huelle():
    """Eine alte App-Huelle zeigt im Hauptmenue eine alte Version: nicht einpacken."""
    if not os.path.exists(HUELLE):
        sys.exit('Es fehlt %s, zuerst unter Windows paket_android.py ausfuehren.' % HUELLE)
    version = pruefe_version()
    with zipfile.ZipFile(HUELLE) as z:
        if b'\0v' + version.encode() + b'\0' not in z.read('lib/arm64-v8a/libmain.so'):
            sys.exit('%s ist nicht von Version %s, zuerst unter Windows paket_android.py ausfuehren.' % (HUELLE, version))


def programm():
    """tm_recomp.exe und installer.exe (32 Bit) mit MSVC bauen."""
    vswhere = os.path.join(os.environ['ProgramFiles(x86)'], 'Microsoft Visual Studio', 'Installer', 'vswhere.exe')
    if not os.path.exists(vswhere):
        sys.exit('Visual Studio mit C++-Werkzeugen fehlt.')
    vs = subprocess.run([vswhere, '-latest', '-products', '*', '-requires',
                         'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath'],
                        capture_output=True, text=True).stdout.strip()
    if not vs:
        sys.exit('Visual Studio mit C++-Werkzeugen fehlt.')
    skript = os.path.join(BAU, 'bauen.cmd')
    os.makedirs(BAU, exist_ok=True)
    with open(skript, 'w', encoding='oem', newline='\r\n') as f:
        f.write('@echo off\nset PATH=%%PATH:"=%%;%s\n' % os.path.dirname(vswhere)
                + 'call "%s\\VC\\Auxiliary\\Build\\vcvarsall.bat" amd64_x86 >nul || exit /b 1\n' % vs
                + 'cmake -S "%s" -B "%s" -G Ninja -DCMAKE_BUILD_TYPE=Release >nul || exit /b 1\n' % (HIER, BAU)
                + 'cmake --build "%s" || exit /b 1\n' % BAU)
    if subprocess.run(['cmd', '/c', skript]).returncode:
        sys.exit('Die Programme liessen sich nicht bauen.')


def python_paket(ziel):
    """Python ohne Installation: Laufzeit und nur die benoetigten Pakete."""
    quelle = sys.base_prefix
    os.makedirs(ziel)
    dll = 'python%d%d' % sys.version_info[:2]
    for f in ('python.exe', dll + '.dll', 'python3.dll', 'vcruntime140.dll', 'vcruntime140_1.dll', 'LICENSE.txt'):
        shutil.copy2(os.path.join(quelle, f), ziel)
    # Suchpfad fest: nichts vom Rechner des Spielers einmischen
    with open(os.path.join(ziel, dll + '._pth'), 'w') as f:
        f.write('Lib\nDLLs\nLib\\site-packages\n')
    os.makedirs(os.path.join(ziel, 'DLLs'))
    for f in ('_ctypes.pyd', 'libffi-8.dll', '_multiprocessing.pyd', '_socket.pyd', '_queue.pyd', 'select.pyd',
              'unicodedata.pyd', '_bz2.pyd', '_lzma.pyd', '_decimal.pyd', '_wmi.pyd'):
        shutil.copy2(os.path.join(quelle, 'DLLs', f), os.path.join(ziel, 'DLLs'))
    weg = shutil.ignore_patterns('__pycache__', 'site-packages', 'test', 'tests', 'idlelib', 'tkinter', 'turtledemo',
                                 'ensurepip', 'venv', 'lib2to3', 'pydoc_data', 'sqlite3', 'dbm', '*.pyc')
    shutil.copytree(os.path.join(quelle, 'Lib'), os.path.join(ziel, 'Lib'), ignore=weg)
    pakete = os.path.join(WERK, 'python-pakete')
    shutil.copytree(pakete, os.path.join(ziel, 'Lib', 'site-packages'),
                    ignore=shutil.ignore_patterns('__pycache__', '*.pyc', 'include'))


def zig_paket(ziel):
    """Zig nur fuer C: 32-Bit-DLL fuer Windows und 64-Bit-Bibliothek fuer Android."""
    lib = os.path.join(WERK, 'zig', 'lib')
    fremd = ('glibc', 'musl', 'wasi', 'darwin', 'freebsd', 'netbsd', 'openbsd')

    def weg(ordner, namen):
        rel = os.path.relpath(ordner, lib).replace('\\', '/')
        if rel == '.':
            return [n for n in namen if n in ('docs', 'lldb', 'build-web', 'init', 'libcxx', 'libcxxabi', 'libtsan')]
        if rel == 'libc':
            return [n for n in namen if n in fremd]
        if rel == 'libc/include':
            return [n for n in namen if not n.startswith('any-windows') and n not in ZIG_ANDROID]
        return []
    shutil.copytree(lib, os.path.join(ziel, 'lib'), ignore=weg)
    for f in ('zig.exe', 'LICENSE'):
        shutil.copy2(os.path.join(WERK, 'zig', f), ziel)


def paket():
    pruefe_huelle()
    if os.path.isdir(ZIEL):
        if not os.path.exists(os.path.join(ZIEL, MARKE)):
            sys.exit(ZIEL + ' ist kein von paket.py erstellter Ordner, nicht angefasst.')
        shutil.rmtree(ZIEL)
    kern = os.path.join(ZIEL, 'konverter')
    os.makedirs(ZIEL)
    open(os.path.join(ZIEL, MARKE), 'w').close()
    shutil.copytree(os.path.join(HIER, 'konverter'), kern, ignore=shutil.ignore_patterns('__pycache__', 'schriften'))
    for teil in ('tools', 'runtime/recomp32/recomp_types.h', 'LICENSE', 'NOTICE'):
        a, b = os.path.join(HIER, 'pcrecomp', teil), os.path.join(kern, 'pcrecomp', teil)
        if os.path.isdir(a):
            shutil.copytree(a, b, ignore=shutil.ignore_patterns('__pycache__', 'audit_repo.py', 'pruefe_texte.py'))
        else:
            os.makedirs(os.path.dirname(b), exist_ok=True)
            shutil.copy2(a, b)
    prog = os.path.join(kern, 'programm')
    os.makedirs(prog)
    libs = os.path.join(WERK, 'bibliotheken')
    shutil.copy2(os.path.join(BAU, 'tm_recomp.exe'), prog)
    shutil.copy2(os.path.join(BAU, 'tm_recomp.lib'), prog)
    shutil.copy2(os.path.join(libs, 'SDL2', 'lib', 'x86', 'SDL2.dll'), prog)
    shutil.copy2(os.path.join(libs, 'openal', 'bin', 'soft_oal.dll'), os.path.join(prog, 'OpenAL32.dll'))
    shutil.copy2(HUELLE, prog)
    python_paket(os.path.join(kern, 'python'))
    zig_paket(os.path.join(kern, 'zig'))
    liz = os.path.join(ZIEL, 'Lizenzen')
    shutil.copytree(os.path.join(HIER, 'Lizenzen'), liz)
    for a, b in ((os.path.join(HIER, 'LICENSE'), 'TechnoMage-Installer.txt'),
                 (os.path.join(libs, 'SDL2', 'LICENSE.txt'), 'SDL2.txt'),
                 (os.path.join(libs, 'openal', 'COPYING'), 'OpenAL-Soft-LGPL.txt'),
                 (os.path.join(libs, 'openal', 'LICENSE-pffft'), 'OpenAL-Soft-pffft.txt'),
                 (os.path.join(HIER, 'pcrecomp', 'LICENSE'), 'pcrecomp.txt'),
                 (os.path.join(WERK, 'zig', 'LICENSE'), 'Zig.txt'),
                 (os.path.join(HIER, 'konverter', 'bilder', 'IMFell_OFL.txt'), 'IM-Fell-English-SC.txt'),
                 (os.path.join(sys.base_prefix, 'LICENSE.txt'), 'Python.txt')):
        shutil.copy2(a, os.path.join(liz, b))
    gross = sum(os.path.getsize(os.path.join(o, f)) for o, _, fs in os.walk(ZIEL) for f in fs)
    print('%s: %.0f MB' % (ZIEL, gross / 1e6))


class Packer:
    """LZMS ueber die Windows Compression API (cabinet.dll)."""
    LZMS = 5

    def __init__(self):
        self.dll = ctypes.WinDLL('cabinet', use_last_error=True)

    def __call__(self, daten):
        h, n = ctypes.c_void_p(), ctypes.c_size_t()
        if not self.dll.CreateCompressor(self.LZMS, None, ctypes.byref(h)):
            raise ctypes.WinError(ctypes.get_last_error())
        try:
            aus = ctypes.create_string_buffer(len(daten) + 65536)
            if not self.dll.Compress(h, bytes(daten), ctypes.c_size_t(len(daten)), aus, ctypes.c_size_t(len(aus)),
                                     ctypes.byref(n)):
                raise ctypes.WinError(ctypes.get_last_error())
            return aus.raw[:n.value]
        finally:
            self.dll.CloseCompressor(h)


def nutzlast():
    """installer.exe + gepackter Ordner ZIEL -> TechnoMage-Installer-Windows-AMD64.exe (Aufbau: src/setup/nutzlast.h)"""
    dateien = [os.path.join(o, f) for o, _, fs in os.walk(ZIEL) for f in fs]
    # gleichartige Dateien nebeneinander packen besser
    dateien.sort(key=lambda p: (os.path.splitext(p)[1].lower(), p.lower()))
    kopf, strom = [struct.pack('<I', len(dateien))], bytearray()
    for p in dateien:
        with open(p, 'rb') as f:
            d = f.read()
        name = os.path.relpath(p, ZIEL).replace(os.sep, '/').encode()
        kopf.append(struct.pack('<QH', len(d), len(name)) + name)
        strom += d
    packen, block = Packer(), 16 << 20
    teile = [bytes(strom[i:i + block]) for i in range(0, len(strom), block)]
    with cf.ThreadPoolExecutor(max(1, (os.cpu_count() or 2) - 2)) as pool:
        gepackt = list(pool.map(packen, teile))
    neu = INSTALLER + '.neu'
    shutil.copyfile(os.path.join(BAU, 'installer.exe'), neu)
    with open(neu, 'ab') as f:
        kopf.append(struct.pack('<I', len(teile)))
        for roh, g in zip(teile, gepackt):
            kopf.append(struct.pack('<QIII', f.tell(), len(g), len(roh), zlib.crc32(roh)))
            f.write(g)
        kopf = b''.join(kopf)
        v = struct.pack('<I', len(kopf)) + packen(kopf)
        lage = f.tell()
        f.write(v + struct.pack('<8sQQII', b'TMSETUP1', lage, len(v), zlib.crc32(v), 0))
    os.replace(neu, INSTALLER)
    print('%s: %.0f MB, darin %d Dateien mit %.0f MB' % (INSTALLER, os.path.getsize(INSTALLER) / 1e6, len(dateien),
                                                        len(strom) / 1e6))


if __name__ == '__main__':
    setup_bilder()
    programm()
    if '--nur-programm' not in sys.argv:
        paket()
        nutzlast()
