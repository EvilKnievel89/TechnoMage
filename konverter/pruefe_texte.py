"""Nur zum Entwickeln: Haben alle Texte des Installers eine Uebersetzung mit denselben Platzhaltern?

Aufruf: python konverter/pruefe_texte.py       (Rueckgabe 1, wenn etwas fehlt)
"""
import ast
import glob
import os
import re
import sys

HIER = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HIER)
from texte import TEXTE                                             # noqa: E402

INTERN = ('upx.py', 'spielcode.py')     # Meldungen fuer Entwickler, bleiben englisch
WORT = r'((?:L"(?:[^"\\]|\\.)*"\s*)+)'
PLATZ = r'%(?:\(\w+\))?[.\d]*[sdf%]'


def cpp(roh):
    s = ''.join(re.findall(r'L"((?:[^"\\]|\\.)*)"', roh))
    return re.sub(r'\\u([0-9a-fA-F]{4})', lambda m: chr(int(m[1], 16)), s)


def lies(p):
    with open(p, encoding='utf-8') as f:
        return f.read()


def main():
    fehler, python, fenster = [], set(), set()
    for p in glob.glob(os.path.join(HIER, '*.py')):
        if os.path.basename(p) in INTERN:
            continue
        for n in ast.walk(ast.parse(lies(p))):
            if isinstance(n, ast.Call) and getattr(n.func, 'id', '') == 'T' and len(n.args) == 2:
                python.add(ast.literal_eval(n.args[1]))
    import konverter
    python |= {s[1] for s in konverter.SCHRITTE} | {s[1] for s in konverter.SPRACHEN.values()}
    setup = os.path.join(os.path.dirname(HIER), 'src', 'setup')
    for p in ('setup.cpp', 'nutzlast.cpp'):
        s = lies(os.path.join(setup, p))
        fenster |= {cpp(m[1]) for m in re.findall(r'\bT\(' + WORT + r',\s*' + WORT + r'\)', s)}
        for b in re.findall(r'SCHRITT\[\]\[2\] = \{(.*?)\};', s, re.S):
            fenster |= {cpp(m[1]) for m in re.findall(r'\{ ' + WORT + ', ' + WORT + r' \}', b)}
    tab = {cpp(m[0]): tuple(cpp(x) for x in m[1:])
           for m in re.findall(r'\{ ' + WORT + r',\s*\{ ' + WORT + r',\s*' + WORT + r',\s*' + WORT + r'\} \}', lies(os.path.join(setup, 'texte.h')))}
    # Fenster fuer Linux: eigene Texte und die aus texte.h
    baum = ast.parse(lies(os.path.join(setup, 'linux', 'fenster.py')))
    linux, eigene = set(), {}
    for n in ast.walk(baum):
        if isinstance(n, ast.Call) and getattr(n.func, 'id', '') == 'T' and len(n.args) == 2:
            linux.add(ast.literal_eval(n.args[1]))
        elif isinstance(n, ast.Assign) and getattr(n.targets[0], 'id', '') in ('EIGENE', 'SCHRITT'):
            v = ast.literal_eval(n.value)
            if isinstance(v, dict):
                eigene = v
            else:
                linux |= {s[1] for s in v}
    fehler += ['Fenster Linux, ohne Uebersetzung: %r' % t for t in sorted(linux - set(eigene) - set(tab))]
    for name, soll, ist in (('Konverter', python, TEXTE), ('Fenster', fenster, tab), ('Fenster Linux, eigene', linux - set(tab), eigene)):
        fehler += ['%s, ohne Uebersetzung: %r' % (name, t) for t in sorted(soll - set(ist))]
        fehler += ['%s, unbenutzt: %r' % (name, t) for t in sorted(set(ist) - soll)]
        fehler += ['%s, andere Platzhalter: %r' % (name, u) for en, t in ist.items() for u in t
                   if re.findall(PLATZ, u) != re.findall(PLATZ, en)]
        fehler += ['%s, nicht drei Sprachen: %r' % (name, en) for en, t in ist.items() if len(t) != 3]
        print('%s: %d Texte' % (name, len(soll)))
    print('\n'.join(fehler) or 'vollstaendig')
    return bool(fehler)


if __name__ == '__main__':
    sys.exit(main())
