/*
 * TechnoMage-Installer: Fenster im Stil des Hauptmenues. Der Spieler waehlt CD,
 * CD-Image oder Installation und den Zielordner; die Arbeit macht der Konverter
 * (konverter/konverter.py), der gepackt an dieser EXE haengt. Er laeuft
 * unsichtbar und meldet seinen Fortschritt zeilenweise (--maschine).
 *
 * TechnoMage-Installer-Windows-AMD64.exe [--quelle PFAD] [--zweite PFAD] [--ziel ORDNER] [--android | --nur-android] [--los] [--sprache de|en|fr|it|es]
 */
#include "zeichnen.h"
#include "nutzlast.h"
#include "ressourcen.h"
#include "sprache.h"
#include "texte.h"
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <windowsx.h>
#include <cmath>
#include <thread>
#include <vector>

Sprache g_sprache = EN;
const wchar_t* const g_kuerzel[5] = { L"de", L"en", L"fr", L"it", L"es" };

const wchar_t* T(const wchar_t* de, const wchar_t* en) {
    if (g_sprache == DE) return de;
    if (g_sprache != EN)
        for (const Uebersetzung& u : k_texte) if (!wcscmp(u.en, en)) return u.t[g_sprache - FR];
    return en;
}

static Sprache windows_sprache() {
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_GERMAN: return DE;
    case LANG_FRENCH: return FR;
    case LANG_ITALIAN: return IT;
    case LANG_SPANISH: return ES;
    default: return EN;
    }
}

namespace {
const wchar_t* const SCHRITT[][2] = { { L"Spieldateien kopieren", L"Copying game files" },
    { L"Men\u00fcbilder und Schriften erzeugen", L"Creating menu images and fonts" },
    { L"Spielcode \u00fcbersetzen", L"Translating the game code" }, { L"Programm bauen", L"Building the program" },
    { L"Spiel zusammenstellen", L"Assembling the game" },
    { L"App f\u00fcr Android bauen", L"Building the Android app" } };       // nur mit g_android
enum { M_ZEILE = WM_APP + 1, M_ENDE, M_ENTPACKT };
enum Seite { S_WAHL, S_LAUF, S_FERTIG, S_FEHLER };
enum Knopf {
    K_KEINER, K_IMAGE, K_ORDNER, K_IMAGE2, K_ORDNER2, K_ZIEL, K_PC, K_DESKTOP, K_START, K_ANDROID, K_LOS, K_ENDE, K_ABBRUCH, K_JA, K_NEIN,
    K_SPIELEN, K_OEFFNEN, K_ZURUECK, K_KLEIN, K_ZU
};
using Gdiplus::RectF;
struct Feld { int id; RectF r; };

HWND g_fenster;
Seite g_seite = S_WAHL;
std::vector<Feld> g_felder;
int g_maus, g_fokus, g_gedrueckt;               // Knopf unter dem Zeiger, mit Tab gewaehlt, gehalten
bool g_tab;                                     // Fokus zeigen
bool g_frage;                                   // "Installation abbrechen?"
DWORD g_jetzt;

std::wstring g_exe, g_temp, g_wurzel;           // Konverter liegt in g_wurzel
Nutzlast g_last;
std::thread g_entpacker;
bool g_bereit;
std::wstring g_startfehler;

std::wstring g_quelle, g_zweite, g_ziel;
bool g_pc = true, g_android;                     // was entstehen soll
bool g_desktop = true, g_menue = true, g_los;
bool nur_app() { return !g_pc; }
// Ergebnis der Pruefung
bool g_prueft, g_gut;
std::wstring g_art, g_mangel;                   // Mangel: Erklaerung, warum es so nicht geht
std::wstring g_zusatz;                          // was aus weiteren Images dazukommt
int g_fehlt;
unsigned long long g_platz = 1800000000ull, g_platz_android = 1300000000ull;
std::wstring g_app;                             // Text zur App auf der letzten Seite
bool g_app_fehlt, g_app_lang;                   // lang: vier Zeilen statt drei

float g_anteil, g_gezeigt;
int g_schritt;
DWORD g_beginn;
std::wstring g_fehler;
ITaskbarList3* g_leiste;

/* ------------------------------------------------------------ Konverter */
HANDLE g_job, g_prozess;
int g_lauf;                                     // Nummer: Meldungen alter Laeufe verwerfen
std::wstring g_letzte;                          // Fehlermeldung aus A oder X
bool g_fertig;
bool g_angefangen;                              // im Ziel liegen Dateien einer unfertigen Installation

std::wstring breit(const std::string& s) {
    std::wstring w(s.size(), 0);
    w.resize(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], (int)w.size()));
    return w;
}

/* Ein Argument nach den Regeln von CommandLineToArgvW */
std::wstring arg(const std::wstring& s) {
    std::wstring a = L" \"";
    size_t n = 0;
    for (wchar_t c : s) {
        if (c == L'\\') { n++; a += c; continue; }
        if (c == L'"') a.append(n + 1, L'\\');
        n = 0;
        a += c;
    }
    a.append(n, L'\\');
    return a + L"\"";
}

void beenden_lauf() {
    g_lauf++;
    if (g_job) {
        TerminateJobObject(g_job, 1);           // auch Zig und die Helfer
        if (g_prozess) WaitForSingleObject(g_prozess, 5000);
        for (int i = 0; i < 100; i++) {         // bis alle weg sind, sonst sind Dateien noch offen
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION k;
            if (!QueryInformationJobObject(g_job, JobObjectBasicAccountingInformation, &k, sizeof k, nullptr) ||
                !k.ActiveProcesses) break;
            Sleep(20);
        }
        CloseHandle(g_job);
        g_job = nullptr;
    }
    if (g_prozess) CloseHandle(g_prozess);
    g_prozess = nullptr;
}

