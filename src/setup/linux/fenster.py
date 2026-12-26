"""TechnoMage-Installer fuer Linux: Fenster im Stil des Hauptmenues.

Gegenstueck zu setup.cpp und zeichnen.cpp (Windows), hier mit SDL2 ueber ctypes
und Pillow. Beides und Python liegen dem Installer bei; start.sh packt sie aus
und ruft dieses Programm auf. Die Arbeit macht der Konverter
(konverter/konverter.py --maschine), der gepackt an der Installer-Datei haengt.

TechnoMage-Installer-Linux-AMD64.run [--quelle PFAD] [--zweite PFAD] [--ziel ORDNER] [--android | --nur-android]
                                     [--los] [--ohne-verknuepfungen] [--sprache de|en|fr|it|es]
TechnoMage-Installer-Linux-AMD64.run --konsole QUELLE [Optionen von konverter.py]
"""
import collections
import ctypes as C
import fcntl
import glob
import json
import lzma
import math
import os
import queue
import re
import shutil
import signal
import struct
import subprocess
import sys
import threading
import time
import zlib

HIER = os.path.dirname(os.path.abspath(__file__))
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont   # noqa: E402

# ------------------------------------------------------------ Texte

SPRACHEN = ('de', 'en', 'fr', 'it', 'es')
sprache = 'en'

# Nur unter Linux: Englisch -> Franzoesisch, Italienisch, Spanisch. Alles andere aus texte.h.
EIGENE = {
    'Menu': ('Menu', 'Menu', 'Menú'),
    "The game's code is being translated for Linux on your computer. You can keep working in the meantime.": (
        'Le code du jeu est traduit pour Linux sur votre ordinateur. Vous pouvez continuer à travailler pendant ce temps.',
        'Il codice del gioco viene tradotto per Linux sul tuo computer. Nel frattempo puoi continuare a lavorare.',
        'El código del juego se traduce en tu ordenador para Linux. Mientras tanto puedes seguir trabajando.'),
    'The converter could not be started.': ("Le convertisseur n'a pas pu démarrer.", 'Non è stato possibile avviare il convertitore.', 'No se pudo iniciar el conversor.'),
    'Games/TechnoMage': ('Jeux/TechnoMage', 'Giochi/TechnoMage', 'Juegos/TechnoMage'),
    'no desktop (X11 or Wayland)': ('aucun bureau (X11 ou Wayland)', 'nessun desktop (X11 o Wayland)', 'no hay escritorio (X11 o Wayland)'),
    'Home': ('Dossier personnel', 'Home', 'Carpeta personal'),
    'Up': ('Dossier parent', 'Su', 'Subir'),
    'Choose this folder': ('Choisir ce dossier', 'Scegli questa cartella', 'Elegir esta carpeta'),
    'Nothing to choose here.': ('Rien à choisir ici.', "Qui non c'è nulla da scegliere.", 'Aquí no hay nada que elegir.'),
    'This folder cannot be opened.': ("Ce dossier ne peut pas être ouvert.", 'Questa cartella non può essere aperta.', 'No se puede abrir esta carpeta.'),
    'No window can be opened here: %s\nWithout a window: sh TechnoMage-Installer-Linux-AMD64.run --konsole SOURCE --ziel FOLDER': (
        "Impossible d'ouvrir une fenêtre ici\u00a0: %s\nSans fenêtre\u00a0: sh TechnoMage-Installer-Linux-AMD64.run --konsole SOURCE --ziel DOSSIER",
        'Qui non si può aprire una finestra: %s\nSenza finestra: sh TechnoMage-Installer-Linux-AMD64.run --konsole ORIGINE --ziel CARTELLA',
        'Aquí no se puede abrir una ventana: %s\nSin ventana: sh TechnoMage-Installer-Linux-AMD64.run --konsole ORIGEN --ziel CARPETA'),
}


def texte_lesen(datei):
    """Uebersetzungen aus texte.h des Windows-Fensters."""
    wort = r'((?:L"(?:[^"\\]|\\.)*"\s*)+)'

    def klar(roh):
        s = ''.join(re.findall(r'L"((?:[^"\\]|\\.)*)"', roh))
        s = re.sub(r'\\u([0-9a-fA-F]{4})', lambda m: chr(int(m[1], 16)), s)
        return s.replace('\\\\', '\\')
    with open(datei, encoding='utf-8') as f:
        s = f.read()
    return {klar(m[0]): tuple(klar(x) for x in m[1:])
            for m in re.findall(r'\{ ' + wort + r',\s*\{ ' + wort + r',\s*' + wort + r',\s*' + wort + r'\} \}', s)}


TEXTE = {}


def T(de, en):
    if sprache == 'de':
        return de
    if sprache != 'en':
        t = EIGENE.get(en) or TEXTE.get(en)
        if t:
            return t[SPRACHEN.index(sprache) - 2]
    return en


# ------------------------------------------------------------ SDL2

class FRect(C.Structure):
    _fields_ = [(n, C.c_float) for n in 'xywh']


class Rect(C.Structure):
    _fields_ = [(n, C.c_int) for n in 'xywh']


class Point(C.Structure):
    _fields_ = [('x', C.c_int), ('y', C.c_int)]


HITTEST = C.CFUNCTYPE(C.c_int, C.c_void_p, C.POINTER(Point), C.c_void_p)
SDL = None


def sdl_laden():
    global SDL
    SDL = C.CDLL(os.path.join(HIER, 'lib', 'libSDL2-2.0.so.0'))
    p, i, u, f = C.c_void_p, C.c_int, C.c_uint32, C.c_float
    for name, zurueck, args in (
            ('SetHint', i, [C.c_char_p, C.c_char_p]), ('Init', i, [u]), ('Quit', None, []), ('GetError', C.c_char_p, []),
            ('GetCurrentVideoDriver', C.c_char_p, []),
            ('CreateWindow', p, [C.c_char_p, i, i, i, i, u]), ('CreateRenderer', p, [p, i, u]),
            ('SetWindowHitTest', i, [p, HITTEST, p]), ('GetWindowSize', None, [p, p, p]),
            ('GetRendererOutputSize', i, [p, p, p]), ('GetGlobalMouseState', u, [p, p]),
            ('GetNumVideoDisplays', i, []), ('GetDisplayUsableBounds', i, [i, p]),
            ('CreateTexture', p, [p, u, i, i, i]), ('UpdateTexture', i, [p, p, p, i]), ('DestroyTexture', None, [p]),
            ('SetTextureBlendMode', i, [p, i]), ('SetTextureScaleMode', i, [p, i]),
            ('SetTextureColorMod', i, [p, C.c_uint8, C.c_uint8, C.c_uint8]), ('SetTextureAlphaMod', i, [p, C.c_uint8]),
            ('SetRenderDrawBlendMode', i, [p, i]),
            ('SetRenderDrawColor', i, [p, C.c_uint8, C.c_uint8, C.c_uint8, C.c_uint8]),
            ('RenderFillRectF', i, [p, p]), ('RenderCopyF', i, [p, p, p, p]),
            ('RenderCopyExF', i, [p, p, p, p, C.c_double, p, i]), ('RenderPresent', None, [p]), ('RenderClear', i, [p]),
            ('RenderReadPixels', i, [p, p, u, p, i]),
            ('WaitEventTimeout', i, [p, i]), ('PollEvent', i, [p]), ('MinimizeWindow', None, [p]), ('FlashWindow', i, [p, i]),
            ('CreateSystemCursor', p, [i]), ('SetCursor', None, [p]), ('free', None, [p]), ('GetWindowFlags', u, [p]),
            ('CreateRGBSurfaceWithFormatFrom', p, [p, i, i, i, i, u]), ('SetWindowIcon', None, [p, p]),
            ('DisableScreenSaver', None, []), ('EnableScreenSaver', None, []), ('DestroyWindow', None, [p])):
        fn = getattr(SDL, 'SDL_' + name)
        fn.restype, fn.argtypes = zurueck, args
    return f


ABGR8888 = 0x16762004               # Bytefolge R, G, B, A
JETZT = lambda: int(time.monotonic() * 1000)                        # noqa: E731

# ------------------------------------------------------------ Zeichnen: Einheiten von 1920 x 1080, Farben 0xAARRGGBB

LINKS, MITTE, RECHTS = range(3)
C_TEXT, C_DIM, C_GOLD, C_BRASS, C_OFF = 0xFFE9DCC0, 0xFFB5A588, 0xFFFFD98A, 0xFFB98A45, 0xFF75694F
C_NIGHT, C_MAGIC = 0x00120C14, 0x00A46BFF


def ALPHA(c, a):
    return c & 0xFFFFFF | int(a * 255 + .5) << 24


