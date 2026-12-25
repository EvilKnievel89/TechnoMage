/* Entpackt die an die EXE gehaengten Dateien (nutzlast.h), je Kern ein Block. */
#include "nutzlast.h"
#include "sprache.h"
#include <compressapi.h>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

namespace {
struct Datei { std::wstring name; uint64_t ab, laenge; };
struct Block { uint64_t lage; uint32_t gepackt, laenge, crc; uint64_t ab; };

uint32_t crc32(const uint8_t* p, size_t n) {
    static uint32_t t[256];
    static std::once_flag einmal;
    std::call_once(einmal, [] {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0);
            t[i] = c;
        }
    });
    uint32_t c = ~0u;
    while (n--) c = c >> 8 ^ t[(c ^ *p++) & 255];
    return ~c;
}

bool lesen(HANDLE f, uint64_t ab, void* p, uint32_t n) {
    OVERLAPPED o = {};
    o.Offset = (DWORD)ab;
    o.OffsetHigh = (DWORD)(ab >> 32);
    DWORD da = 0;
    return ReadFile(f, p, n, &da, &o) && da == n;
}

bool schreiben(HANDLE f, uint64_t ab, const uint8_t* p, uint32_t n) {
    OVERLAPPED o = {};
    o.Offset = (DWORD)ab;
    o.OffsetHigh = (DWORD)(ab >> 32);
    DWORD da = 0;
    return WriteFile(f, p, n, &da, &o) && da == n;
}

bool auspacken(const std::vector<uint8_t>& ein, std::vector<uint8_t>& aus, size_t laenge) {
    DECOMPRESSOR_HANDLE d = nullptr;
    if (!CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &d)) return false;
    aus.resize(laenge);
    SIZE_T n = 0;
    BOOL ok = Decompress(d, ein.data(), ein.size(), aus.data(), aus.size(), &n);
    CloseDecompressor(d);
    return ok && n == laenge;
}

HANDLE oeffnen(const std::wstring& p) {
    return CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
}

struct Fuss { char marke[8]; uint64_t lage, laenge; uint32_t crc, null; };

bool fuss(HANDLE f, Fuss& u) {
    LARGE_INTEGER g;
    return GetFileSizeEx(f, &g) && g.QuadPart > (LONGLONG)sizeof u &&
           lesen(f, g.QuadPart - sizeof u, &u, sizeof u) && !memcmp(u.marke, "TMSETUP1", 8);
}

const wchar_t* kaputt() {
    return T(L"Das Installationsprogramm ist unvollst\u00e4ndig oder besch\u00e4digt. Bitte lade es noch einmal herunter.",
             L"The installer is incomplete or damaged. Please download it again.");
}
}

bool Nutzlast::vorhanden(const std::wstring& exe) {
    HANDLE f = oeffnen(exe);
    if (f == INVALID_HANDLE_VALUE) return false;
    Fuss u;
    bool da = fuss(f, u);
    CloseHandle(f);
    return da;
}

