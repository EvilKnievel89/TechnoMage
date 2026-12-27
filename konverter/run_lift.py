#!/usr/bin/env python3
"""TechnoMage lift driver: original/TechnoMage_entpackt.exe -> src/recomp/gen/.

Eingaben:
  original/TechnoMage_entpackt.exe   die entpackte EXE (Image Base 0x00400000)
  analysis/functions_v2.json         disasm32-Katalog (Phase 2, inkl. _GMCODE)
  analysis/seeds_forced.json         zusaetzlich erzwungene Starts (Phase 2)

Ausgabe (gitignored, wird bei jedem Lauf neu geschrieben):
  src/recomp/gen/recomp_NNNN.c, recomp_funcs.h, recomp_dispatch.c
  analysis/lift_stats.json

Aufbau nach dem Vorbild von gunman/run_lift.py (sp00nznet/gunman, MIT-Lizenz,
Copyright (c) 2026 sp00nz): descend() ist von dort uebernommen. Die Funktions-
Lifter und der Chunk-Writer sind pcrecomps lift/generate.py und lift32.Lifter.

Unterschiede zu gunman: ein Modul, kein Rebase (die EXE hat keine Relocations
und wird an ihrer bevorzugten Basis gemappt), und der Code-Bereich umfasst
alle Code-Sektionen (.text UND _GMCODE), nicht nur .text.

    .venv\\Scripts\\python.exe run_lift.py
"""
import bisect
import collections
import json
import os
import re
import sys
import time

import pefile

_HERE = os.path.dirname(os.path.abspath(__file__))
_PC = os.environ.get('PCRECOMP') or os.path.join(_HERE, 'pcrecomp')
_TOOLS = os.path.join(_PC, 'tools')
sys.path.insert(0, os.path.join(_TOOLS, 'lift'))
sys.path.insert(0, os.path.join(_TOOLS, 'pe'))

from capstone import Cs, CS_ARCH_X86, CS_MODE_32                     # noqa: E402
from capstone.x86 import X86_OP_IMM, X86_OP_MEM, X86_OP_REG          # noqa: E402
from generate import (LinearInstruction,                             # noqa: E402
                      lift_function_linear, write_chunk)
from lift32 import Lifter                                            # noqa: E402
from pe_analyze import analyze_pe, build_iat_map                     # noqa: E402

EXE = os.path.join(_HERE, 'original', 'TechnoMage_entpackt.exe')
CATALOG = os.path.join(_HERE, 'analysis', 'functions_v2.json')
SEEDS = os.path.join(_HERE, 'analysis', 'seeds_forced.json')
OUT = os.path.join(_HERE, 'src', 'recomp', 'gen')
STATS = os.path.join(_HERE, 'analysis', 'lift_stats.json')

# Thunk-Tabelle des inkrementellen Linkens (Phase 1): 1133 `jmp rel32` ab hier.
ILT_LO, ILT_HI = 0x00401005, 0x00402626

# Funktionen pro generierter Datei.
SPLIT = 400

_COND = {'je', 'jne', 'jz', 'jnz', 'ja', 'jae', 'jb', 'jbe', 'jg', 'jge', 'jl', 'jle',
         'js', 'jns', 'jo', 'jno', 'jp', 'jnp', 'jcxz', 'jecxz', 'loop', 'loope', 'loopne'}


def descend(md, code, cs, ce, start, entries, limit=0x10000, read32=None,
            indirect=None):
    """The instructions of the body at `start`, by recursive descent.

    Uebernommen aus gunman/run_lift.py (MIT). Gibt (Befehle sortiert nach
    Adresse, leaders) in der Form zurueck, die generate.lift_function_linear
    erwartet. Es werden nur erreichte Bytes dekodiert; `jmp [table + reg*4]`
    liest seine Arme aus der Tabelle (MSVC legt switch-Tabellen in .text ab).
    Ein Sprung auf einen anderen bewiesenen Einstieg ist ein Tail-Call.
    """
    hard = min(start + limit, ce)
    low = max(start - limit, cs)
    view = memoryview(code)
    byaddr, leaders, work = {}, {start}, [start]

    def branch(t):
        if t is not None and low <= t < hard and t not in entries - {start}:
            leaders.add(t)
            work.append(t)
            return True
        return False

    vectors, vjump = [], [False]
    known, unknown = set(), [False]

    def vector_table(d):
        if read32 and read32(d) == 0:
            d += 4
        while read32 and len(vectors) < 64:
            t = read32(d)
            if t is None or not (low <= t < hard):
                break
            vectors.append(t)
            d += 4

    def take_vectors():
        if vjump[0]:
            for t in vectors:
                known.add(t)
                if t not in leaders:
                    leaders.add(t)
                    work.append(t)

    while work:
        va = work.pop()
        if va in byaddr:
            continue
        nxt = None
        prev = None
        for ins in md.disasm(view[va - cs:min(va + 0x1000, hard) - cs], va):
            nxt = ins.address + ins.size
            if ins.address in byaddr:
                nxt = None
                break
            li = LinearInstruction(ins)
            byaddr[ins.address] = li
            m = ins.mnemonic
            t = None
            if ins.operands and ins.operands[0].type == X86_OP_IMM:
                t = ins.operands[0].imm & 0xFFFFFFFF
            if m in ('ret', 'retn', 'retf', 'iret', 'int3', 'hlt'):
                break
            if (m == 'mov' and len(ins.operands) == 2 and ins.operands[1].type == X86_OP_MEM
                    and ins.operands[1].mem.scale == 4 and ins.operands[1].mem.index
                    and not ins.operands[1].mem.base):
                vector_table(ins.operands[1].mem.disp & 0xFFFFFFFF)
                take_vectors()
            if m == 'jmp':
                if (t is None and ins.operands[0].type == X86_OP_MEM
                        and not ins.operands[0].mem.base and not ins.operands[0].mem.index):
                    v = read32(ins.operands[0].mem.disp & 0xFFFFFFFF) if read32 else None
                    if v is not None and cs <= v < ce:
                        vjump[0] = True
                        take_vectors()
                    elif v is None:
                        unknown[0] = True
                elif t is None and not (ins.operands[0].type == X86_OP_MEM
                                        and ins.operands[0].mem.scale == 4
                                        and ins.operands[0].mem.index):
                    unknown[0] = True
                if t is None and ins.operands[0].type == X86_OP_MEM:
                    mem = ins.operands[0].mem
                    d = mem.disp & 0xFFFFFFFF
                    if mem.scale == 4 and mem.index and cs <= d < ce:
                        step = 4
                        if (prev is not None and prev.mnemonic == 'neg'
                                and prev.operands[0].type == X86_OP_REG
                                and prev.operands[0].reg == mem.index):
                            step = -4
                        skip = 1
                        while cs <= d and d + 4 <= ce:
                            arm = int.from_bytes(code[d - cs:d - cs + 4], 'little')
                            if branch(arm) or arm in leaders:
                                known.add(arm)
                                skip = 0
                            elif skip:
                                skip = 0
                            else:
                                break
                            d += step
                else:
                    branch(t)
                    if (prev is not None and prev.mnemonic == 'push'
                            and prev.operands[0].type == X86_OP_IMM):
                        branch(prev.operands[0].imm & 0xFFFFFFFF)
                break
            if m in _COND:
                branch(t)
                leaders.add(ins.address + ins.size)
            prev = ins
            if ins.address + ins.size >= hard:
                nxt = None
                break
        else:
            if nxt is not None and nxt < hard:
                work.append(nxt)
    if vjump[0] and not vectors:
        unknown[0] = True
    if indirect is not None:
        indirect['targets'] = None if unknown[0] else known
    return [byaddr[a] for a in sorted(byaddr)], leaders


def code_patches(md, code, cs):
    """Adressen im Code, auf die der Code selbst schreibt (selbstmodifizierend).

    Aus gunman/run_lift.py (MIT). Nur absolute Speicherziele werden gesucht.
    """
    from capstone import CS_AC_WRITE
    md.skipdata = True
    out = set()
    ce = cs + len(code)
    for ins in md.disasm(code, cs):
        if ins.id == 0 or not ins.operands:
            continue
        op = ins.operands[0]
        if (op.type == X86_OP_MEM and op.access & CS_AC_WRITE
                and op.mem.base == 0 and op.mem.index == 0
                and cs <= (op.mem.disp & 0xFFFFFFFF) < ce):
            out.add(op.mem.disp & 0xFFFFFFFF)
    md.skipdata = False
    return out


NONLOCAL_EXIT = re.compile(r'^\s*esp = MEM32\(', re.M)


