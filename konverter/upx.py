"""TechnoMage.exe entpacken: Die Datei ist mit UPX 1.07 verkleinert.

Uebertragen nach Python aus TechnoMageRecomp, recomp/crates/rc-unpack/src/lib.rs
(MIT, Copyright (c) 2026 GameRecomp, siehe Lizenzen/TechnoMageRecomp.txt). Das
Ergebnis entspricht "upx -d". Unterstuetzt nur, was diese eine Datei benutzt:
PE32, NRV2D mit 32-Bit-Puffer (Methode 5), Filter 0x26.
"""
import struct
import zlib

from sprache import T

KOPF, SEKTION = 0xF8, 40


class Fehler(Exception):
    pass


def le32(b, o):
    return struct.unpack_from('<I', b, o)[0]


def put32(b, o, v):
    struct.pack_into('<I', b, o, v & 0xFFFFFFFF)


def auf(v, a):
    return -(-v // a) * a


def nrv2d(src, laenge):
    """UCL NRV2D, Bitpuffer 32 Bit little endian."""
    dst = bytearray()
    pos = bb = bc = 0
    letzter = 1

    def bit():
        nonlocal pos, bb, bc
        if bc:
            bc -= 1
        else:
            bb = le32(src, pos)
            pos += 4
            bc = 31
        return (bb >> bc) & 1

    while True:
        while bit():
            dst.append(src[pos])
            pos += 1
        ab = 1
        while True:
            ab = ab * 2 + bit()
            if bit():
                break
            ab = (ab - 1) * 2 + bit()
        if ab == 2:
            ab = letzter
            n = bit()
        else:
            ab = ((ab - 3) * 256 + src[pos]) & 0xFFFFFFFF
            pos += 1
            if ab == 0xFFFFFFFF:
                break
            n = ~ab & 1
            ab = letzter = (ab >> 1) + 1
        n = n * 2 + bit()
        if n == 0:
            n = 1
            while True:
                n = n * 2 + bit()
                if bit():
                    break
            n += 2
        n += (ab > 0x500) + 1
        von = len(dst) - ab
        if von < 0 or len(dst) + n > laenge:
            raise Fehler(T('Daten beschaedigt', 'Data damaged'))
        if ab >= n:
            dst += dst[von:von + n]
        else:
            for i in range(n):
                dst.append(dst[von + i])
    if pos != len(src) or len(dst) != laenge:
        raise Fehler(T('Daten beschaedigt', 'Data damaged'))
    return dst


def filter_zurueck(b, zusatz, marke):
    """Ziele von call/jmp wurden zum Packen absolut gespeichert."""
    i, ende = 0, len(b) - 5
    while i < ende:
        if b[i] in (0xE8, 0xE9) and b[i + 1] == marke:
            v = struct.unpack_from('>I', b, i + 1)[0] - i - 1 - zusatz - (marke << 24)
            put32(b, i + 1, v)
            i += 5
        else:
            i += 1


def nulltext(b, o):
    return bytes(b[o:b.index(0, o)])


def importe(o, kopf, extra, rvamin, upx2, upx2_va, ih_import):
    verz = le32(kopf, 120 + 8)
    liste, namen = le32(o, extra), le32(o, extra + 4)
    quelle = upx2[ih_import - upx2_va:]
    # Laenge aller DLL-Namen: dahinter beginnen die Funktionsnamen
    p, summe = liste, 0
    while le32(o, p):
        summe += len(nulltext(quelle, le32(o, p))) + 1
        p += 8
        while o[p]:
            p += {1: 2 + len(nulltext(o, p + 1)) if o[p] == 1 else 0, 0xFF: 3}.get(o[p], 5)
        p += 1
    im, dll = verz - rvamin, namen - rvamin
    start = fn = dll + auf(summe, 2)
    p = liste
    while le32(o, p):
        name = nulltext(quelle, le32(o, p)) + b'\0'
        iat = le32(o, p + 4) + rvamin
        o[dll:dll + len(name)] = name
        put32(o, im + 12, dll + rvamin)
        put32(o, im + 16, iat)
        dll += len(name)
        neu = iat - rvamin
        p += 8
        while o[p]:
            if o[p] == 1:
                name = nulltext(o, p + 1) + b'\0'
                if (fn - start) & 1:
                    fn -= 1
                o[fn + 2:fn + 2 + len(name)] = name
                put32(o, neu, fn + rvamin)
                fn += 2 + len(name)
                p += 1 + len(name)
            elif o[p] == 0xFF:
                put32(o, neu, struct.unpack_from('<H', o, p + 1)[0] | 0x80000000)
                p += 3
            else:
                put32(o, neu, le32(quelle, le32(o, p + 1)))
                p += 5
            neu += 4
        put32(o, neu, 0)
        p += 1
        im += 20
    return extra + 8


def relokationen(o, kopf, extra, rvamin):
    verz = le32(kopf, 120 + 40)
    basis = le32(kopf, 52)
    fix, art = le32(o, extra), o[extra + 4]
    if art & 6:
        raise Fehler(T('16-Bit-Relokationen', '16-bit relocations'))
    orte, pc = [], -4
    while o[fix]:
        d = o[fix]
        if d < 0xF0:
            fix += 1
        else:
            d = (d & 15) * 0x10000 + struct.unpack_from('<H', o, fix + 1)[0]
            fix += 3
            if d == 0:
                d = le32(o, fix)
                fix += 4
        pc += d
        orte.append(pc)
    for q in orte:
        put32(o, q, struct.unpack_from('>I', o, q)[0] + basis + rvamin)
    aus, seiten = bytearray(), {}
    for q in sorted(orte):
        seiten.setdefault((q + rvamin) & ~0xFFF, []).append(0x3000 | (q + rvamin) & 0xFFF)
    for seite, eintraege in sorted(seiten.items()):
        if len(eintraege) & 1:
            eintraege.append(0)
        aus += struct.pack('<2I%dH' % len(eintraege), seite, 8 + 2 * len(eintraege), *eintraege)
    o[verz - rvamin:verz - rvamin + len(aus)] = aus
    put32(kopf, 120 + 44, len(aus))


def entpacken(datei):
    pe = le32(datei, 0x3C)
    ih = datei[pe:pe + KOPF]
    zahl = struct.unpack_from('<H', ih, 6)[0]
    sekt = [struct.unpack_from('<III', datei, pe + KOPF + SEKTION * i + 12) for i in range(zahl)]
    ph = datei.find(b'UPX!', sekt[1][2] - 64, sekt[1][2] + 1024)
    if datei[pe + KOPF:pe + KOPF + 3] != b'UPX' or ph < 0:
        raise Fehler(T('nicht mit UPX gepackt', 'not packed with UPX'))
    version, form, methode = datei[ph + 4:ph + 7]
    if form != 9 or methode != 5 or datei[ph + 28] != 0x26 or version < 10:
        raise Fehler(T('unbekannte UPX-Fassung', 'unknown UPX version'))
    u_pruef, c_pruef, u_len, c_len = struct.unpack_from('<4I', datei, ph + 8)
    gepackt = datei[ph + 32:ph + 32 + c_len]
    if zlib.adler32(gepackt) != c_pruef:
        raise Fehler(T('Pruefsumme der gepackten Daten', 'checksum of the packed data'))
    o = nrv2d(gepackt, u_len)
    if zlib.adler32(o) != u_pruef:
        raise Fehler(T('Pruefsumme der entpackten Daten', 'checksum of the unpacked data'))

    ab = le32(o, u_len - 4)
    kopf = bytearray(o[ab:ab + KOPF])
    zahl = struct.unpack_from('<H', kopf, 6)[0]
    tabelle = bytes(o[ab + KOPF:ab + KOPF + SEKTION * zahl])
    neu = [struct.unpack_from('<III', tabelle, SEKTION * i + 12) for i in range(zahl)]
    extra = ab + KOPF + SEKTION * zahl
    rvamin = neu[0][0]
    code, laenge = le32(kopf, 44) - rvamin, le32(kopf, 28)
    teil = o[code:code + laenge]
    filter_zurueck(teil, code, datei[ph + 29])
    o[code:code + laenge] = teil

    ohne_reloc = struct.unpack_from('<H', ih, 22)[0] & 1
    if ohne_reloc:
        struct.pack_into('<H', kopf, 22, struct.unpack_from('<H', kopf, 22)[0] | 1)
        kopf[120 + 40:120 + 48] = bytes(8)
    upx2 = datei[sekt[2][2]:sekt[2][2] + sekt[2][1]]
    extra = importe(o, kopf, extra, rvamin, upx2, sekt[2][0], le32(ih, 120 + 8))
    if not ohne_reloc and le32(kopf, 120 + 44):
        relokationen(o, kopf, extra, rvamin)

    for d in (6, 12, 11):                   # Debug, IAT, gebundene Importe
        kopf[120 + 8 * d:128 + 8 * d] = bytes(8)
    ausr = le32(kopf, 60)
    put32(kopf, 84, auf(pe + KOPF + SEKTION * zahl, ausr))
    put32(kopf, 88, 0)
    aus = bytearray(datei[:pe]) + kopf + tabelle
    aus += bytes(next(r for _, _, r in neu if r) - len(aus))
    for va, groesse, roh in neu:
        if roh:
            aus += o[va - rvamin:va - rvamin + auf(groesse, ausr)]
    return bytes(aus)