bool starten(const std::wstring& argumente, bool melden = true) {
    beenden_lauf();
    g_letzte.clear();
    g_fertig = false;
    SECURITY_ATTRIBUTES sa = { sizeof sa, nullptr, TRUE };
    HANDLE lesen, schreiben;
    if (!CreatePipe(&lesen, &schreiben, &sa, 0)) return false;
    SetHandleInformation(lesen, HANDLE_FLAG_INHERIT, 0);
    HANDLE err = CreateFileW((g_temp + L"\\fehler.txt").c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
    HANDLE nichts = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ, &sa, OPEN_EXISTING, 0, nullptr);
    std::wstring py = g_wurzel + L"\\konverter\\python\\python.exe";
    std::wstring zeile = L"\"" + py + L"\" -X utf8 -B" + arg(g_wurzel + L"\\konverter\\konverter.py") + L" --maschine --sprache " + g_kuerzel[g_sprache] + argumente;
    STARTUPINFOW si = { sizeof si };
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nichts, si.hStdOutput = schreiben, si.hStdError = err;
    PROCESS_INFORMATION pi = {};
    g_job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li = {};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &li, sizeof li);
    SetEnvironmentVariableW(L"PYTHONDONTWRITEBYTECODE", L"1");
    BOOL ok = CreateProcessW(py.c_str(), &zeile[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr,
                             g_wurzel.c_str(), &si, &pi);
    CloseHandle(schreiben);
    if (err != INVALID_HANDLE_VALUE) CloseHandle(err);
    CloseHandle(nichts);
    if (!ok) { CloseHandle(lesen); return false; }
    AssignProcessToJobObject(g_job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    g_prozess = pi.hProcess;
    int lauf = g_lauf;
    std::thread([lesen, lauf, melden] {
        std::string rest;
        char b[4096];
        DWORD n;
        while (ReadFile(lesen, b, sizeof b, &n, nullptr) && n) {
            rest.append(b, n);
            for (size_t k; (k = rest.find('\n')) != std::string::npos; rest.erase(0, k + 1)) {
                std::string z = rest.substr(0, k);
                if (melden) PostMessageW(g_fenster, M_ZEILE, (WPARAM)lauf, (LPARAM) new std::wstring(breit(z)));
            }
        }
        CloseHandle(lesen);
        if (melden) PostMessageW(g_fenster, M_ENDE, (WPARAM)lauf, 0);
    }).detach();
    return true;
}

std::wstring quellen() { return arg(g_quelle) + (g_zweite.empty() ? L"" : L" --zweite" + arg(g_zweite)); }

void nicht_gestartet() {
    g_fehler = T(L"Der Konverter lie\u00df sich nicht starten. M\u00f6glicherweise blockiert ihn ein Virenscanner.", L"The converter could not be started. A virus scanner may be blocking it.");
    g_seite = S_FEHLER;
}

void pruefen() {
    g_gut = false;
    g_mangel.clear();
    g_art.clear();
    g_zusatz.clear();
    g_fehlt = 0;
    g_anteil = 0;
    g_prueft = !g_quelle.empty();
    if (g_prueft && g_bereit && !starten(L" --pruefen" + quellen())) nicht_gestartet();
}

/* ------------------------------------------------------------ Ordner und Dateien */

unsigned long long frei(std::wstring p) {
    ULARGE_INTEGER n;
    while (!p.empty()) {
        if (GetDiskFreeSpaceExW(p.c_str(), &n, nullptr, nullptr)) return n.QuadPart;
        size_t k = p.find_last_of(L'\\');
        if (k == std::wstring::npos) break;
        p.resize(k == 2 && p.size() > 3 ? 3 : k);
    }
    return 0;
}

bool gibt_es(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

/* Eine APK aus einem frueheren Lauf zaehlt nicht */
bool leer(const std::wstring& p) {
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((p + L"\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return true;
    bool l = true;
    do if (wcscmp(d.cFileName, L".") && wcscmp(d.cFileName, L"..") && _wcsicmp(d.cFileName, L"TechnoMage-Android.apk")) l = false; while (l && FindNextFileW(h, &d));
    FindClose(h);
    return l;
}

void loeschen(const std::wstring& p) {
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((p + L"\\*").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(d.cFileName, L".") || !wcscmp(d.cFileName, L"..")) continue;
            std::wstring q = p + L"\\" + d.cFileName;
            if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) loeschen(q);
            else DeleteFileW(q.c_str());
        } while (FindNextFileW(h, &d));
        FindClose(h);
    }
    RemoveDirectoryW(p.c_str());
}

/* Eigener Ordner unter %TEMP%, benannt nach dem Prozess. Reste abgestuerzter
 * Laeufe erkennt man daran, dass ihre Sperrdatei nicht mehr offen ist. */
HANDLE g_sperre = INVALID_HANDLE_VALUE;
void temp_anlegen() {
    wchar_t t[MAX_PATH + 1] = L"";
    GetTempPathW(MAX_PATH, t);
    std::wstring vor = std::wstring(t) + L"TechnoMage-Installer-";
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((vor + L"*").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            std::wstring p = std::wstring(t) + d.cFileName, s = p + L"\\sperre";
            if (gibt_es(s) && DeleteFileW(s.c_str())) loeschen(p);
        } while (FindNextFileW(h, &d));
        FindClose(h);
    }
    g_temp = vor + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(g_temp.c_str(), nullptr);
    g_sperre = CreateFileW((g_temp + L"\\sperre").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
}

/* Eingelegte oder eingebundene CD mit dem Installationsarchiv des Spiels */
std::wstring cd_suchen() {
    for (DWORD l = GetLogicalDrives(), i = 0; i < 26; i++) {
        std::wstring p = std::wstring(1, (wchar_t)(L'A' + i)) + L":\\";
        if ((l >> i & 1) && GetDriveTypeW(p.c_str()) == DRIVE_CDROM && gibt_es(p + L"data1.hdr") && gibt_es(p + L"Mov"))
            return p;
    }
    return L"";
}

std::wstring dialog(bool ordner, const wchar_t* titel, const std::wstring& ab) {
    std::wstring aus;
    IFileOpenDialog* d = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return aus;
    DWORD o = 0;
    d->GetOptions(&o);
    d->SetOptions(o | FOS_FORCEFILESYSTEM | (ordner ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
    d->SetTitle(titel);
    if (!ordner) {
        const COMDLG_FILTERSPEC f[] = { { T(L"CD-Images", L"CD images"), L"*.iso;*.bin;*.cue;*.img;*.mdf" }, { T(L"Alle Dateien", L"All files"), L"*.*" } };
        d->SetFileTypes(2, f);
    }
    IShellItem* i = nullptr;
    std::wstring p = ab;
    while (p.size() > 3 && !gibt_es(p)) p.resize(p.find_last_of(L'\\') == std::wstring::npos ? 0 : p.find_last_of(L'\\'));
    if (!p.empty() && SUCCEEDED(SHCreateItemFromParsingName(p.c_str(), nullptr, IID_PPV_ARGS(&i)))) { d->SetFolder(i); i->Release(); }
    if (SUCCEEDED(d->Show(g_fenster)) && SUCCEEDED(d->GetResult(&i))) {
        PWSTR s = nullptr;
        if (SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &s))) { aus = s; CoTaskMemFree(s); }
        i->Release();
    }
    d->Release();
    return aus;
}

/* TM_VERKNUEPFUNG lenkt zum Testen beide in einen anderen Ordner um */
void verknuepfung(REFKNOWNFOLDERID wo, const wchar_t* probe) {
    wchar_t um[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"TM_VERKNUEPFUNG", um, MAX_PATH);
    PWSTR s = nullptr;
    IShellLinkW* l = nullptr;
    IPersistFile* f = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(wo, KF_FLAG_CREATE, nullptr, &s)) &&
        SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l)))) {
        l->SetPath((g_ziel + L"\\tm_recomp.exe").c_str());
        l->SetWorkingDirectory(g_ziel.c_str());
        l->SetDescription(T(L"TechnoMage \u2013 Die R\u00fcckkehr der Ewigkeit", L"TechnoMage \u2013 Return of Eternity"));
        if (gibt_es(g_ziel + L"\\TechnoMage.ico")) l->SetIconLocation((g_ziel + L"\\TechnoMage.ico").c_str(), 0);
        if (SUCCEEDED(l->QueryInterface(IID_PPV_ARGS(&f)))) {
            f->Save((n && n < MAX_PATH ? std::wstring(um) + probe : std::wstring(s) + L"\\TechnoMage.lnk").c_str(), TRUE);
            f->Release();
        }
        l->Release();
    }
    CoTaskMemFree(s);
}

