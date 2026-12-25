/*
 * Host-Shims fuer TechnoMage unter win32hle (Linux), Gegenstueck zu shims.c.
 * Registriert vor den Tabellen von win32hle (bei gleichem Namen gewinnt der
 * zuerst registrierte Shim); Faelle, die nicht uns gehoeren, gehen an den
 * Shim von win32hle weiter (Argumente liegen noch auf dem Gaststapel).
 *
 *   LoadLibraryA / GetProcAddress / FreeLibrary: "ddraw.dll" und "dinput.dll"
 *       sind Schein-Module mit den Exporten aus dx7.c bzw. dinput.c.
 *   CoCreateInstance: CLSID_DirectDraw -> dx7.c, CLSID_DirectInput -> dinput.c.
 *   Get/SetDeviceGammaRamp: Gamma nur fuers Spielbild (dx7.c).
 *   GetPriorityClass, UnregisterClassA: fehlen in win32hle.
 *   Miles (mss32.dll): audio.c.
 *   Bink: win32hle/bink.c (ffmpeg) mit derselben Video-Umleitung wie shims.c
 *       (Bild in eine eigene Surface, skaliert und mittig in den Backbuffer).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <string.h>
#include "guest.h"
#include "hcom.h"
#include "port.h"
#include "audio.h"
#include "dx7.h"
#include "persp.h"
#include "steady.h"
#include "dinput_host.h"
#include "lin.h"
#include "settings.h"
#include "lang.h"
#include "tasten.h"


static uint32_t g_fake_ddraw, g_fake_dinput;   /* Schein-Modul-Handles (Gastadressen) */

/* Shim von win32hle mit diesem Namen (zum Weiterreichen). */
static recomp_func_t hle_fn(const win32hle_shim* t, const char* name) {
    for (; t->name; t++)
        if (!strcmp(t->name, name)) return t->fn;
    fprintf(stderr, "[shim] %s fehlt in win32hle\n", name);
    return NULL;
}
static recomp_func_t p_LoadLibraryA, p_GetProcAddress, p_FreeLibrary, p_CoCreateInstance, p_PeekMessageA;
static recomp_func_t p_BinkOpen, p_BinkCopyToBuffer, p_BinkNextFrame, p_BinkClose;

/* name ("x.dll" oder "x") ohne Pfad, in beliebiger Schreibweise? */
static int is_dll_name(const char* name, const char* x) {
    if (!name || strchr(name, '\\') || strchr(name, '/')) return 0;
    size_t n = strlen(x);
    return !_strnicmp(name, x, n) && (!name[n] || !_stricmp(name + n, ".dll"));
}

static void shim_LoadLibraryA(void) {          /* (LPCSTR) */
    const char* name = GP(const char*, HC_ARG(0));
    if (is_dll_name(name, "ddraw")) HC_RET(g_fake_ddraw, 1);
    if (is_dll_name(name, "dinput")) HC_RET(g_fake_dinput, 1);
    p_LoadLibraryA();
}

static void shim_GetProcAddress(void) {        /* (HMODULE, LPCSTR) */
    uint32_t m = HC_ARG(0), name = HC_ARG(1);
    /* Ordinal (< 0x10000) gibt es bei den Schein-Modulen nicht */
    if (m == g_fake_ddraw) HC_RET(name > 0xFFFF ? tm_dx7_export(GP(const char*, name)) : 0, 2);
    if (m == g_fake_dinput) HC_RET(name > 0xFFFF ? tm_di_export(GP(const char*, name)) : 0, 2);
    p_GetProcAddress();
}

static void shim_FreeLibrary(void) {           /* (HMODULE) */
    uint32_t m = HC_ARG(0);
    if (m == g_fake_ddraw || m == g_fake_dinput) HC_RET(TRUE, 1);
    p_FreeLibrary();
}

static void shim_CoCreateInstance(void) {      /* (REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID*) */
    const void* clsid = GP(const void*, HC_ARG(0));
    uint32_t ppv = HC_ARG(4), obj = 0;
    HRESULT hr;
    if (clsid && !memcmp(clsid, &CLSID_DirectDraw, sizeof(GUID))) {
        hr = tm_dx7_create(HC_ARG(3), &obj);
        fprintf(stderr, "[shim] CoCreateInstance(CLSID_DirectDraw) ueber OpenGL -> 0x%08lX\n", (unsigned long)hr);
    } else if (clsid && tm_di_is_clsid(clsid)) {
        hr = tm_di_create(HC_ARG(3), &obj);
        fprintf(stderr, "[shim] CoCreateInstance(CLSID_DirectInput) eigenes -> 0x%08lX\n", (unsigned long)hr);
    } else {
        p_CoCreateInstance();
        return;
    }
    if (ppv) G32(ppv) = obj;
    HC_RET(hr, 5);
}

