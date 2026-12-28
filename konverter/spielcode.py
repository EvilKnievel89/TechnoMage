"""Spielcode erzeugen: TechnoMage_entpackt.exe -> C -> spielcode.dll (Linux: spielcode.so).

Die Uebersetzung selbst steht in run_lift.py und pcrecomp. Hier laeuft sie auf
mehrere Prozesse verteilt, und das Ergebnis wird mit dem beiliegenden Zig (das
einen C-Compiler enthaelt) zu einer 32-Bit-DLL, unter Linux zu einer 64-Bit-Bibliothek.
Dasselbe C wird fuer Android noch einmal uebersetzt (libspielcode.so, android.py).
"""
import concurrent.futures as cf
import multiprocessing as mp
import os
import re
import subprocess

HIER = os.path.dirname(os.path.abspath(__file__))
os.environ.setdefault('PCRECOMP', os.path.join(HIER, 'pcrecomp') if os.path.isdir(os.path.join(HIER, 'pcrecomp'))
                      else os.path.join(os.path.dirname(HIER), 'pcrecomp'))
import run_lift                                                     # noqa: E402
from capstone import CS_ARCH_X86, CS_MODE_32, Cs                    # noqa: E402
import system                                                       # noqa: E402
from sprache import T                                               # noqa: E402

VERSION = 3                     # wie TM_SPIELCODE_VERSION in src/getrennt/spielcode.h
JE_DATEI = 1500000              # Zeichen C je Datei: genug Dateien fuer alle Kerne

_w = {}


def _laden(exe):
    run_lift.EXE = exe
    run_lift.CATALOG = os.path.join(HIER, 'katalog', 'funktionen.json')
    run_lift.SEEDS = os.path.join(HIER, 'katalog', 'starts.json')
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    md.detail = True
    return (md,) + run_lift.load()


def _start(exe, patches):
    md, info, cs, ce, code, read32, byaddr, proven = _laden(exe)
    lifter = run_lift.Lifter(iat_map=run_lift.build_iat_map(info), lifted=set(byaddr),
                             patch_sites=patches, precise_carry=True)
    _w.update(md=md, cs=cs, ce=ce, code=code, read32=read32, lifter=lifter, starts=proven & set(byaddr))


def _heben(adressen):
    """Wie die Schleife in run_lift.main(), fuer einen Teil der Funktionen."""
    aus = []
    for addr in adressen:
        name, ind = 'sub_%08X' % addr, {}
        insns, leaders = run_lift.descend(_w['md'], _w['code'], _w['cs'], _w['ce'], addr, _w['starts'],
                                          read32=_w['read32'], indirect=ind)
        aus.append((run_lift.lift_function_linear(_w['lifter'], name, insns, leaders, addr,
                                                  indirect_targets=ind.get('targets'))
                    if insns else 'void %s(void) { }\n' % name, addr, name))
    return aus