def propagate_nonlocal_exits(bodies):
    """Aus gunman/run_lift.py (MIT): eine Funktion, die esp aus dem Speicher
    restauriert (nicht-lokaler Ausstieg), muss die C-Frames darueber mit
    abbauen. Aufrufer solcher Funktionen kehren sofort zurueck, wenn esp ueber
    ihren Eintrittswert gestiegen ist. In normalem Code feuert das nie."""
    exiters = {name for body, _, name in bodies if NONLOCAL_EXIT.search(body)}
    if not exiters:
        print('[*] keine nicht-lokalen esp-Restores')
        return bodies
    call = re.compile(r'(RECOMP_CALL\((%s)\);[^\n]*)' % '|'.join(sorted(exiters)))
    out, patched = [], 0
    for body, addr, name in bodies:
        if call.search(body):
            body = body.replace('RECOMP_ENTER(0x%08Xu);' % addr,
                                'RECOMP_ENTER(0x%08Xu);\n    uint32_t _entry_esp = esp;' % addr, 1)
            body = call.sub(r'\1 if (esp > _entry_esp) return;  /* non-local exit */', body)
            patched += 1
        out.append((body, addr, name))
    print('[*] nicht-lokale esp-Restores in %d Funktionen; %d Aufrufer angepasst'
          % (len(exiters), patched))
    return out


