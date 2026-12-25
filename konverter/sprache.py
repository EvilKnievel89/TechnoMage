"""Meldungen in zwei Sprachen: Deutsch auf deutschem Windows, sonst Englisch (oder --sprache de|en)."""
import ctypes

LANG_GERMAN = 7                         # winnt.h; die unteren 10 Bit sind die Hauptsprache
englisch = ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3ff != LANG_GERMAN


def waehle(sprache):
    global englisch
    englisch = sprache != 'de'


def T(de, en):
    return en if englisch else de