/* ------------------------------------------------------------ Ablauf */

void leiste(TBPFLAG art) { if (g_leiste) g_leiste->SetProgressState(g_fenster, art); }

void los() {
    if (!g_gut || g_seite != S_WAHL || !(g_pc || g_android)) return;
    g_seite = S_LAUF;
    g_fokus = 0;
    g_frage = false;
    g_anteil = g_gezeigt = 0;
    g_schritt = 1;
    g_app.clear();
    g_app_fehlt = g_app_lang = false;
    g_beginn = GetTickCount();
    leiste(TBPF_NORMAL);
    SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);
    if (!starten(quellen() + (nur_app() ? L" --nur-android" : g_android ? L" --android" : L"") + L" --ziel" + arg(g_ziel))) nicht_gestartet();
}

/* Nach Abbruch oder Fehler: angefangene Dateien entfernen */
void aufraeumen() {
    HCURSOR alt = SetCursor(LoadCursor(nullptr, IDC_WAIT));
    if (starten(L" --aufraeumen --ziel" + arg(g_ziel), false)) WaitForSingleObject(g_prozess, 60000);
    beenden_lauf();
    g_angefangen = false;
    SetCursor(alt);
}

void lauf_zu_ende(bool gut) {
    SetThreadExecutionState(ES_CONTINUOUS);
    leiste(gut ? TBPF_NOPROGRESS : TBPF_ERROR);
    g_frage = false;
    g_fokus = 0;
    if (gut) {
        if (g_pc && g_desktop) verknuepfung(FOLDERID_Desktop, L"\\desktop.lnk");
        if (g_pc && g_menue) verknuepfung(FOLDERID_Programs, L"\\start.lnk");
        g_seite = S_FERTIG;
        if (GetForegroundWindow() != g_fenster) {
            FLASHWINFO f = { sizeof f, g_fenster, FLASHW_TRAY | FLASHW_TIMERNOFG, 0, 0 };
            FlashWindowEx(&f);
        }
    } else {
        aufraeumen();
        g_seite = S_FEHLER;
    }
}

void zeile(const std::wstring& z) {
    std::vector<std::wstring> f(1);
    for (wchar_t c : z) if (c == L'\t') f.emplace_back(); else if (c != L'\r') f.back() += c;
    f.resize(4);
    auto text = [](std::wstring s) {
        for (size_t k; (k = s.find(L"\\n")) != std::wstring::npos;) s.replace(k, 2, L"\n");
        return s;
    };
    if (f[0] == L"Q") g_art = f[1];
    else if (f[0] == L"Z") g_zusatz = f[1];
    else if (f[0] == L"M") {
        g_fehlt = _wtoi(f[1].c_str());
        bool klang = f[1] == f[2], eine = g_fehlt == 1;
        std::wstring s = klang ? eine ? T(L"Eine Klangdatei fehlt oder ist besch\u00e4digt. ", L"One sound file is missing or damaged. ")
                                      : T(L"%s Klangdateien fehlen oder sind besch\u00e4digt. ", L"%s sound files are missing or damaged. ")
                               : eine ? T(L"Eine Datei fehlt oder ist besch\u00e4digt. ", L"One file is missing or damaged. ")
                                      : T(L"%s Dateien fehlen oder sind besch\u00e4digt. ", L"%s files are missing or damaged. ");
        if (!eine) s.replace(s.find(L"%s"), 2, f[1]);
        g_mangel = s + (!g_zweite.empty() ? T(L"Auch die zweite Quelle enth\u00e4lt sie nicht unbesch\u00e4digt.", L"The second source has no intact copy either.")
            : eine ? T(L"Sie l\u00e4sst sich aus einer zweiten Quelle erg\u00e4nzen, etwa einer Installation oder der CD.", L"It can be taken from a second source, such as an installation or the CD.")
                   : T(L"Sie lassen sich aus einer zweiten Quelle erg\u00e4nzen, etwa einer Installation oder der CD.", L"They can be taken from a second source, such as an installation or the CD."));
    } else if (f[0] == L"G") g_platz = _wcstoui64(f[1].c_str(), nullptr, 10), g_platz_android = _wcstoui64(f[2].c_str(), nullptr, 10);
    else if (f[0] == L"H") g_app = std::wstring(T(L"F\u00fcrs Handy liegt TechnoMage-Android.apk im Zielordner: aufs Handy kopieren und dort antippen. Zum Spielen brauchst du einen Controller. Die App enth\u00e4lt das ganze Spiel, bitte nicht weitergeben.", L"TechnoMage-Android.apk is in the destination folder: copy it to your phone and tap it there. You need a controller to play. The app contains the whole game and is for you only, please do not share it.")) + (f[1].empty() ? L"" : L" " + f[1]), g_app_lang = !f[1].empty();
    else if (f[0] == L"W") g_app = std::wstring(T(L"Das Spiel ist fertig, nur die App f\u00fcr Android lie\u00df sich nicht bauen: ", L"The game is ready, only the Android app could not be built: ")) + text(f[1]), g_app_fehlt = g_app_lang = true;
    else if (f[0] == L"S") g_schritt = _wtoi(f[1].c_str());
    else if (f[0] == L"P") {
        g_anteil = (float)_wtof(f[1].c_str());
        if (g_leiste && g_seite == S_LAUF) g_leiste->SetProgressValue(g_fenster, (ULONGLONG)(g_anteil * 1000), 1000);
    } else if (f[0] == L"L") z_logo_laden(f[1]);
    else if (f[0] == L"F") g_fertig = true;
    else if (f[0] == L"A" || f[0] == L"X") g_letzte = text(f[1]);
}

