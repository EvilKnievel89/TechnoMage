/*
 * Host-Shims fuer TechnoMage (native32_shim_t, siehe native32.h).
 *
 * DirectDraw/Direct3D: eigener Renderer (dx7.c, OpenGL):
 *   LoadLibraryA("ddraw.dll")          -> Schein-Modul, Exporte aus dx7.c
 *   CoCreateInstance(CLSID_DirectDraw) -> tm_dx7_create
 * (Bis 30.10.2026 gab es dgVoodoo als Rueckfalloption, NOTES "Altlasten
 * entfernen".)
 * DirectInput: eigenes Objekt fuer Tastatur und Mausrad (dinput.c):
 *   LoadLibraryA("dinput.dll")             -> Schein-Modul, Exporte aus dinput.c
 *   CoCreateInstance(CLSID_DirectInput)    -> tm_di_create
 *   PeekMessageA                           -> abgeholte Meldungen an tm_di_message
 * Videos: BinkCopyToBuffer in eine eigene Surface, dann skaliert und mittig
 * per Blt auf den Bildschirm (Fenster und Vollbild), siehe Abschnitt unten.
 * Alles andere geht unveraendert an Windows. Begruendung in NOTES.md (Phase 1:
 * das Spiel erzeugt sein DirectDraw-Objekt per CoCreateInstance, COM laedt dafuer
 * die System-ddraw.dll; Phase 4: schwarzes Fenster im Fenstermodus).
 *
 * Ein Shim laeuft im gelifteten Modell: Argumente ab g_esp + 4, Rueckgabe in
 * g_eax, stdcall-Aufraeumen (Ruecksprungadresse + Argumente) selbst.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>     /* CLSID_DirectDraw aus ddraw.h in dieser Datei definieren */
#include <ddraw.h>
#include <stdio.h>
#include <string.h>
#include "native32.h"
#include "shims.h"
#include "d3dhook.h"
#include "display.h"
#include "texrep.h"
#include "savedir.h"
#include "audio.h"
#include "lang.h"
#include "tasten.h"
#include "dx7.h"
#include "persp.h"
#include "steady.h"
#include "perf.h"
#include "dinput_host.h"
#include "guest.h"
#include "settings.h"
#include "vergleich.h"

/* name ("x.dll" oder "x") ohne Pfad, in beliebiger Schreibweise? */
static int is_dll_name(const char* name, const char* x) {
    if (!name) return 0;
    const char* base = strrchr(name, '\\');
    const char* alt = strrchr(name, '/');
    if (alt && (!base || alt > base)) base = alt;
    if (base) return 0;                      /* expliziter Pfad: nicht anfassen */
    size_t n = strlen(x);
    return !_strnicmp(name, x, n) && (!name[n] || !_stricmp(name + n, ".dll"));
}

/* Eigener Renderer (dx7.c, Schritt 3) und eigenes DirectInput (dinput.c):
 * "ddraw.dll" und "dinput.dll" sind Schein-Module, deren Exporte
 * GetProcAddress aus dx7.c bzw. dinput.c liefert. */
static const char g_fake_ddraw = 0, g_fake_dinput = 0;
#define FAKE_DDRAW  ((HMODULE)&g_fake_ddraw)
#define FAKE_DINPUT ((HMODULE)&g_fake_dinput)

/* FARPROC WINAPI GetProcAddress(HMODULE, LPCSTR) */
static void shim_GetProcAddress(void) {
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    HMODULE m = (HMODULE)(uintptr_t)a[0];
    const char* name = (const char*)(uintptr_t)a[1];
    /* Ordinal (< 0x10000) gibt es bei den Schein-Modulen nicht */
    g_eax = m == FAKE_DDRAW ? ((uintptr_t)name > 0xFFFF ? tm_dx7_export(name) : 0)
          : m == FAKE_DINPUT ? ((uintptr_t)name > 0xFFFF ? tm_di_export(name) : 0)
          : (uint32_t)(uintptr_t)GetProcAddress(m, name);
    g_esp += 4 + 2 * 4;
}

/* BOOL WINAPI FreeLibrary(HMODULE) */
static void shim_FreeLibrary(void) {
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    HMODULE m = (HMODULE)(uintptr_t)a[0];
    g_eax = m == FAKE_DDRAW || m == FAKE_DINPUT ? TRUE : (uint32_t)FreeLibrary(m);
    g_esp += 4 + 1 * 4;
}

