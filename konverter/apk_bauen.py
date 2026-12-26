"""APK zusammensetzen und signieren, nur mit der Python-Standardbibliothek.

huelle.apk (eigener Code) + libspielcode.so + Spieldaten -> eine installierbare
APK, ohne Android-SDK und Java. Signiert wird nach APK Signature Scheme v2
(source.android.com/docs/security/features/apksigning/v2) mit ECDSA P-256.

Schluessel: eigene Datei je Rechner. Mit einem anderen Schluessel nimmt das
Handy eine neue Fassung nicht als Update an.
"""
import concurrent.futures as cf
import hashlib
import hmac
import json
import os
import secrets
import struct
import zipfile
import zlib

GRENZE = 2**31 - 2**20                  # ab 2 GB wird die Installation unzuverlaessig


class ZuGross(Exception):
    pass


# ------------------------------------------------------------------ ECDSA P-256 (FIPS 186-4)
P = 2**256 - 2**224 + 2**192 + 2**96 - 1
N = 0xFFFFFFFF00000000FFFFFFFFFFFFFFFFBCE6FAADA7179E84F3B9CAC2FC632551
G = (0x6B17D1F2E12C4247F8BCE6E563A440F277037D812DEB33A0F4A13945D898C296,
     0x4FE342E2FE1A7F9B8EE7EB4A7C0F9E162BCE33576B315ECECBB6406837BF51F5)


def _plus(a, b):
    if a is None or b is None:
        return a or b
    if a[0] == b[0]:
        if (a[1] + b[1]) % P == 0:
            return None
        m = (3 * a[0] * a[0] - 3) * pow(2 * a[1], -1, P) % P
    else:
        m = (b[1] - a[1]) * pow(b[0] - a[0], -1, P) % P
    x = (m * m - a[0] - b[0]) % P
    return x, (m * (a[0] - x) - a[1]) % P


def _mal(k, q):
    r = None
    while k:
        if k & 1:
            r = _plus(r, q)
        q, k = _plus(q, q), k >> 1
    return r