# Host-Patches im generierten C (Phase 5, NOTES "Weg B"). Jeder Eintrag ersetzt
# genau eine Anweisung, erkannt an ihrem Adresskommentar; passt etwas nicht
# (anderer Lift), bricht der Lauf ab. Die Host-Funktionen liegen in src/host/.
HOST_PATCHES = [
    # Spielstand-Vorschaubild FUN_00429460 -> FUN_00537390(dest, 4, 4): liest
    # den ganzen Bildschirm in 4er-Schritten und laeuft bei hoher Aufloesung
    # ueber den 160x120-Puffer hinaus (Absturz nach F9). Eigene Fassung in
    # d3dhook.c, immer 160x120. Ziel = erstes Argument auf dem Stack.
    (0x00429469, 'RECOMP_CALL(sub_00537390);', 'tm_save_thumb(MEM32(esp));',
     'void tm_save_thumb(uint32_t);'),
    # Projektion FUN_0053bb70 / FUN_0053bcf0: Brennweite 0x14FC7A8 (440 bei 480
    # Zeilen) an die eingestellte Hoehe anpassen. Nur diese Lesestellen, damit
    # Kamera-Effekte (FUN_00423dd0, FUN_00424710) den Originalwert sehen.
    (0x0053BC60, 'edx = MEM32(0x14FC7A8);', 'edx = tm_focal(MEM32(0x14FC7A8));',
     'uint32_t tm_focal(uint32_t);'),
    (0x0053BDE0, 'edx = MEM32(0x14FC7A8);', 'edx = tm_focal(MEM32(0x14FC7A8));',
     'uint32_t tm_focal(uint32_t);'),
    # Sichtweite: Level-Setter FUN_004476A0(h) -> Bodenfenster 0x55F420 = 2h
    # Kacheln. tm_view_tiles kann h vergroessern ([Anzeige] Sichtweite).
    (0x004476B2, 'eax = MEM32(esp + 0x8);', 'eax = tm_view_tiles(MEM32(esp + 0x8));',
     'uint32_t tm_view_tiles(uint32_t);'),
    # Spieltempo (tempo.c, NOTES "Spieltempo"): Zeitschritt je Bild in
    # FUN_00428360 genau statt in ganzen Millisekunden. Die Stellen, die damit
    # rechnen, patcht apply_step_patches().
    (0x004283E9, 'MEM32(0x14DBC60) = esi;', 'tm_tempo_measure(esi, edi); MEM32(0x14DBC60) = esi;',
     'void tm_tempo_measure(uint32_t, uint32_t);'),
    (0x00428408, 'ecx = eax;', 'eax = tm_tempo_step(eax); ecx = eax;', 'uint32_t tm_tempo_step(uint32_t);'),
    (0x00428439, 'ecx = 0x200u;', 'ecx = tm_tempo_min(ecx);', 'uint32_t tm_tempo_min(uint32_t);'),
    (0x004284AF, 'MEM32(0xDE8F60) = 0x1000u;', 'tm_tempo_set(0x1000u); MEM32(0xDE8F60) = 0x1000u;',
     'void tm_tempo_set(uint32_t);'),
    (0x004284ED, 'MEM32(0xDE8F60) = eax;', 'tm_tempo_set(eax); MEM32(0xDE8F60) = eax;',
     'void tm_tempo_set(uint32_t);'),
    (0x004284F4, 'MEM32(0xDE8F60) = 0x200u;', 'MEM32(0xDE8F60) = tm_tempo_min(eax);',
     'uint32_t tm_tempo_min(uint32_t);'),
    # Perspektive (persp.c): Aufruf der Umwandlungsfunktion je Listeneintrag
    # in FUN_00530e60 umschliessen (Eintrag = edi), beide Tabellen.
    (0x00531D0E, 'RECOMP_ICALL(eax);', 'tm_persp_begin(edi); RECOMP_ICALL(eax); tm_persp_end();',
     'void tm_persp_begin(uint32_t); void tm_persp_end(void);'),
    (0x00531CC3, 'RECOMP_ICALL(eax);', 'tm_persp_begin(edi); RECOMP_ICALL(eax); tm_persp_end();',
     'void tm_persp_begin(uint32_t); void tm_persp_end(void);'),
    # Ruhige Eckpunkte (steady.c): Projektion FUN_0053bb70 (ein Punkt) und
    # FUN_0053bcf0 (drei) - Punkte beim Eintritt lesen, vor dem einzigen ret
    # mit dem Ergebnis merken; Zeichnen der Tiefenliste umschliessen.
    (0x0053BB70, 'ecx = MEM32(0x14FC688);', 'tm_steady_before(1); ecx = MEM32(0x14FC688);',
     'void tm_steady_before(int);'),
    (0x0053BCF0, 'ecx = MEM32(0x14FC688);', 'tm_steady_before(3); ecx = MEM32(0x14FC688);',
     'void tm_steady_before(int);'),
    (0x0053BCE2, 'RECOMP_FLAGS_OUT(); esp += 4; { RECOMP_REGS_OUT(); return; }',
     'tm_steady_after(); RECOMP_FLAGS_OUT(); esp += 4; { RECOMP_REGS_OUT(); return; }',
     'void tm_steady_after(void);'),
    (0x0053C0EA, 'RECOMP_FLAGS_OUT(); esp += 4; { RECOMP_REGS_OUT(); return; }',
     'tm_steady_after(); RECOMP_FLAGS_OUT(); esp += 4; { RECOMP_REGS_OUT(); return; }',
     'void tm_steady_after(void);'),
    # Genaue Kamera (steady.c): Matrixprodukt FUN_0053b380 und Verschiebung
    # einer Bodenkachel in FUN_004482e0 daneben in Kommazahlen rechnen
    (0x0053B381, 'eax = MEM32(esp + 0x8);', 'tm_steady_product(MEM32(esp + 0x8), MEM32(esp + 0xC)); eax = MEM32(esp + 0x8);',
     'void tm_steady_product(uint32_t, uint32_t);'),
    # Kachelzeichner in FUN_004482e0 (vergleich.c): vor der ersten Zeile (edx =
    # Zahl der Zeilen, 0 springt nach 0x44A057) und nach der letzten.
    (0x00448764, 'eax = 0;', 'eax = 0; edx = tm_welt_rows(edx);', 'uint32_t tm_welt_rows(uint32_t);'),
    (0x0044A057, 'eax = MEM32(0x59DE38);', 'tm_welt_done(); eax = MEM32(0x59DE38);', 'void tm_welt_done(void);'),
    (0x00448990, 'MEM32(0x14F6DBC) = ecx;', 'MEM32(0x14F6DBC) = ecx; tm_steady_tile(esi, ebx, ecx);',
     'void tm_steady_tile(uint32_t, uint32_t, uint32_t);'),
    (0x004281E7, 'RECOMP_CALL(sub_00530E60);',
     'tm_steady_frame(1); RECOMP_CALL(sub_00530E60); tm_steady_frame(0);', 'void tm_steady_frame(int);'),
] + [
    # Figur FUN_0045a820, Schatten FUN_0045c500, Umhang FUN_00412e40: alle
    # Aufrufe laufen ueber den Thunk. RECOMP_ITAIL kehrt nach der Funktion
    # hierher zurueck. Objekt = erstes Argument (nur bei der Figur benutzt).
    (va, 'goto L_%08X;' % fn,
     'tm_steady_char_begin(%d, MEM32(esp + 4)); RECOMP_ITAIL(0x%08Xu); tm_steady_char_end(); '
     '{ RECOMP_REGS_OUT(); return; }' % (kind, fn),
     'void tm_steady_char_begin(int, uint32_t); extern void tm_steady_char_end(void);')
    for va, fn, kind in ((0x00401910, 0x0045A820, 0), (0x004024C8, 0x0045C500, 1), (0x004025EF, 0x00412E40, 2))
] + [
    # Lichtsammlung FUN_0044b520 (Puffer fuer 16 Lichter auf dem Stack von
    # FUN_004482e0) bleibt dabei im Originalfenster.
    (0x0044846A, 'RECOMP_CALL(sub_00401DD9);',
     'tm_view_lights(1, esp); RECOMP_CALL(sub_00401DD9); tm_view_lights(0, esp);',
     'void tm_view_lights(int, uint32_t);'),
    # Kachel, deren Ecken gleich projiziert werden: Lage zur Kamera als int32
    # (local_254, iVar29) und Drehung edi (view.c, Ueberlauf der int16-Ecken).
    (0x00448B48, 'MEM32(esp + 0x70) = edi;',
     'MEM32(esp + 0x70) = edi; tm_view_tile((int32_t)MEM32(esp + 0x60), (int32_t)MEM32(esp + 0x74), edi);',
     'void tm_view_tile(int32_t, int32_t, uint32_t);'),
    (0x0044A83C, 'RECOMP_FLAGS_OUT(); esp += 4; { RECOMP_REGS_OUT(); return; }',
     'tm_view_tile_end(); RECOMP_FLAGS_OUT(); esp += 4; { RECOMP_REGS_OUT(); return; }',
     'void tm_view_tile_end(void);'),
    # Figurenschleife FUN_00457e10: Umkreis +0xD8 waechst mit dem Fenster, nur
    # fuer den Abstandsvergleich (neue Figuren erben den Wert der Figur).
    (0x00457EA9, 'ebx = MEM32(esi + 0xD8);', 'ebx = tm_view_reach(MEM32(esi + 0xD8));',
     'uint32_t tm_view_reach(uint32_t);'),
    # Ferne Funken entfernt das Spiel selbst (+0x44 < 0)
    (0x0051BF8C, 'MEM16(esi + 0x44) = (uint16_t)(MEM16(esi + 0x44) - LO16(ecx));',
     'MEM16(esi + 0x44) = (uint16_t)(MEM16(esi + 0x44) - LO16(ecx)); if (tm_view_spark(esi)) MEM16(esi + 0x44) = 0xFFFFu;',
     'int tm_view_spark(uint32_t);'),
    # Menueflug mit neuem Boden: Fuer die Dauer der Figurenschleife ist die
    # ganze Karte das Fenster (alle Aufrufe laufen ueber den Thunk), und Objekte
    # blenden am alten Fensterrand nicht aus.
    (0x00401FF0, 'goto L_00457E10;',
     'tm_view_all(1); RECOMP_ITAIL(0x00457E10u); tm_view_all(0); tm_fern_figures(); { RECOMP_REGS_OUT(); return; }',
     'void tm_view_all(int); extern void tm_fern_figures(void);'),
    # Danach die Figuren in der Ferne aus Kopien (fern.c), ihre Modelle nach dem
    # Zeichnen der Modelle FUN_00511d90 (einziger Aufruf 0x4506C5 ueber den Thunk).
    (0x00401721, 'goto L_00511D90;',
     'RECOMP_ITAIL(0x00511D90u); tm_fern_models(); { RECOMP_REGS_OUT(); return; }',
     'void tm_fern_models(void);'),
    (0x00511D4D, 'eax = (int32_t)(int16_t)MEM16(0x97E18C);',
     'eax = tm_view_fade((uint32_t)(int32_t)(int16_t)MEM16(0x97E18C));', 'uint32_t tm_view_fade(uint32_t);'),
    (0x00511ECF, 'eax = (int32_t)(int16_t)MEM16(0x97E18C);',
     'eax = tm_view_fade_model((uint32_t)(int32_t)(int16_t)MEM16(0x97E18C));', 'uint32_t tm_view_fade_model(uint32_t);'),
    # Ausloeser fuer Rauch usw. (FUN_0045cbe0): sein Punkt gehoert zur Figur
    (0x004023D3, 'goto L_0045CBE0;',
     'tm_view_object(MEM32(esp + 4)); RECOMP_ITAIL(0x0045CBE0u); tm_view_object(0); { RECOMP_REGS_OUT(); return; }',
     'void tm_view_object(uint32_t);'),
    # Polygonspeicher (PRIMSPACE, 0x25800 Byte ohne Grenzpruefung): groesserer Ersatz.
    (0x0044FD07, 'MEM32(0x598B54) = eax;', 'MEM32(0x598B54) = tm_view_pool(eax);',
     'uint32_t tm_view_pool(uint32_t);'),
] + [
    # Sprite-Groesse (Figuren, Kisten, Pflanzen ...): projizierte Groesse * 320
    # / Viewport-Breite 0xF5B320. Mit skalierter Brennweite muss hier die
    # Bezugsbreite 640 stehen, sonst schrumpfen Sprites mit der Aufloesung.
    (va, 'int32_t _dv = (int32_t)MEM32(0xF5B320);',
     'int32_t _dv = (int32_t)tm_ref_width(MEM32(0xF5B320));',
     'uint32_t tm_ref_width(uint32_t);')
    for va in (0x0045ADA4, 0x0050DD7D, 0x0051C304, 0x0051C5BF, 0x0052C4CF)
] + [
    # Kamera-Zoom-Start FUN_0040fac0: 0x5913B4 = (Breite == 640) ? 0x1A0 : 0x100
    # (0x100 ist fuer LO-RES gedacht, greift aber bei jeder anderen Breite).
    (0x0040FAC0, 'ecx = MEM32(0xF5B320);', 'ecx = tm_ref_width(MEM32(0xF5B320));',
     'uint32_t tm_ref_width(uint32_t);'),
    # Mausposition (Nachrichten-Handler 0x426CC0, WM_MOUSEMOVE): lParam in
    # Fensterpixeln in den 640x480-Raum des 2D-Layouts umrechnen.
    (0x0042747B, 'ecx = MEM32(esp + 0x160);', 'ecx = tm_mouse_lparam(MEM32(esp + 0x160));',
     'uint32_t tm_mouse_lparam(uint32_t);'),
    # Das Original haelt sie danach in 0..Breite-1. Bei Breitbild ist das nur
    # der 4:3-Bereich in der Mitte; die Grenzen reichen jetzt bis an den echten
    # Bildrand (links negativ). tm_ref_width kommt vom Layout-Patch dazu.
    (0x0042748E, 'MEM16(0x59CB14) = (uint16_t)(LO16(ebx));',
     'MEM16(0x59CB14) = (uint16_t)tm_mouse_left(ecx);', 'uint32_t tm_mouse_left(uint32_t);'),
    (0x00427497, 'edx = MEM32(0xF5B320);', 'edx = tm_mouse_width(MEM32(0xF5B320));',
     'uint32_t tm_mouse_width(uint32_t);'),
    # Mauszeiger (MOUSEPOINTER) ist ein kleines 3D-Objekt, das FUN_00517a00 in
    # die 2D-Ebene zeichnet (Maus - Breite/2 + Projektion). Fuer diesen Aufruf
    # rechnet die Projektion im 640x480-Raum (tm_logical_proj), damit der Host
    # ihn wie die uebrige 2D-Ebene skaliert. Die Mausposition bleibt logisch.
    # Iris-Blende sub_004242B0: Breite der Seitenbalken = Bildmitte - Radius,
    # im Original ab <= 0 keine Balken mehr. Bei Breitbild deckt die Iris dann
    # erst den 4:3-Bereich; tm_iris_gap laesst die Balken (negativ, d3dhook.c
    # zieht ihren Aussenrand an den Bildrand) bis zum echten Bildrand stehen.
    (0x00424310, 'ecx = edx;', 'ecx = edx = tm_iris_gap(ecx); _flag_a = edx; _flag_b = edx;',
     'uint32_t tm_iris_gap(uint32_t);'),
    (0x0042818C, 'RECOMP_CALL(sub_00401DC0);',
     'tm_logical_proj(1); RECOMP_CALL(sub_00401DC0); tm_logical_proj(0);',
     'void tm_logical_proj(int);'),
    # Bildschirmposition des Spielers (echte Pixel) dort, wo sie mit der Maus
    # verglichen wird: in den 640x480-Raum.
    (0x0042810C, 'edx = (int32_t)(int16_t)MEM16(ecx + 0x38);',
     'edx = (int32_t)(int16_t)tm_log_x(MEM16(ecx + 0x38));', 'uint32_t tm_log_x(uint32_t);'),
    (0x0042811B, 'ecx = (int32_t)(int16_t)MEM16(ecx + 0x3A);',
     'ecx = (int32_t)(int16_t)tm_log_y(MEM16(ecx + 0x3A));', 'uint32_t tm_log_y(uint32_t);'),
    (0x00517A7E, 'edx = (int32_t)(int16_t)MEM16(eax + 0x38);',
     'edx = (int32_t)(int16_t)tm_log_x(MEM16(eax + 0x38));', 'uint32_t tm_log_x(uint32_t);'),
    (0x00517A82, 'eax = (int32_t)(int16_t)MEM16(eax + 0x3A);',
     'eax = (int32_t)(int16_t)tm_log_y(MEM16(eax + 0x3A));', 'uint32_t tm_log_y(uint32_t);'),
    # zweite Winkelberechnung am Ende von FUN_00517a00 (ueberschreibt die erste)
    (0x005183DE, 'ecx = (int32_t)(int16_t)MEM16(eax + 0x38);',
     'ecx = (int32_t)(int16_t)tm_log_x(MEM16(eax + 0x38));', 'uint32_t tm_log_x(uint32_t);'),
    (0x005183E2, 'edx = (int32_t)(int16_t)MEM16(eax + 0x3A);',
     'edx = (int32_t)(int16_t)tm_log_y(MEM16(eax + 0x3A));', 'uint32_t tm_log_y(uint32_t);'),
] + [
    # Bildmitte in der Projektion: im logischen Modus der 640x480-Raum.
    (va, '%s = MEM32(0x%X);' % (reg, g), '%s = %s(MEM32(0x%X));' % (reg, fn, g), 'uint32_t %s(uint32_t);' % fn)
    for va, reg, g, fn in (
        (0x0053BC66, 'esi', 0x14FC7A0, 'tm_center_x'), (0x0053BCA1, 'edx', 0x14FC7A4, 'tm_center_y'),
        (0x0053BDF8, 'ecx', 0x14FC7A0, 'tm_center_x'), (0x0053BE1B, 'ebp', 0x14FC7A4, 'tm_center_y'),
        (0x0053BF2B, 'ecx', 0x14FC7A0, 'tm_center_x'), (0x0053BF4E, 'ebp', 0x14FC7A4, 'tm_center_y'),
        (0x0053C054, 'ebx', 0x14FC7A0, 'tm_center_x'), (0x0053C081, 'edi', 0x14FC7A4, 'tm_center_y'))
] + [
    # HUD-Kompass (Modell WINDROSE) und Radar (RADAR_RING/RADAR_WAVE, Symbole)
    # in FUN_0041baa0: 3D-Modelle mit eigener Matrix vor der Kamera, ganz vorne
    # einsortiert (z ~ 0,14). In echten Pixeln projiziert hielt der Host sie fuer
    # 2D und schob sie aus dem Bild. Wie beim Mauszeiger im logischen Modus
    # projizieren, dann skaliert der Host sie wie das uebrige HUD.
    # Mit [Anzeige] HUD=Rand (Modus 2) liegt die Bildmitte um tm_hud_dx weiter
    # rechts: Kompass und Radar sitzen dann am rechten Bildrand.
    (va, 'RECOMP_CALL(%s);' % fn, 'tm_logical_proj(2); RECOMP_CALL(%s); tm_logical_proj(0);' % fn,
     'void tm_logical_proj(int);')
    for va, fn in ((0x0041CAD0, 'sub_0053BCF0'), (0x0041CF8B, 'sub_0053BCF0'), (0x0041D21E, 'sub_0053BCF0'),
                   (0x0041D2BD, 'sub_0053BB70'), (0x0041D56E, 'sub_0053BCF0'))
] + [
    # HUD an den linken Bildrand ([Anzeige] HUD=Rand, display.c): Das
    # Aufnahme-Symbol (0x41C6B6) rechnet sein x selbst und bekommt den Versatz
    # im Argument (2. Argument, esp + 4).
    (0x0041C6B6, 'RECOMP_CALL(sub_0041E3D0);', 'tm_hud_arg_x(esp + 4); RECOMP_CALL(sub_0041E3D0);',
     'void tm_hud_arg_x(uint32_t);'),
] + [
    # Trankroehren: FUN_0041baa0 liest die von sub_0041B530 angelegten
    # x-Positionen (Roehren, Fuellstaende, Blasen) mit Versatz nach links.
    # 0x41C389: die zwei Zahlen ueber den Roehren beim Stufenaufstieg.
    (va, '%s = (int32_t)(int16_t)MEM16(0x%X);' % (reg, g),
     '%s = (int32_t)(int16_t)tm_hud_left((uint32_t)(int32_t)(int16_t)MEM16(0x%X));' % (reg, g),
     'uint32_t tm_hud_left(uint32_t);')
    for va, reg, g in ((0x0041BBCA, 'edx', 0x14DF9E0), (0x0041BC2E, 'ecx', 0x14DF9E4),
                       (0x0041BCBB, 'ecx', 0x14DF9E8), (0x0041C04D, 'ecx', 0x14DF9EC),
                       (0x0041C170, 'ecx', 0x14DF9EC), (0x0041C2B7, 'ecx', 0x14DF9F0),
                       (0x0041C389, 'eax', 0x14DF9E0))
] + [
    # Dieselben Positionen als 32-Bit-Lesestellen (nur das untere Wort = x wird
    # weiterverwendet, als word nach +0x10 des Zeicheneintrags): 0x41BF7E die
    # Blasen in den Roehren (Schleife ueber die Versaetze 0x59C6C0), 0x41BE15
    # ebenfalls in der Roehrenanzeige. Fehlten bis 04.11.2026 (Meldung des
    # Nutzers: Blasen blieben an der alten Stelle).
    (va, '%s = MEM32(0x%X);' % (reg, g), '%s = tm_hud_left(MEM32(0x%X));' % (reg, g),
     'uint32_t tm_hud_left(uint32_t);')
    for va, reg, g in ((0x0041BE15, 'ecx', 0x14DF9EC), (0x0041BF7E, 'edx', 0x14DF9F0))
] + [
    # Waffenfeld und Felder darunter (FUN_00433510): x der vier Feldobjekte
    # (+0x68) mit Versatz, der beim Hineingleiten in den Rucksack auf 0 sinkt.
    (va, 'MEM16(ecx + 0x68) = (uint16_t)(LO16(edx));',
     'MEM16(ecx + 0x68) = (uint16_t)(LO16(tm_hud_slot_x((uint32_t)(int32_t)(int16_t)LO16(edx))));',
     'uint32_t tm_hud_slot_x(uint32_t);')
    for va in (0x004335F8, 0x004337CF, 0x004338AF, 0x00433989)
] + [
    # Glitzern um ein neu belegtes Feld (FUN_0042c190 -> Tabelle 0x97FA60,
    # gezeichnet in FUN_00434c3c): x fest 50/1000 der Breite, wie die Felder
    # im Spiel an den Bildrand.
    (0x0042C45B, 'edx = edx + ecx;', 'edx = tm_hud_left(edx + ecx);', 'uint32_t tm_hud_left(uint32_t);'),
] + [
    # Lebensbalken des Bosses (FUN_0042ddb0): steht am rechten Rand und gleitet
    # von dort herein, wie der Kompass an den echten Bildrand.
    (0x0042F9F6, 'esi = esi - edi;', 'esi = tm_hud_right(esi - edi);', 'uint32_t tm_hud_right(uint32_t);'),
] + [
    # Rucksack: Wertebalken und Symbolreihe (FUN_00433510) gleiten von links,
    # das Fenster (FUN_0042ddb0, Rahmen und Inhalt) von rechts herein. Der
    # Anfang liegt nur in 4:3 ausserhalb des Bilds, daher mit Versatz, der bis
    # zur Endlage auf 0 sinkt. von/nach in 640ern: Tausendstel im Code * 0,64.
    (va, 'edx = edx + eax;', 'edx = tm_hud_slide(edx + eax, %d, %d);' % (von, nach),
     'uint32_t tm_hud_slide(uint32_t, int, int);')
    for va, von, nach in ((0x00433B6E, -69, 214), (0x00433C5C, -69, 214), (0x00433D4A, -69, 214),
                          (0x00433E38, -69, 214), (0x00433F20, -69, 214), (0x00433AD9, -128, 62),
                          (0x0042E313, 768, 438), (0x0042E4D3, 780, 460))
] + [
    # Textausgabe FUN_0041ac70: gibt das groesste Zeilenende zurueck, beginnend
    # bei 0. Links neben dem 4:3-Bereich klebte dadurch ein angehaengter Text
    # ("12" + "/40" in den Wertebalken) an x = 0.
    (0x0041B2B6, 'ecx = MEM32(esp + 0x18);', 'ecx = tm_text_end(eax, MEM32(esp + 0x18));',
     'uint32_t tm_text_end(uint32_t, uint32_t);'),
] + [
    # Lens-Flare-Ringe FUN_00424b80 (Zweig param_8 & 2, Lichter aus FUN_0044b520):
    # Ring i = P + t_i * (C - P) / 128 in die 2D-Liste 0x795860. C kommt aus
    # FUN_00450ec0 als Breite/2, Hoehe/2 (Layout-Patch: 320/240), P aus der
    # Projektion in echten Pixeln. P hier in den 640x480-Raum, dann skaliert
    # der Host die Ringe wie die uebrige 2D-Ebene. Der Stern (Zweig & 1)
    # bleibt in echten Pixeln, daher edi danach wieder echt.
    (va, old, new, 'uint32_t %s(uint32_t);' % fn)
    for va, old, new, fn in (
        (0x00425075, 'esi = esi - ebx;', 'esi = esi - (uint32_t)(int32_t)(int16_t)tm_log_x(ebx);', 'tm_log_x'),
        (0x0042508B, 'esi = esi - edi;', 'esi = esi - (uint32_t)(int32_t)(int16_t)tm_log_y(edi);', 'tm_log_y'),
        (0x00425183, 'edx = MEM32(esp + 0x40);', 'edx = (int32_t)(int16_t)tm_log_x(MEM32(esp + 0x40));', 'tm_log_x'),
        (0x004251A5, 'ebx = MEM32(esp + 0x44);', 'ebx = (int32_t)(int16_t)tm_log_y(MEM32(esp + 0x44));', 'tm_log_y'),
        (0x004251AF, 'ebx = MEM32(esp + 0x40);', 'ebx = (int32_t)(int16_t)tm_log_x(MEM32(esp + 0x40));', 'tm_log_x'),
        (0x004251D0, 'esi = MEM32(esp + 0x44);', 'esi = (int32_t)(int16_t)tm_log_y(MEM32(esp + 0x44));', 'tm_log_y'),
        (0x0042525F, 'edi = esi;', 'edi = MEM32(esp + 0x44);', 'tm_log_y'))
] + [
    # FUN_00425b20: Animationsschritt je nach Breite == 640 (sonst LO-RES-Zweig).
    (0x00425C30, 'eax = MEM32(0xF5B320);', 'eax = tm_ref_width(MEM32(0xF5B320));',
     'uint32_t tm_ref_width(uint32_t);'),
    # Treffer-Blinken FUN_00457e10: Bit 0x40 in +0xE0 wechselt im Original pro
    # Bild (xor). Mit ausgelassenen Bildern bleibt die Figur dann unsichtbar;
    # tm_blink_flags (gamefix.c) setzt das Bit nach Echtzeit. Die Flags des xor
    # liest niemand (0x458D82 test al, al setzt sie neu).
    (0x00458D75, 'MEM32(esi + 0xE0) = MEM32(esi + 0xE0) ^ 0x40u;',
     'MEM32(esi + 0xE0) = tm_blink_flags(MEM32(esi + 0xE0));',
     'uint32_t tm_blink_flags(uint32_t);'),
    # CD-Suche FUN_004262f0 (CD-Wurzel, Filmpfad): GetLogicalDrives liefert
    # keine Laufwerke, das Spiel nimmt den Weg "keine CD" (gamefix.c).
    # Schadenszahlen (SMARTDIGITS, FUN_00518eb0): Position ueber dem Objekt per
    # FUN_0053bb70 in Bildpixeln, gezeichnet aber als 2D (z ~0,013), das der
    # Host aus 640x480 skaliert -> landeten ausserhalb des Bildes. Projektion
    # fuer diesen Aufruf im 640x480-Raum wie beim Mauszeiger (0x42818C).
    (0x00518FE9, 'RECOMP_CALL(sub_0053BB70);',
     'tm_logical_proj(1); RECOMP_CALL(sub_0053BB70); tm_logical_proj(0);',
     'void tm_logical_proj(int);'),
    # Testhilfe Schadenszahlen (gamefix.c tm_digit_test, nur mit TM_DIGIT_TEST).
    # Dazu --laden (gamefix.c tm_load_tick): einmal F12, sobald das Level laeuft.
    (0x004506AC, 'RECOMP_CALL(sub_004021DA);',
     'tm_load_tick(); tm_tile_tick(); if (tm_digit_test()) { PUSH32(esp, 2); PUSH32(esp, 123); PUSH32(esp, MEM32(0x59142C)); '
     'RECOMP_CALL(sub_00401794); esp = esp + 0xCu; } RECOMP_CALL(sub_004021DA);',
     'int tm_digit_test(void); void tm_load_tick(void); void tm_tile_tick(void);'),
    # Spielstand direkt laden (--laden N, gamefix.c): nach dem Einlesen von
    # TECHMAGE.CFG (FUN_0040f4a0) LEVEL/STAGE/MOVIES fuer den Direktstart setzen;
    # F12-Zweig 0x4273F0 laedt sonst fest Platz 10.
    (0x00426681, 'RECOMP_CALL(sub_00401168);', 'RECOMP_CALL(sub_00401168); tm_load_cfg();', 'void tm_load_cfg(void);'),
    (0x004273F0, 'PUSH32(esp, 0xAu);', 'PUSH32(esp, tm_quickload_slot());', 'uint32_t tm_quickload_slot(void);'),
    # Startvideos (SFLOGO, LOGO beim Programmstart) auf Wunsch ueberspringen:
    # MOVIES = 0 nur fuer diese beiden Aufrufe (settings.c, [Spiel] Startvideos).
    (0x0044FD61, 'RECOMP_CALL(sub_00401D4D);', 'tm_startvideos_mark(1); RECOMP_CALL(sub_00401D4D);',
     'void tm_startvideos_mark(int);'),
    (0x0044FD6C, 'RECOMP_CALL(sub_00401D4D);', 'RECOMP_CALL(sub_00401D4D); tm_startvideos_mark(0);',
     'void tm_startvideos_mark(int);'),
    # TechnoMage.ini als Text (settings.c, NOTES "TechnoMage.ini in Textform"):
    # statt fopen("TechnoMage.ini") beim Start (FUN_004262f0) und beim Beenden
    # (FUN_00427c20) fuellt bzw. schreibt der Host dieselben Speicherstellen;
    # Rueckgabe 0 -> das Spiel liest und schreibt die Binaerdatei nicht.
    # FUN_00427c20 hat drei Zweige mit je einem fopen: 0x427E75 (0x59CC5C = 0,
    # der benutzte), 0x427C84 (INI mit Kennung gelesen), 0x427D63 (altes Format);
    # alle drei abgefangen.
    (0x00426337, 'RECOMP_CALL(sub_0053D82A);', 'eax = tm_ini_load();', 'uint32_t tm_ini_load(void);'),
    (0x00427C84, 'RECOMP_CALL(sub_0053D82A);', 'eax = tm_ini_save();', 'uint32_t tm_ini_save(void);'),
    (0x00427D63, 'RECOMP_CALL(sub_0053D82A);', 'eax = tm_ini_save();', 'uint32_t tm_ini_save(void);'),
    (0x00427E75, 'RECOMP_CALL(sub_0053D82A);', 'eax = tm_ini_save();', 'uint32_t tm_ini_save(void);'),
    # Schliessen-Feld: Das Spiel reicht WM_SYSCOMMAND/SC_CLOSE (0x112, wParam
    # 0xF060, winuser.h) in FUN_0052F050 an seinen Handler weiter, ein WM_CLOSE
    # (0x10) entsteht daraus nicht; das Fenster bleibt offen. Wie unter Linux:
    # bei beiden Einstellungen schreiben und beenden (settings.c tm_close_window).
    # Nachricht [esp+8], wParam [esp+12] beim Eintritt.
    (0x0052F050, 'esp = esp - 0x40u;',
     'if (MEM32(esp + 8) == 0x10u || (MEM32(esp + 8) == 0x112u && (MEM32(esp + 12) & 0xFFF0u) == 0xF060u)) '
     'tm_close_window(); esp = esp - 0x40u;',
     'void tm_close_window(void);'),
    (0x004266AE, 'RECOMP_ICALL(MEM32(0x14FE628));', 'eax = tm_cd_drives();', 'uint32_t tm_cd_drives(void);'),
    (0x0042678D, 'RECOMP_ICALL(MEM32(0x14FE628));', 'eax = tm_cd_drives();', 'uint32_t tm_cd_drives(void);'),
    # Gamepad ueber SDL (gamepad.c, NOTES "Schritt 1 Steuerung"):
    # FUN_00537df0: ebx = [esp+0x10] = Aktions-Bits von Tastatur/Joystick auf
    # allen Wegen nach 0x53826B; hier kommen die Bits des Controllers dazu.
    (0x0053826B, 'edx = MEM32(0x8088C0);',
     'ebx = tm_pad_bits(ebx); MEM32(esp + 0x10) = ebx; edx = MEM32(0x8088C0);',
     'uint32_t tm_pad_bits(uint32_t);'),
    # FUN_004262f0: DirectInput-Joystick des Spiels nur ohne SDL-Gamepad oeffnen
    # (Rueckgabe wird nicht benutzt).
    (0x00426A5E, 'RECOMP_CALL(sub_00538480);',
     'if (!tm_pad_enabled()) { RECOMP_CALL(sub_00538480); }', 'int tm_pad_enabled(void);'),
    # FUN_00518ad0: Kraft (x, y) fuer Force Feedback -> Vibration.
    (0x00518C8B, 'RECOMP_CALL(sub_005387B0);',
     'tm_pad_force(MEM32(esp), MEM32(esp + 4)); RECOMP_CALL(sub_005387B0);',
     'void tm_pad_force(uint32_t, uint32_t);'),
    # FUN_00410320: Laufwinkel aus der 8-Richtungen-Tabelle 0x559884; mit
    # ausgelenktem Stick gilt dessen genauer Winkel.
    (0x00411524, 'eax = (int32_t)(int16_t)MEM16(eax * 2 + 0x559884);',
     'eax = tm_pad_angle(eax, (int32_t)(int16_t)MEM16(eax * 2 + 0x559884));',
     'uint32_t tm_pad_angle(uint32_t, uint32_t);'),
    (0x00411606, 'edx = (int32_t)(int16_t)MEM16(edx * 2 + 0x559884);',
     'edx = tm_pad_angle(edx, (int32_t)(int16_t)MEM16(edx * 2 + 0x559884));',
     'uint32_t tm_pad_angle(uint32_t, uint32_t);'),
    # Kamera drehen (Tempo 0x59A4D4): mit dem rechten Stick je nach Ausschlag
    # langsamer, Tasten und Knoepfe unveraendert (gamepad.c).
    (0x00410A33, 'MEM32(0x59A4D4) = esi;', 'esi = tm_pad_camera(esi, edx); MEM32(0x59A4D4) = esi;',
     'uint32_t tm_pad_camera(uint32_t, uint32_t);'),
    (0x00410A48, 'MEM32(0x59A4D4) = esi;', 'esi = tm_pad_camera(esi, 0u - eax); MEM32(0x59A4D4) = esi;',
     'uint32_t tm_pad_camera(uint32_t, uint32_t);'),
    # Hall wie mit EAX (audio.c, [Ton] Hall=an): Das Spiel fragt den
    # EAX-Modus 0x59CAFC nur hier ab. FUN_00429ed0 setzt damit Raumtyp und
    # Nachhallzeit, FUN_00519dd0 nimmt nur bei Modus 3 den Hallanteil der
    # Gegend (Leveldaten +6). Der Wert im Speicher bleibt unveraendert, damit
    # er nicht in TechnoMage.ini landet.
    (0x00429ED1, 'eax = MEM32(0x59CAFC);', 'eax = tm_audio_eax_mode(MEM32(0x59CAFC));',
     'uint32_t tm_audio_eax_mode(uint32_t);'),
    (0x00519DED, 'if (CMP_NE(_flag_a, _flag_b)) goto L_00519DF7;',
     'if (CMP_NE(_flag_a, _flag_b) && tm_audio_eax_mode(MEM32(0x59CAFC)) != 3) goto L_00519DF7;',
     'uint32_t tm_audio_eax_mode(uint32_t);'),
    # Einstellungsmenue im Hauptmenue (menu.c): Hauptmenue-Tabelle und
    # Rueckrufe tauschen (FUN_005241f0 bzw. Rueckkehr in FUN_00525090), eigene
    # Text-IDs in der Textsuche FUN_00418210 (Zweig "nicht gefunden").
    (0x00524422, 'RECOMP_CALL(sub_00401393);',
     'tm_menu_main_args(esp); RECOMP_CALL(sub_00401393); tm_menu_main_after();',
     'void tm_menu_main_args(uint32_t); extern void tm_menu_main_after(void);'),
    (0x00525645, 'RECOMP_CALL(sub_00401393);',
     'tm_menu_main_args(esp); RECOMP_CALL(sub_00401393); tm_menu_main_after();',
     'void tm_menu_main_args(uint32_t); extern void tm_menu_main_after(void);'),
    (0x004182C9, 'eax = 0;', 'eax = tm_menu_text(MEM32(esp + 8));', 'uint32_t tm_menu_text(uint32_t);'),
    # Hauptmenue FUN_00525090: Lautstaerken aus den Optionen statt 0x7F (gamefix.c).
    (0x005250AC, 'RECOMP_CALL(sub_0040229D);', 'tm_menu_volumes(esp); RECOMP_CALL(sub_0040229D);',
     'void tm_menu_volumes(uint32_t);'),
    # Neue Menues (ui.c, NOTES "Neue Menues"): Menuesystem, Titelbild und
    # Speichern/Laden in der Hauptschleife FUN_0044fc50.
    # Kamerafahrt durch Dreamertown hinter dem Hauptmenue (stadt.c): Die Stadt
    # laeuft als gewoehnlicher Abschnitt, aber ohne Held und Anzeige.
    (0x004502FC, 'RECOMP_CALL(sub_0040100F);', 'RECOMP_REGS_OUT(); if (!tm_stadt_frame()) { RECOMP_CALL(sub_0040100F); }',
     'int tm_stadt_frame(void);'),
    (0x004504E3, 'RECOMP_CALL(sub_004012E4);', 'if (!tm_stadt_on()) { RECOMP_CALL(sub_004012E4); }',
     'int tm_stadt_on(void);'),   # Rucksack, Waffenfelder
    (0x00450642, 'RECOMP_CALL(sub_00401172);', 'RECOMP_REGS_OUT(); if (!tm_stadt_camera()) { RECOMP_CALL(sub_00401172); }',
     'int tm_stadt_camera(void);'),
    (0x0045064C, 'RECOMP_CALL(sub_00401A50);', 'if (!tm_stadt_on()) { RECOMP_CALL(sub_00401A50); }',
     'int tm_stadt_on(void);'),   # Automap
    (0x00450656, 'RECOMP_CALL(sub_0040219E);', 'if (!tm_stadt_on()) { RECOMP_CALL(sub_0040219E); }',
     'int tm_stadt_on(void);'),   # Ausloeser
    (0x0045065B, 'RECOMP_CALL(sub_00401FA0);', 'if (!tm_stadt_on()) { RECOMP_CALL(sub_00401FA0); }',
     'int tm_stadt_on(void);'),   # Gespraeche
    (0x00450660, 'RECOMP_CALL(sub_0040166D);', 'if (!tm_stadt_on()) { RECOMP_CALL(sub_0040166D); }',
     'int tm_stadt_on(void);'),   # Zeitgeber
    (0x0045066A, 'RECOMP_CALL(sub_0040223E);', 'if (!tm_stadt_on()) { RECOMP_CALL(sub_0040223E); }',
     'int tm_stadt_on(void);'),   # Dialogfenster
    (0x004506C0, 'RECOMP_CALL(sub_004025EF);', 'if (!tm_stadt_on()) { RECOMP_CALL(sub_004025EF); }',
     'int tm_stadt_on(void);'),   # Umhang
    (0x004506EB, 'RECOMP_CALL(sub_004022B6);', 'if (!tm_stadt_on()) { RECOMP_CALL(sub_004022B6); }',
     'int tm_stadt_on(void);'),   # Statusanzeige
    (0x0045015D, 'RECOMP_CALL(sub_00402153);', 'RECOMP_REGS_OUT(); if (!tm_ui_frame()) { RECOMP_CALL(sub_00402153); }',
     'int tm_ui_frame(void);'),
    (0x004502D7, 'RECOMP_CALL(sub_00401F41);', 'RECOMP_REGS_OUT(); if (!tm_ui_title()) { RECOMP_CALL(sub_00401F41); }',
     'int tm_ui_title(void);'),
    (0x004502C9, 'RECOMP_CALL(sub_0040222A);', 'RECOMP_REGS_OUT(); if (!tm_ui_saveload()) { RECOMP_CALL(sub_0040222A); }',
     'int tm_ui_saveload(void);'),
    (0x004504D6, 'RECOMP_CALL(sub_0040222A);', 'RECOMP_REGS_OUT(); if (!tm_ui_saveload()) { RECOMP_CALL(sub_0040222A); }',
     'int tm_ui_saveload(void);'),
    # Blinkendes "Pause" (OPT_PAUSE, FUN_0041baa0): nicht hinter den neuen Menues.
    (0x0041C79A, 'if (TEST_Z(_flag_a, _flag_b)) goto L_0041C817;',
     'if (TEST_Z(_flag_a, _flag_b) || tm_ui_active()) goto L_0041C817;', 'int tm_ui_active(void);'),
    # Dialogfenster (FUN_00418db0): Taste statt Pfeil unten rechts (tasten.c).
    (0x00419679, 'MEM32(0x59DE10) = ebx;', 'MEM32(0x59DE10) = ebx; tm_keys_dialog(ebx);',
     'void tm_keys_dialog(uint32_t);'),
    # Pausemenue (FUN_0044fc50): Tabelle und Rueckrufe tauschen (menu.c).
    (0x0045046A, 'RECOMP_CALL(sub_00401393);', 'tm_menu_pause_args(esp); RECOMP_CALL(sub_00401393);',
     'void tm_menu_pause_args(uint32_t);'),
    # FUN_00413870 (Treffer am Spieler) setzt die Schutzzeit: Vibration.
    (0x00413958, 'MEM16(eax + 0x100) = (uint16_t)(0x2D0u);',
     'MEM16(eax + 0x100) = (uint16_t)(0x2D0u); tm_pad_hit();', 'void tm_pad_hit(void);'),
    # Fehler des Originalspiels (origfix.c, NOTES "Fehler des Originalspiels"),
    # jeweils am Funktionsanfang, nach TechnoMageRecomp (MIT).
    # Turm: Ereignis eines Gebiets (Name = erstes Argument), Kampf um die Schluessel.
    (0x004DF260, 'eax = MEM32(0x563C70);', 'tm_fix_tower_event(MEM32(esp + 4)); eax = MEM32(0x563C70);',
     'void tm_fix_tower_event(uint32_t);'),
    # Abschnitt im Turm bzw. in Dreamertown betreten: Zeitgeber nach dem Laden.
    (0x004DDE20, 'esp = esp - 0xCu;', 'tm_fix_timers(1); esp = esp - 0xCu;', 'void tm_fix_timers(int);'),
    (0x0047A370, '/* test MEM32(0x563C84), 0x00010000u */',
     'tm_fix_timers(0); /* test MEM32(0x563C84), 0x00010000u */', 'void tm_fix_timers(int);'),
    # Fenster-Nachrichten (Nachricht = zweites Argument): Maustaste ohne Mausbewegung.
    (0x00426CC0, 'eax = MEM32(esp + 0x8);', 'eax = tm_fix_message(MEM32(esp + 0x8));',
     'uint32_t tm_fix_message(uint32_t);'),
    # Eingabe je Bild: Maustasten, Kameratasten im Rennen, haengender Schlag
    # (dann FUN_0052a700(0): Anzeige der Ladung beenden).
    (0x00428030, 'PUSH32(esp, ecx);',
     'if (tm_fix_input()) { PUSH32(esp, 0); RECOMP_CALL(sub_0040146A); esp = esp + 4; } PUSH32(esp, ecx);',
     'int tm_fix_input(void);'),
    # Kaeferrennen: Lenkung unabhaengig von der Bildrate.
    (0x00410320, 'esp = esp - 0x14u;', 'tm_fix_race(); esp = esp - 0x14u;', 'void tm_fix_race(void);'),
    # Mine: Ventilator (erstes Argument); FUN_0051b2c0 beendet das Bild der Fluegel.
    (0x00474FC0, 'PUSH32(esp, ebx);',
     '{ uint32_t _pic = tm_fix_fan(MEM32(esp + 4)); if (_pic) { PUSH32(esp, _pic); RECOMP_CALL(sub_00401E51); '
     'esp = esp + 4; } } PUSH32(esp, ebx);', 'uint32_t tm_fix_fan(uint32_t);'),
    (0x00475005, 'MEM8(esi + 0x8C) = (uint8_t)(LO8(eax));',
     'MEM8(esi + 0x8C) = (uint8_t)(LO8(eax)); tm_fix_fan_blown(esi);', 'void tm_fix_fan_blown(uint32_t);'),
]


