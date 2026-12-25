"""Meldungen in fuenf Sprachen: wie Windows, sonst Englisch (oder --sprache de|en|fr|it|es)."""
import ctypes

from texte import TEXTE

SPRACHEN = ('de', 'en', 'fr', 'it', 'es')
# winnt.h: LANG_GERMAN, LANG_FRENCH, LANG_ITALIAN, LANG_SPANISH; die unteren 10 Bit sind die Hauptsprache
aktuell = {0x07: 'de', 0x0c: 'fr', 0x10: 'it', 0x0a: 'es'}.get(ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3ff, 'en')


def waehle(sprache):
    global aktuell
    aktuell = sprache


def T(de, en):
    if aktuell == 'de':
        return de
    if aktuell != 'en' and en in TEXTE:
        return TEXTE[en][SPRACHEN.index(aktuell) - 2]
    return en