void lauf_beendet() {
    std::wstring warum = g_letzte;
    if (!g_fertig && warum.empty()) {           // abgestuerzt: Ende der Fehlerausgabe zeigen
        warum = T(L"Der Konverter wurde unerwartet beendet.", L"The converter ended unexpectedly.");
        HANDLE h = CreateFileW((g_temp + L"\\fehler.txt").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            char b[401];
            DWORD n = 0;
            LARGE_INTEGER g;
            if (GetFileSizeEx(h, &g) && g.QuadPart > 400) SetFilePointer(h, -400, nullptr, FILE_END);
            if (ReadFile(h, b, 400, &n, nullptr) && n) warum += L"\n" + breit(std::string(b, n));
            CloseHandle(h);
        }
    }
    if (g_seite == S_LAUF && !g_fertig && g_fehlt) {
        // Erst beim Kopieren aufgefallen (echte CD): zweite Quelle waehlen, Kopiertes behalten
        SetThreadExecutionState(ES_CONTINUOUS);
        leiste(TBPF_NOPROGRESS);
        g_frage = false;
        g_fokus = 0;
        g_gut = false;
        g_angefangen = true;
        g_seite = S_WAHL;
    } else if (g_seite == S_LAUF) {
        g_fehler = warum;
        lauf_zu_ende(g_fertig);
    } else if (g_prueft) {
        g_prueft = false;
        g_gut = g_fertig && !g_fehlt;
        if (!g_fertig) g_mangel = warum;
        if (g_los && g_gut) los();
        g_los = false;
    }
}

void quelle_setzen(const std::wstring& p, bool zweite) {
    if (p.empty()) return;
    if (zweite) g_zweite = p; else { g_quelle = p; g_zweite.clear(); }
    pruefen();
}

void ziel_setzen(std::wstring p) {
    if (p.empty()) return;
    while (p.size() > 3 && p.back() == L'\\') p.pop_back();
    if (p.size() == 3 || (!leer(p) && !gibt_es(p + L"\\.tm_konverter_spiel"))) p += (p.back() == L'\\' ? L"TechnoMage" : L"\\TechnoMage");
    g_ziel = p;
}

/* ------------------------------------------------------------ Bild */
const float PX = 1078, PW = 770;                // Tafel wie in den Einstellungen des Spiels

void feld(int id, float x, float y, float w, float h) { g_felder.push_back({ id, RectF(x, y, w, h) }); }
bool an(int id) { return g_maus == id || (g_tab && g_fokus == id); }

/* Textknopf; x ist je nach wo linke oder rechte Kante. Rueckgabe: Breite */
float knopf(int id, const std::wstring& s, float x, float y, float h, float em, int wo, bool aktiv = true) {
    float w = z_breite(s, em);
    bool hell = aktiv && an(id);
    if (hell) { z_schein(s, x, y, h, em, ALPHA(C_MAGIC, .95f), wo); z_schein(s, x, y, h, em, ALPHA(C_MAGIC, .5f), wo); }
    z_text(s, x, y, h, em, !aktiv ? C_OFF : hell ? C_GOLD : C_TEXT, wo);
    if (aktiv) feld(id, (wo == RECHTS ? x - w : x) - 14, y - 4, w + 28, h + 8);
    return w;
}

void tafel(float y, float h, const wchar_t* titel) {
    z_schatten(PX, y + 14, PW, h, 60, .6f);
    z_rechteck(PX, y, PW, h, ALPHA(C_NIGHT, .88f));
    z_rahmen(PX, y, PW, h, 2, C_BRASS);
    z_rahmen(PX + 9, y + 9, PW - 18, h - 18, 1, ALPHA(C_BRASS, .45f));
    z_text(titel, PX + 50, y + 36, 60, 56, C_GOLD);
}

void pfadfeld(const std::wstring& s, const wchar_t* leerer, float y) {
    z_rechteck(PX + 50, y, 670, 50, 0x59000000u);
    z_rahmen(PX + 50, y, 670, 50, 1, ALPHA(C_BRASS, .6f));
    z_pfad(s.empty() ? leerer : s, PX + 66, y, 638, 50, 25, s.empty() ? C_OFF : C_TEXT);
}

/* schmal: nur so breit wie der Text, sonst ganze Zeile. Rueckgabe: rechte Kante */
float haken(int id, bool gesetzt, const wchar_t* s, float y, float x = PX + 50, bool schmal = false, bool aktiv = true) {
    bool hell = aktiv && an(id);
    float w = schmal ? 42 + z_breite(s, 32) : 0, l = schmal ? x - 14 : PX + 27, b = schmal ? w + 28 : 716;
    if (hell) { z_verlauf(l, y, b, 44, 0x6B965FFFu, 0x0F965FFFu); z_rechteck(l, y, 4, 44, C_GOLD); }
    z_rechteck(x, y + 9, 26, 26, 0x80000000u);
    z_rahmen(x, y + 9, 26, 26, 2, !aktiv ? C_OFF : hell ? C_GOLD : C_BRASS);
    uint32_t c = aktiv ? C_GOLD : C_OFF;
    if (gesetzt) { z_linie(x + 6, y + 22, x + 11, y + 28, 3.2f, c); z_linie(x + 11, y + 28, x + 21, y + 15, 3.2f, c); }
    z_text(s, x + 42, y, 44, 32, !aktiv ? C_OFF : hell ? C_GOLD : C_TEXT);
    if (aktiv) feld(id, l, y, b, 44);
    return x + w;
}

std::wstring gb(unsigned long long n) {
    wchar_t b[32];
    double g = (double)n / 1e9;
    swprintf(b, 32, g < 10 ? L"%.1f GB" : L"%.0f GB", g);
    for (wchar_t* p = b; *p && g_sprache != EN; p++) if (*p == L'.') *p = L',';
    std::wstring s = b;
    return g_sprache == FR ? s.replace(s.size() - 2, 2, L"Go") : s;
}

