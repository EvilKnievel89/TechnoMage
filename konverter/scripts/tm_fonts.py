"""Gemeinsame Teile fuer die Schrift-Werkzeuge (NOTES "Schrift / Textdarstellung").

Das Spiel setzt jede Glyphe selbst in ihre Zelle aus dem Schrift-Atlas
(FUN_0041ac70: Zelle u, v, Breite, Hoehe; oberer Rand = Zeile + y-Versatz;
Vorschub = Breite + 1). Weg 2 behaelt diese Zellen und zeichnet nur ihren
Inhalt mit einer TrueType-Schrift neu, so bleiben Umbrueche und Layout gleich.
"""
import os, struct
from PIL import Image, ImageDraw, ImageFilter, ImageFont
import tpl_export

FONTS = r'C:\Windows\Fonts'
# Ohne Windows fehlen dessen Schriften: aehnliche freie aus dem Ordner schriften
# (liegt nur dem Installer fuer Linux bei). Groessen passend zur Hoehe der Versalien.
FREI = {'tahoma.ttf': ('DejaVuSansCondensed.ttf', 1), 'verdanab.ttf': ('DejaVuSans-Bold.ttf', 1),
        'impact.ttf': ('Anton-Regular.ttf', .92)}


def schrift(name):
    """(Datei, Faktor fuer die Groesse) zu einer Schrift von Windows"""
    if os.name == 'nt':
        return os.path.join(FONTS, name), 1
    datei, faktor = FREI[name]
    return os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'schriften', datei), faktor


# Zuordnung (gemessen mit font_match.py, vom Nutzer bestaetigt 28.10.2026):
# Schriftname im Spiel -> (Datei, Groesse in px bei 1x, schwarzer Rand in px bei 1x,
#                          Verstaerkung je Seite in px bei 1x)
# Die Original-Atlanten wurden mit Windows-Hinting gerendert: Staemme sind auf
# ganze Pixel gerundet (Tahoma 16,5: "i", "l", "n" mit 2 px statt ~1,5 px).
# Die Verstaerkung gleicht das in der hohen Aufloesung aus (Meldung des
# Nutzers: "i" und "l" zu duenn). 0,125 gewaehlt per Sichtvergleich bei 2,25x
# (analysis/font_match/staerke_STARTMENU.png): gleiche Wirkung wie das Original.
MAPPING = {
    'DIALOGFONT':  ('tahoma.ttf', 16.5, 0, 0.125),
    'STARTMENU':   ('tahoma.ttf', 21.5, 0, 0.125),
    'CREDITS':     ('impact.ttf', 14.5, 0, 0),
    'STATUS':      ('verdanab.ttf', 12.5, 1, 0),
    'SMARTDIGITS': ('verdanab.ttf', 13, 1, 0),
    'LSM':         ('verdanab.ttf', 13, 1, 0),
    # Questlog (Quest.TPL): Groesse aus der Tinte des Originals (Kern-Versalhoehe
    # 10 px + Rand passt in die 12 px hohe Zelle), siehe NOTES.
    'QUESTLOG':    ('tahoma.ttf', 13.5, 1, -0.125),
}

# Eingebrannte Farben (Glyphe, Rand) fuer Schriften, die nicht weiss sind.
# QUESTLOG (Quest.TPL): "gravierte" Schrift, 1 px dunkelbrauner Kern (32, 16, 0)
# mit goldenem Saum (156..189, 139..172, 82..98); auf dem hellen Pergament
# liest man den dunklen Kern. Daher Glyphe dunkel, Rand gold, Glyphe verduennt
# (Sichtvergleich analysis/font_match/vergleich_QUESTLOG2.png, Pergamentfarbe).
FARBEN = {
    'QUESTLOG': ((32, 16, 0, 255), (156, 139, 82, 255)),
}


def tpl_fonts(path):
    """(Datei-Bytes, Seitenanzahl, Liste der Schriften) einer TPL."""
    d = open(path, 'rb').read()
    return d, struct.unpack_from('<i', d, 0)[0], tpl_export.fonts(d)


def page16(d, n, i):
    p16 = 0x800 + n * 65536
    return d[p16 + i * 131072:p16 + (i + 1) * 131072]


def glyph_table(font):
    """Zeichen -> (Glyphe, u, v, Breite, Hoehe, y-Versatz), ohne Leerzeichen und leere Glyphen."""
    u, v, w, h, yo = font['cols']
    res = {}
    for c in range(33, 256):
        g = font['cmap'][c]
        if g and h[g]:
            res[bytes([c]).decode('cp1252', 'replace')] = (g, u[g], v[g], w[g], h[g], yo[g])
    return res