/* BOOL WINAPI Get/SetDeviceGammaRamp(HDC, LPVOID): nur fuer das Spielbild. */
static void shim_GetDeviceGammaRamp(void) { HC_RET(tm_dx7_get_gamma(GP(WORD*, HC_ARG(1))), 2); }
static void shim_SetDeviceGammaRamp(void) { HC_RET(tm_dx7_set_gamma(GP(const WORD*, HC_ARG(1))), 2); }

/* Eigenes DirectInput (dinput.c) sieht jede vom Spiel abgeholte Nachricht,
 * wie unter Windows (shims.c). Der Shim von win32hle raeumt den Stapel ab,
 * daher die Argumente vorher lesen. */
static void shim_PeekMessageA(void) {          /* (LPMSG, HWND, min, max, flags) */
    uint32_t m = HC_ARG(0), flags = HC_ARG(4);
    p_PeekMessageA();
    if (g_eax && m && (flags & PM_REMOVE)) {
        MSG msg;
        memset(&msg, 0, sizeof msg);
        msg.message = G32(m + 4);
        msg.wParam = G32(m + 8);
        msg.lParam = (LPARAM)(LONG)G32(m + 12);
        tm_di_message(&msg);
    }
}

/* ------------------------------------------------------------ Videos
 * Wie shims.c (dort die Begruendung): Bink schreibt in eine eigene Surface in
 * Videogroesse; bei BinkNextFrame/BinkClose kommt das Bild skaliert und mittig
 * in den Backbuffer und wird ausgegeben. Hier ist Bink win32hle/bink.c: die
 * Argumente auf dem Gaststapel werden angepasst, dann geht der Aufruf weiter. */
#define GAME_WINDOWED    G32(0x008053C0u)                     /* 1 = Blt-Pfad in FUN_00536AE0 */
#define GAME_PRIMARY     tm_dx7_surf(G32(0x00805540u))
#define GAME_BACK        tm_dx7_surf(G32(0x00805544u))
#define GAME_MODE        G32(0x00805510u)                     /* +0x20 Breite, +0x24 Hoehe */
#define VIDEO_SURFACE    G32(0x00808CE4u)

static tm_surf* g_vsurf;            /* Offscreen-Surface des laufenden Videos */
static uint32_t g_vid_w, g_vid_h;
static int g_vid_pending, g_vid_first, g_vid_failed;

static void vid_present(void) {
    if (!g_vid_pending) return;
    g_vid_pending = 0;
    tm_surf *prim = GAME_PRIMARY, *back = GAME_BACK;
    if (!prim || !back) return;
    uint32_t mode = GAME_MODE;
    LONG w = (LONG)G32(mode + 0x20), h = (LONG)G32(mode + 0x24);
    double s = (double)w / 640.0 < (double)h / 480.0 ? (double)w / 640.0 : (double)h / 480.0;
    LONG dw = (LONG)(g_vid_w * s + 0.5), dh = (LONG)(g_vid_h * s + 0.5);
    RECT dst = { (w - dw) / 2, (h - dh) / 2, 0, 0 };
    dst.right = dst.left + dw;
    dst.bottom = dst.top + dh;
    tm_dx7_blt(back, NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, 0);
    HRESULT hr = tm_dx7_blt(back, &dst, g_vsurf, NULL, DDBLT_WAIT, 0);
    if (GAME_WINDOWED == 1) {
        RECT a = { 0, 0, w, h };            /* Lage im Fenster zaehlt fuer dx7.c nicht */
        if (SUCCEEDED(hr)) hr = tm_dx7_blt(prim, &a, back, NULL, DDBLT_WAIT, 0);
    } else if (SUCCEEDED(hr)) {
        tm_dx7_flip(prim);
    }
    if (g_vid_first) {
        g_vid_first = 0;
        fprintf(stderr, "[shim] Video %ux%u -> (%ld,%ld)-(%ld,%ld) in %ldx%ld\n", g_vid_w, g_vid_h,
                (long)dst.left, (long)dst.top, (long)dst.right, (long)dst.bottom, (long)w, (long)h);
    }
}