# 2D-Layout in 640x480 (Phase 5, Schritt 4, Variante a): Lesestellen der
# Viewport-Groesse 0xF5B320/0xF5B324 werden zu tm_ref_width/tm_ref_height
# (bei eigener Aufloesung 640/480). Der Host skaliert die 2D-Zeichenbefehle
# danach gleichmaessig (d3dhook.c). Ausgenommen sind Funktionen, die fuer die
# 3D-Darstellung die echte Groesse brauchen oder schon oben gepatcht sind.
# Die Bildschirm-Effekte aus FUN_00423dd0 (Iris-Blende sub_00423BF0/sub_004242B0,
# Abdunkeln sub_004240BA, Blitz sub_00424710) zeichnen 2D-Flaechen und laufen
# deshalb im 640x480-Raum; d3dhook.c zieht ihre Raender bis an den Bildrand.
LAYOUT_SIZE = {0xF5B320: 'tm_ref_width', 0xF5B324: 'tm_ref_height'}
LAYOUT_EXCLUDE = {
    0x0052C95D, 0x0052B8F0,              # Bildmitte 0x14FC7A0/A4 (Zittern)
    0x0040FAC0, 0x00425B20,              # oben gepatcht (Zoom, Effekte)
    0x0045AB99, 0x0050DCA3, 0x0051C097, 0x0052C228,   # Sprite-Groesse (oben)
    0x00424920,                          # Leuchten (Glow-Tabelle Breite/320)
}
# Einzelne Lesestellen mit echter Groesse in sonst umgestellten Funktionen.
LAYOUT_EXCLUDE_SITES = {
    0x0041B800, 0x0041B80B,              # sub_0041B530: 3D-Clip-Grenzen (FUN_0040c0a0)
    0x0044BC0A, 0x0044BC23,              # FUN_0044b520: Licht im Bild? (echte Pixel, Partikel)
    0x0051D3B0, 0x0051D3CA,              # FUN_0051d310: Teleporter im Bild? (echte Pixel, Partikel)
}