bool Nutzlast::entpacken(const std::wstring& exe, const std::wstring& ziel) {
    HANDLE f = oeffnen(exe);
    Fuss u;
    std::vector<uint8_t> roh, v;
    std::vector<Datei> dateien;
    std::vector<Block> bloecke;
    auto ende = [&](const wchar_t* warum) {
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        if (warum) fehler = warum;
        return !warum;
    };
    if (f == INVALID_HANDLE_VALUE || !fuss(f, u) || u.laenge < 8 || u.laenge > 1u << 26) return ende(kaputt());
    roh.resize((size_t)u.laenge);
    if (!lesen(f, u.lage, roh.data(), (uint32_t)u.laenge) || crc32(roh.data(), roh.size()) != u.crc) return ende(kaputt());
    uint32_t n;
    memcpy(&n, roh.data(), 4);                      // entpackte Laenge des Verzeichnisses
    roh.erase(roh.begin(), roh.begin() + 4);
    if (n > 1u << 26 || !auspacken(roh, v, n)) return ende(kaputt());

    size_t p = 0;
    bool gut = true;
    auto zahl = [&](auto& x) {
        if (p + sizeof x > v.size()) { gut = false; x = 0; return; }
        memcpy(&x, &v[p], sizeof x);
        p += sizeof x;
    };
    uint64_t ab = 0;
    zahl(n);
    for (uint32_t i = 0; i < n && gut; i++) {
        Datei d;
        uint16_t l;
        zahl(d.laenge);
        zahl(l);
        if (p + l > v.size()) return ende(kaputt());
        d.name.resize(l);
        d.name.resize(MultiByteToWideChar(CP_UTF8, 0, (const char*)&v[p], l, &d.name[0], l));
        p += l;
        for (auto& c : d.name) if (c == L'/') c = L'\\';
        d.ab = ab;
        ab += d.laenge;
        dateien.push_back(std::move(d));
    }
    const uint64_t gesamt = ab;
    zahl(n);
    ab = 0;
    for (uint32_t i = 0; i < n && gut; i++) {
        Block b;
        zahl(b.lage);
        zahl(b.gepackt);
        zahl(b.laenge);
        zahl(b.crc);
        b.ab = ab;
        ab += b.laenge;
        if (b.gepackt > 1u << 28 || b.laenge > 1u << 28) gut = false;
        bloecke.push_back(b);
    }
    if (!gut || ab != gesamt) return ende(kaputt());

    ULARGE_INTEGER frei;
    CreateDirectoryW(ziel.c_str(), nullptr);
    if (GetDiskFreeSpaceExW(ziel.c_str(), &frei, nullptr, nullptr) && frei.QuadPart < gesamt + (64u << 20))
        return ende(T(L"Auf dem Laufwerk f\u00fcr tempor\u00e4re Dateien ist zu wenig Platz (gebraucht werden 500 MB).", L"There is not enough space on the drive for temporary files (500 MB are needed)."));
    std::set<std::wstring> ordner;
    for (auto& d : dateien)
        for (size_t k = d.name.find(L'\\'); k != std::wstring::npos; k = d.name.find(L'\\', k + 1))
            if (ordner.insert(d.name.substr(0, k)).second) CreateDirectoryW((ziel + L"\\" + d.name.substr(0, k)).c_str(), nullptr);

    std::atomic<size_t> naechster{0};
    std::atomic<uint64_t> fertig{0};
    std::atomic<int> schlecht{0};                   // 1 Block kaputt, 2 Schreiben ging nicht
    auto arbeiter = [&] {
        std::vector<uint8_t> ein, aus;
        for (size_t i; !schlecht && !halt && (i = naechster++) < bloecke.size();) {
            const Block& b = bloecke[i];
            ein.resize(b.gepackt);
            if (!lesen(f, b.lage, ein.data(), b.gepackt) || !auspacken(ein, aus, b.laenge) ||
                crc32(aus.data(), aus.size()) != b.crc) { schlecht = 1; return; }
            size_t lo = 0, hi = dateien.size();     // erste Datei, die in den Block reicht
            while (lo < hi) {
                size_t m = (lo + hi) / 2;
                if (dateien[m].ab + dateien[m].laenge <= b.ab) lo = m + 1;
                else hi = m;
            }
            for (; lo < dateien.size() && dateien[lo].ab < b.ab + b.laenge && !halt; lo++) {
                const Datei& d = dateien[lo];
                uint64_t von = d.ab > b.ab ? d.ab : b.ab;
                uint64_t bis = d.ab + d.laenge < b.ab + b.laenge ? d.ab + d.laenge : b.ab + b.laenge;
                HANDLE h = CreateFileW((ziel + L"\\" + d.name).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                       nullptr, OPEN_ALWAYS, 0, nullptr);
                bool ok = h != INVALID_HANDLE_VALUE &&
                          (bis == von || schreiben(h, von - d.ab, &aus[(size_t)(von - b.ab)], (uint32_t)(bis - von)));
                if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
                if (!ok) { schlecht = 2; return; }
            }
            fertig += b.laenge;
            anteil = (float)((double)fertig / (double)gesamt);
        }
    };
    unsigned k = std::thread::hardware_concurrency();
    std::vector<std::thread> faeden;
    for (unsigned i = 0; i < (k < 2 ? 1 : k > 8 ? 6 : k - 1); i++) faeden.emplace_back(arbeiter);
    for (auto& t : faeden) t.join();
    if (halt) return ende(L"");
    if (schlecht == 1) return ende(kaputt());
    if (schlecht) return ende(T(L"Die Dateien des Installationsprogramms lie\u00dfen sich nicht im Ordner f\u00fcr tempor\u00e4re Dateien ablegen.", L"The installer's files could not be written to the folder for temporary files."));
    // leere Dateien am Ende gehoeren zu keinem Block
    for (auto& d : dateien)
        if (!d.laenge) {
            HANDLE h = CreateFileW((ziel + L"\\" + d.name).c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        }
    anteil = 1;
    return ende(nullptr);
}