def baseline(table, rand=0):
    """Grundlinie (ab Zeilenoberkante) = haeufigste Unterkante der Grossbuchstaben
    und Ziffern (einzelne Zellen haben eine Leerzeile mehr). Bei Schriften mit
    eingebranntem Rand liegt der Rand mit in der Zelle, die Grundlinie also
    rand Pixel hoeher."""
    vals = [yo + h for ch, (_, _, _, w, h, yo) in table.items() if ch in 'ABDEHIKLMNRTUXZ0123456789']
    return max(set(vals), key=vals.count) - rand


def pen(size, S):
    """Stiftposition (Grundlinie) auf der Zeichenflaeche von draw_glyph."""
    return int(size * S * 1.5), int(size * S * 2)


def draw_glyph(ttf, size, rand, ch, S, fill=(255, 255, 255, 255), fett=0, randfarbe=(0, 0, 0, 255)):
    """Glyphe in S-facher Aufloesung auf einer grossen, durchsichtigen Flaeche,
    Grundlinie bei pen(size, S). Pillows getbbox liefert die Layout-Box
    (Ursprung bis Vorschub), nicht die Tinte; die Tinte misst man am Bild."""
    f = ImageFont.truetype(ttf, size * S)
    bold = int(round(fett * S))
    outer = rand * S + max(bold, 0)
    sz = int(size * S * 3) + 2 * outer
    im = Image.new('RGBA', (sz, sz), (0, 0, 0, 0))
    x, y = pen(size, S)
    dr = ImageDraw.Draw(im)
    if rand:
        dr.text((x, y), ch, font=f, fill=randfarbe, anchor='ls', stroke_width=outer, stroke_fill=randfarbe)
    if bold >= 0:
        dr.text((x, y), ch, font=f, fill=fill, anchor='ls', stroke_width=bold, stroke_fill=fill)
    else:                               # duenner: Glyphenflaeche schrumpfen (Minimumfilter)
        core = Image.new('L', im.size, 0)
        ImageDraw.Draw(core).text((x, y), ch, font=f, fill=255, anchor='ls')
        core = core.filter(ImageFilter.MinFilter(2 * -bold + 1))
        im.paste(Image.new('RGBA', im.size, fill), (0, 0), core)
    return im


def render_cell(ttf, size, rand, ch, w, h, top_to_base, scale, fill=(255, 255, 255, 255), fett=0,
                randfarbe=(0, 0, 0, 255)):
    """Inhalt einer Glyphenzelle (w x h bei 1x) in scale-facher Aufloesung, RGBA,
    Hintergrund durchsichtig. Die sichtbare Glyphe (mit Rand) sitzt waagrecht
    mittig in der Zelle, wie im Original die Tinte die Zelle fuellt; senkrecht
    auf der Grundlinie. fett = Verstaerkung je Seite in px bei 1x (negativ:
    Glyphe duenner, der Rand bleibt an der urspruenglichen Kontur),
    randfarbe = Farbe des Randes (bei rand > 0).
    Gezeichnet wird in doppelter Aufloesung und dann verkleinert, damit die
    Verstaerkung auch halbe Pixel der Zielaufloesung annehmen kann."""
    ss = 2 if scale > 1 else 1
    S = scale * ss
    big = draw_glyph(ttf, size, rand, ch, S, fill, fett, randfarbe)
    px, py = pen(size, S)
    x0, y0, x1, y1 = big.getchannel('A').getbbox() or (px, py, px, py)
    # Zelle so legen, dass die Tinte waagrecht mittig sitzt und die Grundlinie
    # top_to_base Pixel unter der Zellenoberkante liegt.
    cy = py - top_to_base * S
    if x1 - x0 > w * S:
        # Breiter als die Zelle (meist nur der Rand): waagrecht auf die
        # Zellenbreite stauchen statt abschneiden. Vormultipliziert skalieren,
        # sonst faerbt die Farbe der durchsichtigen Pixel die Kanten.
        im = big.crop((x0, cy, x1, cy + h * S)).convert('RGBa').resize((w * S, h * S), Image.LANCZOS).convert('RGBA')
    else:
        cx = int(round(x0 - (w * S - (x1 - x0)) / 2))
        im = big.crop((cx, cy, cx + w * S, cy + h * S))
    if ss > 1:
        im = im.resize((w * scale, h * scale), Image.BOX)
    # Durchsichtige Pixel tragen die Farbe des Randes bzw. der Glyphe:
    # beim bilinearen Filtern mischt Direct3D sonst Schwarz in die Kanten
    # (dunkler Saum um weisse Schrift). Einfarbige Schrift: Farbe ueberall fill.
    a = im.getchannel('A')
    if not rand:
        im = Image.merge('RGBA', [Image.new('L', im.size, c) for c in fill[:3]] + [a])
    else:
        im = Image.composite(im, Image.new('RGBA', im.size, randfarbe[:3] + (0,)), a.point(lambda v: 255 if v else 0))
    return im
