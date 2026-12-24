"""Schriftzug "TechnoMage" fuer die neuen Menues aus den Dateien des Spielers.

Der Schriftzug liegt in Gfx\\Hi\\TM_SM.TPL (Seite 2) in zwei Teilen. Er wird
sechsfach vergroessert, geschaerft und mit glatter Kante freigestellt.
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'scripts'))
from PIL import Image, ImageFilter                                  # noqa: E402
import tm_fonts                                                     # noqa: E402
import tpl_export                                                   # noqa: E402

FACH = 6


def _teil(seite, kasten):
    i = seite.crop(kasten)
    a = i.getchannel('A')
    # Farben unter die Kante ziehen, sonst entsteht beim Vergroessern ein dunkler Saum
    f, w = Image.composite(i.convert('RGB'), Image.new('RGB', i.size), a), a
    for _ in range(4):
        px, wx = f.filter(ImageFilter.BoxBlur(1)).load(), w.filter(ImageFilter.BoxBlur(1)).load()
        wo, n, nw = w.load(), f.copy(), w.copy()
        nx, nwx = n.load(), nw.load()
        for y in range(i.height):
            for x in range(i.width):
                if wo[x, y] == 0 and wx[x, y] > 0:
                    nx[x, y] = tuple(min(255, c * 255 // wx[x, y]) for c in px[x, y])
                    nwx[x, y] = 255
        f, w = n, nw
    gr = (i.width * FACH, i.height * FACH)
    aus = f.resize(gr, Image.LANCZOS).filter(ImageFilter.UnsharpMask(5, 70, 2))
    aus.putalpha(a.resize(gr, Image.BICUBIC).filter(ImageFilter.GaussianBlur(FACH * .62))
                 .point(lambda v: max(0, min(255, int((v - 104) * 255 / 48)))))
    return aus


def logo(tpl):
    d, n, _ = tm_fonts.tpl_fonts(tpl)
    seite = tpl_export.page16(tm_fonts.page16(d, n, 2))
    t, m = _teil(seite, (0, 0, 214, 80)), _teil(seite, (0, 83, 146, 168))
    # Reste der Nachbarbilder
    t.paste((0, 0, 0, 0), (205 * FACH, 0, t.width, 6 * FACH))
    t.paste((0, 0, 0, 0), (211 * FACH + 3, 0, t.width, t.height))
    aus = Image.new('RGBA', (t.width + m.width, max(t.height, m.height)), (0, 0, 0, 0))
    aus.alpha_composite(t, (0, 0))
    aus.alpha_composite(m, (t.width, 0))
    return aus.crop(aus.getbbox())
