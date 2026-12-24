"""Texturseiten und Schriften aus einer TechnoMage-TPL als PNG exportieren.

Format (NOTES "Schrift / Textdarstellung", FUN_00428600 / FUN_00417790):
  0x000  int32 Seitenanzahl n
  0x004  256 x RGB Palette (Magenta = transparent)
  0x800  n Seiten 256x256 mit 8 Bit (Palettenindex)
         n Seiten 256x256 mit 16 Bit, ARGB1555 (am Bild geprueft)
         danach tplRAM (Namen, Sprites, ..., als letzter Block die Schriften)
Texturseite einer Schrift = Byte 0x10 + Byte 0x11 des Datensatzes (FUN_0041ac70).

Aufruf: python -I tpl_export.py <datei.TPL> <ausgabeordner>
"""
import os, struct, sys
from PIL import Image, ImageDraw

SIDE = 256
ZOOM = 4


def page16(raw):
    out = bytearray()
    for v in struct.unpack('<%dH' % (len(raw) // 2), raw):
        out += bytes((((v >> 10) & 31) * 255 // 31, ((v >> 5) & 31) * 255 // 31,
                      (v & 31) * 255 // 31, 255 if v & 0x8000 else 0))
    return Image.frombytes('RGBA', (SIDE, SIDE), bytes(out))


def record_size(d, o):
    n = struct.unpack_from('<H', d, o + 0x14)[0]
    return 0x130 + 5 * n + ((4 - (n & 3)) & 3)


def font_block(d):
    """Der Schriftblock ist der letzte Block: int32 Anzahl, dann die Datensaetze
    bis kurz vor das Dateiende (Canyon.TPL: 8 Byte Rest). Von hinten den Anfang
    suchen, an dem das aufgeht und die Namen lesbar sind."""
    for start in range(len(d) - 0x134, max(0, len(d) - 0x40000), -4):
        c = struct.unpack_from('<i', d, start)[0]
        if not 1 <= c <= 16:
            continue
        o, ok = start + 4, True
        for _ in range(c):
            name = d[o:o + 16].split(b'\0')[0]
            if o + 0x130 > len(d) or not name or not all(0x20 < ch < 0x7F for ch in name):
                ok = False
                break
            o += record_size(d, o)
        if ok and len(d) - 16 <= o <= len(d):
            return start
    return None


def fonts(d):
    start = font_block(d)
    if start is None:
        return []
    o, res = start + 4, []
    for _ in range(struct.unpack_from('<i', d, start)[0]):
        n = struct.unpack_from('<H', d, o + 0x14)[0]
        base = o + 0x130
        res.append(dict(name=d[o:o + 16].split(b'\0')[0].decode('latin-1'),
                        page=d[o + 0x10] + d[o + 0x11], lh=d[o + 0x13], n=n,
                        cmap=d[o + 0x30:o + 0x130],
                        cols=[d[base + k * n:base + (k + 1) * n] for k in range(5)]))  # u, v, Breite, Hoehe, y-Versatz
        o += record_size(d, o)
    return res


def main():
    src, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    d = open(src, 'rb').read()
    n = struct.unpack_from('<i', d, 0)[0]
    p16 = 0x800 + n * SIDE * SIDE
    pages = [page16(d[p16 + i * 131072:p16 + (i + 1) * 131072]) for i in range(n)]
    for i, im in enumerate(pages):
        im.save(os.path.join(out, 'seite_%02d.png' % i))
    print('%s: %d Seiten exportiert' % (os.path.basename(src), n))

    for f in fonts(d):
        u, v, w, h, yo = f['cols']
        print('Schrift %-12s %3d Zeichen, Zeilenhoehe %2d, Seite %d' % (f['name'], f['n'], f['lh'], f['page']))
        if f['page'] >= n:
            print('  Seite fehlt in dieser Datei')
            continue
        gl = [g for g in range(f['n']) if h[g]]
        box = (min(u[g] for g in gl), min(v[g] for g in gl),
               max(u[g] + w[g] for g in gl), max(v[g] + h[g] for g in gl))
        bg = Image.new('RGBA', (SIDE, SIDE), (40, 40, 40, 255))
        bg.alpha_composite(pages[f['page']])
        crop = bg.crop(box)
        big = crop.resize((crop.width * ZOOM, crop.height * ZOOM), Image.NEAREST)
        big.save(os.path.join(out, 'schrift_%s_x%d.png' % (f['name'], ZOOM)))
        dr = ImageDraw.Draw(big)
        for g in gl:
            x, y = (u[g] - box[0]) * ZOOM, (v[g] - box[1]) * ZOOM
            dr.rectangle((x, y, x + w[g] * ZOOM - 1, y + h[g] * ZOOM - 1), outline=(255, 0, 255, 255))
        big.save(os.path.join(out, 'schrift_%s_x%d_rahmen.png' % (f['name'], ZOOM)))
        with open(os.path.join(out, 'schrift_%s.txt' % f['name']), 'w', encoding='utf-8') as t:
            t.write('Zeichen  Glyphe  u   v   Breite Hoehe yVersatz\n')
            for c in range(256):
                g = f['cmap'][c]
                if g or c == 0x20:
                    t.write('%-7r  %5d  %3d %3d %5d %5d %5d\n'
                            % (bytes([c]).decode('cp1252', 'replace'), g, u[g], v[g], w[g], h[g], yo[g]))


if __name__ == '__main__':
    main()