/* BOOL WINAPI Get/SetDeviceGammaRamp(HDC, LPVOID): nur fuer das Spielbild
 * (Shader), nicht fuer den ganzen Monitor. */
static void shim_GetDeviceGammaRamp(void) {
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    g_eax = (uint32_t)tm_dx7_get_gamma((WORD*)(uintptr_t)a[1]);
    g_esp += 4 + 2 * 4;
}

static void shim_SetDeviceGammaRamp(void) {
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    g_eax = (uint32_t)tm_dx7_set_gamma((const WORD*)(uintptr_t)a[1]);
    g_esp += 4 + 2 * 4;
}

/* HMODULE WINAPI LoadLibraryA(LPCSTR) */
static void shim_LoadLibraryA(void) {
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    const char* name = (const char*)(uintptr_t)a[0];
    HMODULE h = is_dll_name(name, "ddraw") ? FAKE_DDRAW
              : is_dll_name(name, "dinput") ? FAKE_DINPUT : LoadLibraryA(name);
    g_eax = (uint32_t)(uintptr_t)h;
    g_esp += 4 + 1 * 4;
}

/* HRESULT WINAPI CoCreateInstance(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*) */
static void shim_CoCreateInstance(void) {
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    const CLSID* clsid = (const CLSID*)(uintptr_t)a[0];
    IUnknown* outer = (IUnknown*)(uintptr_t)a[1];
    DWORD ctx = a[2];
    const IID* iid = (const IID*)(uintptr_t)a[3];
    void** ppv = (void**)(uintptr_t)a[4];
    HRESULT hr;
    if (IsEqualCLSID(clsid, &CLSID_DirectDraw)) {
        uint32_t obj = 0;
        hr = tm_dx7_create(a[3], &obj);
        if (ppv) *ppv = (void*)(uintptr_t)obj;
        fprintf(stderr, "[shim] CoCreateInstance(CLSID_DirectDraw) ueber OpenGL -> 0x%08lX\n", (unsigned long)hr);
    } else if (tm_di_is_clsid(clsid)) {
        uint32_t obj = 0;
        hr = tm_di_create(a[3], &obj);
        if (ppv) *ppv = (void*)(uintptr_t)obj;
        fprintf(stderr, "[shim] CoCreateInstance(CLSID_DirectInput) eigenes -> 0x%08lX\n", (unsigned long)hr);
    } else {
        hr = CoCreateInstance(clsid, outer, ctx, iid, ppv);
    }
    g_eax = (uint32_t)hr;
    g_esp += 4 + 5 * 4;
}

/* ------------------------------------------------------------ Videos
 * Der Video-Player FUN_0053C8D0 sperrt die Surface, die er bekommt, und laesst
 * Bink das Bild direkt hineinschreiben, zentriert mit festen 640x480
 * (x = (0x280 - Breite) / 2, im Fenstermodus plus ClientToScreen). Im
 * Fenstermodus ist das eine bildschirmgrosse Surface (Pitch 2560*4 auf einem
 * 2560x1440-Desktop, eigener Zeiger, nicht GAME_PRIMARY); unter dgVoodoo
 * erschien dort nichts. In hoeheren Aufloesungen saesse das Video
 * unskaliert oben links.
 *
 * Deshalb:
 *   BinkCopyToBuffer -> in eine eigene Offscreen-Surface in Videogroesse,
 *                       Pixelformat der Primary (die Video-Surface zeigt auf
 *                       dieselbe Bildschirmflaeche; Binks flags passen).
 *                       Der Zeiger 0x808CE4 ist keine IDirectDrawSurface7
 *                       (v7-Aufrufe darauf zerstoerten den Stack), daher
 *                       werden v7-Methoden nur auf GAME_PRIMARY aufgerufen.
 *   BinkNextFrame / BinkClose (laufen nach dem Unlock der Video-Surface)
 *                    -> skaliert mit min(Breite/640, Hoehe/480) und mittig
 *                       in den Backbuffer, dann wie FUN_00536AE0 angezeigt
 *                       (vid_present); bei 640x480 die Originalposition.
 * Die Video-Surface des Spiels bleibt gesperrt und unbeschrieben.
 * Adressen: NOTES.md Phase 4/5. */