class Zeichner:
    def __init__(self, fenster):
        self.ren = SDL.SDL_CreateRenderer(fenster, -1, 2 | 4) or SDL.SDL_CreateRenderer(fenster, -1, 0)
        if not self.ren:
            raise OSError(SDL.SDL_GetError().decode())
        self.fenster, self.gr, self.s = fenster, (0, 0), 1.0
        self.bilder = {n: Image.open(os.path.join(HIER, n)) for n in ('hintergrund.jpg', 'rad.png', 'kern.png')}
        self.merk, self.breiten, self.schriften = collections.OrderedDict(), {}, {}
        self.mess = ImageFont.truetype(os.path.join(HIER, 'schrift.ttf'), 200)
        self.logo, self.logo_seit = None, 0
        SDL.SDL_SetRenderDrawBlendMode(self.ren, 1)

    def groesse(self):
        w, h = C.c_int(), C.c_int()
        SDL.SDL_GetRendererOutputSize(self.ren, C.byref(w), C.byref(h))
        if (w.value, h.value) != self.gr:
            self.leeren()
            self.gr, self.s = (w.value, h.value), h.value / 1080

    def leeren(self):
        for t, _ in self.merk.values():
            SDL.SDL_DestroyTexture(t)
        self.merk.clear()

    def textur(self, schluessel, machen):
        """(Textur, Groesse), gemerkt; machen() liefert ein Bild in RGBA."""
        if schluessel in self.merk:
            self.merk.move_to_end(schluessel)
            return self.merk[schluessel]
        im = machen()
        t = SDL.SDL_CreateTexture(self.ren, ABGR8888, 0, im.width, im.height)
        SDL.SDL_UpdateTexture(t, None, im.tobytes(), im.width * 4)
        SDL.SDL_SetTextureBlendMode(t, 1)
        SDL.SDL_SetTextureScaleMode(t, 1)
        while len(self.merk) > 300:
            SDL.SDL_DestroyTexture(self.merk.popitem(last=False)[1][0])
        self.merk[schluessel] = t, im.size
        return t, im.size

    def kopie(self, t, x, y, w, h, c=0xFFFFFFFF, winkel=None):
        """Textur an Pixelposition; c faerbt weisse Bilder ein."""
        SDL.SDL_SetTextureColorMod(t, c >> 16 & 255, c >> 8 & 255, c & 255)
        SDL.SDL_SetTextureAlphaMod(t, c >> 24)
        r = FRect(x, y, w, h)
        if winkel is None:
            SDL.SDL_RenderCopyF(self.ren, t, None, C.byref(r))
        else:
            SDL.SDL_RenderCopyExF(self.ren, t, None, C.byref(r), winkel, None, 0)

    def hintergrund(self):
        SDL.SDL_SetRenderDrawColor(self.ren, 0, 0, 0, 255)
        SDL.SDL_RenderClear(self.ren)
        t, _ = self.textur('hintergrund', lambda: self.bilder['hintergrund.jpg'].convert('RGB').resize(self.gr, Image.LANCZOS).convert('RGBA'))
        self.kopie(t, 0, 0, *self.gr)

    def raster(self, x, y, w, h):
        """Kanten auf ganze Pixel, mindestens 1 Pixel"""
        s = self.s
        x0, y0 = math.floor(x * s + .5), math.floor(y * s + .5)
        return x0, y0, max(1, math.floor((x + w) * s + .5) - x0), max(1, math.floor((y + h) * s + .5) - y0)

    def rechteck(self, x, y, w, h, c):
        SDL.SDL_SetRenderDrawColor(self.ren, c >> 16 & 255, c >> 8 & 255, c & 255, c >> 24)
        SDL.SDL_RenderFillRectF(self.ren, C.byref(FRect(*self.raster(x, y, w, h))))

    def verlauf(self, x, y, w, h, links, rechts):
        def machen():
            a, b = (tuple(c >> k & 255 for k in (16, 8, 0, 24)) for c in (links, rechts))
            im = Image.new('RGBA', (256, 1))
            im.putdata([tuple(round(p + (q - p) * i / 255) for p, q in zip(a, b)) for i in range(256)])
            return im
        self.kopie(self.textur(('verlauf', links, rechts), machen)[0], *self.raster(x, y, w, h))

    def rahmen(self, x, y, w, h, t, c):
        self.rechteck(x, y, w, t, c)
        self.rechteck(x, y + h - t, w, t, c)
        self.rechteck(x, y + t, t, h - 2 * t, c)
        self.rechteck(x + w - t, y + t, t, h - 2 * t, c)

    def schatten(self, x, y, w, h, rand, a):
        def machen():                   # Viertelgroesse reicht fuer etwas so Weiches
            f = self.s / 4
            m = Image.new('L', (max(1, round((w + 2 * rand) * f)), max(1, round((h + 2 * rand) * f))), 0)
            ImageDraw.Draw(m).rectangle([rand * f, rand * f, (rand + w) * f, (rand + h) * f], fill=round(255 * a))
            m = m.filter(ImageFilter.GaussianBlur(rand * f * .4))
            return Image.merge('RGBA', [Image.new('L', m.size)] * 3 + [m])
        s = self.s
        self.kopie(self.textur(('schatten', w, h, rand, a), machen)[0], (x - rand) * s, (y - rand) * s, (w + 2 * rand) * s, (h + 2 * rand) * s)

    @staticmethod
    def weiss(maske):
        e = Image.new('L', maske.size, 255)
        return Image.merge('RGBA', (e, e, e, maske))

    def linie(self, x0, y0, x1, y1, dicke, c):
        s, d = self.s, dicke * self.s
        ax, ay = math.floor(min(x0, x1) * s - d), math.floor(min(y0, y1) * s - d)
        p = [(v * s - o) * 4 for v, o in ((x0, ax), (y0, ay), (x1, ax), (y1, ay))]

        def machen():
            m = Image.new('L', [(math.ceil(abs(b - a) * s + 2 * d) + 2) * 4 for a, b in ((x0, x1), (y0, y1))], 0)
            z, r = ImageDraw.Draw(m), d * 2
            z.line(p, fill=255, width=max(1, round(d * 4)))
            for px, py in (p[:2], p[2:]):
                z.ellipse([px - r, py - r, px + r, py + r], fill=255)
            return self.weiss(m.resize((m.width // 4, m.height // 4), Image.BOX))
        t, gr = self.textur(('linie', *(round(v, 2) for v in p), round(d, 2)), machen)
        self.kopie(t, ax, ay, *gr, c)

    def zahnrad(self, cx, cy, groesse, jetzt, a=1):
        s = self.s
        puls = .775 + .225 * math.cos(jetzt % 2600 / 2600 * math.tau)
        for name, g, winkel, hell in (('rad.png', groesse * 1.04 * s, jetzt % 14000 / 14000 * 360, a),
                                      ('kern.png', groesse * .37 * s, None, a * puls)):
            n = max(1, round(g))
            t, _ = self.textur((name, n), lambda: self.bilder[name].convert('RGBa').resize((n, n), Image.LANCZOS).convert('RGBA'))
            self.kopie(t, cx * s - g / 2, cy * s - g / 2, g, g, ALPHA(0xFFFFFF, hell), winkel)

    # ---- Menueschrift

    def breite(self, s, em):
        if s not in self.breiten:
            self.breiten[s] = self.mess.getlength(s) / 200
        return self.breiten[s] * em

    def schrift(self, name, em):
        px = max(1.0, round(em * self.s, 2))
        if (name, px) not in self.schriften:
            self.schriften[name, px] = ImageFont.truetype(os.path.join(HIER, name), px)
        return self.schriften[name, px]

    def lage(self, s, x, y, h, em, wo):
        """Pixel: Schreibposition links, Grundlinie; Zeile h senkrecht mittig"""
        if wo != LINKS:
            x -= self.breite(s, em) * (.5 if wo == MITTE else 1)
        auf, ab = self.mess.getmetrics()
        return x * self.s, (y + (h - em * (auf + ab) / 200) / 2 + em * auf / 200) * self.s

    def maske(self, s, em, strich, rand, vx=0.0, vy=0.0):
        f = self.schrift('schrift.ttf', em)
        x0, y0, x1, y1 = f.getbbox(s, anchor='ls', stroke_width=strich)
        ox, oy = math.floor(x0) - rand - 1, math.floor(y0) - rand - 1
        m = Image.new('L', (math.ceil(x1) + rand + 2 - ox, math.ceil(y1) + rand + 2 - oy), 0)
        ImageDraw.Draw(m).text((vx - ox, vy - oy), s, font=f, fill=255, anchor='ls', stroke_width=strich, stroke_fill=255)
        return m, ox, oy

    def text(self, s, x, y, h, em, c, wo=LINKS):
        if not s.strip():
            return 0
        px, py = self.lage(s, x, y, h, em, wo)
        ix, iy = math.floor(px), math.floor(py + .5)
        vx = round((px - ix) * 4) / 4
        strich = em * self.s * .9 / 64 * .6 if c >> 24 == 255 else 0    # etwas kraeftiger, wie die Menueschrift
        k = ('text', s, round(em * self.s, 2), vx, strich > 0)
        if k + ('ort',) not in self.breiten or k not in self.merk:
            m, ox, oy = self.maske(s, em, strich, 0, vx)
            self.breiten[k + ('ort',)] = ox, oy
            self.textur(k, lambda: self.weiss(m))
        t, gr = self.textur(k, None)
        ox, oy = self.breiten[k + ('ort',)]
        self.kopie(t, ix + ox, iy + oy, *gr, c)
        return self.breite(s, em)

    def schein(self, s, x, y, h, em, c, wo=LINKS):
        """Weichgezeichneter Text in einer Farbe"""
        px, py = self.lage(s, x, y, h, em, wo)
        k = ('schein', s, round(em * self.s, 2))
        if k + ('ort',) not in self.breiten or k not in self.merk:
            sigma = .13 * em * self.s
            m, ox, oy = self.maske(s, em, 0, math.ceil(3 * sigma) + 2)
            self.breiten[k + ('ort',)] = ox, oy
            self.textur(k, lambda: self.weiss(m.filter(ImageFilter.GaussianBlur(sigma)).point(lambda v: min(255, int(v * 1.35)))))
        t, gr = self.textur(k, None)
        ox, oy = self.breiten[k + ('ort',)]
        self.kopie(t, round(px) + ox, round(py) + oy, *gr, c)

    # ---- Lesetext

    def zeilen(self, s, f, breit, hoechstens):
        aus = []
        for absatz in s.split('\n'):
            zeile = ''
            for wort in absatz.split(' '):
                while wort:
                    neu = zeile + ' ' + wort if zeile else wort
                    if f.getlength(neu) <= breit:
                        zeile, wort = neu, ''
                    elif zeile:
                        aus.append(zeile)
                        zeile = ''
                    else:               # ein Wort breiter als die Zeile: Pfade
                        n = next((n for n in range(len(wort) - 1, 1, -1) if f.getlength(wort[:n]) <= breit), 1)
                        aus.append(wort[:n])
                        wort = wort[n:]
            aus.append(zeile)
        if len(aus) > hoechstens:
            aus = aus[:hoechstens]
            while aus[-1] and f.getlength(aus[-1] + ' …') > breit:
                aus[-1] = aus[-1][:-1]
            aus[-1] += ' …'
        return aus

    def absatz(self, s, x, y, w, h, em, c):
        f = self.schrift('lese.ttf', em)
        zh = em * self.s * 1.22
        k = ('absatz', s, w, h, round(em * self.s, 2))

        def machen():
            z = self.zeilen(s, f, w * self.s, max(1, int(h * self.s / zh + .15)))
            m = Image.new('L', (math.ceil(w * self.s) + 4, math.ceil(len(z) * zh + zh * .3)), 0)
            for i, t in enumerate(z):
                ImageDraw.Draw(m).text((0, i * zh + zh * .8), t, font=f, fill=255, anchor='ls')
            return self.weiss(m)
        t, gr = self.textur(k, machen)
        self.kopie(t, round(x * self.s), round(y * self.s), *gr, c)

    def pfad(self, s, x, y, w, h, em, c):
        """Eine Zeile, senkrecht mittig; zu lange Pfade werden in der Mitte gekuerzt"""
        f = self.schrift('lese.ttf', em)
        s = s.encode('utf-8', 'replace').decode()

        def machen():
            t, breit = s, w * self.s
            if f.getlength(t) > breit:
                ende = s[s.rstrip('/').rfind('/'):] if '/' in s else s[-12:]
                while len(ende) > 4 and f.getlength('…' + ende) > breit * .75:
                    ende = ende[1:]
                vorn = s[:len(s) - len(ende)]
                while vorn and f.getlength(vorn + '…' + ende) > breit:
                    vorn = vorn[:-1]
                t = vorn + '…' + ende
            m = Image.new('L', (math.ceil(breit) + 4, math.ceil(h * self.s)), 0)
            ImageDraw.Draw(m).text((0, m.height / 2 + em * self.s * .32), t, font=f, fill=255, anchor='ls')
            return self.weiss(m)
        t, gr = self.textur(('pfad', s, w, h, round(em * self.s, 2)), machen)
        self.kopie(t, round(x * self.s), round(y * self.s), *gr, c)

    # ---- Schriftzug

    def logo_laden(self, datei):
        try:
            im = Image.open(datei).convert('RGBa')
        except OSError:
            return
        self.logo = im.resize((1240, round(1240 * im.height / im.width)), Image.LANCZOS)
        self.logo_seit = JETZT()

    def schriftzug(self, jetzt):
        a = min(1.0, (jetzt - self.logo_seit) / 900) if self.logo else 0
        if a < 1:
            s = 'TechnoMage'
            em, x, y, h = 640 / self.breite(s, 1), 1848, 868, 150
            for _ in range(2):
                self.schein(s, x, y + 4, h, em, 0xE6000000, RECHTS)
            px, py = self.lage(s, x, y, h, em, RECHTS)

            def machen():
                rand, ox, oy = self.maske(s, em, 2 * self.s, 0)
                innen = Image.new('L', rand.size, 0)
                ImageDraw.Draw(innen).text((-ox, -oy), s, font=self.schrift('schrift.ttf', em), fill=255, anchor='ls')
                stufen = ((0, (255, 240, 205)), (.4, (255, 217, 138)), (.72, (185, 138, 69)), (1, (122, 84, 38)))
                farbe = Image.new('RGB', (1, rand.height))
                for j in range(rand.height):
                    v = min(1, max(0, ((j + oy + py) / self.s - y - 28) / (h - 44)))
                    k = next(k for k in range(3) if v <= stufen[k + 1][0])
                    (v0, c0), (v1, c1) = stufen[k], stufen[k + 1]
                    farbe.putpixel((0, j), tuple(round(p + (q - p) * (v - v0) / (v1 - v0)) for p, q in zip(c0, c1)))
                im = Image.composite(farbe.resize(rand.size), Image.new('RGB', rand.size, (42, 26, 10)), innen)
                im.putalpha(ImageChops.lighter(rand, innen))
                self.breiten['schriftzug'] = ox, oy
                return im
            t, gr = self.textur('schriftzug', machen)
            ox, oy = self.breiten['schriftzug']
            self.kopie(t, round(px) + ox, round(py) + oy, *gr, ALPHA(0xFFFFFF, 1 - a))
        if self.logo:
            h = 620 * self.logo.height / self.logo.width
            gr = round(620 * self.s), round(h * self.s)
            t, _ = self.textur('logo', lambda: self.logo.resize(gr, Image.LANCZOS).convert('RGBA'))
            self.kopie(t, round(1228 * self.s), round((1022 - h) * self.s), *gr, ALPHA(0xFFFFFF, a))


# ------------------------------------------------------------ Nutzlast (Aufbau: paket_linux.py)

class Kaputt(Exception):
    pass


def kaputt():
    return Kaputt(T('Das Installationsprogramm ist unvollst\u00e4ndig oder besch\u00e4digt. Bitte lade es noch einmal herunter.',
                    'The installer is incomplete or damaged. Please download it again.'))


class Nutzlast:
    def __init__(self, datei, ziel):
        self.datei, self.ziel = datei, ziel
        self.anteil, self.halt = 0.0, False

    def entpacken(self):
        try:
            with open(self.datei, 'rb') as f:
                f.seek(-32, 2)
                marke, lage, laenge, crc, _ = struct.unpack('<8sQQII', f.read(32))
                if marke != b'TMSETUP2':
                    raise kaputt()
                f.seek(lage)
                v = f.read(laenge)
            if zlib.crc32(v) != crc:
                raise kaputt()
            v = json.loads(lzma.decompress(v))
        except (OSError, struct.error, lzma.LZMAError):
            raise kaputt()
        gesamt = sum(d[1] for d in v['dateien'])
        os.makedirs(self.ziel, exist_ok=True)
        if shutil.disk_usage(self.ziel).free < gesamt + (64 << 20):
            raise Kaputt(T('Auf dem Laufwerk f\u00fcr tempor\u00e4re Dateien ist zu wenig Platz (gebraucht werden 500 MB).',
                           'There is not enough space on the drive for temporary files (500 MB are needed).'))
        try:
            self._schreiben(v, gesamt)
        except OSError:
            raise Kaputt(T('Die Dateien des Installationsprogramms lie\u00dfen sich nicht im Ordner f\u00fcr tempor\u00e4re Dateien ablegen.',
                           "The installer's files could not be written to the folder for temporary files."))
        self.anteil = 1.0

    def _schreiben(self, v, gesamt):
        dateien, ab = [], 0                 # (Anfang im Strom, Laenge, Pfad)
        for name, laenge, modus in v['dateien']:
            p = os.path.join(self.ziel, name)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, 'wb') as f:
                f.truncate(laenge)
            os.chmod(p, modus)
            dateien.append((ab, laenge, p))
            ab += laenge
        schloss, fehler, fertig = threading.Lock(), [], [0]
        arbeit, ab = queue.SimpleQueue(), 0
        for lage, gepackt, laenge, crc in v['bloecke']:
            arbeit.put((lage, gepackt, laenge, crc, ab))
            ab += laenge

        def arbeiter():
            try:
                with open(self.datei, 'rb') as q:
                    while not self.halt and not fehler:
                        try:
                            lage, gepackt, laenge, crc, ab = arbeit.get_nowait()
                        except queue.Empty:
                            return
                        q.seek(lage)
                        try:
                            d = lzma.decompress(q.read(gepackt))
                        except lzma.LZMAError:
                            raise kaputt()
                        if len(d) != laenge or zlib.crc32(d) != crc:
                            raise kaputt()
                        for a, n, p in dateien:
                            von, bis = max(a, ab), min(a + n, ab + laenge)
                            if von < bis:
                                with open(p, 'r+b') as f:
                                    f.seek(von - a)
                                    f.write(memoryview(d)[von - ab:bis - ab])
                        with schloss:
                            fertig[0] += laenge
                            self.anteil = fertig[0] / gesamt
            except Exception as e:                                  # noqa: BLE001
                fehler.append(e)
        faeden = [threading.Thread(target=arbeiter) for _ in range(min(6, max(1, (os.cpu_count() or 2) - 1)))]
        for t in faeden:
            t.start()
        for t in faeden:
            t.join()
        if fehler:
            raise fehler[0]


# ------------------------------------------------------------ Ordner

def leer(p):
    """Eine APK aus einem frueheren Lauf zaehlt nicht."""
    try:
        return not set(os.listdir(p)) - {'TechnoMage-Android.apk'}
    except OSError:
        return True


def frei(p):
    while p and not os.path.isdir(p):
        p = os.path.dirname(p)
    try:
        return shutil.disk_usage(p or '/').free
    except OSError:
        return 0


def medien():
    """Eingehaengte CDs, Sticks und Platten: (Ordner, Dateisystem)"""
    sys.path.append(os.path.join(HIER, 'gemeinsam'))
    import system
    aus = [(o, a) for g, o, a in system.einhaengepunkte()
           if a in ('iso9660', 'udf') or (o.startswith(('/media/', '/run/media/', '/mnt/')) and os.path.isdir(o))]
    return sorted(set(aus))


def cd_suchen():
    """Eingehaengte CD mit dem Installationsarchiv des Spiels"""
    for o, a in medien():
        if a in ('iso9660', 'udf'):
            try:
                if {'data1.hdr', 'mov'} <= {f.lower().split(';')[0] for f in os.listdir(o)}:
                    return o
            except OSError:
                pass
    return ''


def xdg(name, vorgabe):
    w = os.environ.get(name, '')
    return w if w.startswith('/') else os.path.expanduser(vorgabe)


def desktop_ordner():
    try:
        with open(os.path.join(xdg('XDG_CONFIG_HOME', '~/.config'), 'user-dirs.dirs'), encoding='utf-8') as f:
            m = re.search(r'^\s*XDG_DESKTOP_DIR="(.*)"', f.read(), re.M)
        p = re.sub(r'\\(.)', r'\1', m[1].replace('$HOME', os.path.expanduser('~'), 1)) if m else ''
    except OSError:
        p = ''
    p = p or os.path.expanduser('~/Desktop')
    return p if os.path.isdir(p) and os.path.realpath(p) != os.path.realpath(os.path.expanduser('~')) else ''


def starter(ziel):
    """Inhalt der .desktop-Datei (Desktop Entry Specification)"""
    def wert(s):
        return s.replace('\\', '\\\\')
    prog = re.sub(r'(["`$\\])', r'\\\1', os.path.join(ziel, 'tm_recomp')).replace('%', '%%')
    return '\n'.join((
        '[Desktop Entry]', 'Type=Application', 'Name=TechnoMage',
        'Comment=' + T('TechnoMage \u2013 Die R\u00fcckkehr der Ewigkeit', 'TechnoMage \u2013 Return of Eternity'),
        'Exec=' + wert('"%s"' % prog), 'Path=' + wert(ziel), 'Icon=' + wert(os.path.join(ziel, 'TechnoMage.png')),
        'Terminal=false', 'Categories=Game;AdventureGame;', 'StartupWMClass=tm_recomp', ''))


def verknuepfen(ziel, desktop, menue):
    """TM_VERKNUEPFUNG lenkt zum Testen beide in einen anderen Ordner um."""
    um = os.environ.get('TM_VERKNUEPFUNG')
    orte = []
    if desktop and (um or desktop_ordner()):
        orte.append((os.path.join(um, 'desktop') if um else desktop_ordner(), True))
    if menue:
        orte.append((os.path.join(um, 'menue') if um else os.path.join(xdg('XDG_DATA_HOME', '~/.local/share'), 'applications'), False))
    for ordner, tisch in orte:
        p = os.path.join(ordner, 'technomage.desktop')
        try:
            os.makedirs(ordner, exist_ok=True)
            with open(p, 'w', encoding='utf-8') as f:
                f.write(starter(ziel))
            os.chmod(p, 0o755)
            if tisch and shutil.which('gio'):       # GNOME startet nur, was als vertrauenswuerdig gilt
                subprocess.run(['gio', 'set', p, 'metadata::trusted', 'true'], capture_output=True, timeout=10)
        except (OSError, subprocess.SubprocessError):
            pass


# ------------------------------------------------------------ Ablauf

SCHRITT = (('Spieldateien kopieren', 'Copying game files'), ('Men\u00fcbilder und Schriften erzeugen', 'Creating menu images and fonts'),
           ('Spielcode \u00fcbersetzen', 'Translating the game code'), ('Programm bauen', 'Building the program'),
           ('Spiel zusammenstellen', 'Assembling the game'),
           ('App f\u00fcr Android bauen', 'Building the Android app'))              # nur mit self.android
S_WAHL, S_LAUF, S_FERTIG, S_FEHLER, S_DATEI = range(5)
(K_KEINER, K_IMAGE, K_ORDNER, K_IMAGE2, K_ORDNER2, K_ZIEL, K_PC, K_DESKTOP, K_START, K_ANDROID, K_LOS, K_ENDE, K_ABBRUCH, K_JA, K_NEIN,
 K_SPIELEN, K_OEFFNEN, K_ZURUECK, K_KLEIN, K_ZU, K_HEIM, K_HOCH, K_WAEHLEN, K_D_ZURUECK) = range(24)
K_MEDIUM, K_ZEILE = 100, 200                # je Eintrag eine Nummer
PX, PW = 1078, 770                          # Tafel wie in den Einstellungen des Spiels
ZEILEN = 10                                 # der Dateiauswahl
IMAGES = ('.iso', '.bin', '.cue', '.img', '.mdf')


class Installer:
    def __init__(self, temp, last):
        self.temp, self.wurzel = temp, os.path.join(temp, 'daten')
        self.last, self.bereit, self.startfehler = last, False, ''
        self.seite = S_WAHL
        self.felder, self.maus, self.fokus, self.gedrueckt, self.tab, self.frage = [], 0, 0, 0, False, False
        self.quelle = self.zweite = self.ziel = ''
        self.pc, self.android = True, False         # was entstehen soll
        self.desktop = self.menue = True
        # Text zur App auf der letzten Seite; lang: vier Zeilen statt drei
        self.app, self.app_fehlt, self.app_lang = '', False, False
        self.von_selbst = False
        self.prueft = self.gut = False
        self.art = self.mangel = self.zusatz = self.fehler = self.letzte = ''
        self.fehlt, self.platz, self.platz_android = 0, 1800000000, 1300000000
        self.anteil = self.gezeigt = 0.0
        self.nr = 1
        self.beginn, self.rest, self.rest_seit = 0, 0.0, 0
        self.lauf, self.prozess, self.meldungen = 0, None, queue.SimpleQueue()
        self.fertig = self.angefangen = False
        self.frei_fuer, self.frei_seit, self.frei_wert = None, 0, 0
        self.datei = {}
        self.neu, self.ende = True, False

    # ---- Konverter

    def beenden_lauf(self):
        self.lauf += 1
        if self.prozess:
            try:                                    # auch Zig und die Helfer
                os.killpg(self.prozess.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            self.prozess.wait()
            self.prozess = None

    def starten(self, *argumente, melden=True):
        self.beenden_lauf()
        self.letzte, self.fertig = '', False
        umgebung = dict(os.environ, PYTHONDONTWRITEBYTECODE='1')
        try:
            with open(os.path.join(self.temp, 'fehler.txt'), 'wb') as err:
                self.prozess = p = subprocess.Popen(
                    [sys.executable, '-X', 'utf8', '-I', '-B', os.path.join(self.wurzel, 'konverter', 'konverter.py'), '--maschine',
                     '--sprache', sprache, *argumente],
                    stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=err, cwd=self.wurzel, env=umgebung, start_new_session=True)
        except OSError:
            return False
        lauf = self.lauf

        def lesen():
            for z in p.stdout:
                if melden:
                    self.meldungen.put((lauf, z.decode('utf-8', 'replace').rstrip('\n')))
            if melden:
                self.meldungen.put((lauf, None))
        threading.Thread(target=lesen, daemon=True).start()
        return True

    def quellen(self):
        return ([] if not self.zweite else ['--zweite', self.zweite]) + [self.quelle]

    def nicht_gestartet(self):
        self.fehler = T('Der Konverter lie\u00df sich nicht starten.', 'The converter could not be started.')
        self.seite = S_FEHLER

    def pruefen(self):
        self.gut, self.mangel, self.art, self.zusatz, self.fehlt, self.anteil = False, '', '', '', 0, 0.0
        self.prueft = bool(self.quelle)
        if self.prueft and self.bereit and not self.starten('--pruefen', *self.quellen()):
            self.nicht_gestartet()

    def entpackt(self, fehler):
        self.bereit = not fehler
        if fehler:
            self.startfehler, self.prueft = fehler, False
        elif self.prueft:
            self.pruefen()

    def los(self):
        if not self.gut or self.seite != S_WAHL or not (self.pc or self.android):
            return
        self.seite, self.fokus, self.frage = S_LAUF, 0, False
        self.anteil = self.gezeigt = 0.0
        self.nr, self.beginn, self.rest = 1, JETZT(), 0.0
        self.app, self.app_fehlt, self.app_lang = '', False, False
        SDL.SDL_DisableScreenSaver()
        if not self.starten(*(['--nur-android'] if not self.pc else ['--android'] if self.android else []), '--ziel', self.ziel, *self.quellen()):
            self.nicht_gestartet()

    def aufraeumen(self):
        """Nach Abbruch oder Fehler: angefangene Dateien entfernen"""
        if self.starten('--aufraeumen', '--ziel', self.ziel, melden=False):
            try:
                self.prozess.wait(60)
            except subprocess.TimeoutExpired:
                pass
        self.beenden_lauf()
        self.angefangen = False

    def lauf_zu_ende(self, gut):
        SDL.SDL_EnableScreenSaver()
        self.frage, self.fokus = False, 0
        if gut:
            if self.pc:
                verknuepfen(self.ziel, self.desktop, self.menue)
            self.seite = S_FERTIG
            SDL.SDL_FlashWindow(self.fenster, 2)    # bis das Fenster nach vorn geholt wird
        else:
            self.aufraeumen()
            self.seite = S_FEHLER

    def zeile(self, z):
        f = (z.split('\t') + ['', '', ''])[:4]
        art, wert = f[0], f[1]
        if art == 'Q':
            self.art = wert
        elif art == 'Z':
            self.zusatz = wert
        elif art == 'M':
            self.fehlt = int(wert)
            klang, eine = f[1] == f[2], self.fehlt == 1
            if klang:
                s = T('Eine Klangdatei fehlt oder ist besch\u00e4digt. ', 'One sound file is missing or damaged. ') if eine else \
                    T('%s Klangdateien fehlen oder sind besch\u00e4digt. ', '%s sound files are missing or damaged. ') % wert
            else:
                s = T('Eine Datei fehlt oder ist besch\u00e4digt. ', 'One file is missing or damaged. ') if eine else \
                    T('%s Dateien fehlen oder sind besch\u00e4digt. ', '%s files are missing or damaged. ') % wert
            self.mangel = s + (
                T('Auch die zweite Quelle enth\u00e4lt sie nicht unbesch\u00e4digt.', 'The second source has no intact copy either.') if self.zweite else
                T('Sie l\u00e4sst sich aus einer zweiten Quelle erg\u00e4nzen, etwa einer Installation oder der CD.',
                  'It can be taken from a second source, such as an installation or the CD.') if eine else
                T('Sie lassen sich aus einer zweiten Quelle erg\u00e4nzen, etwa einer Installation oder der CD.',
                  'They can be taken from a second source, such as an installation or the CD.'))
        elif art == 'G':
            self.platz, self.platz_android = int(wert), int(f[2])
        elif art == 'H':
            self.app = T('F\u00fcrs Handy liegt TechnoMage-Android.apk im Zielordner: aufs Handy kopieren und dort antippen. Zum Spielen brauchst du einen Controller. Die App enth\u00e4lt das ganze Spiel, bitte nicht weitergeben.',
                         'TechnoMage-Android.apk is in the destination folder: copy it to your phone and tap it there. You need a controller to play. The app contains the whole game and is for you only, please do not share it.') + (' ' + wert if wert else '')
            self.app_lang = bool(wert)
        elif art == 'W':
            self.app = T('Das Spiel ist fertig, nur die App f\u00fcr Android lie\u00df sich nicht bauen: ', 'The game is ready, only the Android app could not be built: ') + wert.replace('\\n', '\n')
            self.app_fehlt = self.app_lang = True
        elif art == 'S':
            self.nr = int(wert)
        elif art == 'P':
            self.anteil = float(wert)
        elif art == 'L':
            self.z.logo_laden(wert)
        elif art == 'F':
            self.fertig = True
        elif art in ('A', 'X'):
            self.letzte = wert.replace('\\n', '\n')

    def lauf_beendet(self):
        warum = self.letzte
        if not self.fertig and not warum:           # abgestuerzt: Ende der Fehlerausgabe zeigen
            warum = T('Der Konverter wurde unerwartet beendet.', 'The converter ended unexpectedly.')
            try:
                with open(os.path.join(self.temp, 'fehler.txt'), 'rb') as f:
                    warum += '\n' + f.read()[-400:].decode('utf-8', 'replace')
            except OSError:
                pass
        if self.seite == S_LAUF and not self.fertig and self.fehlt:
            # Erst beim Kopieren aufgefallen (echte CD): zweite Quelle waehlen, Kopiertes behalten
            SDL.SDL_EnableScreenSaver()
            self.frage, self.fokus, self.gut, self.angefangen, self.seite = False, 0, False, True, S_WAHL
        elif self.seite == S_LAUF:
            self.fehler = warum
            self.lauf_zu_ende(self.fertig)
        elif self.prueft:
            self.prueft = False
            self.gut = self.fertig and not self.fehlt
            if not self.fertig:
                self.mangel = warum
            if self.von_selbst and self.gut:
                self.los()
            self.von_selbst = False

    def quelle_setzen(self, p, zweite):
        if not p:
            return
        if zweite:
            self.zweite = p
        else:
            self.quelle, self.zweite = p, ''
        self.pruefen()

    def ziel_setzen(self, p):
        if not p:
            return
        p = os.path.abspath(os.path.expanduser(p))
        if p == '/' or (not leer(p) and not os.path.exists(os.path.join(p, '.tm_konverter_spiel'))):
            p = os.path.join(p, 'TechnoMage')
        self.ziel = p

    # ---- Dateiauswahl

    def waehlen(self, ordner, titel, ab, danach):
        while ab and not os.path.isdir(ab):
            ab = os.path.dirname(ab)
        self.datei = {'ordner': ordner, 'titel': titel, 'danach': danach, 'medien': medien()[:3]}
        self.seite, self.fokus, self.tab = S_DATEI, 0, False
        self.gehe(ab or os.path.expanduser('~'))

    def gehe(self, pfad):
        d = self.datei
        d.update(pfad=os.path.abspath(pfad), ab=0, fehler='')
        try:
            with os.scandir(d['pfad']) as s:
                alle = [(e.name, e.is_dir()) for e in s if not e.name.startswith('.')]
        except OSError:
            alle, d['fehler'] = [], T('Dieser Ordner l\u00e4sst sich nicht \u00f6ffnen.', 'This folder cannot be opened.')
        if d['ordner']:
            d['liste'] = [e for e in alle if e[1]]
        else:
            d['liste'] = [e for e in alle if e[1] or e[0].lower().endswith(IMAGES)]
        d['liste'].sort(key=lambda e: (not e[1], e[0].lower()))

    def rollen(self, n):
        d = self.datei
        d['ab'] = max(0, min(len(d['liste']) - ZEILEN, d['ab'] + n))

    # ---- Bild

    def feld(self, nr, x, y, w, h):
        self.felder.append((nr, x, y, w, h))

    def an(self, nr):
        return self.maus == nr or (self.tab and self.fokus == nr)

    def knopf(self, nr, s, x, y, h, em, wo, aktiv=True):
        """Textknopf; x ist je nach wo linke oder rechte Kante. Rueckgabe: Breite"""
        z, w = self.z, self.z.breite(s, em)
        hell = aktiv and self.an(nr)
        if hell:
            z.schein(s, x, y, h, em, ALPHA(C_MAGIC, .95), wo)
            z.schein(s, x, y, h, em, ALPHA(C_MAGIC, .5), wo)
        z.text(s, x, y, h, em, C_OFF if not aktiv else C_GOLD if hell else C_TEXT, wo)
        if aktiv:
            self.feld(nr, (x - w if wo == RECHTS else x) - 14, y - 4, w + 28, h + 8)
        return w

    def tafel(self, y, h, titel):
        z = self.z
        z.schatten(PX, y + 14, PW, h, 60, .6)
        z.rechteck(PX, y, PW, h, ALPHA(C_NIGHT, .88))
        z.rahmen(PX, y, PW, h, 2, C_BRASS)
        z.rahmen(PX + 9, y + 9, PW - 18, h - 18, 1, ALPHA(C_BRASS, .45))
        z.text(titel, PX + 50, y + 36, 60, min(56, 670 / max(.01, z.breite(titel, 1))), C_GOLD)

    def pfadfeld(self, s, leerer, y):
        self.z.rechteck(PX + 50, y, 670, 50, 0x59000000)
        self.z.rahmen(PX + 50, y, 670, 50, 1, ALPHA(C_BRASS, .6))
        self.z.pfad(s or leerer, PX + 66, y, 638, 50, 25, C_TEXT if s else C_OFF)

    def haken(self, nr, gesetzt, s, y, x=PX + 50, schmal=False, aktiv=True):
        """schmal: nur so breit wie der Text, sonst ganze Zeile. Rueckgabe: rechte Kante"""
        z, hell = self.z, aktiv and self.an(nr)
        w = 42 + z.breite(s, 32)
        l, b = (x - 14, w + 28) if schmal else (PX + 27, 716)
        if hell:
            z.verlauf(l, y, b, 44, 0x6B965FFF, 0x0F965FFF)
            z.rechteck(l, y, 4, 44, C_GOLD)
        z.rechteck(x, y + 9, 26, 26, 0x80000000)
        z.rahmen(x, y + 9, 26, 26, 2, C_OFF if not aktiv else C_GOLD if hell else C_BRASS)
        if gesetzt:
            c = C_GOLD if aktiv else C_OFF
            z.linie(x + 6, y + 22, x + 11, y + 28, 3.2, c)
            z.linie(x + 11, y + 28, x + 21, y + 15, 3.2, c)
        z.text(s, x + 42, y, 44, 32, C_OFF if not aktiv else C_GOLD if hell else C_TEXT)
        if aktiv:
            self.feld(nr, l, y, b, 44)
        return x + w

    @staticmethod
    def gb(n):
        g = n / 1e9
        s = '%.1f GB' % g if g < 10 else '%.0f GB' % g
        if sprache != 'en':
            s = s.replace('.', ',')
        return s.replace('GB', 'Go') if sprache == 'fr' else s

    def bild_wahl(self):
        z = self.z
        self.tafel(64, 760, T('Installation', 'Installation'))
        y, r = 176, PX + 720
        z.text(T('Quelle', 'Source'), PX + 50, y, 44, 36, C_DIM)
        w = self.knopf(K_ORDNER, T('Ordner oder CD \u2026', 'Folder or CD \u2026'), r, y, 44, 32, RECHTS)
        self.knopf(K_IMAGE, T('CD-Image \u2026', 'CD image \u2026'), r - w - 38, y, 44, 32, RECHTS)
        self.pfadfeld(self.quelle, T('CD, CD-Image oder installiertes Spiel', 'CD, CD image or installed game'), y + 50)
        y += 112                                    # 288: Ergebnis der Pruefung, bis 432
        if self.startfehler:
            z.absatz(self.startfehler, PX + 50, y, 670, 130, 24, C_GOLD)
        elif not self.quelle:
            z.absatz(T('Gebraucht wird die Vollversion 1.04 von der Heft-CD der SCREENFUN 03/2004. '
                       'Bei mehreren CD-Images w\u00e4hle ihren Ordner: Die anderen ersetzen besch\u00e4digte Dateien und liefern weitere Sprachen. '
                       'Du kannst alles auch auf dieses Fenster ziehen.',
                       'You need the German full version 1.04 from the cover CD of SCREENFUN 03/2004. '
                       'If you have several CD images, choose their folder: the others replace damaged files and add languages. '
                       'You can also drag everything onto this window.'), PX + 50, y, 670, 150, 22.5, C_DIM)
        elif self.prueft:
            z.zahnrad(PX + 70, y + 20, 40, self.jetzt)
            z.absatz(T('Die Quelle wird gepr\u00fcft \u2026', 'Checking the source \u2026') if self.bereit else
                     T('Einen Moment, der Installer bereitet sich vor \u2026', 'One moment, the installer is getting ready \u2026'),
                     PX + 104, y + 6, 600, 40, 24, C_TEXT)
            f = self.anteil if self.bereit else self.last.anteil
            z.rechteck(PX + 104, y + 46, 616, 3, 0xFF5D4A36)
            z.rechteck(PX + 104, y + 46, max(1, 616 * f), 3, C_BRASS)
        elif self.gut:
            z.linie(PX + 54, y + 20, PX + 62, y + 29, 4, C_GOLD)
            z.linie(PX + 62, y + 29, PX + 78, y + 9, 4, C_GOLD)
            z.absatz(T('TechnoMage 1.04 gefunden (', 'TechnoMage 1.04 found (') + self.art + ').' + (
                T(' Zusammen mit der zweiten Quelle vollst\u00e4ndig.', ' Complete together with the second source.') if self.zweite else ''),
                PX + 96, y + 4, 624, 64, 24, C_TEXT)
            if self.zusatz:
                z.absatz(self.zusatz, PX + 96, y + (68 if self.zweite else 38), 624, 90, 24, C_DIM)
            elif self.zweite:
                z.pfad(self.zweite, PX + 96, y + 66, 624, 34, 22, C_DIM)
        else:
            z.absatz(self.mangel, PX + 50, y, 670, 98 if self.fehlt else 156, 24, C_GOLD)
            if self.fehlt:
                z.text(T('Zweite Quelle', 'Second source'), PX + 50, y + 100, 40, 30, C_DIM)
                w = self.knopf(K_ORDNER2, T('Ordner oder CD \u2026', 'Folder or CD \u2026'), r, y + 100, 40, 30, RECHTS)
                self.knopf(K_IMAGE2, T('CD-Image \u2026', 'CD image \u2026'), r - w - 34, y + 100, 40, 30, RECHTS)
        y = 452
        z.text(T('Ziel', 'Destination'), PX + 50, y, 44, 36, C_DIM)
        self.knopf(K_ZIEL, T('\u00c4ndern \u2026', 'Change \u2026'), r, y, 44, 32, RECHTS)
        self.pfadfeld(self.ziel, '', y + 50)
        if self.frei_fuer != self.ziel or self.jetzt - self.frei_seit > 2000:   # nicht in jedem Bild fragen
            self.frei_fuer, self.frei_seit, self.frei_wert = self.ziel, self.jetzt, frei(self.ziel)
        noetig = self.platz + (self.platz_android if self.android else 0)
        raum = self.frei_wert > noetig
        z.absatz(T('Ben\u00f6tigt ', 'Needs ') + self.gb(noetig) + T(', frei sind ', ', available: ') + self.gb(self.frei_wert) + '.',
                 PX + 50, y + 110, 670, 34, 24, C_DIM if raum else C_GOLD)
        self.haken(K_PC, self.pc, T('Spiel f\u00fcr diesen PC', 'Game for this PC'), 596)
        kurz = T('Verkn\u00fcpfung:', 'Shortcuts:')
        z.text(kurz, PX + 92, 640, 44, 32, C_DIM if self.pc else C_OFF)
        x = self.haken(K_DESKTOP, self.desktop, T('Desktop', 'Desktop'), 640, PX + 92 + z.breite(kurz, 32) + 20, True, self.pc)
        self.haken(K_START, self.menue, T('Men\u00fc', 'Menu'), 640, x + 28, True, self.pc)
        self.haken(K_ANDROID, self.android, T('App f\u00fcr Android-Handys (APK)', 'App for Android phones (APK)'), 684)
        z.rechteck(PX + 50, 728, 670, 1, ALPHA(C_BRASS, .6))
        self.knopf(K_ENDE, T('Beenden', 'Quit'), PX + 50, 749, 43, 36, LINKS)
        self.knopf(K_LOS, T('App bauen', 'Build app') if self.android and not self.pc else T('Installieren', 'Install'),
                   PX + 706, 749, 43, 36, RECHTS, self.gut and raum and (self.pc or self.android))

    def bild_datei(self):
        z, d = self.z, self.datei
        self.tafel(64, 760, d['titel'])
        self.pfadfeld(d['pfad'], '', 164)
        x = PX + 50 + self.knopf(K_HEIM, T('Pers\u00f6nlicher Ordner', 'Home'), PX + 50, 222, 40, 28, LINKS) + 34
        for i, (o, _) in enumerate(d['medien']):
            s = os.path.basename(o)[:16]
            if x + z.breite(s, 28) < PX + 590:
                x += self.knopf(K_MEDIUM + i, s, x, 222, 40, 28, LINKS) + 34
        self.knopf(K_HOCH, T('Nach oben', 'Up'), PX + 720, 222, 40, 28, RECHTS, d['pfad'] != '/')
        z.rechteck(PX + 50, 270, 670, 1, ALPHA(C_BRASS, .6))
        liste, ab = d['liste'], d['ab']
        if not liste:
            z.absatz(d['fehler'] or T('Hier gibt es nichts auszuw\u00e4hlen.', 'Nothing to choose here.'), PX + 50, 290, 670, 60, 24, C_DIM)
        for i, (name, ordner) in enumerate(liste[ab:ab + ZEILEN]):
            y, nr = 280 + i * 43, K_ZEILE + i
            hell = self.an(nr)
            if hell:
                z.verlauf(PX + 27, y, 690, 43, 0x6B965FFF, 0x0F965FFF)
                z.rechteck(PX + 27, y, 4, 43, C_GOLD)
            f = C_GOLD if hell else C_BRASS
            if ordner:
                z.rechteck(PX + 50, y + 11, 11, 4, f)
                z.rechteck(PX + 50, y + 14, 26, 17, f)
            else:                                   # CD
                z.linie(PX + 63, y + 21.5, PX + 63.1, y + 21.5, 22, f)
                z.linie(PX + 63, y + 21.5, PX + 63.1, y + 21.5, 7, 0xFF120C14)
            z.pfad(name, PX + 92, y, 606, 43, 24, C_GOLD if hell else C_TEXT)
            self.feld(nr, PX + 27, y, 690, 43)
        if len(liste) > ZEILEN:                     # Rollbalken
            h = 43 * ZEILEN
            z.rechteck(PX + 726, 280, 4, h, 0xFF5D4A36)
            z.rechteck(PX + 726, 280 + h * ab / len(liste), 4, h * ZEILEN / len(liste), C_GOLD)
        z.rechteck(PX + 50, 728, 670, 1, ALPHA(C_BRASS, .6))
        self.knopf(K_D_ZURUECK, T('Zur\u00fcck', 'Back'), PX + 50, 749, 43, 36, LINKS)
        if d['ordner']:
            self.knopf(K_WAEHLEN, T('Diesen Ordner w\u00e4hlen', 'Choose this folder'), PX + 706, 749, 43, 36, RECHTS, not d['fehler'])

    def bild_lauf(self):
        z = self.z
        self.tafel(64, 760, T('Installation l\u00e4uft', 'Installing') if self.pc else T('App wird gebaut', 'Building the app'))
        y = 186
        for i, s in enumerate(SCHRITT[:3] + SCHRITT[-1:] if not self.pc else SCHRITT if self.android else SCHRITT[:-1]):
            jetzt, war = i + 1 == self.nr, i + 1 < self.nr
            if jetzt:
                z.verlauf(PX + 27, y, 716, 54, 0x6B965FFF, 0x0F965FFF)
                z.rechteck(PX + 27, y, 4, 54, C_GOLD)
                z.zahnrad(PX + 72, y + 27, 40, self.jetzt)
            elif war:
                z.linie(PX + 62, y + 28, PX + 69, y + 36, 3.6, C_BRASS)
                z.linie(PX + 69, y + 36, PX + 83, y + 18, 3.6, C_BRASS)
            else:
                z.rechteck(PX + 69, y + 24, 7, 7, C_OFF)
            z.text(T(*s), PX + 112, y, 54, 36, C_GOLD if jetzt else C_TEXT if war else C_OFF)
            y += 56 if self.android and self.pc else 58
        # Balken wie die Regler der Einstellungen, nur groesser
        self.gezeigt += (self.anteil - self.gezeigt) * .15
        f, y = min(1.0, self.gezeigt), 530
        z.rechteck(PX + 50, y, 670, 30, 0x80000000)
        z.rahmen(PX + 50, y, 670, 30, 2, C_BRASS)
        if f > .002:
            z.verlauf(PX + 55, y + 5, 660 * f, 20, 0xFF6A3FC0, 0xFFA46BFF)
            z.rechteck(PX + 55, y + 5, 660 * f, 5, 0x38FFFFFF)
            z.rechteck(PX + 55 + 660 * f - 2, y + 2, 3, 26, C_GOLD)
        z.text(T('%d %%', '%d%%') % int(f * 100), PX + 720, y + 42, 50, 40, C_TEXT, RECHTS)
        s = (self.jetzt - self.beginn) / 1000
        if self.jetzt - self.rest_seit > 3000:      # nur alle paar Sekunden neu, sonst springt die Zahl
            self.rest = s / self.anteil * (1 - self.anteil) if self.anteil > .01 else 0
            self.rest_seit = self.jetzt
        r = T('Das dauert einige Minuten.', 'This takes a few minutes.')
        if self.anteil > .15 and s > 10:
            m = int(self.rest / 60 + .6)
            r = T('Gleich fertig', 'Almost done') if m < 1 else T('Noch etwa eine Minute', 'About one minute left') if m == 1 else \
                T('Noch etwa ', 'About ') + str(m) + T(' Minuten', ' minutes left')
        z.text(r, PX + 50, y + 42, 50, 32, C_DIM)
        z.absatz(T('Der Code des Spiels wird auf deinem Rechner f\u00fcr Linux \u00fcbersetzt. Du kannst so lange weiterarbeiten.',
                   "The game's code is being translated for Linux on your computer. You can keep working in the meantime.") if self.pc else
                 T('Der Code des Spiels wird auf deinem Rechner f\u00fcr Android \u00fcbersetzt. Du kannst so lange weiterarbeiten.',
                   "The game's code is being translated for Android on your computer. You can keep working in the meantime."),
                 PX + 50, 640, 670, 70, 23, C_DIM)
        z.rechteck(PX + 50, 728, 670, 1, ALPHA(C_BRASS, .6))
        if self.frage:
            z.text(T('Wirklich abbrechen?', 'Really cancel?'), PX + 50, 749, 43, 34, C_GOLD)
            w = self.knopf(K_NEIN, T('Nein', 'No'), PX + 706, 749, 43, 36, RECHTS)
            self.knopf(K_JA, T('Ja', 'Yes'), PX + 706 - w - 50, 749, 43, 36, RECHTS)
        else:
            self.knopf(K_ABBRUCH, T('Abbrechen', 'Cancel'), PX + 706, 749, 43, 36, RECHTS)

    def bild_fertig(self):
        z, rechts = self.z, 1842
        eintraege = ((K_SPIELEN, T('Spielen', 'Play')), (K_OEFFNEN, T('Ordner \u00f6ffnen', 'Open folder')), (K_ENDE, T('Beenden', 'Quit')))
        if not self.pc:                             # nur die App: alles eine Zeile tiefer
            eintraege = eintraege[1:]
        t = T('TechnoMage ist installiert', 'TechnoMage is installed') if self.pc else T('Die App ist fertig', 'The app is ready')
        hoch, tief = 119 if self.app_lang else 92, 548 if self.pc else 636
        titel = tief - hoch - 76
        for _ in range(2):
            z.schein(t, rechts, titel, 70, 52, 0xE6000000, RECHTS)
        z.text(t, rechts, titel, 70, 52, C_GOLD, RECHTS)
        if self.app:                                # zur App fuer Android
            farbe = C_GOLD if self.app_fehlt else C_TEXT
            z.rechteck(rechts - 764, tief - hoch, 764, hoch, ALPHA(C_NIGHT, .82))
            z.rechteck(rechts - 764, tief - hoch, 3, hoch, C_GOLD if self.app_fehlt else C_BRASS)
            z.absatz(self.app, rechts - 746, tief + 6 - hoch, 734, hoch - 12, 22, farbe)
        eins = any(self.an(nr) for nr, _ in eintraege)
        y = 1080 - 262 - 88 * len(eintraege)
        for i, (nr, t) in enumerate(eintraege):
            hell = self.an(nr) or (not eins and not i)
            w = z.breite(t, 64)
            z.schein(t, rechts, y, 88, 64, 0xCC000000, RECHTS)
            if hell:
                z.schein(t, rechts, y, 88, 64, ALPHA(C_MAGIC, .95), RECHTS)
                z.schein(t, rechts, y, 88, 64, ALPHA(C_MAGIC, .6), RECHTS)
                x = rechts - w - 156
                m = (rechts - x) * .45
                z.verlauf(x, y + 82, m, 2, ALPHA(C_BRASS, 0), C_BRASS)
                z.verlauf(x + m, y + 82, rechts - x - m, 2, C_BRASS, C_GOLD)
                z.zahnrad(rechts - w - 52, y + 44, 60, self.jetzt)
            z.text(t, rechts, y + 2, 88, 64, 0xE6000000, RECHTS)
            z.text(t, rechts, y, 88, 64, C_GOLD if hell else C_TEXT, RECHTS)
            self.feld(nr, rechts - w - 96, y, w + 96, 88)
            y += 88

    def bild_fehler(self):
        self.tafel(64, 760, T('Das hat nicht geklappt', 'That did not work'))
        self.z.absatz(self.fehler, PX + 50, 190, 670, 500, 27, C_TEXT)
        self.z.rechteck(PX + 50, 728, 670, 1, ALPHA(C_BRASS, .6))
        self.knopf(K_ENDE, T('Beenden', 'Quit'), PX + 50, 749, 43, 36, LINKS)
        self.knopf(K_ZURUECK, T('Zur\u00fcck', 'Back'), PX + 706, 749, 43, 36, RECHTS)

    def malen(self):
        z = self.z
        self.jetzt = JETZT()
        z.groesse()
        z.hintergrund()
        self.felder = []
        z.schriftzug(self.jetzt)
        (self.bild_wahl, self.bild_lauf, self.bild_fertig, self.bild_fehler, self.bild_datei)[self.seite]()
        k, x = (C_GOLD if self.an(n) else C_TEXT for n in (K_KLEIN, K_ZU))
        z.linie(1812, 40, 1830, 40, 3, k)           # Fensterknoepfe
        z.linie(1870, 22, 1888, 40, 3, x)
        z.linie(1888, 22, 1870, 40, 3, x)
        self.feld(K_KLEIN, 1794, 6, 54, 50)
        self.feld(K_ZU, 1852, 6, 54, 50)
        z.rahmen(0, 0, 1920, 1080, 1, ALPHA(C_BRASS, .7))
        if self.fotos:
            self.foto()
        SDL.SDL_RenderPresent(z.ren)

    fotos = None                                    # Testhilfe TM_FOTO=ORDNER: jede Sekunde ein Bild

    def foto(self):
        n = self.jetzt // 1000
        if n != getattr(self, 'letztes_foto', None):
            self.letztes_foto = n
            w, h = self.z.gr
            b = C.create_string_buffer(w * h * 4)
            SDL.SDL_RenderReadPixels(self.z.ren, None, ABGR8888, b, w * 4)
            Image.frombuffer('RGBA', (w, h), b, 'raw', 'RGBA', 0, 1).convert('RGB').save(
                os.path.join(self.fotos, 'bild_%03d_%d.png' % ((self.jetzt - self.seit) // 1000, self.seite)))

    # ---- Bedienung

    def schliessen(self):
        if self.seite == S_LAUF:
            self.frage, self.fokus = True, K_NEIN
        else:
            self.ende = True

    def druecken(self, nr):
        self.neu = True
        d = self.datei
        if nr in (K_IMAGE, K_IMAGE2):
            self.waehlen(False, T('CD-Image von TechnoMage w\u00e4hlen', 'Choose a CD image of TechnoMage'), self.quelle,
                         lambda p: self.quelle_setzen(p, nr == K_IMAGE2))
        elif nr in (K_ORDNER, K_ORDNER2):
            self.waehlen(True, T('Ordner der Installation oder CD-Laufwerk w\u00e4hlen', 'Choose the installation folder or CD drive'), self.quelle,
                         lambda p: self.quelle_setzen(p, nr == K_ORDNER2))
        elif nr == K_ZIEL:
            if self.angefangen:
                self.aufraeumen()
            self.waehlen(True, T('Wohin soll TechnoMage?', 'Where should TechnoMage go?'), self.ziel, self.ziel_setzen)
        elif nr == K_HEIM:
            self.gehe(os.path.expanduser('~'))
        elif nr == K_HOCH:
            self.gehe(os.path.dirname(d['pfad']))
        elif K_MEDIUM <= nr < K_ZEILE:
            self.gehe(d['medien'][nr - K_MEDIUM][0])
        elif nr >= K_ZEILE:
            name, ordner = d['liste'][d['ab'] + nr - K_ZEILE]
            p = os.path.join(d['pfad'], name)
            if ordner:
                self.gehe(p)
            else:
                self.seite = S_WAHL
                d['danach'](p)
        elif nr == K_WAEHLEN:
            self.seite = S_WAHL
            d['danach'](d['pfad'])
        elif nr == K_D_ZURUECK:
            self.seite, self.fokus = S_WAHL, 0
        elif nr == K_PC:
            self.pc = not self.pc
        elif nr == K_DESKTOP:
            self.desktop = not self.desktop
        elif nr == K_START:
            self.menue = not self.menue
        elif nr == K_ANDROID:
            self.android = not self.android
        elif nr == K_LOS:
            self.los()
        elif nr == K_ABBRUCH:
            self.frage, self.fokus = True, K_NEIN
        elif nr == K_NEIN:
            self.frage, self.fokus = False, K_ABBRUCH
        elif nr == K_JA:
            self.beenden_lauf()
            SDL.SDL_EnableScreenSaver()
            self.aufraeumen()
            self.frage, self.fokus, self.seite = False, 0, S_WAHL
        elif nr == K_SPIELEN:
            subprocess.Popen([os.path.join(self.ziel, 'tm_recomp')], cwd=self.ziel, start_new_session=True, stdin=subprocess.DEVNULL,
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            self.ende = True
        elif nr == K_OEFFNEN:
            try:
                subprocess.Popen(['xdg-open', self.ziel], start_new_session=True, stdin=subprocess.DEVNULL,
                                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            except OSError:
                pass
        elif nr == K_ZURUECK:
            self.seite = S_WAHL
            self.pruefen()
        elif nr == K_KLEIN:
            SDL.SDL_MinimizeWindow(self.fenster)
        elif nr in (K_ENDE, K_ZU):
            self.schliessen()

    def unter(self, x, y):
        """Knopf an einer Stelle des Fensters"""
        w, h = C.c_int(), C.c_int()
        SDL.SDL_GetWindowSize(self.fenster, C.byref(w), C.byref(h))
        f = 1080 / max(1, h.value)
        x, y = x * f, y * f
        return next((nr for nr, a, b, c, d in self.felder if a <= x < a + c and b <= y < b + d), K_KEINER)

    def taste(self, t, mod):
        TAB, HOCH, RUNTER, LI, RE, EIN, LEER, ESC, EIN2 = 9, 0x40000052, 0x40000051, 0x40000050, 0x4000004F, 13, 32, 27, 0x40000058
        self.neu = True
        folge = [f[0] for f in self.felder[:-2]]    # ohne die Fensterknoepfe
        i = folge.index(self.fokus) if self.fokus in folge else -1
        zurueck = t in (HOCH, LI) or (t == TAB and mod & 3)
        if t in (TAB, HOCH, RUNTER, LI, RE):
            if self.seite == S_DATEI and self.tab and t in (HOCH, RUNTER) and self.fokus >= K_ZEILE:
                # am Rand der Liste rollen statt weitergehen
                n, ab = self.fokus - K_ZEILE, self.datei['ab']
                if (t == HOCH and n == 0 and ab > 0) or (t == RUNTER and n == ZEILEN - 1 and ab + ZEILEN < len(self.datei['liste'])):
                    self.rollen(-1 if t == HOCH else 1)
                    return
            if folge:
                self.fokus = folge[(len(folge) - 1 if i <= 0 else i - 1) if zurueck else (i + 1) % len(folge)]
            self.tab, self.maus = True, 0
        elif t in (EIN, EIN2, LEER):
            nr = self.fokus if self.tab and i >= 0 else (K_SPIELEN if self.pc else K_OEFFNEN) if self.seite == S_FERTIG else K_LOS if self.seite == S_WAHL and self.gut else 0
            if nr in folge:
                self.druecken(nr)
        elif t == ESC:
            if self.frage:
                self.druecken(K_NEIN)
            elif self.seite == S_DATEI:
                self.druecken(K_D_ZURUECK)
            elif self.seite != S_FERTIG:
                self.schliessen()

    def ereignis(self, e):
        art = struct.unpack_from('<I', e)[0]
        if art == 0x100:                            # QUIT
            self.schliessen()
            self.neu = True
        elif art == 0x200:                          # WINDOWEVENT: Groesse, freigelegt, Maus verlassen
            self.neu = True
            if e[12] == 11 and self.maus:
                self.maus = 0
        elif art == 0x300:
            self.taste(*struct.unpack_from('<iH', e, 20))
        elif art == 0x400:
            nr = self.unter(*struct.unpack_from('<ii', e, 20))
            if nr != self.maus:
                self.maus, self.tab, self.neu = nr, False, True
        elif art in (0x401, 0x402) and e[16] == 1:
            nr = self.unter(*struct.unpack_from('<ii', e, 20))
            if art == 0x401:
                self.gedrueckt = nr
            else:
                if nr and nr == self.gedrueckt:
                    self.druecken(nr)
                self.gedrueckt = 0
        elif art == 0x403 and self.seite == S_DATEI:
            self.rollen(-3 * struct.unpack_from('<i', e, 20)[0])
            self.neu = True
        elif art == 0x1000:                         # DROPFILE
            zeiger = struct.unpack_from('<Q', e, 8)[0]
            if zeiger:
                p = os.fsdecode(C.string_at(zeiger))
                SDL.SDL_free(zeiger)
                if self.seite in (S_WAHL, S_DATEI):
                    self.seite = S_WAHL
                    self.quelle_setzen(p, bool(self.fehlt and not self.zweite and self.quelle != p))
            self.neu = True

    def zeige(self):
        """Fenster und Hauptschleife"""
        sdl_laden()
        for n, w in ((b'SDL_APP_NAME', b'TechnoMage-Installer'), (b'SDL_VIDEO_X11_WMCLASS', b'TechnoMage-Installer'),
                     (b'SDL_VIDEO_WAYLAND_WMCLASS', b'TechnoMage-Installer'), (b'SDL_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR', b'0')):
            SDL.SDL_SetHint(n, w)
        if SDL.SDL_Init(0x20):
            raise OSError(SDL.SDL_GetError().decode())
        if SDL.SDL_GetCurrentVideoDriver() not in (b'x11', b'wayland'):     # sonst zeichnet SDL ins Leere
            raise OSError(T('kein Desktop (X11 oder Wayland)', 'no desktop (X11 or Wayland)'))
        # Halbe Bildschirmhoehe, mindestens 1280 x 720, hoechstens 90 % des Bildschirms, auf dem der Zeiger ist
        mx, my, r, nr = C.c_int(), C.c_int(), Rect(), 0
        SDL.SDL_GetGlobalMouseState(C.byref(mx), C.byref(my))
        for i in range(SDL.SDL_GetNumVideoDisplays()):
            SDL.SDL_GetDisplayUsableBounds(i, C.byref(r))
            if r.x <= mx.value < r.x + r.w and r.y <= my.value < r.y + r.h:
                nr = i
        SDL.SDL_GetDisplayUsableBounds(nr, C.byref(r))
        h = min(max(720, r.h * .5), r.h * .9, r.w * .9 * 9 / 16)    # DPI-Angaben sind hier unzuverlaessig
        h = max(360, int(h))
        mitte = 0x2FFF0000 | nr
        self.fenster = SDL.SDL_CreateWindow(T('TechnoMage-Installer', 'TechnoMage Installer').encode(), mitte, mitte, round(h * 16 / 9), h,
                                            0x10 | 0x2000)          # ohne Rahmen, volle Aufloesung
        if not self.fenster:
            raise OSError(SDL.SDL_GetError().decode())
        self.z = Zeichner(self.fenster)
        symbol = Image.open(os.path.join(HIER, 'symbol.png')).convert('RGBA').tobytes()
        SDL.SDL_SetWindowIcon(self.fenster, SDL.SDL_CreateRGBSurfaceWithFormatFrom(symbol, 256, 256, 32, 1024, ABGR8888))
        # sonst am Bild verschieben
        verschieben = HITTEST(lambda w, p, d: 0 if self.unter(p[0].x, p[0].y) else 1)
        SDL.SDL_SetWindowHitTest(self.fenster, verschieben, None)
        zeiger, gezeigt = [SDL.SDL_CreateSystemCursor(n) for n in (0, 11)], None
        self.jetzt = self.seit = JETZT()
        puffer, zuletzt = C.create_string_buffer(64), 0
        fertig = queue.SimpleQueue()

        def packen():
            try:
                self.last.entpacken()
                fertig.put('')
            except Kaputt as e:
                fertig.put(str(e))
            except Exception as e:                                  # noqa: BLE001
                fertig.put('%s: %s' % (type(e).__name__, e))
        faden = threading.Thread(target=packen)
        faden.start()
        self.pruefen()
        naechstes = 0
        while not self.ende:
            jetzt = JETZT()
            if SDL.SDL_WaitEventTimeout(puffer, max(1, min(40, naechstes - jetzt))):
                self.ereignis(puffer.raw)
                while SDL.SDL_PollEvent(puffer):
                    self.ereignis(puffer.raw)
            while not fertig.empty():
                self.entpackt(fertig.get())
                self.neu = True
            while not self.meldungen.empty():
                lauf, z = self.meldungen.get()
                if lauf == self.lauf:
                    if z is None:
                        self.lauf_beendet()
                    else:
                        self.zeile(z)
                    self.neu = True
            # Zahnrad, Balken und Ueberblendung bewegen sich; sonst reicht ein Bild je Sekunde
            jetzt = JETZT()
            bewegt = self.seite in (S_LAUF, S_FERTIG) or self.prueft
            if jetzt >= naechstes and (self.neu or bewegt or jetzt - zuletzt > 1000):
                self.neu = False
                if not SDL.SDL_GetWindowFlags(self.fenster) & 0x40:                 # nicht minimiert
                    self.malen()
                zuletzt, naechstes = jetzt, jetzt + (33 if bewegt else 15)
            if (self.maus > 0) != gezeigt:
                gezeigt = self.maus > 0
                SDL.SDL_SetCursor(zeiger[gezeigt])
        SDL.SDL_DestroyWindow(self.fenster)
        self.last.halt = True
        faden.join()
        self.beenden_lauf()
        if self.angefangen:
            self.aufraeumen()
        SDL.SDL_Quit()


# ------------------------------------------------------------ Start

def reste_entfernen(temp):
    """Ordner abgestuerzter Laeufe: Ihre Sperre haelt niemand mehr."""
    for p in glob.glob(os.path.join(glob.escape(os.path.dirname(temp)), 'TechnoMage-Installer.??????')):
        if p == temp or not os.path.isfile(os.path.join(p, 'sperre')):
            continue
        try:
            with open(os.path.join(p, 'sperre')) as f:
                fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                shutil.rmtree(p, ignore_errors=True)
        except OSError:
            pass


def main():
    global sprache
    last, temp, args = sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3:]
    sys.path.append(os.path.join(HIER, 'gemeinsam'))
    import system
    sprache = system.sprache()
    if '--sprache' in args[:-1] and args[args.index('--sprache') + 1] in SPRACHEN:
        sprache = args[args.index('--sprache') + 1]
    TEXTE.update(texte_lesen(os.path.join(HIER, 'texte.h')))
    sperre = open(os.path.join(temp, 'sperre'), 'w')                # offen halten
    fcntl.flock(sperre, fcntl.LOCK_EX)
    reste_entfernen(temp)
    nutz = Nutzlast(last, os.path.join(temp, 'daten'))
    if '--konsole' in args:
        args.remove('--konsole')
        try:
            nutz.entpacken()
        except Kaputt as e:
            print(e, file=sys.stderr)
            return 1
        if '--ziel' not in args and not {'--pruefen', '--help', '-h'} & set(args):
            args += ['--ziel', os.path.abspath('TechnoMage-Spiel')]
        return subprocess.call([sys.executable, '-X', 'utf8', '-I', '-B', os.path.join(temp, 'daten', 'konverter', 'konverter.py'), *args])

    f = Installer(temp, nutz)
    f.fotos = os.environ.get('TM_FOTO')
    ziel, i = '', 0
    while i < len(args):
        s, wert = args[i], args[i + 1] if i + 1 < len(args) else None
        if s == '--los':
            f.von_selbst = True
        elif s == '--ohne-verknuepfungen':
            f.desktop = f.menue = False
        elif s == '--android':
            f.android = True
        elif s == '--nur-android':
            f.android, f.pc = True, False
        elif s in ('--quelle', '--zweite', '--ziel', '--sprache') and wert is not None:
            i += 1
            if s == '--quelle':
                f.quelle = os.path.abspath(wert)
            elif s == '--zweite':
                f.zweite = os.path.abspath(wert)
            elif s == '--ziel':
                ziel = wert
        elif s in ('--help', '-h'):
            print(__doc__.split('\n\n', 2)[2])
            return 0
        elif not s.startswith('-'):
            f.quelle = os.path.abspath(s)
        i += 1
    f.quelle = f.quelle or cd_suchen()
    f.ziel_setzen(ziel or os.path.join('~', T('Spiele/TechnoMage', 'Games/TechnoMage')))
    try:
        f.zeige()
    except OSError as e:
        print(T('Hier l\u00e4sst sich kein Fenster \u00f6ffnen: %s\nOhne Fenster: sh TechnoMage-Installer-Linux-AMD64.run --konsole QUELLE --ziel ORDNER',
                'No window can be opened here: %s\nWithout a window: sh TechnoMage-Installer-Linux-AMD64.run --konsole SOURCE --ziel FOLDER') % e, file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