void seite_wahl() {
    tafel(64, 760, T(L"Installation", L"Installation"));
    float y = 176, r = PX + 720;
    z_text(T(L"Quelle", L"Source"), PX + 50, y, 44, 36, C_DIM);
    float w = knopf(K_ORDNER, T(L"Ordner oder CD \u2026", L"Folder or CD \u2026"), r, y, 44, 32, RECHTS);
    knopf(K_IMAGE, T(L"CD-Image \u2026", L"CD image \u2026"), r - w - 38, y, 44, 32, RECHTS);
    pfadfeld(g_quelle, T(L"CD, CD-Image oder installiertes Spiel", L"CD, CD image or installed game"), y + 50);
    y += 112;                                   // 288: Ergebnis der Pruefung, bis 432
    bool raum = true;
    if (!g_startfehler.empty()) z_absatz(g_startfehler, PX + 50, y, 670, 130, 24, C_GOLD);
    else if (g_quelle.empty())
        z_absatz(T(L"Gebraucht wird die Vollversion 1.04 von der Heft-CD der SCREENFUN 03/2004. "
                   L"Bei mehreren CD-Images w\u00e4hle ihren Ordner: Die anderen ersetzen besch\u00e4digte Dateien und liefern weitere Sprachen. "
                   L"Du kannst alles auch auf dieses Fenster ziehen.",
                   L"You need the German full version 1.04 from the cover CD of SCREENFUN 03/2004. "
                   L"If you have several CD images, choose their folder: the others replace damaged files and add languages. "
                   L"You can also drag everything onto this window."), PX + 50, y, 670, 146, 24, C_DIM);
    else if (g_prueft) {
        z_zahnrad(PX + 70, y + 20, 40, g_jetzt, 1);
        z_absatz(g_bereit ? T(L"Die Quelle wird gepr\u00fcft \u2026", L"Checking the source \u2026") : T(L"Einen Moment, der Installer bereitet sich vor \u2026", L"One moment, the installer is getting ready \u2026"), PX + 104, y + 6, 600, 40, 24, C_TEXT);
        float f = g_bereit ? g_anteil : g_last.anteil.load();
        z_rechteck(PX + 104, y + 46, 616, 3, 0xFF5D4A36u);
        z_rechteck(PX + 104, y + 46, max(1.0f, 616 * f), 3, C_BRASS);
    } else if (g_gut) {
        z_linie(PX + 54, y + 20, PX + 62, y + 29, 4, C_GOLD);
        z_linie(PX + 62, y + 29, PX + 78, y + 9, 4, C_GOLD);
        z_absatz(T(L"TechnoMage 1.04 gefunden (", L"TechnoMage 1.04 found (") + g_art + L")." +
                 (g_zweite.empty() ? L"" : T(L" Zusammen mit der zweiten Quelle vollst\u00e4ndig.", L" Complete together with the second source.")), PX + 96, y + 4, 624, 64, 24, C_TEXT);
        if (!g_zusatz.empty()) z_absatz(g_zusatz, PX + 96, y + (g_zweite.empty() ? 38.0f : 68.0f), 624, 90, 24, C_DIM);
        else if (!g_zweite.empty()) z_pfad(g_zweite, PX + 96, y + 66, 624, 34, 22, C_DIM);
    } else {
        z_absatz(g_mangel, PX + 50, y, 670, g_fehlt ? 98.0f : 156.0f, 24, C_GOLD);
        if (g_fehlt) {
            z_text(T(L"Zweite Quelle", L"Second source"), PX + 50, y + 100, 40, 30, C_DIM);
            w = knopf(K_ORDNER2, T(L"Ordner oder CD \u2026", L"Folder or CD \u2026"), r, y + 100, 40, 30, RECHTS);
            knopf(K_IMAGE2, T(L"CD-Image \u2026", L"CD image \u2026"), r - w - 34, y + 100, 40, 30, RECHTS);
        }
    }
    y = 452;
    z_text(T(L"Ziel", L"Destination"), PX + 50, y, 44, 36, C_DIM);
    knopf(K_ZIEL, T(L"\u00c4ndern \u2026", L"Change \u2026"), r, y, 44, 32, RECHTS);
    pfadfeld(g_ziel, L"", y + 50);
    static unsigned long long platz;            // nicht in jedem Bild das Laufwerk fragen
    static DWORD zuletzt;
    static std::wstring fuer;
    if (fuer != g_ziel || g_jetzt - zuletzt > 2000) { platz = frei(g_ziel); zuletzt = g_jetzt; fuer = g_ziel; }
    unsigned long long noetig = g_platz + (g_android ? g_platz_android : 0);
    raum = platz > noetig;
    z_absatz(T(L"Ben\u00f6tigt ", L"Needs ") + gb(noetig) + T(L", frei sind ", L", available: ") + gb(platz) + L".", PX + 50, y + 110, 670, 34, 24, raum ? C_DIM : C_GOLD);
    haken(K_PC, g_pc, T(L"Spiel f\u00fcr diesen PC", L"Game for this PC"), 596);
    const wchar_t* kurz = T(L"Verkn\u00fcpfung:", L"Shortcuts:");
    z_text(kurz, PX + 92, 640, 44, 32, g_pc ? C_DIM : C_OFF);
    float x = haken(K_DESKTOP, g_desktop, T(L"Desktop", L"Desktop"), 640, PX + 92 + z_breite(kurz, 32) + 20, true, g_pc);
    haken(K_START, g_menue, T(L"Startmen\u00fc", L"Start menu"), 640, x + 28, true, g_pc);
    haken(K_ANDROID, g_android, T(L"App f\u00fcr Android-Handys (APK)", L"App for Android phones (APK)"), 684);
    z_rechteck(PX + 50, 728, 670, 1, ALPHA(C_BRASS, .6f));
    knopf(K_ENDE, T(L"Beenden", L"Quit"), PX + 50, 749, 43, 36, LINKS);
    knopf(K_LOS, g_android && nur_app() ? T(L"App bauen", L"Build app") : T(L"Installieren", L"Install"), PX + 706, 749, 43, 36, RECHTS, g_gut && raum && (g_pc || g_android));
}

