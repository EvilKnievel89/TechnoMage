#!/usr/bin/env python3
"""
Bilder und Schrift fuer die neuen Menues (src/host/ui.c, NOTES "Neue Menues").

Eingabe (nur lokal, Ordner --quelle, Vorgabe analysis\\menue_entwurf\\teile):
  hintergrund.png|jpg  Hintergrundbild des Nutzers
  logo.png             Schriftzug "TechnoMage" aus dem Handbuch, freigestellt
  IMFeENsc28P.ttf      IM Fell English SC (Igino Marini, SIL Open Font License)
  IMFell_OFL.txt       deren Lizenz

Ausgabe: <spielordner>\\menue\\ (Spieldaten und Nutzerbild, nie ins Repo):
  hintergrund.tga, logo.tga (mit eingerechnetem Schatten), schatten.tga
  (Abdunklung rechts), rad.tga, kern.tga (Zahnrad und Kern), pfeil.tga,
  weich.tga (weicher Tafelschatten), taste.tga (Tastenkappe), schrift.bin,
  Schrift-Lizenz.txt

schrift.bin (alles little endian):
  "TMF1", u32 Anzahl Groessen, je Groesse:
    u32 px, i32 Ober-, i32 Unterlaenge, i32 Breite, i32 Hoehe des Alphabilds
    256 x { i16 x, y, b, h, ox, oy; f32 Vorschub }   (Code = CP1252)
    96 x 96 i8 Unterschneidung in 1/8 Pixel (Codes 32..127)
    Breite*Hoehe Byte Alpha
  Die Groesse 0 ist die weichgezeichnete Fassung (Schein und Schatten).

Aufruf: python -I make_menu.py <spielordner> [--quelle ORDNER]
Braucht Pillow.
"""
import argparse
import os
import shutil
import struct
import sys

try:
    import PIL                          # noqa: F401
except ImportError:                     # Pillow liegt sonst in der .venv des Projekts
    sys.path.append(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), '.venv', 'Lib', 'site-packages'))
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

SIZES = [20, 23, 28, 32, 37, 42, 48, 56, 64, 74, 85, 98, 112, 128]
GLOW_PX, GLOW_SIGMA = 40, 0.13
SS = 4                                  # Ueberabtastung der Schrift
STROKE = 0.45 / 64                      # Verstaerkung wie im Entwurf (0,9 px bei 64 px)
CHARS = [c for c in range(32, 256) if c not in (0x7F, 0x81, 0x8D, 0x8F, 0x90, 0x9D)]


def write_tga(im, path):
    """32 Bit BGRA bzw. 24 Bit BGR, Ursprung oben links."""
    alpha = im.mode == 'RGBA'
    w, h = im.size
    hdr = struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32 if alpha else 24, 0x28 if alpha else 0x20)
    with open(path, 'wb') as f:
        f.write(hdr)
        f.write(im.tobytes('raw', 'BGRA' if alpha else 'BGR'))
    print('%-18s %4d x %4d' % (os.path.basename(path), w, h))