def _der(art, *inhalt):
    b = b''.join(inhalt)
    n = len(b)
    lang = bytes([n]) if n < 128 else (lambda l: bytes([128 + len(l)]) + l)(n.to_bytes((n.bit_length() + 7) // 8, 'big'))
    return bytes([art]) + lang + b


def _zahl(n):
    return _der(2, n.to_bytes(n.bit_length() // 8 + 1, 'big'))


ECDSA_SHA256 = _der(0x30, bytes.fromhex('06082a8648ce3d040302'))
EC_P256 = _der(0x30, bytes.fromhex('06072a8648ce3d0201'), bytes.fromhex('06082a8648ce3d030107'))


def unterschreiben(d, daten):
    h = hashlib.sha256(daten).digest()
    # k nach RFC 6979, haengt nur von Schluessel und Daten ab
    e = (int.from_bytes(h, 'big') % N).to_bytes(32, 'big')
    v, k = b'\1' * 32, b'\0' * 32
    for m in (b'\0', b'\1'):
        k = hmac.new(k, v + m + d.to_bytes(32, 'big') + e, 'sha256').digest()
        v = hmac.new(k, v, 'sha256').digest()
    while True:
        v = hmac.new(k, v, 'sha256').digest()
        z = int.from_bytes(v, 'big')
        if 0 < z < N:
            r = _mal(z, G)[0] % N
            s = pow(z, -1, N) * (int.from_bytes(h, 'big') + r * d) % N
            if r and s:
                return _der(0x30, _zahl(r), _zahl(s))
        k = hmac.new(k, v + b'\0', 'sha256').digest()
        v = hmac.new(k, v, 'sha256').digest()


def schluessel(pfad):
    """(geheime Zahl, oeffentlicher Schluessel, Zertifikat); legt die Datei beim ersten Mal an."""
    if not os.path.exists(pfad):
        d = secrets.randbelow(N - 1) + 1
        name = _der(0x30, _der(0x31, _der(0x30, bytes.fromhex('0603550403'), _der(0x0C, b'TechnoMage'))))
        dauer = _der(0x30, _der(0x17, b'260101000000Z'), _der(0x18, b'20760101000000Z'))
        tbs = _der(0x30, _der(0xA0, _zahl(2)), _zahl(secrets.randbits(63) | 1), ECDSA_SHA256, name, dauer, name, _spki(d))
        zert = _der(0x30, tbs, ECDSA_SHA256, _der(3, b'\0', unterschreiben(d, tbs)))
        with os.fdopen(os.open(pfad + '.neu', os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), 'w') as f:
            json.dump({'schluessel': '%064x' % d, 'zertifikat': zert.hex()}, f)
        os.replace(pfad + '.neu', pfad)
    with open(pfad) as f:
        j = json.load(f)
    d = int(j['schluessel'], 16)
    return d, _spki(d), bytes.fromhex(j['zertifikat'])


def _spki(d):
    x, y = _mal(d, G)
    return _der(0x30, EC_P256, _der(3, b'\0\4', x.to_bytes(32, 'big'), y.to_bytes(32, 'big')))


# ------------------------------------------------------------------ ZIP und Signatur
def _lp(*teile):
    return b''.join(struct.pack('<I', len(t)) + t for t in teile)


def _packen(auftrag):
    name, quelle, fest = auftrag
    if isinstance(quelle, bytes):
        roh = quelle
    else:
        with open(quelle, 'rb') as f:
            roh = f.read()
    crc, daten, art = zlib.crc32(roh), roh, 0
    if not fest and roh:
        z = zlib.compressobj(6, zlib.DEFLATED, -15)
        g = z.compress(roh) + z.flush()
        if len(g) < len(roh) * 0.95:
            daten, art = g, 8
    return name, daten, art, crc, len(roh)


def bauen(huelle, dateien, ziel, schluesseldatei, melde=lambda anteil: None):
    """dateien: Name in der APK -> Pfad oder Inhalt, ersetzt Gleichnamiges der Huelle. Bibliotheken bleiben ungepackt an 16-KB-Grenzen."""
    arbeit = []
    with zipfile.ZipFile(huelle) as z:
        for i in z.infolist():
            if i.filename in dateien:
                continue
            fest = i.filename.endswith('.so') or i.filename == 'resources.arsc'
            arbeit.append((i.filename, z.read(i), fest))
    arbeit += [(n, p, n.endswith('.so')) for n, p in sorted(dateien.items())]
    stueck, digests, verzeichnis, lage = 1 << 20, [], [], 0

    def summe(b):
        return hashlib.sha256(b'\xa5' + struct.pack('<I', len(b)) + b).digest()

    with open(ziel + '.neu', 'wb') as f, cf.ThreadPoolExecutor(max(2, (os.cpu_count() or 4) - 2)) as pool:
        rest, offen = bytearray(), []

        def schreiben(b):
            nonlocal lage
            f.write(b)
            lage += len(b)
            rest.extend(b)
            n = len(rest) // stueck * stueck
            if n:
                m = bytes(rest[:n])
                offen.extend(pool.submit(summe, m[i:i + stueck]) for i in range(0, n, stueck))
                del rest[:n]

        fertig, laufend, i = 0, [], 0
        while fertig < len(arbeit):             # hoechstens 32 Dateien gleichzeitig im Speicher
            while i < len(arbeit) and len(laufend) < 32:
                laufend.append(pool.submit(_packen, arbeit[i]))
                i += 1
            name, daten, art, crc, roh = laufend.pop(0).result()
            nb = name.encode()
            grenze = 16384 if name.endswith('.so') else 4
            fuell = -(lage + 30 + len(nb)) % grenze if art == 0 else 0
            if 0 < fuell < 4:                   # ein Zusatzfeld braucht mindestens 4 Byte
                fuell += grenze
            zusatz = struct.pack('<HH', 0xD935, fuell - 4) + bytes(fuell - 4) if fuell else b''
            kopf = struct.pack('<HHHHHIII', 20, 0x800, art, 0, 0x5A21, crc, len(daten), roh)
            verzeichnis.append(struct.pack('<IH', 0x02014B50, 20) + kopf + struct.pack('<HHHHHII', len(nb), 0, 0, 0, 0, 0, lage) + nb)
            if lage + len(daten) > GRENZE:
                raise ZuGross('%d MB' % ((lage + len(daten)) >> 20))
            schreiben(struct.pack('<I', 0x04034B50) + kopf + struct.pack('<HH', len(nb), len(zusatz)) + nb + zusatz + daten)
            fertig += 1
            melde(fertig / len(arbeit))
        digests = [o.result() for o in offen]
        if rest:
            digests.append(summe(bytes(rest)))
        zentral = b''.join(verzeichnis)
        ende = lambda ab: struct.pack('<IHHHHIIH', 0x06054B50, 0, 0, len(arbeit), len(arbeit), len(zentral), ab, 0)
        digests += [summe(zentral[a:a + stueck]) for a in range(0, len(zentral), stueck)] + [summe(ende(lage))]
        alles = hashlib.sha256(b'\x5a' + struct.pack('<I', len(digests)) + b''.join(digests)).digest()

        d, oeffentlich, zert = schluessel(schluesseldatei)
        art = struct.pack('<I', 0x0201)         # ECDSA mit SHA-256
        inhalt = _lp(_lp(art + _lp(alles))) + _lp(_lp(zert)) + _lp(b'')
        signer = _lp(inhalt, _lp(art + _lp(unterschreiben(d, inhalt))), oeffentlich)
        wert = struct.pack('<I', 0x7109871A) + _lp(_lp(signer))
        paar = struct.pack('<Q', len(wert)) + wert
        block = struct.pack('<Q', len(paar) + 24) + paar + struct.pack('<Q', len(paar) + 24) + b'APK Sig Block 42'
        f.write(block + zentral + ende(lage + len(block)))
    os.replace(ziel + '.neu', ziel)
    return os.path.getsize(ziel)