void seite_lauf() {
    tafel(64, 760, nur_app() ? T(L"App wird gebaut", L"Building the app") : T(L"Installation l\u00e4uft", L"Installing"));
    float y = 186;
    int nr = 0;
    for (int i = 0; i < 6; i++) {
        if (nur_app() ? i == 3 || i == 4 : i == 5 && !g_android) continue;
        bool jetzt = ++nr == g_schritt, war = nr < g_schritt;
        if (jetzt) { z_verlauf(PX + 27, y, 716, 54, 0x6B965FFFu, 0x0F965FFFu); z_rechteck(PX + 27, y, 4, 54, C_GOLD); z_zahnrad(PX + 72, y + 27, 40, g_jetzt, 1); }
        if (war) { z_linie(PX + 62, y + 28, PX + 69, y + 36, 3.6f, C_BRASS); z_linie(PX + 69, y + 36, PX + 83, y + 18, 3.6f, C_BRASS); }
        if (!war && !jetzt) z_rechteck(PX + 69, y + 24, 7, 7, C_OFF);
        z_text(T(SCHRITT[i][0], SCHRITT[i][1]), PX + 112, y, 54, 36, jetzt ? C_GOLD : war ? C_TEXT : C_OFF);
        y += g_android && g_pc ? 56 : 58;
    }
    // Balken wie die Regler der Einstellungen, nur groesser
    g_gezeigt += (g_anteil - g_gezeigt) * .15f;
    float f = min(1.0f, g_gezeigt);
    y = 530;
    z_rechteck(PX + 50, y, 670, 30, 0x80000000u);
    z_rahmen(PX + 50, y, 670, 30, 2, C_BRASS);
    if (f > .002f) {
        z_verlauf(PX + 55, y + 5, 660 * f, 20, 0xFF6A3FC0u, 0xFFA46BFFu);
        z_rechteck(PX + 55, y + 5, 660 * f, 5, 0x38FFFFFFu);
        z_rechteck(PX + 55 + 660 * f - 2, y + 2, 3, 26, C_GOLD);
    }
    wchar_t t[80];
    swprintf(t, 80, T(L"%d %%", L"%d%%"), (int)(f * 100));
    z_text(t, PX + 720, y + 42, 50, 40, C_TEXT, RECHTS);
    float s = (float)(g_jetzt - g_beginn) / 1000.0f;
    static float rest;                          // nur alle paar Sekunden neu, sonst springt die Zahl
    static DWORD zuletzt;
    if (g_jetzt - zuletzt > 3000 || g_jetzt < zuletzt) { rest = g_anteil > .01f ? s / g_anteil * (1 - g_anteil) : 0; zuletzt = g_jetzt; }
    std::wstring r = T(L"Das dauert einige Minuten.", L"This takes a few minutes.");
    if (g_anteil > .15f && s > 10) {
        int m = (int)(rest / 60 + .6f);
        r = m < 1 ? T(L"Gleich fertig", L"Almost done") : m == 1 ? T(L"Noch etwa eine Minute", L"About one minute left")
            : T(L"Noch etwa ", L"About ") + std::to_wstring(m) + T(L" Minuten", L" minutes left");
    }
    z_text(r, PX + 50, y + 42, 50, 32, C_DIM);
    z_absatz(nur_app() ? T(L"Der Code des Spiels wird auf deinem Rechner f\u00fcr Android \u00fcbersetzt. Du kannst so lange weiterarbeiten.", L"The game's code is being translated for Android on your computer. You can keep working in the meantime.") :
             T(L"Der Code des Spiels wird auf deinem Rechner f\u00fcr heutiges Windows \u00fcbersetzt. Du kannst so lange weiterarbeiten.", L"The game's code is being translated for current Windows on your computer. You can keep working in the meantime."),
             PX + 50, 640, 670, 70, 23, C_DIM);
    z_rechteck(PX + 50, 728, 670, 1, ALPHA(C_BRASS, .6f));
    if (g_frage) {
        z_text(T(L"Wirklich abbrechen?", L"Really cancel?"), PX + 50, 749, 43, 34, C_GOLD);
        float w = knopf(K_NEIN, T(L"Nein", L"No"), PX + 706, 749, 43, 36, RECHTS);
        knopf(K_JA, T(L"Ja", L"Yes"), PX + 706 - w - 50, 749, 43, 36, RECHTS);
    } else knopf(K_ABBRUCH, T(L"Abbrechen", L"Cancel"), PX + 706, 749, 43, 36, RECHTS);
}

void seite_fertig() {
    // unten frei wie im Hauptmenue
    const wchar_t* const t[] = { T(L"Spielen", L"Play"), T(L"Ordner \u00f6ffnen", L"Open folder"), T(L"Beenden", L"Quit") };
    const int id[] = { K_SPIELEN, K_OEFFNEN, K_ENDE };
    const int ab = nur_app() ? 1 : 0;           // nur die App: ohne "Spielen", alles eine Zeile tiefer
    const float rechts = 1842, hoch = g_app_lang ? 119.0f : 92.0f, tief = 548.0f + 88 * ab, titel = tief - hoch - 76;
    const wchar_t* kopf = nur_app() ? T(L"Die App ist fertig", L"The app is ready") : T(L"TechnoMage ist installiert", L"TechnoMage is installed");
    z_schein(kopf, rechts, titel, 70, 52, 0xE6000000u, RECHTS);
    z_schein(kopf, rechts, titel, 70, 52, 0xE6000000u, RECHTS);
    z_text(kopf, rechts, titel, 70, 52, C_GOLD, RECHTS);
    if (!g_app.empty()) {                       // zur App fuer Android, links neben den Knoepfen
        z_rechteck(rechts - 764, tief - hoch, 764, hoch, ALPHA(C_NIGHT, .82f));
        z_rechteck(rechts - 764, tief - hoch, 3, hoch, g_app_fehlt ? C_GOLD : C_BRASS);
        z_absatz(g_app, rechts - 746, tief + 6 - hoch, 734, hoch - 12, 22, g_app_fehlt ? C_GOLD : C_TEXT);
    }
    bool eins = false;
    for (int i : id) eins |= g_maus == i || (g_tab && g_fokus == i);
    float y = 1080 - 262 - 88.0f * (3 - ab);
    for (int i = ab; i < 3; i++, y += 88) {
        bool hell = an(id[i]) || (!eins && i == ab);
        float w = z_breite(t[i], 64);
        z_schein(t[i], rechts, y, 88, 64, 0xCC000000u, RECHTS);
        if (hell) {
            z_schein(t[i], rechts, y, 88, 64, ALPHA(C_MAGIC, .95f), RECHTS);
            z_schein(t[i], rechts, y, 88, 64, ALPHA(C_MAGIC, .6f), RECHTS);
            float x = rechts - w - 156, m = (rechts - x) * .45f;
            z_verlauf(x, y + 82, m, 2, ALPHA(C_BRASS, 0), C_BRASS);
            z_verlauf(x + m, y + 82, rechts - x - m, 2, C_BRASS, C_GOLD);
            z_zahnrad(rechts - w - 52, y + 44, 60, g_jetzt, 1);
        }
        z_text(t[i], rechts, y + 2, 88, 64, 0xE6000000u, RECHTS);
        z_text(t[i], rechts, y, 88, 64, hell ? C_GOLD : C_TEXT, RECHTS);
        feld(id[i], rechts - w - 96, y, w + 96, 88);
    }
}