def glyph(font, ch, sigma=0.0, pad=0):
    """Alphabild eines Zeichens, ox/oy relativ zu Schreibposition/Oberkante."""
    px = font.size / SS
    stroke = max(1, round(STROKE * font.size))
    x0, y0, x1, y1 = font.getbbox(ch, stroke_width=stroke, anchor='ls')
    if x1 <= x0 or y1 <= y0 or not ch.strip():
        return None, 0, 0
    # auf ganze Zielpixel ausrichten
    m = 2 + pad
    left = (x0 // SS) - m
    top = (y0 // SS) - m
    w = -(-x1 // SS) + m - left
    h = -(-y1 // SS) + m - top
    big = Image.new('L', (w * SS, h * SS), 0)
    ImageDraw.Draw(big).text((-left * SS, -top * SS), ch, font=font, fill=255, anchor='ls',
                             stroke_width=stroke, stroke_fill=255)
    im = big.resize((w, h), Image.BOX)
    if sigma:
        im = im.filter(ImageFilter.GaussianBlur(sigma * px))
        im = im.point(lambda v: min(255, int(v * 1.35)))
    return im, left, top


def make_size(ttf, px, sigma=0.0):
    font = ImageFont.truetype(ttf, px * SS, layout_engine=ImageFont.Layout.BASIC)
    asc, desc = (round(v / SS) for v in font.getmetrics())
    pad = int(3 * sigma * px) if sigma else 0
    cells, table = [], {}
    for c in CHARS:
        ch = bytes([c]).decode('cp1252')
        im, ox, oy = glyph(font, ch, sigma, pad)
        adv = font.getlength(ch) / SS
        table[c] = [0, 0, 0, 0, ox, oy, adv]
        if im:
            cells.append((im.size[1], c, im))
    cells.sort(key=lambda t: (-t[0], t[1]))
    W = 512 if px < 48 else 1024 if px < 100 else 2048
    x = y = row = 0
    place = []
    for h, c, im in cells:
        w = im.size[0]
        if x + w + 1 > W:
            x, y, row = 0, y + row + 1, 0
        place.append((c, im, x, y))
        x += w + 1
        row = max(row, h)
    H = y + row + 1
    atlas = Image.new('L', (W, H), 0)
    for c, im, x, y in place:
        atlas.paste(im, (x, y))
        table[c][:4] = [x, y, im.size[0], im.size[1]]
    kern = bytearray(96 * 96)
    single = {c: font.getlength(chr(c)) for c in range(32, 127)}
    for a in range(33, 127):
        for b in range(33, 127):
            k = round((font.getlength(chr(a) + chr(b)) - single[a] - single[b]) / SS * 8)
            kern[(a - 32) * 96 + b - 32] = max(-128, min(127, k)) & 255
    out = struct.pack('<IiiII', px, asc, desc, W, H)
    for c in range(256):
        out += struct.pack('<6hf', *table.get(c, [0, 0, 0, 0, 0, 0, 0.0]))
    return out + bytes(kern) + atlas.tobytes()


def find(folder, *names):
    for n in names:
        p = os.path.join(folder, n)
        if os.path.exists(p):
            return p
    sys.exit('fehlt: %s in %s' % (' oder '.join(names), folder))


def make_logo(src):
    """Breite 1240 (620 Einheiten bei 2160 Zeilen), Rand 100 fuer den Schatten."""
    logo = Image.open(src).convert('RGBA')
    w = 1240
    h = round(logo.size[1] * w / logo.size[0])
    # vormultipliziert verkleinern, sonst faerben durchsichtige Punkte die Kanten
    r, g, b, a = logo.split()
    pm = [ImageChops.multiply(c, a).resize((w, h), Image.LANCZOS) for c in (r, g, b)]
    a = a.resize((w, h), Image.LANCZOS)
    pad = 100
    size = (w + 2 * pad, h + 2 * pad)
    mask = Image.new('L', size, 0)
    mask.paste(a, (pad, pad))
    sh1 = ImageChops.offset(mask, 0, 6).filter(ImageFilter.GaussianBlur(4)).point(lambda v: int(v * .9))
    sh2 = mask.filter(ImageFilter.GaussianBlur(30)).point(lambda v: int(v * .75))
    shade = ImageChops.screen(sh1, sh2)
    alpha = ImageChops.screen(mask, shade)
    out = Image.new('RGBA', size)
    ap, sp = alpha.load(), out.load()
    cols = []
    for c in pm:
        t = Image.new('L', size, 0)
        t.paste(c, (pad, pad))
        cols.append(t.load())
    for y in range(size[1]):
        for x in range(size[0]):
            v = ap[x, y]
            if v:
                sp[x, y] = tuple(min(255, c[x, y] * 255 // v) for c in cols) + (v,)
    return out, pad, h


def make_shade():
    """Abdunklung (Entwurf .schatten) auf 1920 x 1080, rechtsbuendig; Farbe 18,12,20."""
    W, H = 480, 270
    im = Image.new('RGBA', (W, H))
    px = im.load()

    def lerp(t, pts):
        for (t0, v0), (t1, v1) in zip(pts, pts[1:]):
            if t <= t1:
                return v0 + (v1 - v0) * max(0.0, t - t0) / (t1 - t0)
        return pts[-1][1]
    for y in range(H):
        for x in range(W):
            X, Y = (x + .5) * 4, (y + .5) * 4
            r = (((1920 - X) / 1150) ** 2 + ((1080 - Y) / 760) ** 2) ** .5
            a1 = lerp(r, [(0, .9), (.45, .62), (1, 0), (9, 0)])
            a2 = lerp(X / 1920, [(0, 0), (.56, 0), (.82, .5), (1, .66)])
            px[x, y] = (18, 12, 20, round(255 * (1 - (1 - a1) * (1 - a2))))
    return im


def make_gear():
    """Zahnrad (Entwurf .rad): Ring mit 10 Zaehnen, Messingverlauf, dunkler Rand."""
    S = 1600
    f = S / 104.0                       # 2 Einheiten Rand
    c = S / 2

    def ring(grow):
        m = Image.new('L', (S, S), 0)
        tooth = Image.new('L', (S, S), 0)
        ImageDraw.Draw(tooth).rounded_rectangle(
            [c - (6.5 + grow) * f, c - (48 + grow) * f, c + (6.5 + grow) * f, c - (30 - grow) * f],
            radius=(2 + grow) * f, fill=255)
        for i in range(10):
            m = ImageChops.lighter(m, tooth.rotate(-36 * i, Image.BICUBIC))
        d = ImageDraw.Draw(m)
        d.ellipse([c - (38 + grow) * f] * 2 + [c + (38 + grow) * f] * 2, fill=255)
        d.ellipse([c - (23 - grow) * f] * 2 + [c + (23 - grow) * f] * 2, fill=0)
        return m
    outer, inner = ring(.75), ring(-.75)
    grad = Image.new('RGB', (1, S))
    stops = [(0, (255, 226, 160)), (.5, (185, 138, 69)), (1, (107, 74, 32))]
    for y in range(S):
        t = y / (S - 1)
        k = 0 if t < .5 else 1
        u = (t - stops[k][0]) * 2
        grad.putpixel((0, y), tuple(round(a + (b - a) * u) for a, b in zip(stops[k][1], stops[k + 1][1])))
    grad = grad.resize((S, S))
    rgb = Image.composite(grad, Image.new('RGB', (S, S), (42, 26, 10)), inner)
    out = rgb.convert('RGBA')
    out.putalpha(outer)
    return out.resize((160, 160), Image.BOX)


def make_core():
    W = 96
    im = Image.new('RGBA', (W * 4, W * 4))
    px = im.load()
    c = W * 2
    for y in range(W * 4):
        for x in range(W * 4):
            r = ((x + .5 - c) ** 2 + (y + .5 - c) ** 2) ** .5 / (c - 8)
            if r > 1:
                continue
            a, b, t = ((255, 255, 255), (185, 138, 255), r / .45) if r < .45 else \
                      ((185, 138, 255), (90, 34, 200), (r - .45) / .55)
            px[x, y] = tuple(round(p + (q - p) * t) for p, q in zip(a, b)) + (255,)
    return im.resize((W, W), Image.BOX)


def white(mask):
    im = Image.new('RGBA', mask.size, (255, 255, 255, 0))
    im.putalpha(mask)
    return im


def make_arrow():
    m = Image.new('L', (480, 480), 0)
    ImageDraw.Draw(m).polygon([(60, 20), (420, 240), (60, 460)], fill=255)
    return white(m.resize((60, 60), Image.BOX))


def make_soft():
    m = Image.new('L', (256, 256), 0)
    ImageDraw.Draw(m).rectangle([96, 96, 159, 159], fill=255)
    return white(m.filter(ImageFilter.GaussianBlur(28)))


def make_key():
    """Tastenkappe 64 x 64, Ecken 16: Rand in Messing, innen fast schwarz."""
    S = 512
    a = Image.new('L', (S, S), 0)
    b = Image.new('L', (S, S), 0)
    ImageDraw.Draw(a).rounded_rectangle([0, 0, S - 1, S - 1], 80, fill=255)
    ImageDraw.Draw(b).rounded_rectangle([20, 20, S - 21, S - 21], 62, fill=255)
    rgb = Image.composite(Image.new('RGB', (S, S), (18, 12, 20)), Image.new('RGB', (S, S), (185, 138, 69)), b)
    out = rgb.convert('RGBA')
    out.putalpha(Image.composite(Image.new('L', (S, S), 190), a, b))
    return out.resize((64, 64), Image.BOX)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('game')
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ap.add_argument('--quelle', default=os.path.join(here, 'analysis', 'menue_entwurf', 'teile'))
    a = ap.parse_args()
    if not os.path.isdir(a.game):
        sys.exit('Spielordner fehlt: ' + a.game)
    out = os.path.join(a.game, 'menue')
    os.makedirs(out, exist_ok=True)
    write_tga(Image.open(find(a.quelle, 'hintergrund.png', 'hintergrund.jpg')).convert('RGB'),
              os.path.join(out, 'hintergrund.tga'))
    logo, pad, h = make_logo(find(a.quelle, 'logo.png'))
    write_tga(logo, os.path.join(out, 'logo.tga'))
    for name, im in (('schatten', make_shade()), ('rad', make_gear()), ('kern', make_core()), ('pfeil', make_arrow()),
                     ('weich', make_soft()), ('taste', make_key())):
        write_tga(im, os.path.join(out, name + '.tga'))
    ttf = find(a.quelle, 'IMFeENsc28P.ttf')
    blob = b'TMF1' + struct.pack('<I', len(SIZES) + 1) + make_size(ttf, GLOW_PX, GLOW_SIGMA)
    for s in SIZES:
        blob += make_size(ttf, s)
    with open(os.path.join(out, 'schrift.bin'), 'wb') as f:
        f.write(blob)
    print('schrift.bin        %d Groessen, %.1f MB' % (len(SIZES) + 1, len(blob) / 1e6))
    shutil.copyfile(find(a.quelle, 'IMFell_OFL.txt'), os.path.join(out, 'Schrift-Lizenz.txt'))


if __name__ == '__main__':
    main()