def layout_sites(md, code, cs, byaddr):
    """Adressen aller Befehle, die 0xF5B320/24 lesen, je Funktion (Katalog)."""
    starts = sorted(byaddr)
    md.skipdata = True
    sites = {}
    for ins in md.disasm(code, cs):
        if ins.id == 0 or not ins.operands:
            continue
        for k, op in enumerate(ins.operands):
            if op.type == X86_OP_MEM and op.mem.base == 0 and op.mem.index == 0 \
                    and (op.mem.disp & 0xFFFFFFFF) in LAYOUT_SIZE:
                if k == 0 and ins.mnemonic.startswith('mov'):
                    continue                        # Schreibzugriff
                i = bisect.bisect_right(starts, ins.address) - 1
                fn = starts[i] if i >= 0 else 0
                if fn not in LAYOUT_EXCLUDE and ins.address not in LAYOUT_EXCLUDE_SITES:
                    sites[ins.address] = fn
    md.skipdata = False
    return sites


ADDR_COMMENT = re.compile(r'/\* 0x([0-9A-F]{8}):')


def apply_layout_patches(bodies, sites):
    out, done = [], set()
    for body, addr, name in bodies:
        if not any('0x%08X:' % a in body for a in sites):   # schneller Vorfilter
            out.append((body, addr, name))
            continue
        lines, cur = body.split('\n'), None
        for k, line in enumerate(lines):
            m = ADDR_COMMENT.search(line)
            if m:
                cur = int(m.group(1), 16)
            if cur in sites:
                for g, fn in LAYOUT_SIZE.items():
                    for w in ('MEM32', 'MEM16'):
                        old = '%s(0x%X)' % (w, g)
                        if old in line and ('%s = ' % old) not in line:
                            line = line.replace(old, '%s(%s)' % (fn, old))
                            done.add(cur)
                lines[k] = line
        body = '\n'.join(lines)
        if any(fn + '(' in body for fn in LAYOUT_SIZE.values()):
            body = ''.join('extern uint32_t %s(uint32_t);\n' % fn for fn in LAYOUT_SIZE.values()) + body
        out.append((body, addr, name))
    print('[*] 2D-Layout-Patches: %d von %d Lesestellen' % (len(done), len(sites)))
    return out