void seite_fehler() {
    tafel(64, 760, T(L"Das hat nicht geklappt", L"That did not work"));
    z_absatz(g_fehler, PX + 50, 190, 670, 500, 27, C_TEXT);
    z_rechteck(PX + 50, 728, 670, 1, ALPHA(C_BRASS, .6f));
    knopf(K_ENDE, T(L"Beenden", L"Quit"), PX + 50, 749, 43, 36, LINKS);
    knopf(K_ZURUECK, T(L"Zur\u00fcck", L"Back"), PX + 706, 749, 43, 36, RECHTS);
}

void malen(HDC dc) {
    RECT r;
    GetClientRect(g_fenster, &r);
    if (r.right < 16 || r.bottom < 16) return;
    g_jetzt = GetTickCount();
    z_groesse(r.right, r.bottom);
    z_beginn();
    g_felder.clear();
    z_schriftzug(g_jetzt);
    if (g_seite == S_WAHL) seite_wahl();
    else if (g_seite == S_LAUF) seite_lauf();
    else if (g_seite == S_FERTIG) seite_fertig();
    else seite_fehler();
    // Fensterknoepfe
    uint32_t k = an(K_KLEIN) ? C_GOLD : C_TEXT, z = an(K_ZU) ? C_GOLD : C_TEXT;
    z_linie(1812, 40, 1830, 40, 3, k);
    z_linie(1870, 22, 1888, 40, 3, z);
    z_linie(1888, 22, 1870, 40, 3, z);
    feld(K_KLEIN, 1794, 6, 54, 50);
    feld(K_ZU, 1852, 6, 54, 50);
    z_rahmen(0, 0, 1920, 1080, 1, ALPHA(C_BRASS, .7f));
    z_zeigen(dc);
}

/* ------------------------------------------------------------ Bedienung */

void drehen() { InvalidateRect(g_fenster, nullptr, FALSE); }

void schliessen() {
    if (g_seite == S_LAUF) { g_frage = true; g_fokus = K_NEIN; drehen(); return; }
    DestroyWindow(g_fenster);
}

void druecken(int id) {
    switch (id) {
    case K_IMAGE: case K_IMAGE2:
        quelle_setzen(dialog(false, T(L"CD-Image von TechnoMage w\u00e4hlen", L"Choose a CD image of TechnoMage"), g_quelle), id == K_IMAGE2);
        break;
    case K_ORDNER: case K_ORDNER2:
        quelle_setzen(dialog(true, T(L"Ordner der Installation oder CD-Laufwerk w\u00e4hlen", L"Choose the installation folder or CD drive"), g_quelle), id == K_ORDNER2);
        break;
    case K_ZIEL:
        if (g_angefangen) aufraeumen();
        ziel_setzen(dialog(true, T(L"Wohin soll TechnoMage?", L"Where should TechnoMage go?"), g_ziel)); break;
    case K_PC: g_pc = !g_pc; break;
    case K_DESKTOP: g_desktop = !g_desktop; break;
    case K_START: g_menue = !g_menue; break;
    case K_ANDROID: g_android = !g_android; break;
    case K_LOS: los(); break;
    case K_ABBRUCH: g_frage = true; g_fokus = K_NEIN; break;
    case K_NEIN: g_frage = false; g_fokus = K_ABBRUCH; break;
    case K_JA:
        beenden_lauf();
        SetThreadExecutionState(ES_CONTINUOUS);
        leiste(TBPF_NOPROGRESS);
        aufraeumen();
        g_frage = false;
        g_fokus = 0;
        g_seite = S_WAHL;
        break;
    case K_SPIELEN:
        ShellExecuteW(g_fenster, nullptr, (g_ziel + L"\\tm_recomp.exe").c_str(), nullptr, g_ziel.c_str(), SW_SHOWNORMAL);
        DestroyWindow(g_fenster);
        return;
    case K_OEFFNEN: ShellExecuteW(g_fenster, nullptr, g_ziel.c_str(), nullptr, nullptr, SW_SHOWNORMAL); break;
    case K_ZURUECK: g_seite = S_WAHL; leiste(TBPF_NOPROGRESS); pruefen(); break;
    case K_KLEIN: ShowWindow(g_fenster, SW_MINIMIZE); break;
    case K_ENDE: case K_ZU: schliessen(); return;
    }
    drehen();
}

int unter(LPARAM l) {
    float s = z_masstab(), x = GET_X_LPARAM(l) / s, y = GET_Y_LPARAM(l) / s;
    for (auto& f : g_felder) if (f.r.Contains(x, y)) return f.id;
    return K_KEINER;
}

void taste(WPARAM t) {
    int n = (int)g_felder.size() - 2, i = -1;   // ohne die Fensterknoepfe
    for (int k = 0; k < n; k++) if (g_felder[k].id == g_fokus) i = k;
    bool zurueck = t == VK_UP || t == VK_LEFT || (t == VK_TAB && GetKeyState(VK_SHIFT) < 0);
    if (t == VK_TAB || t == VK_DOWN || t == VK_RIGHT || zurueck) {
        if (n > 0) g_fokus = g_felder[zurueck ? (i <= 0 ? n - 1 : i - 1) : (i + 1) % n].id;
        g_tab = true;
        g_maus = 0;
    } else if (t == VK_RETURN || t == VK_SPACE) {
        int id = g_tab && i >= 0 ? g_fokus : g_seite == S_FERTIG ? nur_app() ? K_OEFFNEN : K_SPIELEN : g_seite == S_WAHL && g_gut ? K_LOS : 0;
        for (auto& f : g_felder) if (f.id == id) { druecken(id); return; }
    } else if (t == VK_ESCAPE) {
        if (g_frage) { druecken(K_NEIN); return; }
        if (g_seite != S_FERTIG) { schliessen(); return; }
    }
    drehen();
}