#define GAME_HWND        ((HWND)(uintptr_t)G32(0x0080552Cu))  /* CreateWindowExA, 0x0052D397 */
#define GAME_WINDOWED    G32(0x008053C0u)                     /* 1 = Blt-Pfad in FUN_00536AE0 */
#define GAME_PRIMARY     tm_dx7_surf(G32(0x00805540u))
#define GAME_BACK        tm_dx7_surf(G32(0x00805544u))
#define GAME_MODE        G32(0x00805510u)                     /* +0x20 Breite, +0x24 Hoehe */
#define GAME_DOUBLE      G32(0x00804920u)                     /* 1 = Ausgabe doppelt so gross */
#define VIDEO_SURFACE    G32(0x00808CE4u)

typedef void* (WINAPI *binkopen_t)(const char*, uint32_t);
typedef int   (WINAPI *bink1_t)(void*);
typedef int   (WINAPI *binkcopy_t)(void*, void*, int, uint32_t, uint32_t, uint32_t, uint32_t);
static binkopen_t real_BinkOpen;
static bink1_t real_BinkDoFrame, real_BinkNextFrame, real_BinkClose;
static binkcopy_t real_BinkCopyToBuffer;

static int g_vidfix;                /* Umleitung aktiv (Bink-Shims vorhanden) */
static tm_surf* g_vsurf;            /* Offscreen-Surface des laufenden Videos */
static uint32_t g_vid_w, g_vid_h;
static int g_vid_pending;           /* g_vsurf enthaelt ein noch nicht gezeigtes Bild */
static int g_vid_first;             /* naechstes Bild ist das erste des Videos */
static int g_vid_failed;            /* Surface fuer dieses Video nicht anlegbar */

static tm_surf* vid_create(tm_surf* like, uint32_t w, uint32_t h) {
    DDPIXELFORMAT pf;
    tm_dx7_pixel_format(like, &pf);
    tm_surf* surf = tm_dx7_new_surface(w, h, &pf, 0);
    fprintf(stderr, "[shim] Video-Surface %ux%u -> %s\n", w, h, surf ? "ok" : "fehlgeschlagen");
    return surf;
}

/* Videobild zeigen wie FUN_00536AE0 ein Spielbild: in den Backbuffer
 * (schwarz gefuellt, Video skaliert und mittig), dann im Fenster per Blt an
 * die Client-Position, im Vollbild per Flip. Direkt skaliert auf die Primary
 * zu blitten blieb im Fenster bei 1920x1080 unsichtbar (Blt meldete Erfolg). */
static void vid_present(void) {
    if (!g_vid_pending) return;
    g_vid_pending = 0;
    tm_surf *prim = GAME_PRIMARY, *back = GAME_BACK;
    if (!prim || !back) return;
    uint32_t mode = GAME_MODE;
    LONG w = (LONG)G32(mode + 0x20), h = (LONG)G32(mode + 0x24);
    /* Original: Video unskaliert in 640x480 zentriert; hier gleichmaessig
     * auf den Bildbereich vergroessert (bei 640x480 die Originalposition). */
    double s = (double)w / 640.0 < (double)h / 480.0 ? (double)w / 640.0 : (double)h / 480.0;
    LONG dw = (LONG)(g_vid_w * s + 0.5), dh = (LONG)(g_vid_h * s + 0.5);
    RECT dst = { (w - dw) / 2, (h - dh) / 2, 0, 0 };
    dst.right = dst.left + dw;
    dst.bottom = dst.top + dh;
    tm_dx7_blt(back, NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, 0);
    HRESULT hr = tm_dx7_blt(back, &dst, g_vsurf, NULL, DDBLT_WAIT, 0);
    if (GAME_WINDOWED == 1) {
        POINT p = { (LONG)G32(0x00805560u), (LONG)G32(0x00805564u) };
        ClientToScreen(GAME_HWND, &p);
        if (GAME_DOUBLE == 1) { w *= 2; h *= 2; }
        RECT a = { p.x, p.y, p.x + w, p.y + h };
        if (SUCCEEDED(hr))
            hr = tm_dx7_blt(prim, &a, back, NULL, DDBLT_WAIT, 0);
    } else if (SUCCEEDED(hr)) {
        tm_dx7_flip(prim);
    }
    static int errs;
    if (FAILED(hr) && errs++ < 3)
        fprintf(stderr, "[shim] Video-Ausgabe: 0x%08lX\n", (unsigned long)hr);
    if (g_vid_first) {
        g_vid_first = 0;
        fprintf(stderr, "[shim] Video %ux%u -> (%ld,%ld)-(%ld,%ld) in %ldx%ld\n", g_vid_w, g_vid_h,
                dst.left, dst.top, dst.right, dst.bottom, w, h);
    }
}