def apply_host_patches(bodies):
    out, done = [], set()
    for body, addr, name in bodies:
        protos = []
        for va, old, new, proto in HOST_PATCHES:
            tag = '%s /* 0x%08X:' % (old, va)
            n = body.count(tag)
            if n == 0:
                continue
            if n != 1:
                sys.exit('Host-Patch 0x%08X: %d Treffer in %s' % (va, n, name))
            body = body.replace(tag, '%s /* 0x%08X:' % (new, va))
            done.add(va)
            if proto not in protos:
                protos.append(proto)
        if protos:
            body = ''.join('extern %s\n' % p for p in protos) + body
        out.append((body, addr, name))
    missing = [va for va, *_ in HOST_PATCHES if va not in done]
    if missing:
        sys.exit('Host-Patches ohne Treffer: ' + ', '.join('0x%08X' % va for va in missing))
    print('[*] Host-Patches: %d angewendet' % len(done))
    return out


def apply_step_patches(bodies):
    """Vor jedem "Zeitschritt * K >> n" den Wert so aendern, dass die Summe
    ueber die Bilder nicht von der Bildrate abhaengt (tempo.c). Stellen:
    scripts/step_sites.txt, erzeugt von scripts/step_sites.py."""
    sites = {}
    with open(os.path.join(_HERE, 'scripts', 'step_sites.txt'), encoding='utf-8') as f:
        for line in f:
            if line.strip() and not line.startswith('#'):
                va, reg, n, *rest = line.split()
                sites['0x' + va] = (reg, int(n), 'tm_tempo_part' + ('_div' if 'Division' in rest else ''))
    pat = re.compile(r'if \((\d+)u\) _cf = \(\(\((e[a-ds][xip]|ebp)\) >> \d+\) & 1u\);'
                     r' /\* (0x[0-9A-F]{8}): sar ')
    done = set()

    def repl(m):
        site = sites.get(m[3])
        if not site:
            return m[0]
        if site[:2] != (m[2], int(m[1])):
            sys.exit('Schritt-Patch %s passt nicht zum Lift' % m[3])
        done.add(m[3])
        return '%s = %s(%s, %d); %s' % (m[2], site[2], m[2], site[1], m[0])

    out = []
    for body, addr, name in bodies:
        new = pat.sub(repl, body)
        if new != body:
            new = ('extern uint32_t tm_tempo_part(uint32_t, int);\n'
                   'extern uint32_t tm_tempo_part_div(uint32_t, int);\n' + new)
        out.append((new, addr, name))
    missing = sorted(set(sites) - done)
    if missing:
        sys.exit('Schritt-Patches ohne Treffer: ' + ', '.join(missing[:20]))
    print('[*] Schritt-Patches: %d angewendet' % len(done))
    return out


