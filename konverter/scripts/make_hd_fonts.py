"""Scharfe Schrift (Weg 2): HD-Fassungen aller Texturseiten mit Schriften erzeugen.

Fuer jede TPL im Spielordner und jede Seite, auf der eine Schrift aus
tm_fonts.MAPPING liegt:
  - die Seite wird 4-fach vergroessert (Farbe bilinear, Durchsichtigkeit
    1 Bit wie im Original, also naechster Nachbar),
  - jede Glyphenzelle wird geleert und mit der TrueType-Schrift in 4-facher
    Aufloesung neu gezeichnet (tm_fonts.render_cell: Original-Zelle,
    Original-Grundlinie, Glyphe mittig).
Ausgabe: <spielordner>\\hd\\<hash>.tga (32 Bit BGRA, Ursprung oben links).
<hash> = FNV-1a 64 ueber die 131072 Byte der 16-Bit-Seite, so wie sie in der
TPL steht und das Spiel sie in den Speicher laedt; der Host (texrep.c) erkennt
die Seite daran wieder. Vorschau-PNGs nach --vorschau ORDNER.

Aufruf: python -I make_hd_fonts.py <spielordner> [--vorschau ORDNER]
"""
import glob, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image
import tm_fonts

SCALE = 4


def fnv1a64(data):
    h = 0xCBF29CE484222325
    for b in data:
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def upscale(page):
    """Farbe bilinear, Alpha (1 Bit) naechster Nachbar."""
    size = (page.width * SCALE, page.height * SCALE)
    r, g, b, a = page.split()
    rgb = Image.merge('RGB', (r, g, b)).resize(size, Image.BILINEAR)
    return Image.merge('RGBA', (*rgb.split(), a.resize(size, Image.NEAREST)))


def write_tga(im, path):
    hdr = bytes([0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                 im.width & 255, im.width >> 8, im.height & 255, im.height >> 8, 32, 0x28])  # 8 Bit Alpha, oben links
    r, g, b, a = im.split()
    with open(path, 'wb') as f:
        f.write(hdr)
        f.write(Image.merge('RGBA', (b, g, r, a)).tobytes())


def main():
    game = sys.argv[1]
    preview = sys.argv[sys.argv.index('--vorschau') + 1] if '--vorschau' in sys.argv else None
    out = os.path.join(game, 'hd')
    os.makedirs(out, exist_ok=True)
    if preview:
        os.makedirs(preview, exist_ok=True)
    done, unknown = {}, set()
    tpls = sorted(glob.glob(os.path.join(game, 'Gfx', '**', '*.TPL'), recursive=True))
    for tpl in tpls:
        d, n, fonts = tm_fonts.tpl_fonts(tpl)
        pages = {}
        for f in fonts:
            if f['name'] not in tm_fonts.MAPPING:
                unknown.add(f['name'])
            elif f['page'] < n:
                pages.setdefault(f['page'], []).append(f)
        for p, flist in sorted(pages.items()):
            raw = tm_fonts.page16(d, n, p)
            key = '%016x' % fnv1a64(raw)
            if key in done:
                done[key].append(os.path.basename(tpl))
                continue
            hd = upscale(tm_fonts.tpl_export.page16(raw))
            for f in flist:
                ttf, size, rand, fett = tm_fonts.MAPPING[f['name']]
                fill, randfarbe = tm_fonts.FARBEN.get(f['name'], ((255, 255, 255, 255), (0, 0, 0, 255)))
                ttf, faktor = tm_fonts.schrift(ttf)
                size *= faktor
                table = tm_fonts.glyph_table(f)
                base = tm_fonts.baseline(table, rand)
                for ch, (g, u, v, w, h, yo) in table.items():
                    box = (u * SCALE, v * SCALE, (u + w) * SCALE, (v + h) * SCALE)
                    # paste statt alpha_composite: die Farbe der durchsichtigen
                    # Pixel muss erhalten bleiben (siehe render_cell)
                    hd.paste(tm_fonts.render_cell(ttf, size, rand, ch, w, h, base - yo, SCALE, fill=fill, fett=fett,
                                                     randfarbe=randfarbe), box[:2])
            write_tga(hd, os.path.join(out, key + '.tga'))
            if preview:
                hd.save(os.path.join(preview, '%s_%s_seite%02d.png' % (key, os.path.splitext(os.path.basename(tpl))[0], p)))
            done[key] = [os.path.basename(tpl)]
            print('%s  Seite %2d  %-40s %s' % (key, p, ', '.join(f['name'] for f in flist), os.path.basename(tpl)))
    print('%d TPL-Dateien, %d HD-Seiten nach %s' % (len(tpls), len(done), out))
    if unknown:
        print('Schriften ohne Zuordnung (unveraendert):', ', '.join(sorted(unknown)))


if __name__ == '__main__':
    main()