static void shim_BinkOpen(void) {              /* (name, flags) */
    uint32_t name = HC_ARG(0), flags = HC_ARG(1);
    g_vid_first = 1;
    g_vid_pending = 0;
    g_vid_failed = 0;
    p_BinkOpen();
    fprintf(stderr, "[shim] BinkOpen(\"%s\", 0x%X) -> 0x%08X\n", (flags & 0x00800000u /* BINKFILEHANDLE, win32hle/bink.c */) || !name ? "(Handle)" : GP(const char*, name),
            flags, g_eax);
}

/* (HBINK, dest, pitch, height, x, y, flags): Ziel ist die eigene Surface. */
static void shim_BinkCopyToBuffer(void) {
    uint32_t bink = HC_ARG(0);
    if (bink && !g_vsurf && !g_vid_failed && VIDEO_SURFACE && GAME_PRIMARY) {
        DDPIXELFORMAT pf;
        g_vid_w = G32(bink);                /* Bink-Kopf: +0 Breite, +4 Hoehe */
        g_vid_h = G32(bink + 4);
        tm_dx7_pixel_format(GAME_PRIMARY, &pf);
        g_vsurf = tm_dx7_new_surface(g_vid_w, g_vid_h, &pf, 0);
        g_vid_failed = !g_vsurf;
        fprintf(stderr, "[shim] Video-Surface %ux%u -> %s\n", g_vid_w, g_vid_h, g_vsurf ? "ok" : "fehlgeschlagen");
    }
    LONG pitch;
    BYTE* mem = g_vsurf ? tm_dx7_lock(g_vsurf, 0, &pitch) : NULL;
    if (mem) {
        G32(g_esp + 8) = GVA(mem);
        G32(g_esp + 12) = (uint32_t)pitch;
        G32(g_esp + 16) = g_vid_h;
        G32(g_esp + 20) = 0;
        G32(g_esp + 24) = 0;
        p_BinkCopyToBuffer();
        tm_dx7_unlock(g_vsurf);
        g_vid_pending = 1;
    } else {
        p_BinkCopyToBuffer();
    }
}

static void shim_BinkNextFrame(void) {         /* (HBINK) */
    vid_present();
    p_BinkNextFrame();
}

static void shim_BinkClose(void) {             /* (HBINK) */
    vid_present();                             /* letztes Bild: kein BinkNextFrame mehr */
    p_BinkClose();
    if (g_vsurf) {
        tm_dx7_release(g_vsurf);
        g_vsurf = NULL;
    }
}

/* Die Surfaces sind eigene Objekte (dx7.c), keine von win32hle/ddraw.c: Typ
 * aus dem Pixelformat wie shims.c (Werte aus win32hle/bink.c). */
static void shim_BinkDDSurfaceType(void) {     /* (LPDIRECTDRAWSURFACE) */
    tm_surf* s = tm_dx7_surf(HC_ARG(0));
    DDPIXELFORMAT pf;
    if (s) tm_dx7_pixel_format(s, &pf);
    unsigned bpp = s ? pf.dwRGBBitCount : 0;
    HC_RET(!s ? 0xFFFFFFFFu : bpp == 32 ? 3u : bpp == 24 ? 1u : bpp == 16 ? 10u : 0u, 1);
}

/* ------------------------------------------------------------ Spielstaende
 * Wie savedir.c unter Windows: Pfade "Saves" und "Saves\..." des Spiels
 * (fopen, _mkdir, remove, _stat der CRT) gehen in den Datenordner, ohne
 * Unterordner; main_lin.c legt dafuer Laufwerk S: auf den Datenordner. Der
 * neue Pfad steht in einem Puffer im Gastspeicher, der Zeiger auf dem
 * Gaststapel wird ersetzt, dann geht der Aufruf an win32hle. */
static recomp_func_t p_CreateFileA, p_CreateDirectoryA, p_DeleteFileA, p_FindFirstFileA;
static char* g_save_path;                  /* 512 Byte im Gastspeicher */

