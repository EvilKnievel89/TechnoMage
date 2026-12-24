#!/usr/bin/env python3
"""
Knopfbilder fuer Xbox- und PlayStation-Controller (src/host/tasten.c, NOTES
"Tastenanzeige nach Geraet"). Alle Bilder werden hier gezeichnet, keine
fremden Vorlagen.

Ausgabe:
  <spielordner>\\menue\\knoepfe.tga
      Bildtafel fuer die neuen Menues (ui.c): 7 Spalten x 4 Zeilen, Zelle
      KNOPF_W x KNOPF_H mal 8; Zeilen 0/1 Xbox, 2/3 PlayStation, Reihenfolge
      wie K_A.. in gamepad.c (KEYS).
  <spielordner>\\menue\\KEY_GERMAN.TPL, KEY_ENGLISH.TPL
      Kopie der Tastenbilder des Spiels (GFX\\HI\\KEY_*.TPL), dazu im freien
      Teil der Seite die Knoepfe als Bilder PDX_<KEY> und PDP_<KEY> sowie
      MOUSE_L, MOUSE_M, MOUSE_R (die Namen sucht das Spiel selbst, die Bilder
      fehlen in seinen Dateien). Der Host oeffnet diese Datei statt des
      Originals; das Original bleibt unveraendert.
  <spielordner>\\hd\\<hash>.tga
      dieselbe Seite vierfach (texrep.c), Knoepfe scharf gezeichnet.

Hinter den Seiten der KEY_*.TPL (FUN_00405320, im Speicher ab 0x14FB420,
hoechstens 0x1130 Byte) stehen zwei Bildtabellen, die erste ist leer (12 Byte).
Je Tabelle: i32 Anzahl, i32 Laenge der Namen, Namen (Laenge des Eintrags, Text,
0; auf 4 aufgefuellt), je Bild 12 Byte (FF FF FF FF, Textur 2 Byte, Seite, u, v,
Breite, Hoehe, FF); danach ein Rest.

Aufruf: python make_knoepfe.py <spielordner> [--vorschau ORDNER]
Braucht Pillow und Verdana Bold (Windows).
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
try:
    import PIL                          # noqa: F401
except ImportError:                     # Pillow liegt sonst in der .venv des Projekts
    sys.path.append(os.path.join(os.path.dirname(HERE), '.venv', 'Lib', 'site-packages'))
from PIL import Image, ImageDraw, ImageFont
import make_hd_fonts
import tm_fonts
import tpl_export

KEYS = ['A', 'B', 'X', 'Y', 'LB', 'RB', 'LT', 'RT', 'BACK', 'START', 'L3', 'R3', 'GUIDE', 'TOUCHPAD']
WIDE = {'LB', 'RB', 'LT', 'RT', 'BACK', 'START', 'TOUCHPAD'}
KNOPF_W, KNOPF_H, ROUND_W = 29, 21, 21  # Masse der Tastenbilder des Spiels (breit 29 x 21)
KFG_MAX = 0x1130                        # Platz im Speicher des Spiels
SS = 4                                  # Ueberabtastung
FONT = os.path.join(tm_fonts.FONTS, 'verdanab.ttf')

# Farben: Dialoge (graue Tasten des Spiels daneben) und Menues (Messing)
DIALOG = {'rand': (10, 10, 14), 'saum': (176, 176, 184), 'flaeche': (46, 46, 54), 'zeichen': (240, 240, 244)}
MENUE = {'rand': (42, 26, 10), 'saum': (185, 138, 69), 'flaeche': (18, 12, 20), 'zeichen': (255, 217, 138)}
XBOX = {'A': (124, 200, 62), 'B': (240, 84, 66), 'X': (72, 156, 244), 'Y': (250, 196, 40)}
PS = {'A': (130, 170, 244), 'B': (246, 98, 98), 'X': (238, 142, 200), 'Y': (72, 212, 172)}


def draw(style, key, scale, pal):
    """Ein Knopf, 1x = KNOPF_H Pixel hoch; Rand 1 Pixel frei."""
    S = scale * SS
    w = (KNOPF_W if key in WIDE else ROUND_W) * S
    h = KNOPF_H * S
    im = Image.new('RGBA', (w, h), pal['rand'] + (0,))
    d = ImageDraw.Draw(im)
    ink = pal['zeichen']
    cx, cy = w / 2, h / 2

    def body(inset, col):
        i = inset * S
        if key in WIDE:
            r = {'LT': 7, 'RT': 7, 'LB': 5, 'RB': 5}.get(key, 4) * S
            t = 2.5 * S
            d.rounded_rectangle([i, t + i, w - 1 - i, h - 1 - t - i], max(1, r - i), fill=col + (255,))
        else:
            d.ellipse([i, i, w - 1 - i, h - 1 - i], fill=col + (255,))

    body(.75, pal['rand'])
    body(1.5, pal['saum'])
    body(2.6, pal['flaeche'])

    def text(s, size, col, dy=0.0):
        f = ImageFont.truetype(FONT, round(size * S))
        x0, y0, x1, y1 = d.textbbox((0, 0), s, font=f)
        d.text((cx - (x0 + x1) / 2, cy - (y0 + y1) / 2 + dy * S), s, font=f, fill=col + (255,))

    def line(pts, width, col, closed=False):
        p = [(cx + x * S, cy + y * S) for x, y in pts]
        if closed:
            p = p + p[:2]
        d.line(p, fill=col + (255,), width=round(width * S), joint='curve')
        if not closed:
            for x, y in (p[0], p[-1]):
                r = width * S / 2
                d.ellipse([x - r, y - r, x + r, y + r], fill=col + (255,))

    if style == 'P' and key in PS:
        c = PS[key]
        if key == 'A':
            line([(-3.6, -3.6), (3.6, 3.6)], 1.9, c)
            line([(-3.6, 3.6), (3.6, -3.6)], 1.9, c)
        elif key == 'B':
            r = 4.7 * S
            d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=c + (255,), width=round(1.8 * S))
        elif key == 'X':
            line([(-3.7, -3.7), (3.7, -3.7), (3.7, 3.7), (-3.7, 3.7)], 1.8, c, True)
        else:
            line([(0, -4.9), (4.5, 2.9), (-4.5, 2.9)], 1.8, c, True)
    elif key in XBOX:
        text(key, 12.5, XBOX[key])
    elif key in ('LB', 'RB', 'LT', 'RT'):
        text(key if style == 'X' else key[0] + ('1' if key[1] == 'B' else '2'), 10, ink)
    elif key in ('L3', 'R3'):
        text(key, 8, ink)
    elif key == 'START' or (key == 'BACK' and style == 'P'):
        if key == 'START':              # Menue / Options: drei Striche
            for y in (-3, 0, 3):
                line([(-4.5, y), (4.5, y)], 1.5, ink)
        else:                           # Create / Share: drei Strahlen
            for x0, y0, x1, y1 in ((-2.6, -.4, -5, -3), (0, -1, 0, -4), (2.6, -.4, 5, -3)):
                line([(x0, y0 + 2), (x1, y1 + 2)], 1.5, ink)
    elif key == 'BACK':                 # Ansicht: zwei Fenster
        line([(-4.6, -3.6), (1.6, -3.6), (1.6, 1.4), (-4.6, 1.4)], 1.3, ink, True)
        d.rectangle([cx - 2 * S, cy - 1.6 * S, cx + 5.4 * S, cy + 4.4 * S], fill=pal['flaeche'] + (255,))
        line([(-1.4, -1), (4.8, -1), (4.8, 3.8), (-1.4, 3.8)], 1.3, ink, True)
    elif key == 'TOUCHPAD':
        d.rounded_rectangle([cx - 7 * S, cy - 3.6 * S, cx + 7 * S, cy + 3.6 * S], 1.5 * S, outline=ink + (255,), width=round(1.2 * S))
        r = 1.5 * S
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=ink + (255,))
    else:                               # Guide / Home: Haus
        d.polygon([(cx, cy - 5.6 * S), (cx + 6 * S, cy), (cx - 6 * S, cy)], fill=ink + (255,))
        d.rectangle([cx - 3.8 * S, cy - .5 * S, cx + 3.8 * S, cy + 4.4 * S], fill=ink + (255,))
        d.rectangle([cx - 1.2 * S, cy + 1 * S, cx + 1.2 * S, cy + 4.5 * S], fill=pal['flaeche'] + (255,))
    return shrink(im, SS)


def mouse(which, scale):
    """Maus mit hervorgehobener Taste, 21 x 21 wie eine Taste."""
    S = scale * SS
    im = Image.new('RGBA', (ROUND_W * S, KNOPF_H * S), DIALOG['rand'] + (0,))
    d = ImageDraw.Draw(im)
    x0, y0, x1, y1 = 3.5 * S, 1 * S, 17.5 * S, 20 * S
    d.rounded_rectangle([x0, y0, x1, y1], 6.5 * S, fill=DIALOG['rand'] + (255,))
    e = 1.1 * S
    d.rounded_rectangle([x0 + e, y0 + e, x1 - e, y1 - e], 5.4 * S, fill=(214, 214, 206, 255))
    hot = (226, 60, 48, 255)
    cx, split = 10.5 * S, 9 * S
    if which in 'LR':
        clip = Image.new('L', im.size, 0)
        ImageDraw.Draw(clip).rounded_rectangle([x0 + e, y0 + e, x1 - e, y1 - e], 5.4 * S, fill=255)
        half = Image.new('L', im.size, 0)
        ImageDraw.Draw(half).rectangle([0, 0, cx, split] if which == 'L' else [cx, 0, im.width, split], fill=255)
        im.paste(hot, (0, 0), Image.composite(clip, Image.new('L', im.size, 0), half))
    d.line([(x0 + e, split), (x1 - e, split)], fill=DIALOG['rand'] + (255,), width=S)
    d.line([(cx, y0 + e), (cx, split)], fill=DIALOG['rand'] + (255,), width=S)
    d.rounded_rectangle([cx - 1.9 * S, 3.4 * S, cx + 1.9 * S, 8 * S], 1.6 * S, fill=hot if which == 'M' else (90, 90, 96, 255),
                        outline=DIALOG['rand'] + (255,), width=round(.6 * S))
    return shrink(im, SS)


def shrink(im, k):
    """Verkleinern mit vormultiplizierter Deckkraft; durchsichtige Pixel behalten die Randfarbe."""
    size = (im.width // k, im.height // k)
    out = im.convert('RGBa').resize(size, Image.BOX).convert('RGBA')
    base = im.getpixel((0, 0))[:3]
    px = out.load()
    for y in range(size[1]):
        for x in range(size[0]):
            if not px[x, y][3]:
                px[x, y] = base + (0,)
    return out


def sprites(scale):
    """[(Name, Bild)] in fester Reihenfolge, breite zuerst."""
    r = [('PD%s_%s' % (st, k), draw(st, k, scale, DIALOG)) for w in (True, False) for st in 'XP' for k in KEYS if (k in WIDE) == w]
    return r + [('MOUSE_' + m, mouse(m, scale)) for m in 'LMR']


def place(used, sizes):
    """Freie Stellen auf der Seite: zeilenweise, 1 Pixel Abstand zu allem."""
    taken = [(u - 1, v - 1, u + w + 1, v + h + 1) for u, v, w, h in used]
    res = []
    for w, h in sizes:
        spot = next(((x, y) for y in range(1, 256 - h) for x in range(1, 256 - w)
                     if not any(x < t[2] and x + w > t[0] and y < t[3] and y + h > t[1] for t in taken)), None)
        if not spot:
            sys.exit('kein Platz auf der Seite der Tastenbilder')
        res.append(spot)
        taken.append((spot[0] - 1, spot[1] - 1, spot[0] + w + 1, spot[1] + h + 1))
    return res


def make_tpl(src, dst, hd_dir, preview):
    d = open(src, 'rb').read()
    n = struct.unpack_from('<i', d)[0]
    if n != 1:
        sys.exit('%s: %d Seiten statt 1' % (src, n))
    pal = d[4:4 + 768]
    p8, p16, ram = 0x800, 0x800 + 65536, 0x800 + 3 * 65536
    page8, page16 = bytearray(d[p8:p16]), bytearray(d[p16:ram])
    if struct.unpack_from('<2i', d, ram) != (0, 4):
        sys.exit('%s: unerwarteter Aufbau' % src)
    count, off = struct.unpack_from('<2i', d, ram + 12)
    names = d[ram + 20:ram + 20 + off]
    q = 0
    for _ in range(count):              # Ende der Namen (danach Auffuellung)
        q += names[q]
    names = names[:q]
    recs = d[ram + 20 + off:ram + 20 + off + 12 * count]
    rest = d[ram + 20 + off + 12 * count:]
    used = [(r[7], r[8], r[9], r[10]) for r in (recs[i * 12:i * 12 + 12] for i in range(count))]

    small, big = sprites(1), sprites(make_hd_fonts.SCALE)
    spots = place(used, [im.size for _, im in small])
    palette = [tuple(pal[i * 3:i * 3 + 3]) for i in range(256)]
    clear = next((i for i, c in enumerate(palette) if c == (255, 0, 255)), 0)
    for (name, im), (x, y) in zip(small, spots):
        px = im.load()
        for j in range(im.height):
            for i in range(im.width):
                r, g, b, a = px[i, j]
                o = (y + j) * 256 + x + i
                if any(page16[o * 2:o * 2 + 2]) and page16[o * 2 + 1] & 0x80:
                    sys.exit('%s: Stelle %d,%d auf der Seite ist nicht frei' % (name, x + i, y + j))
                on = a >= 128
                struct.pack_into('<H', page16, o * 2, (0x8000 | r >> 3 << 10 | g >> 3 << 5 | b >> 3) if on else 0)
                page8[o] = min((k for k in range(256) if k != clear), key=lambda k: sum((p - q) ** 2 for p, q in zip(palette[k], (r, g, b)))) if on else clear
        names += bytes([len(name) + 2]) + name.encode() + b'\0'
        recs += bytes([255, 255, 255, 255, 0, 0, 0, x, y, im.width, im.height, 255])
        count += 1
    names += b'\0' * (-len(names) % 4)
    body = struct.pack('<2i', count, len(names)) + names + recs + rest
    if len(body) + 12 > KFG_MAX:
        sys.exit('zu viele Bilder: %d von %d Byte' % (len(body), KFG_MAX))
    with open(dst, 'wb') as f:
        f.write(d[:p8] + page8 + page16 + d[ram:ram + 12] + body)

    hd = make_hd_fonts.upscale(tpl_export.page16(bytes(page16)))
    k = make_hd_fonts.SCALE
    for (name, im), (x, y) in zip(big, spots):
        hd.paste(im, (x * k, y * k))
    key = '%016x' % make_hd_fonts.fnv1a64(bytes(page16))
    os.makedirs(hd_dir, exist_ok=True)
    make_hd_fonts.write_tga(hd, os.path.join(hd_dir, key + '.tga'))
    if preview:
        stem = os.path.splitext(os.path.basename(dst))[0]
        tpl_export.page16(bytes(page16)).save(os.path.join(preview, stem + '_1x.png'))
        hd.save(os.path.join(preview, stem + '_4x.png'))
    print('%-16s %d Bilder, %d von %d Byte, HD-Seite %s' % (os.path.basename(dst), count, len(body), KFG_MAX, key))


def make_board():
    s = 8                               # zweimal glatt halbierbar (ui_draw.c)
    im = Image.new('RGBA', (7 * KNOPF_W * s, 4 * KNOPF_H * s), MENUE['rand'] + (0,))
    for r, st in enumerate('XP'):
        for i, k in enumerate(KEYS):
            im.paste(draw(st, k, s, MENUE), ((i % 7) * KNOPF_W * s, (r * 2 + i // 7) * KNOPF_H * s))
    return im


def main():
    if len(sys.argv) < 2 or not os.path.isdir(sys.argv[1]):
        sys.exit(__doc__)
    game = sys.argv[1]
    preview = sys.argv[sys.argv.index('--vorschau') + 1] if '--vorschau' in sys.argv else None
    out = os.path.join(game, 'menue')
    os.makedirs(out, exist_ok=True)
    if preview:
        os.makedirs(preview, exist_ok=True)
    board = make_board()
    make_hd_fonts.write_tga(board, os.path.join(out, 'knoepfe.tga'))
    if preview:
        board.save(os.path.join(preview, 'knoepfe.png'))
    print('knoepfe.tga      %d x %d' % board.size)
    for lang in ('GERMAN', 'ENGLISH'):
        src = find_file(os.path.join(game, 'Gfx', 'Hi'), 'KEY_%s.TPL' % lang)
        if src:
            make_tpl(src, os.path.join(out, 'KEY_%s.TPL' % lang), os.path.join(game, 'hd'), preview)
        else:
            print('KEY_%s.TPL fehlt im Spielordner, uebersprungen' % lang)


def find_file(folder, name):
    """Datei ohne Ruecksicht auf Gross-/Kleinschreibung."""
    for f in os.listdir(folder) if os.path.isdir(folder) else ():
        if f.upper() == name:
            return os.path.join(folder, f)
    return None


if __name__ == '__main__':
    main()