def load():
    info = analyze_pe(EXE)
    pe = pefile.PE(EXE, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    mapped = pe.get_memory_mapped_image()
    # Alle Code-Sektionen: .text (0x401000) und _GMCODE (0x554000) liegen
    # lueckenlos hintereinander.
    secs = [s for s in pe.sections if s.Characteristics & 0x20000000]
    cs = base + min(s.VirtualAddress for s in secs)
    ce = base + max(s.VirtualAddress + s.Misc_VirtualSize for s in secs)
    code = bytes(mapped[cs - base:ce - base])

    def read32(va):
        o = va - base
        return int.from_bytes(mapped[o:o + 4], 'little') if 0 <= o <= len(mapped) - 4 else None

    cat = json.load(open(CATALOG))['functions']
    byaddr = {f['address']: f for f in cat if cs <= f['address'] < ce}
    seeded = set()
    if os.path.exists(SEEDS):
        seeded = {int(x, 0) if isinstance(x, str) else x for x in json.load(open(SEEDS))}
    # Bewiesene Einstiege: Entry Point, Seeds, alles was per CALL erreicht wird,
    # und die Ziele der ILT-Thunks (jeder Slot springt auf einen Funktionsanfang).
    proven = {base + pe.OPTIONAL_HEADER.AddressOfEntryPoint} | seeded
    for f in cat:
        proven.update(f.get('calls_to', ()))
    for va in range(ILT_LO, ILT_HI, 5):
        o = va - cs
        if code[o] == 0xE9:
            proven.add((va + 5 + int.from_bytes(code[o + 1:o + 5], 'little', signed=True)) & 0xFFFFFFFF)
    missing = sorted(a for a in seeded if a not in byaddr)
    if missing:
        sys.exit('Seeds fehlen im Katalog: ' + ', '.join('0x%X' % a for a in missing))
    return info, cs, ce, code, read32, byaddr, proven


def main():
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    md.detail = True
    info, cs, ce, code, read32, byaddr, proven = load()
    print('[*] Code 0x%08X-0x%08X, %d Katalogeintraege, %d bewiesene Einstiege'
          % (cs, ce, len(byaddr), len(proven & set(byaddr))))

    os.makedirs(OUT, exist_ok=True)
    for fn in os.listdir(OUT):
        os.remove(os.path.join(OUT, fn))

    patches = code_patches(md, code, cs)
    print('[*] selbstmodifizierte Code-Felder: %d%s' % (
        len(patches), (' (' + ', '.join('0x%X' % p for p in sorted(patches)[:10]) + ')') if patches else ''))

    # precise_carry: adc/sbb lesen den echten Carry der vorherigen Operation
    # (hardware-korrekt; Entscheidung Phase 3, siehe NOTES.md).
    lifter = Lifter(iat_map=build_iat_map(info), lifted=set(byaddr),
                    patch_sites=patches, precise_carry=True)
    entry_set = proven & set(byaddr)
    entries, chunk, errors = [], [], 0
    t0 = time.time()
    for n, addr in enumerate(sorted(byaddr)):
        name = 'sub_%08X' % addr
        try:
            ind = {}
            insns, leaders = descend(md, code, cs, ce, addr, entry_set,
                                     read32=read32, indirect=ind)
            body = (lift_function_linear(lifter, name, insns, leaders, addr,
                                         indirect_targets=ind.get('targets'))
                    if insns else 'void %s(void) { }\n' % name)
        except Exception as e:                              # noqa: BLE001
            body = '/* ERROR %s: %s */\nvoid %s(void) {}\n' % (name, e, name)
            errors += 1
        chunk.append((body, addr, name))
        entries.append((addr, name))
        if (n + 1) % 1000 == 0:
            print('[*] %d/%d (%d Fehler, %.0fs)' % (n + 1, len(byaddr), errors, time.time() - t0),
                  flush=True)

    chunk = propagate_nonlocal_exits(chunk)
    chunk = apply_host_patches(chunk)
    chunk = apply_step_patches(chunk)
    chunk = apply_layout_patches(chunk, layout_sites(md, code, cs, byaddr))
    idx = 0
    for k in range(0, len(chunk), SPLIT):
        write_chunk(OUT, idx, chunk[k:k + SPLIT])
        idx += 1

    with open(os.path.join(OUT, 'recomp_funcs.h'), 'w', newline='\n') as f:
        f.write('/* TechnoMage - AUTO-GENERATED by run_lift.py - DO NOT EDIT */\n'
                '#pragma once\n#include <stdint.h>\n\n')
        for _, n in entries:
            f.write('void %s(void);\n' % n)
    with open(os.path.join(OUT, 'recomp_dispatch.c'), 'w', newline='\n') as f:
        f.write('/* TechnoMage - AUTO-GENERATED by run_lift.py - DO NOT EDIT */\n'
                '#include "recomp_types.h"\n#include "recomp_funcs.h"\n\n'
                'const recomp_dispatch_entry_t recomp_dispatch_table[] = {\n')
        for a, n in sorted(entries):
            f.write('    { 0x%08Xu, %s },\n' % (a, n))
        f.write('};\nconst uint32_t recomp_dispatch_count = %d;\n' % len(entries))

    lines, unimpl, todo = 0, collections.Counter(), collections.Counter()
    for fn in os.listdir(OUT):
        for line in open(os.path.join(OUT, fn), encoding='utf-8', errors='replace'):
            lines += 1
            if 'UNIMPLEMENTED:' in line:
                unimpl[line.split('UNIMPLEMENTED:')[1].split()[0]] += 1
            if 'RECOMP_TODO' in line:
                todo[line.strip()[:80]] += 1
    stats = {'functions': len(entries), 'errors': errors, 'files': idx, 'lines': lines,
             'unimplemented': dict(unimpl), 'todo': sum(todo.values()),
             'self_modified_fields': sorted(patches)}
    json.dump(stats, open(STATS, 'w'), indent=1)
    print('=' * 60)
    print('  %d Funktionen gelifted, %d Fehler, %d Dateien, %s Zeilen, %.0fs'
          % (len(entries), errors, idx, format(lines, ','), time.time() - t0))
    if unimpl:
        print('  UNIMPLEMENTED: ' + ', '.join('%s x%d' % kv for kv in unimpl.most_common()))
    print('=' * 60)
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