def kopfdatei(ziel):
    """recomp_types.h fuer die DLL: Register und Zustand kommen aus dem Programm."""
    with open(os.path.join(os.environ['PCRECOMP'], 'runtime', 'recomp32', 'recomp_types.h'), encoding='utf-8') as f:
        s = rein = f.read()
    if not system.WINDOWS:              # eine .so findet alles ueber die Symboltabelle des Programms
        with open(os.path.join(ziel, 'recomp_types.h'), 'w', encoding='utf-8') as f:
            f.write(s)
        return
    dll = 'extern __declspec(dllimport) '
    s, n = re.subn(r'^extern (?=(?:uint(?:16|32|64)_t|double|int|xmm_t)\b)', dll, s, flags=re.M)
    s, a = re.subn(r'^RECOMP_WEAK (?=uint32_t g_flag_k|uint32_t g_backedges|void \(\*recomp_yield_hook)', dll, s, flags=re.M)
    s, b = re.subn(r'^RECOMP_SHARED_DATA int64_t g_st_i64\[8\] = \{0\};', dll + 'int64_t g_st_i64[8];', s, flags=re.M)
    if n < 15 or a != 3 or b != 1:
        raise RuntimeError(T('recomp_types.h hat einen unerwarteten Aufbau (%d, %d, %d)', 'recomp_types.h has an unexpected layout (%d, %d, %d)') % (n, a, b))
    with open(os.path.join(ziel, 'recomp_types.h'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('#ifndef _WIN32\n%s\n#else\n%s\n#endif\n' % (rein, s))    # ohne _WIN32: Android


def erzeugen(exe, ziel, kerne, melde):
    """C-Dateien nach ziel schreiben; Rueckgabe: ihre Namen."""
    md, _, cs, _, code, _, byaddr, _ = _laden(exe)
    adressen = sorted(byaddr)
    teile = [adressen[i:i + 40] for i in range(0, len(adressen), 40)]
    funktionen, fertig = {}, 0
    with cf.ThreadPoolExecutor(1) as neben:
        patches = run_lift.code_patches(md, code, cs)
        stellen = neben.submit(run_lift.layout_sites, md, code, cs, byaddr)
        with mp.Pool(min(kerne, 16), _start, (exe, patches)) as pool:
            for teil in pool.imap_unordered(_heben, teile):
                for body, addr, name in teil:
                    funktionen[addr] = (body, addr, name)
                fertig += len(teil)
                melde(fertig / len(adressen))
        stellen = stellen.result()
    chunk = [funktionen[a] for a in adressen]
    chunk = run_lift.propagate_nonlocal_exits(chunk)
    chunk = run_lift.apply_host_patches(chunk)
    chunk = run_lift.apply_step_patches(chunk)
    chunk = run_lift.apply_layout_patches(chunk, stellen)

    kopfdatei(ziel)
    dateien, block, groesse = [], [], 0

    def schreiben():
        nonlocal block, groesse
        if block:
            run_lift.write_chunk(ziel, len(dateien), block)
            dateien.append('recomp_%04d.c' % len(dateien))
        block, groesse = [], 0
    for f in chunk:
        if groesse + len(f[0]) > JE_DATEI:
            schreiben()
        block.append(f)
        groesse += len(f[0])
    schreiben()
    namen = [n for _, _, n in chunk]
    with open(os.path.join(ziel, 'recomp_funcs.h'), 'w', newline='\n') as f:
        f.write('#pragma once\n' + ''.join('void %s(void);\n' % n for n in namen))
    with open(os.path.join(ziel, 'tabelle.c'), 'w', newline='\n') as f:
        f.write('#include "recomp_types.h"\n#include "recomp_funcs.h"\n'
                'static const recomp_dispatch_entry_t tabelle[] = {\n'
                + ''.join('    { 0x%08Xu, %s },\n' % (a, n) for _, a, n in chunk) + '};\n'
                '#ifdef _WIN32\n__declspec(dllexport)\n#else\n__attribute__((visibility("default")))\n#endif\n'
                'const recomp_dispatch_entry_t* tm_spielcode(uint32_t version, uint32_t* zahl) {\n'
                '    *zahl = version == %du ? sizeof tabelle / sizeof tabelle[0] : 0;\n'
                '    return *zahl ? tabelle : 0;\n}\n' % VERSION)
    return dateien + ['tabelle.c']


ALLGEMEIN = ['-O2', '-fno-strict-aliasing', '-fwrapv', '-fno-sanitize=undefined', '-ffp-contract=off', '-w',
             '-DRECOMP_RETADDR=0u', '-DRECOMP_LOCAL_REGS']
LINKEN = []
if system.WINDOWS:
    OPTIONEN = ALLGEMEIN + ['-target', 'x86-windows-gnu', '-mcpu=pentium4', '-DRECOMP_FLAT_MEMORY']
elif system.ARM:                # char mit Vorzeichen wie auf x86; Speicherseiten je nach Kernel 4, 16 oder 64 KB
    OPTIONEN = ALLGEMEIN + ['-target', 'aarch64-linux-gnu.2.38', '-fsigned-char', '-fPIC', '-fvisibility=hidden',
                 '-DRECOMP_MEM_BASE=0x1000000000ull']
    LINKEN = ['-Wl,-z,max-page-size=65536']
else:                           # Speicher des Spiels als Block an fester Stelle, wie in cmake/Linux.cmake
    OPTIONEN = ALLGEMEIN + ['-target', 'x86_64-linux-gnu.2.38', '-mcpu=x86_64', '-fPIC', '-fvisibility=hidden',
                 '-DRECOMP_MEM_BASE=0x100000000000ull']
# Android: Speicher wie in cmake/Linux.cmake, char mit Vorzeichen wie auf x86. x18 haelt
# Android fuer sich frei (Schattenstapel), der Compiler fuer Linux nicht.
ANDROID = ALLGEMEIN + ['-target', 'aarch64-linux-gnu', '-ffixed-x18', '-fsigned-char', '-fPIC', '-fvisibility=hidden',
                       '-DRECOMP_MEM_BASE=0x2000000000ull']
# ohne C-Bibliothek (die kommt aus libmain.so); 16 KB: Speicherseiten neuerer Geraete
ANDROID_LINKEN = ['-nostdlib', '-Wl,-soname,libspielcode.so', '-Wl,-z,max-page-size=16384', '-Wl,--allow-shlib-undefined']


def uebersetzen(zig, ordner, dateien, bibliothek, dll, kerne, melde, android=False):
    """bibliothek: Importbibliothek des Hauptprogramms (Windows) oder libmain.so (Android)"""
    optionen, endung = (ANDROID, '.arm.o') if android else (OPTIONEN, '.o')
    env = dict(os.environ, ZIG_GLOBAL_CACHE_DIR=os.path.join(ordner, 'zig-cache'),
               ZIG_LOCAL_CACHE_DIR=os.path.join(ordner, 'zig-cache'))

    def lauf(*args):
        r = subprocess.run([zig, 'cc'] + optionen + list(args), cwd=ordner, env=env, capture_output=True, text=True,
                           encoding='utf-8', errors='replace', **system.RUHIG)
        if r.returncode:
            raise RuntimeError('Compiler: ' + r.stderr.strip()[-3000:])

    groesse = {f: os.path.getsize(os.path.join(ordner, f)) for f in dateien}
    gesamt, fertig = sum(groesse.values()), 0
    with cf.ThreadPoolExecutor(kerne) as pool:
        # die groessten zuerst, damit am Ende nicht einer allein laeuft
        laeufe = {pool.submit(lauf, '-c', f, '-o', f[:-2] + endung): f
                  for f in sorted(dateien, key=groesse.get, reverse=True)}
        try:
            for l in cf.as_completed(laeufe):
                l.result()
                fertig += groesse[laeufe[l]]
                melde(fertig / gesamt)
        except BaseException:
            pool.shutdown(cancel_futures=True)
            raise
    with open(os.path.join(ordner, 'objekte.txt'), 'w') as f:
        f.write('\n'.join(d[:-2] + endung for d in dateien))
    lauf('-shared', '-s', *(ANDROID_LINKEN if android else LINKEN), '-o', dll, '@objekte.txt', *([bibliothek] if bibliothek else []))