/* S32 BinkCopyToBuffer(HBINK, void* dest, S32 pitch, U32 height, U32 x, U32 y, U32 flags) */
static void shim_BinkCopyToBuffer(void) {
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    void* bink = (void*)(uintptr_t)a[0];
    /* Bink-Kopf: +0 Breite, +4 Hoehe (so rechnet auch FUN_0053C8D0) */
    const uint32_t* hdr = (const uint32_t*)bink;
    if (g_vidfix && !g_vsurf && !g_vid_failed && VIDEO_SURFACE && GAME_PRIMARY) {
        g_vid_w = hdr[0];
        g_vid_h = hdr[1];
        g_vsurf = vid_create(GAME_PRIMARY, g_vid_w, g_vid_h);
        g_vid_failed = !g_vsurf;
    }
    LONG pitch;
    BYTE* mem = g_vsurf ? tm_dx7_lock(g_vsurf, 0, &pitch) : NULL;
    if (mem) {
        g_eax = (uint32_t)real_BinkCopyToBuffer(bink, mem, pitch, g_vid_h, 0, 0, a[6]);
        tm_dx7_unlock(g_vsurf);
        g_vid_pending = 1;
    } else {
        g_eax = (uint32_t)real_BinkCopyToBuffer(bink, (void*)(uintptr_t)a[1], (int)a[2], a[3], a[4], a[5], a[6]);
    }
    g_esp += 4 + 7 * 4;
}

/* S32 BinkDDSurfaceType(LPDIRECTDRAWSURFACE): Die Surfaces sind eigene Objekte
 * mit Shim-Methoden (dx7.c), die die native binkw32.dll nicht aufrufen kann.
 * Typ aus dem Pixelformat, Werte wie in pcrecomp win32hle/bink.c
 * (BINKSURFACE: 32 Bit 3, 24 Bit 1, 16 Bit 565 10); -1 ohne Surface. */
static void shim_BinkDDSurfaceType(void) {
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    tm_surf* s = tm_dx7_surf(a[0]);
    DDPIXELFORMAT pf;
    if (s) tm_dx7_pixel_format(s, &pf);
    unsigned bpp = s ? pf.dwRGBBitCount : 0;
    g_eax = !s ? 0xFFFFFFFFu : bpp == 32 ? 3u : bpp == 24 ? 1u : bpp == 16 ? 10u : 0u;
    g_esp += 4 + 1 * 4;
}

static void shim_BinkNextFrame(void) {     /* _BinkNextFrame@4 */
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    vid_present();
    g_eax = (uint32_t)real_BinkNextFrame((void*)(uintptr_t)a[0]);
    g_esp += 4 + 1 * 4;
}

/* ------------------------------------------------------------ --timing
 * Diagnose: misst die tatsaechliche Abspielrate der Bink-Videos und, ueber
 * PeekMessageA, grob die Durchlaeufe der Hauptschleife pro Sekunde. Die
 * Shims reichen jeden Aufruf unveraendert an die echte Funktion weiter;
 * die Argumentanzahl folgt aus den stdcall-Namen (_Name@Bytes). */
static int g_timing;
static LARGE_INTEGER g_qpf, g_t_last;
static uint32_t g_peeks, g_frames_sec;
static struct { LARGE_INTEGER t0; uint32_t frames; char name[64]; } g_vid;

static double secs_since(LARGE_INTEGER t0) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (double)(now.QuadPart - t0.QuadPart) / (double)g_qpf.QuadPart;
}

static void timing_tick(void) {
    double dt = secs_since(g_t_last);
    if (dt < 1.0) return;
    /* Zeitsteuerung des Spiels (FUN_00428360, NOTES Phase 4): QPC-Schalter,
     * QPF, letzter Zeitschritt und Mittel ueber 16 Bilder (0x1000 = 1/30 s). */
    const volatile uint32_t* g = (const volatile uint32_t*)0;
    fprintf(stderr, "[timing] %6.0f PeekMessageA/s, %4.1f Bink-Frames/s | QPC=%u QPF=%u Schritt=0x%X Mittel=0x%X\n",
            g_peeks / dt, g_frames_sec / dt,
            g[0x00E69380 / 4], g[0x00F0B200 / 4], g[0x00DE8B40 / 4], g[0x00DE8F60 / 4]);
    g_peeks = g_frames_sec = 0;
    QueryPerformanceCounter(&g_t_last);
}