static void save_path_arg0(void) {
    const char* p = GP(const char*, HC_ARG(0));
    if (!p || _strnicmp(p, "Saves", 5) || (p[5] && p[5] != '\\' && p[5] != '/')) return;
    snprintf(g_save_path, 512, "S:\\%s", p[5] ? p + 6 : "");
    G32(g_esp + 4) = GVA(g_save_path);
}
static void shim_CreateFileA(void) { save_path_arg0(); tm_keys_file_arg0(); tm_lang_arg0(); p_CreateFileA(); }
static void shim_CreateDirectoryA(void) { save_path_arg0(); p_CreateDirectoryA(); }
static void shim_DeleteFileA(void) { save_path_arg0(); p_DeleteFileA(); }
static void shim_FindFirstFileA(void) { save_path_arg0(); p_FindFirstFileA(); }

static void shim_GetPriorityClass(void) { HC_RET(0x20 /* NORMAL_PRIORITY_CLASS */, 1); }
static void shim_UnregisterClassA(void) { HC_RET(TRUE, 2); }

static tm_shim_t g_shims[] = {
    { "LoadLibraryA", shim_LoadLibraryA },
    { "GetProcAddress", shim_GetProcAddress },
    { "FreeLibrary", shim_FreeLibrary },
    { "CoCreateInstance", shim_CoCreateInstance },
    { "GetDeviceGammaRamp", shim_GetDeviceGammaRamp },
    { "SetDeviceGammaRamp", shim_SetDeviceGammaRamp },
    { "GetPriorityClass", shim_GetPriorityClass },
    { "UnregisterClassA", shim_UnregisterClassA },
    { "PeekMessageA", shim_PeekMessageA },
    { "CreateFileA", shim_CreateFileA },
    { "CreateDirectoryA", shim_CreateDirectoryA },
    { "DeleteFileA", shim_DeleteFileA },
    { "FindFirstFileA", shim_FindFirstFileA },
    { "_BinkOpen@8", shim_BinkOpen },
    { "_BinkCopyToBuffer@28", shim_BinkCopyToBuffer },
    { "_BinkNextFrame@4", shim_BinkNextFrame },
    { "_BinkClose@4", shim_BinkClose },
    { "_BinkDDSurfaceType@4", shim_BinkDDSurfaceType },
};
#define N_SHIMS ((int)(sizeof g_shims / sizeof g_shims[0]))

int tm_shims_lin_init(const char* game_dir, tm_shim_t** out) {
    p_LoadLibraryA = hle_fn(win32hle_module, "LoadLibraryA");
    p_GetProcAddress = hle_fn(win32hle_module, "GetProcAddress");
    p_FreeLibrary = hle_fn(win32hle_module, "FreeLibrary");
    p_CoCreateInstance = hle_fn(win32hle_ole32, "CoCreateInstance");
    p_PeekMessageA = hle_fn(win32hle_user32, "PeekMessageA");
    p_CreateFileA = hle_fn(win32hle_kernel32_ext, "CreateFileA");
    p_CreateDirectoryA = hle_fn(win32hle_kernel32_ext, "CreateDirectoryA");
    p_DeleteFileA = hle_fn(win32hle_kernel32_ext, "DeleteFileA");
    p_FindFirstFileA = hle_fn(win32hle_kernel32_ext, "FindFirstFileA");
    g_save_path = hc_alloc(512);
    p_BinkOpen = hle_fn(win32hle_bink, "_BinkOpen@8");
    p_BinkCopyToBuffer = hle_fn(win32hle_bink, "_BinkCopyToBuffer@28");
    p_BinkNextFrame = hle_fn(win32hle_bink, "_BinkNextFrame@4");
    p_BinkClose = hle_fn(win32hle_bink, "_BinkClose@4");
    g_fake_ddraw = GVA(hc_alloc(4));
    g_fake_dinput = GVA(hc_alloc(4));

    /* Ton ohne Miles (audio.c): dessen Shims vor die uebrigen haengen. */
    static tm_shim_t all[128];
    tm_shim_t* audio;
    int na = tm_audio_init(game_dir, &audio);
    int n = 0;
    if (na > 0 && na + N_SHIMS < (int)(sizeof all / sizeof all[0])) {
        memcpy(all, audio, (size_t)na * sizeof *all);
        n = na;
    }
    memcpy(all + n, g_shims, sizeof g_shims);
    n += N_SHIMS;
    all[n].name = NULL;                 /* Ende fuer win32hle_register */
    all[n].fn = NULL;
    *out = all;
    return n;
}