LRESULT CALLBACK fenster(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE:
        g_fenster = h;
        DragAcceptFiles(h, TRUE);
        SetTimer(h, 1, 40, nullptr);
        return 0;
    case WM_TIMER: {
        // Zahnrad, Balken und Ueberblendung bewegen sich; sonst reicht ein Bild je Sekunde
        static int n;
        if (!IsIconic(h) && (g_seite == S_LAUF || g_seite == S_FERTIG || g_prueft || ++n % 25 == 0)) drehen();
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT p;
        HDC dc = BeginPaint(h, &p);
        malen(dc);
        EndPaint(h, &p);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: {
        POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        ScreenToClient(h, &p);
        return unter(MAKELPARAM(p.x, p.y)) ? HTCLIENT : HTCAPTION;  // sonst am Bild verschieben
    }
    case WM_NCMOUSEMOVE: if (g_maus) { g_maus = 0; drehen(); } break;
    case WM_NCLBUTTONDBLCLK: return 0;
    case WM_MOUSEMOVE: {
        int id = unter(l);
        if (id != g_maus) { g_maus = id; g_tab = false; drehen(); }
        TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 };
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: g_maus = 0; drehen(); return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) { SetCursor(LoadCursor(nullptr, g_maus ? IDC_HAND : IDC_ARROW)); return TRUE; }
        break;
    case WM_LBUTTONDOWN: g_gedrueckt = unter(l); return 0;
    case WM_LBUTTONUP: { int id = unter(l); if (id && id == g_gedrueckt) druecken(id); g_gedrueckt = 0; return 0; }
    case WM_KEYDOWN: taste(w); return 0;
    case WM_DROPFILES: {
        wchar_t p[32768];
        if (g_seite == S_WAHL && DragQueryFileW((HDROP)w, 0, p, 32768)) quelle_setzen(p, g_fehlt && g_zweite.empty() && g_quelle != p);
        DragFinish((HDROP)w);
        drehen();
        return 0;
    }
    case WM_DPICHANGED: {
        RECT* r = (RECT*)l;
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case M_ENTPACKT:
        g_entpacker.join();
        g_bereit = w != 0;
        if (!g_bereit) { g_startfehler = g_last.fehler; g_prueft = false; } else if (g_prueft) pruefen();
        drehen();
        return 0;
    case M_ZEILE: {
        std::wstring* s = (std::wstring*)l;
        if ((int)w == g_lauf) zeile(*s);
        delete s;
        return 0;
    }
    case M_ENDE: if ((int)w == g_lauf) { lauf_beendet(); drehen(); } return 0;
    case WM_CLOSE: schliessen(); return 0;
    case WM_QUERYENDSESSION: return g_seite != S_LAUF;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int zeigen) {
    SetDllDirectoryW(L"");                      // keine DLLs aus dem Downloadordner
    g_sprache = windows_sprache();
    (void)CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (!z_start(inst)) { MessageBoxW(nullptr, T(L"Die Anzeige lie\u00df sich nicht starten.", L"The display could not be started."), L"TechnoMage", MB_ICONERROR); return 1; }
    wchar_t p[32768];
    GetModuleFileNameW(nullptr, p, 32768);
    g_exe = p;

    int n = 0;
    LPWSTR* a = CommandLineToArgvW(GetCommandLineW(), &n);
    std::wstring ziel;
    for (int i = 1; i < n; i++) {
        std::wstring s = a[i];
        if (s == L"--los") g_los = true;
        else if (s == L"--android") g_android = true;
        else if (s == L"--nur-android") g_android = true, g_pc = false;
        else if (s == L"--ohne-verknuepfungen") g_desktop = g_menue = false;
        else if (i + 1 < n && s == L"--quelle") g_quelle = a[++i];
        else if (i + 1 < n && s == L"--zweite") g_zweite = a[++i];
        else if (i + 1 < n && s == L"--ziel") ziel = a[++i];
        else if (i + 1 < n && s == L"--sprache") {
            i++;
            for (int k = 0; k < 5; k++) if (!wcscmp(a[i], g_kuerzel[k])) g_sprache = (Sprache)k;
        }
        else if (s[0] != L'-') g_quelle = s;    // auf das Symbol gezogen
    }
    LocalFree(a);
    if (g_quelle.empty()) g_quelle = cd_suchen();
    wchar_t win[MAX_PATH] = L"C:\\";
    GetWindowsDirectoryW(win, MAX_PATH);
    ziel_setzen(ziel.empty() ? std::wstring(win, 3) + T(L"Spiele\\TechnoMage", L"Games\\TechnoMage") : ziel);

    WNDCLASSEXW k = { sizeof k, CS_DROPSHADOW, fenster, 0, 0, inst, LoadIconW(inst, MAKEINTRESOURCEW(R_SYMBOL)), nullptr, nullptr, nullptr,
                      L"TechnoMageInstaller", (HICON)LoadImageW(inst, MAKEINTRESOURCEW(R_SYMBOL), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0) };
    RegisterClassExW(&k);
    // 1280 x 720 bei 96 DPI, hoechstens 90 % des Bildschirms, auf dem der Zeiger ist
    POINT z;
    GetCursorPos(&z);
    HWND f = CreateWindowExW(0, k.lpszClassName, T(L"TechnoMage-Installer", L"TechnoMage Installer"), WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, z.x, z.y, 64, 36, nullptr, nullptr, inst, nullptr);
    MONITORINFO mi = { sizeof mi };
    GetMonitorInfoW(MonitorFromPoint(z, MONITOR_DEFAULTTONEAREST), &mi);
    float dpi = (float)GetDpiForWindow(f) / 96.0f;
    float mw = (float)(mi.rcWork.right - mi.rcWork.left), mh = (float)(mi.rcWork.bottom - mi.rcWork.top);
    float hoch = min(720 * dpi, min(mh * .9f, mw * .9f * 9 / 16));
    int H = (int)hoch, W = (int)(hoch * 16 / 9 + .5f);
    SetWindowPos(f, nullptr, mi.rcWork.left + ((int)mw - W) / 2, mi.rcWork.top + ((int)mh - H) / 2, W, H, SWP_NOZORDER);
    CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_leiste));

    temp_anlegen();
    std::wstring neben = g_exe.substr(0, g_exe.find_last_of(L'\\'));
    if (Nutzlast::vorhanden(g_exe)) {
        g_wurzel = g_temp + L"\\daten";
        g_entpacker = std::thread([] {
            bool ok = g_last.entpacken(g_exe, g_wurzel);
            PostMessageW(g_fenster, M_ENTPACKT, ok, 0);
        });
    } else if (gibt_es(neben + L"\\konverter\\python\\python.exe")) {
        g_wurzel = neben;                       // beim Entwickeln: Konverter liegt daneben
        g_bereit = true;
    } else g_startfehler = T(L"Das Installationsprogramm ist unvollst\u00e4ndig. Bitte lade es noch einmal herunter.", L"The installer is incomplete. Please download it again.");
    if (g_startfehler.empty()) pruefen();
    ShowWindow(f, zeigen);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    ShowWindow(f, SW_HIDE);
    g_last.halt = true;
    if (g_entpacker.joinable()) g_entpacker.join();
    beenden_lauf();
    if (g_angefangen) aufraeumen();
    if (g_leiste) g_leiste->Release();
    CloseHandle(g_sperre);
    loeschen(g_temp);
    z_ende();
    CoUninitialize();
    return 0;
}