/* BOOL WINAPI PeekMessageA(LPMSG, HWND, UINT, UINT, UINT): abgeholte
 * Meldungen gehen an das eigene DirectInput (Tasten, Mausrad). */
static void shim_PeekMessageA(void) {
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    LPMSG m = (LPMSG)(uintptr_t)a[0];
    g_eax = (uint32_t)PeekMessageA(m, (HWND)(uintptr_t)a[1], a[2], a[3], a[4]);
    tm_test_awake();
    if (g_eax && m && (a[4] & PM_REMOVE)) tm_di_message(m);
    /* In die Warteschlange gestelltes WM_CLOSE (z. B. Taskleiste "Fenster
     * schliessen") gibt das Spiel nicht an seine Fensterprozedur weiter; wie
     * beim Schliessen-Feld (Lift-Patch 0x52F050): speichern und beenden. */
    if (g_eax && m && m->message == WM_CLOSE) tm_close_window();
    if (g_timing) {
        g_peeks++;
        timing_tick();
    }
    g_esp += 4 + 5 * 4;
}

static void shim_BinkOpen(void) {          /* _BinkOpen@8 */
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    void* h = real_BinkOpen((const char*)(uintptr_t)a[0], a[1]);
    g_vid_first = 1;
    g_vid_pending = 0;
    g_vid_failed = 0;
    if (g_timing) {
        _snprintf(g_vid.name, sizeof g_vid.name - 1, "%s", (const char*)(uintptr_t)a[0]);
        g_vid.frames = 0;
        QueryPerformanceCounter(&g_vid.t0);
        fprintf(stderr, "[timing] BinkOpen(\"%s\") -> %p\n", g_vid.name, h);
    }
    g_eax = (uint32_t)(uintptr_t)h;
    g_esp += 4 + 2 * 4;
}

static void shim_BinkDoFrame(void) {       /* _BinkDoFrame@4, nur --timing */
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    g_eax = (uint32_t)real_BinkDoFrame((void*)(uintptr_t)a[0]);
    g_vid.frames++;
    g_frames_sec++;
    g_esp += 4 + 1 * 4;
}

static void shim_BinkClose(void) {         /* _BinkClose@4 */
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    vid_present();                         /* letztes Bild: kein BinkNextFrame mehr */
    if (g_timing) {
        double dt = secs_since(g_vid.t0);
        fprintf(stderr, "[timing] BinkClose \"%s\": %u Frames in %.1f s = %.2f fps\n",
                g_vid.name, g_vid.frames, dt, dt > 0 ? g_vid.frames / dt : 0.0);
    }
    g_eax = (uint32_t)real_BinkClose((void*)(uintptr_t)a[0]);
    if (g_vsurf) {
        tm_dx7_release(g_vsurf);
        g_vsurf = NULL;
    }
    g_esp += 4 + 1 * 4;
}

/* --messen (perf.h): Dateizugriffe des Spiels mitzaehlen, sonst nur durchreichen. */
static void shim_CreateFileA(void) {
    int64_t t0 = tm_perf_begin();
    tm_keys_file_arg0();                   /* Tastenbilder mit Controller-Knoepfen (tasten.c) */
    tm_lang_arg0();                        /* Sprachausgabe im Sprachordner (lang.c) */
    tm_save_CreateFileA();
    tm_perf_end(PERF_FOPEN, t0);
}

/* VOID WINAPI ExitProcess(UINT): Ende des Spiels (Hauptmenue "Spiel beenden").
 * Vorher OpenAL schliessen (tm_audio_close, NOTES Meldung 04.11.2026). */
static void shim_ExitProcess(void) {
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    tm_audio_close();
    fflush(NULL);
    ExitProcess(a[0]);
}

/* BOOL WINAPI ReadFile(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED) */
static void shim_ReadFile(void) {
    uint32_t* a = (uint32_t*)(uintptr_t)(g_esp + 4);
    int64_t t0 = tm_perf_begin();
    g_eax = (uint32_t)ReadFile((HANDLE)(uintptr_t)a[0], (LPVOID)(uintptr_t)a[1], a[2], (LPDWORD)(uintptr_t)a[3],
                               (LPOVERLAPPED)(uintptr_t)a[4]);
    if (t0) {
        tm_perf_end(PERF_FREAD, t0);
        if (a[3]) tm_perf_bytes(PERF_FREAD, *(const uint32_t*)(uintptr_t)a[3]);
    }
    g_esp += 4 + 5 * 4;
}

