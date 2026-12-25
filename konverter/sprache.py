"""Meldungen in fuenf Sprachen: wie das System, sonst Englisch (oder --sprache de|en|fr|it|es)."""
import system
from texte import TEXTE

SPRACHEN = ('de', 'en', 'fr', 'it', 'es')
aktuell = system.sprache()


def waehle(sprache):
    global aktuell
    aktuell = sprache


def T(de, en):
    if aktuell == 'de':
        return de
    if aktuell != 'en' and en in TEXTE:
        return TEXTE[en][SPRACHEN.index(aktuell) - 2]
    return en
