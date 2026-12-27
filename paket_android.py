#!/usr/bin/env python3
"""Baut die App-Huelle fuer Android: build/android/huelle.apk

Nur fuer Entwickler, unter Windows. Die Huelle enthaelt nur eigenen Code und freie
Bibliotheken, keinen Spielcode, keine Spieldaten und keine Signatur. paket.py und
paket_linux.py legen sie den Installern bei; beim Spieler macht der Konverter
daraus die fertige App (konverter/android.py).

Gebraucht werden das Android-SDK (build-tools, platforms, NDK r28c, CMake), ein
JDK ab 17 und werkzeuge/android/arm64 (einmal bibliotheken_android.sh).
Umgebung: ANDROID_SDK_ROOT, JAVA_HOME

Aufruf: python paket_android.py
"""
import glob
import os
import re
import shutil
import subprocess
import sys
import zipfile

import paket

HIER = os.path.dirname(os.path.abspath(__file__))
WERK = os.path.join(HIER, 'werkzeuge', 'android')
BAU = os.path.join(HIER, 'build', 'android')
HUELLE = os.path.join(BAU, 'huelle.apk')
ABI = 'lib/arm64-v8a/'


def neuestes(*teile):
    """Hoechste Version eines Ordners im SDK."""
    da = glob.glob(os.path.join(os.environ['ANDROID_SDK_ROOT'], *teile))
    if not da:
        sys.exit('Im Android-SDK fehlt ' + '/'.join(teile))
    return max(da, key=lambda p: [int(z) for z in re.findall(r'\d+', os.path.basename(p))]).replace('\\', '/')


def lauf(*args):
    r = subprocess.run([str(a) for a in args], capture_output=True, text=True, errors='replace')
    if r.returncode:
        sys.exit('Fehlgeschlagen: %s\n%s%s' % (args[0], r.stdout[-3000:], r.stderr[-3000:]))
    return r.stdout


def main():
    paket.pruefe_version()
    for n in ('ANDROID_SDK_ROOT', 'JAVA_HOME'):
        if not os.environ.get(n):
            sys.exit('Die Umgebungsvariable %s fehlt.' % n)
    cmake, ndk = neuestes('cmake', '*') + '/bin/', neuestes('ndk', '*')
    werkzeug, jar = neuestes('build-tools', '*') + '/', neuestes('platforms', 'android-*') + '/android.jar'
    java = os.environ['JAVA_HOME'].replace('\\', '/') + '/bin/'
    libs = os.path.join(WERK, 'arm64').replace('\\', '/')
    programm = os.path.join(BAU, 'programm')

    lauf(cmake + 'cmake.exe', '-S', HIER, '-B', programm, '-G', 'Ninja', '-DCMAKE_MAKE_PROGRAM=' + cmake + 'ninja.exe',
         '-DCMAKE_TOOLCHAIN_FILE=' + ndk + '/build/cmake/android.toolchain.cmake', '-DANDROID_ABI=arm64-v8a',
         '-DANDROID_PLATFORM=android-26', '-DCMAKE_BUILD_TYPE=Release', '-DTM_ANDROID_LIBS=' + libs,
         '-DTM_WINE=' + os.path.join(HIER, 'werkzeuge', 'linux', 'wine-include').replace('\\', '/'),
         '-DTM_KHRONOS=' + os.path.join(HIER, 'werkzeuge', 'bibliotheken', 'khronos').replace('\\', '/'))
    print('\n'.join(z for z in lauf(cmake + 'cmake.exe', '--build', programm).splitlines() if 'warning' in z) or 'libmain.so ohne Warnungen')

    teile = os.path.join(BAU, 'teile')
    shutil.rmtree(teile, ignore_errors=True)
    shutil.copytree(os.path.join(HIER, 'android', 'res'), os.path.join(teile, 'res'))
    os.makedirs(os.path.join(teile, 'res', 'drawable'))
    paket.setup_bilder(os.path.join(BAU, 'bilder'))
    from PIL import Image
    Image.open(os.path.join(BAU, 'bilder', 'symbol.png')).resize((192, 192), Image.LANCZOS).save(
        os.path.join(teile, 'res', 'drawable', 'symbol.png'))
    roh = os.path.join(teile, 'roh.apk')
    lauf(werkzeug + 'aapt2.exe', 'compile', '--dir', os.path.join(teile, 'res'), '-o', os.path.join(teile, 'res.zip'))
    lauf(werkzeug + 'aapt2.exe', 'link', '-I', jar, '--manifest', os.path.join(HIER, 'android', 'AndroidManifest.xml'),
         '-o', roh, os.path.join(teile, 'res.zip'))
    klassen = os.path.join(teile, 'klassen')
    quellen = [q for o in (os.path.join(WERK, 'src', 'SDL2-2.32.10', 'android-project', 'app', 'src', 'main', 'java'),
                           os.path.join(HIER, 'android', 'java'))
               for q in glob.glob(os.path.join(o, '**', '*.java'), recursive=True)]
    lauf(java + 'javac.exe', '-nowarn', '--release', '11', '-encoding', 'UTF-8', '-cp', jar, '-d', klassen, *quellen)
    lauf(java + 'java.exe', '-cp', werkzeug + 'lib/d8.jar', 'com.android.tools.r8.D8', '--release', '--min-api', '26',
         '--lib', jar, '--output', teile, *glob.glob(os.path.join(klassen, '**', '*.class'), recursive=True))
    strip = ndk + '/toolchains/llvm/prebuilt/windows-x86_64/bin/llvm-strip.exe'
    with zipfile.ZipFile(roh, 'a', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.write(os.path.join(teile, 'classes.dex'), 'classes.dex')
        for f in (programm + '/libmain.so', libs + '/lib/libSDL2.so', libs + '/lib/libopenal.so'):
            klein = os.path.join(teile, os.path.basename(f))
            lauf(strip, '--strip-unneeded', '-o', klein, f)
            z.write(klein, ABI + os.path.basename(f))
    os.replace(roh, HUELLE)
    print('%s: %.1f MB' % (HUELLE, os.path.getsize(HUELLE) / 1e6))


if __name__ == '__main__':
    main()