static native32_shim_t g_shims[] = {
    /* Spielstaende (savedir.c), reichen bei Ort=Spielordner nur durch */
    { "CreateFileA", shim_CreateFileA },
    { "CreateDirectoryA", tm_save_CreateDirectoryA },
    { "DeleteFileA", tm_save_DeleteFileA },
    { "FindFirstFileA", tm_save_FindFirstFileA },
    { "LoadLibraryA", shim_LoadLibraryA },
    { "CoCreateInstance", shim_CoCreateInstance },
    /* eigener Renderer (dx7.c), reichen sonst nur durch */
    { "GetProcAddress", shim_GetProcAddress },
    { "FreeLibrary", shim_FreeLibrary },
    { "GetDeviceGammaRamp", shim_GetDeviceGammaRamp },
    { "SetDeviceGammaRamp", shim_SetDeviceGammaRamp },
    /* Messung (--messen), reicht sonst nur durch */
    { "ReadFile", shim_ReadFile },
    /* eigenes DirectInput (dinput.c), zaehlt auch fuer --timing */
    { "PeekMessageA", shim_PeekMessageA },
    /* Prozessende: OpenAL vorher schliessen */
    { "ExitProcess", shim_ExitProcess },
    /* Bink: nur wenn binkw32.dll geladen werden konnte */
    { "_BinkOpen@8", shim_BinkOpen },
    { "_BinkCopyToBuffer@28", shim_BinkCopyToBuffer },
    { "_BinkNextFrame@4", shim_BinkNextFrame },
    { "_BinkClose@4", shim_BinkClose },
    { "_BinkDDSurfaceType@4", shim_BinkDDSurfaceType },
    /* nur mit --timing */
    { "_BinkDoFrame@4", shim_BinkDoFrame },
};
#define N_BASE_SHIMS 13                /* Spielstaende, Renderer, Messung, Eingabe: immer */
#define N_BINK_SHIMS 18

int tm_shims_init(const char* game_dir, int timing, native32_shim_t** out) {
    *out = g_shims;
    int n = N_BASE_SHIMS;
    HMODULE bink = LoadLibraryA("binkw32.dll");
    if (bink) {
        real_BinkOpen = (binkopen_t)GetProcAddress(bink, "_BinkOpen@8");
        real_BinkCopyToBuffer = (binkcopy_t)GetProcAddress(bink, "_BinkCopyToBuffer@28");
        real_BinkNextFrame = (bink1_t)GetProcAddress(bink, "_BinkNextFrame@4");
        real_BinkClose = (bink1_t)GetProcAddress(bink, "_BinkClose@4");
        real_BinkDoFrame = (bink1_t)GetProcAddress(bink, "_BinkDoFrame@4");
    }
    if (real_BinkOpen && real_BinkCopyToBuffer && real_BinkNextFrame && real_BinkClose && real_BinkDoFrame)
        n = N_BINK_SHIMS;
    else
        fprintf(stderr, "[shim] binkw32.dll-Exporte nicht gefunden: keine Bink-Shims\n");
    g_timing = 0;
    if (timing && n == N_BINK_SHIMS) {
        QueryPerformanceFrequency(&g_qpf);
        QueryPerformanceCounter(&g_t_last);
        g_timing = 1;
        n = (int)(sizeof g_shims / sizeof g_shims[0]);
    }
    /* Echte Pixel fuer Fenster und Vollbild (nur dieser Prozess). */
    typedef BOOL (WINAPI *dpi_t)(HANDLE);
    dpi_t dpi = (dpi_t)GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDpiAwarenessContext");
    if (dpi) dpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_vidfix = n >= N_BINK_SHIMS;
    fprintf(stderr, "[shim] Video-Umleitung %s, Zeitmessung %s\n",
            g_vidfix ? "AN" : "AUS", g_timing ? "AN" : "AUS");

    /* Ton ohne Miles (audio.c): dessen Shims vor die uebrigen haengen. */
    static native32_shim_t all[128];
    native32_shim_t* audio;
    int na = tm_audio_init(game_dir, &audio);
    tm_audio_config();
    if (na > 0 && na + n <= (int)(sizeof all / sizeof all[0])) {
        memcpy(all, audio, (size_t)na * sizeof *all);
        memcpy(all + na, g_shims, (size_t)n * sizeof *all);
        *out = all;
        n += na;
    }
    return n;
}
