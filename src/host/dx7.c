/*
 * DirectDraw 7 / Direct3D 7 ueber OpenGL (Schritt 3 Grafik, ersetzt dgVoodoo).
 *
 * Eigene COM-Objekte mit genau dem, was das Spiel laut Bestandsaufnahme
 * benutzt (NOTES "Schritt 3, Teil 1"). Objekte, vtables und Surface-Speicher
 * liegen im Gastspeicher, die Methoden sind Shims (hcom.h), gleich unter
 * native32 und win32hle (NOTES "Linux-Port 64 Bit, Schritt 2"). Rueckrufe ins
 * Spiel (Aufzaehlungen) ueber hc_call_guest, Strukturen dafuer im Gastspeicher.
 *
 * Fuer das Spiel sieht alles aus wie unter dgVoodoo (VideoCard internal3D):
 * dieselben Faehigkeiten (dx7_caps.h), Texturformate und Z-Formate in
 * derselben Reihenfolge, damit es denselben Weg nimmt (Geraeteflags
 * 0x805574 = 0xDFE6F1FF).
 *
 * Surfaces liegen im Arbeitsspeicher; Texturen werden beim ersten Zeichnen
 * nach einer Aenderung als BGRA8 hochgeladen. Der Back Buffer (Surface mit
 * DDSCAPS_3DDEVICE) ist das Zielbild in rgl.c; Lock darauf liest es zurueck.
 * Blt/Flip auf die Primary zeigt das Bild (rgl_present). Signaturen,
 * Konstanten und Strukturen aus ddraw.h / d3d.h / d3dtypes.h (SDK 10.0.26100.0).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "dx7.h"
#include "boden.h"
#include "persp.h"
#include "perf.h"
#include "rgl.h"
#include "glwin.h"
#include "plat.h"
#include "display.h"
#include "vergleich.h"
#include "view.h"
#include "grafik.h"
#include "d3dhook.h"
#include "texrep.h"
#include "ui.h"
#include "dx7_caps.h"
#include "guest.h"
#include "hcom.h"
#include "gdx.h"
#include "dx7_vt.h"

#define LOG(...) fprintf(stderr, "[dx7] " __VA_ARGS__)

/* ------------------------------------------------------------ Objekte */
enum { K_PLAIN, K_TEX, K_PRIMARY, K_BACK, K_ZBUF };

/* Jedes Objekt beginnt mit der Gastadresse seiner vtable (hcom.h). */
typedef struct dd_s   { uint32_t vtbl; LONG ref; } dd_t;
typedef struct d3d_s  { uint32_t vtbl; LONG ref; } d3d_t;
typedef struct pal_s  { uint32_t vtbl; LONG ref; PALETTEENTRY e[256]; } pal_t;
typedef struct clip_s { uint32_t vtbl; LONG ref; uint32_t hwnd; } clip_t;
typedef struct surf_s {
    uint32_t vtbl;
    LONG ref;
    GDDSURFACEDESC2 d;          /* Groesse, Caps, Pixelformat, lPitch */
    int kind;
    BYTE* mem;                  /* im Gastspeicher (Lock) */
    unsigned tex;               /* GL-Textur (K_TEX, K_PLAIN) */
    int dirty;
    struct surf_s* back;        /* Primary -> Back Buffer der Flip-Kette */
    struct surf_s* z;           /* angehaengter Z-Puffer */
    pal_t* pal;
    clip_t* clip;
    DDCOLORKEY ck[4];
    DWORD lockfl;
} surf_t;
typedef struct dev_s {
    uint32_t vtbl;
    LONG ref;
    surf_t* rt;
    surf_t* tex[8];
    DWORD rs[256];
    DWORD tss[8][32];
    D3DVIEWPORT7 vp;
} d3ddev_t;

static int g_fullscreen;
static DWORD g_mode_w, g_mode_h, g_mode_bpp;
static surf_t* g_rt;            /* aktuelles Zielbild (Back Buffer) */
static surf_t* g_prim;          /* Primary des Spiels */
static d3ddev_t* g_dev;
static uint32_t g_wnd;          /* Fenster des Spiels */
int tm_dx7_pixels;
static uint8_t g_gamma[768];
static int g_gamma_set;
static int g_fps = 60;
static unsigned g_draws, g_draw_verts;    /* --messen */
#define Z_BACK   0.98f          /* wie d3dhook.c */
#define Z_2D     0.17f          /* ebenso: davor liegt die 2D-Ebene */
#define Z_DIST_A 0x005816A4u    /* wie steady.c */
#define Z_DIST_B 0x00805590u
static int g_vsync;

/* ------------------------------------------------------------ Hilfen */
static void desktop(DWORD* w, DWORD* h) {
    unsigned dw = 640, dh = 480;
    tm_plat_desktop(&dw, &dh, NULL);
    *w = dw;
    *h = dh;
}

static void pf_xrgb8888(DDPIXELFORMAT* pf) {
    memset(pf, 0, sizeof *pf);
    pf->dwSize = sizeof *pf;
    pf->dwFlags = DDPF_RGB;
    pf->dwRGBBitCount = 32;
    pf->dwRBitMask = 0x00FF0000;
    pf->dwGBitMask = 0x0000FF00;
    pf->dwBBitMask = 0x000000FF;
}

/* Struktur mit dwSize am Anfang nur so weit kopieren, wie der Aufrufer sie kennt. */
static void copy_sized(void* dst, const void* src, DWORD full) {
    DWORD n = *(const DWORD*)dst;
    if (!n || n > full) n = full;
    memcpy(dst, src, n);
    *(DWORD*)dst = n;
}

static unsigned ctz32(uint32_t m) { unsigned s = 0; while (m && !(m & 1)) { m >>= 1; s++; } return s; }

static uint32_t chan(uint32_t v, uint32_t m) {
    if (!m) return 255;
    unsigned s = ctz32(m);
    uint32_t mx = m >> s, x = (v & m) >> s;
    return mx ? x * 255u / mx : 255;
}

/* 16-Bit-Formate ueber eine Tabelle je Maskensatz (zuletzt benutzte 4),
 * statt jeden Kanal jedes Punkts einzeln zu schieben (--messen: bis 22 ms je
 * Textur, NOTES "Stottern"). */
static struct { DWORD key[4]; uint32_t* lut; } g_lut[4];
static int g_lut_next;

static const uint32_t* lut16(const DDPIXELFORMAT* pf, int alpha) {
    DWORD key[4] = { pf->dwRBitMask, pf->dwGBitMask, pf->dwBBitMask, alpha ? pf->dwRGBAlphaBitMask : 0 };
    for (int i = 0; i < 4; i++)
        if (g_lut[i].lut && !memcmp(g_lut[i].key, key, sizeof key)) return g_lut[i].lut;
    int i = g_lut_next++ & 3;
    if (!g_lut[i].lut) g_lut[i].lut = malloc(65536 * sizeof(uint32_t));
    if (!g_lut[i].lut) return NULL;
    for (uint32_t v = 0; v < 65536; v++)
        g_lut[i].lut[v] = (alpha ? chan(v, key[3]) : 255u) << 24 | chan(v, key[0]) << 16 | chan(v, key[1]) << 8 | chan(v, key[2]);
    memcpy(g_lut[i].key, key, sizeof key);
    return g_lut[i].lut;
}

/* Surface-Inhalt nach BGRA8 (0xAARRGGBB), w*h Punkte. */
static uint32_t* to_bgra(const surf_t* s) {
    DWORD w = s->d.dwWidth, h = s->d.dwHeight;
    uint32_t* out = malloc((size_t)w * h * 4);
    if (!out || !s->mem) { free(out); return NULL; }
    const DDPIXELFORMAT* pf = &s->d.ddpfPixelFormat;
    unsigned bpp = pf->dwRGBBitCount / 8;
    int alpha = (pf->dwFlags & DDPF_ALPHAPIXELS) != 0;
    const uint32_t* lut = (pf->dwFlags & DDPF_RGB) && bpp == 2 ? lut16(pf, alpha) : NULL;
    int argb32 = (pf->dwFlags & DDPF_RGB) && bpp == 4 && pf->dwRBitMask == 0xFF0000u && pf->dwGBitMask == 0xFF00u &&
                 pf->dwBBitMask == 0xFFu && (!alpha || pf->dwRGBAlphaBitMask == 0xFF000000u);
    for (DWORD y = 0; y < h; y++) {
        const BYTE* row = s->mem + (size_t)y * s->d.lPitch;
        uint32_t* o = out + (size_t)y * w;
        if (lut) {
            const uint16_t* r16 = (const uint16_t*)row;
            for (DWORD x = 0; x < w; x++) o[x] = lut[r16[x]];
        } else if (argb32) {
            memcpy(o, row, (size_t)w * 4);
            if (!alpha)
                for (DWORD x = 0; x < w; x++) o[x] |= 0xFF000000u;
        } else if (pf->dwFlags & DDPF_PALETTEINDEXED8) {
            for (DWORD x = 0; x < w; x++) {
                const PALETTEENTRY* e = s->pal ? &s->pal->e[row[x]] : NULL;
                o[x] = e ? 0xFF000000u | (uint32_t)e->peRed << 16 | (uint32_t)e->peGreen << 8 | e->peBlue : 0xFF000000u;
            }
        } else if (pf->dwFlags & DDPF_RGB) {
            for (DWORD x = 0; x < w; x++) {
                uint32_t v = bpp == 2 ? ((const uint16_t*)row)[x]
                           : bpp == 4 ? ((const uint32_t*)row)[x]
                           : bpp == 3 ? (uint32_t)row[x * 3] | (uint32_t)row[x * 3 + 1] << 8 | (uint32_t)row[x * 3 + 2] << 16
                           : row[x];
                o[x] = (alpha ? chan(v, pf->dwRGBAlphaBitMask) : 255u) << 24 | chan(v, pf->dwRBitMask) << 16 |
                       chan(v, pf->dwGBitMask) << 8 | chan(v, pf->dwBBitMask);
            }
        } else {
            static int warned;
            if (!warned++) LOG("Pixelformat 0x%lX nicht unterstuetzt (grau)\n", (unsigned long)pf->dwFlags);
            for (DWORD x = 0; x < w; x++) o[x] = 0xFF808080u;
        }
    }
    return out;
}

/* ------------------------------------------------------------ Messung
 * --messen (main.c): Bildzeiten nach tm_messung.log im Spielordner. Jede
 * Sekunde eine Zusammenfassung, jedes Bild ueber PERF_SPIKE ms einzeln mit
 * Aufteilung: Spiel (vom Ende der letzten Ausgabe bis zum Flip), Ausgabe
 * (Present + SwapBuffers), Warten (Bildratenbegrenzung), dazu die Teilschritte
 * aus perf.h (Texturen, Dateien, Ton) im selben Bild. Die Rollen-Taste setzt
 * eine Markierung. */
int tm_dx7_perf;
#define PERF_SPIKE 40.0
static FILE* g_pf;
static LARGE_INTEGER g_pq, g_p_end, g_p_sec;
static double g_pc_ms[PERF_N];
static unsigned g_pc_n[PERF_N];
static uint64_t g_pc_bytes[PERF_N];
static double g_tex_max;                /* langsamste Textur im Bild */
static DWORD g_tex_max_w, g_tex_max_h;
static unsigned g_resets;
static struct { unsigned n, over20, over33, over50; double max, sum, game_max; uint32_t dt_max; } g_ps;
static const char* const k_pc_name[PERF_N] = { "Texturen", "HD", "Ruecklesen", "Oeffnen", "Lesen", "TonLaden", "TonStart" };

static double perf_ms(LARGE_INTEGER a, LARGE_INTEGER b) {
    return (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)g_pq.QuadPart;
}
static LARGE_INTEGER perf_now(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t; }

static void perf_open(void) {
    if (g_pf || !tm_dx7_perf) return;
    QueryPerformanceFrequency(&g_pq);
    g_pf = fopen("tm_messung.log", "w");
    if (!g_pf) { tm_dx7_perf = 0; return; }
    unsigned dw = 0, dh = 0, hz = 0;
    tm_plat_desktop(&dw, &dh, &hz);
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(g_pf, "# tm_recomp Messung %02u.%02u.%04u %02u:%02u:%02u, FPS-Grenze %d, VSync %d, Monitor %lux%lu @ %lu Hz\n",
            st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute, st.wSecond, g_fps, g_vsync,
            (unsigned long)dw, (unsigned long)dh, (unsigned long)hz);
    fprintf(g_pf, "# Sekunde: t[s] Bilder Mittel[ms] Max[ms] >20ms >33ms >50ms SpielMax[ms] SpielSchrittMax Nachholen\n");
    fprintf(g_pf, "# HAENGER: t[s] Bild[ms] = Spiel + Ausgabe + Warten, dann je Teilschritt Anzahl/ms (KB), langsamste Textur, Spielschritt\n");
    fflush(g_pf);
    g_p_end = g_p_sec = perf_now();
}

int64_t tm_perf_begin(void) { return tm_dx7_perf && g_pq.QuadPart ? perf_now().QuadPart : 0; }

void tm_perf_end(int cat, int64_t t0) {
    if (!t0 || cat < 0 || cat >= PERF_N) return;
    LARGE_INTEGER a;
    a.QuadPart = t0;
    g_pc_ms[cat] += perf_ms(a, perf_now());
    g_pc_n[cat]++;
}

static double g_part_ms[PART_N];
static const char* const k_part_name[PART_N] = { "Kacheln", "Liste", "Verschmelzen", "Treiber", "Menue", "Ausgabe", "GPU", "Tausch" };

void tm_perf_part(int part, int64_t t0) {
    LARGE_INTEGER a;
    if (!t0) return;
    a.QuadPart = t0;
    g_part_ms[part] += perf_ms(a, perf_now());
}

void tm_perf_bytes(int cat, uint32_t n) {
    if (tm_dx7_perf && cat >= 0 && cat < PERF_N) g_pc_bytes[cat] += n;
}

static void perf_frame(LARGE_INTEGER t_start, LARGE_INTEGER t_swap, LARGE_INTEGER t_done) {
    double game = perf_ms(g_p_end, t_start), out = perf_ms(t_start, t_swap), wait = perf_ms(t_swap, t_done);
    double frame = game + out + wait, t = perf_ms(g_p_sec, t_done) / 1000.0;
    uint32_t dt = G32(0x00DE8F60u);   /* Zeitschritt des Spiels je Bild (Einheit nicht geprueft) */
    g_ps.n++;
    g_ps.sum += frame;
    if (frame > g_ps.max) g_ps.max = frame;
    if (game > g_ps.game_max) g_ps.game_max = game;
    if (dt > g_ps.dt_max) g_ps.dt_max = dt;
    if (frame > 20.0) g_ps.over20++;
    if (frame > 33.4) g_ps.over33++;
    if (frame > 50.0) g_ps.over50++;
    static double t_total;
    if (frame > PERF_SPIKE) {
        fprintf(g_pf, "HAENGER %8.2f %7.1f = %6.1f + %5.1f + %5.1f ", t_total + t, frame, game, out, wait);
        for (int k = 0; k < PERF_N; k++) {
            if (!g_pc_n[k]) continue;
            fprintf(g_pf, " %s %u/%.1f", k_pc_name[k], g_pc_n[k], g_pc_ms[k]);
            if (g_pc_bytes[k]) fprintf(g_pf, "(%lluKB)", (unsigned long long)(g_pc_bytes[k] >> 10));
        }
        if (g_tex_max > 0) fprintf(g_pf, "  max %lux%lu %.1fms", (unsigned long)g_tex_max_w, (unsigned long)g_tex_max_h, g_tex_max);
        fprintf(g_pf, "  Schritt %u\n", dt);
    }
    /* Rollen-Taste: Markierung des Nutzers ("hier hat es gestottert") */
    static int scroll_prev;
    int scroll = tm_plat_key_down(VK_SCROLL);
    if (scroll && !scroll_prev)
        fprintf(g_pf, "MARKE   %8.2f  (Rollen-Taste)\n", t_total + t);
    scroll_prev = scroll;
    memset(g_pc_ms, 0, sizeof g_pc_ms);
    memset(g_pc_n, 0, sizeof g_pc_n);
    memset(g_pc_bytes, 0, sizeof g_pc_bytes);
    g_tex_max = 0;
    g_p_end = t_done;
    if (t >= 1.0) {
        t_total += t;
        fprintf(g_pf, "%8.1f %4u %6.2f %7.1f %4u %4u %4u %7.1f %6u %4u\n", t_total, g_ps.n, g_ps.sum / g_ps.n, g_ps.max,
                g_ps.over20, g_ps.over33, g_ps.over50, g_ps.game_max, g_ps.dt_max, g_resets);
        fprintf(g_pf, "ANTEILE %8.1f", t_total);
        for (int k = 0; k < PART_N; k++) fprintf(g_pf, " %s %.2f", k_part_name[k], g_part_ms[k] / g_ps.n);
        fprintf(g_pf, " Befehle %u Eckpunkte %u\n", g_draws / g_ps.n, g_draw_verts / g_ps.n);
        memset(g_part_ms, 0, sizeof g_part_ms);
        g_draws = g_draw_verts = 0;
        fflush(g_pf);
        memset(&g_ps, 0, sizeof g_ps);
        g_resets = 0;
        g_p_sec = t_done;
    }
}

static unsigned tex_of(surf_t* s) {
    if (!s || !s->mem) return 0;
    if (!s->tex) { s->tex = rgl_tex_new(); s->dirty = 1; }
    if (s->dirty) {
        int64_t t0 = tm_perf_begin();      /* Umwandlung + Hochladen */
        uint32_t* px = to_bgra(s);
        if (px) rgl_tex_upload(s->tex, (int)s->d.dwWidth, (int)s->d.dwHeight, px);
        free(px);
        if (t0) {
            LARGE_INTEGER a;
            a.QuadPart = t0;
            double ms = perf_ms(a, perf_now());
            if (ms > g_tex_max) { g_tex_max = ms; g_tex_max_w = s->d.dwWidth; g_tex_max_h = s->d.dwHeight; }
            tm_perf_end(PERF_TEX, t0);
            tm_perf_bytes(PERF_TEX, s->d.dwWidth * s->d.dwHeight * 4);
        }
        s->dirty = 0;
    }
    return s->tex;
}

/* ------------------------------------------------------------ Bildausgabe */
static LARGE_INTEGER g_qpf, g_next_frame;

/* Bildrate wie bisher mit dgVoodoo FPSLimit = 60 (NOTES "Geschwindigkeit"). */
static void frame_limit(void) {
    if (g_fps <= 0) return;
    LARGE_INTEGER now;
    if (!g_qpf.QuadPart) QueryPerformanceFrequency(&g_qpf);
    QueryPerformanceCounter(&now);
    LONGLONG step = g_qpf.QuadPart / g_fps;
    if (!g_next_frame.QuadPart || now.QuadPart - g_next_frame.QuadPart > step * 4) { g_next_frame = now; g_resets++; }
    g_next_frame.QuadPart += step;
    LONGLONG wait = g_next_frame.QuadPart - now.QuadPart;
    if (wait <= 0) return;
    tm_plat_wait(wait, g_qpf.QuadPart);
}

/* Seitenraender ausserhalb des 4:3-Bereichs nach der Ausgabe schwarz
 * (wie clear_sides in d3dhook.c: das Spiel deckt auf 2D-Seiten nur die
 * Mitte ab). */
static void clear_sides(void) {
    if (!tm_display_scaled()) return;
    int W, H;
    rgl_target_size(&W, &H);
    int ox = (W - 640 * H / 480) / 2;
    if (ox <= 0) return;
    rgl_clear(0, 0, ox, H, 1, 0, 0xFF000000u, 1.0f);
    rgl_clear(W - ox, 0, W, H, 1, 0, 0xFF000000u, 1.0f);
}

/* TM_POOL=1: Fuellstand des Polygon-Pools (0x598B54, TM_VIEW_POOL
 * Byte, Schreibzeiger 0x59DE10, ohne Grenzpruefung) alle 10 s ins Log. */
static void pool_watch(void) {
    static int on = -1;
    static uint32_t peak;
    static DWORD last;
    if (on < 0) on = getenv("TM_POOL") != NULL;
    if (!on) return;
    uint32_t base = G32(0x598B54), cur = G32(0x59DE10);
    if (base && cur >= base && cur - base > peak) peak = cur - base;
    DWORD now = GetTickCount();
    if (now - last >= 10000) {
        LOG("Pool: Spitze %u von %u Byte (%u %%)\n", peak, TM_VIEW_POOL, peak * 100u / TM_VIEW_POOL);
        peak = 0;
        last = now;
    }
}

static struct { LARGE_INTEGER f, since, end; int n; double work; float fps, ms; } g_rate;

static void rate_frame(LARGE_INTEGER start, LARGE_INTEGER swap, LARGE_INTEGER done) {
    if (!g_rate.f.QuadPart) QueryPerformanceFrequency(&g_rate.f), g_rate.since = g_rate.end = start;
    double f = (double)g_rate.f.QuadPart, t = (double)(done.QuadPart - g_rate.since.QuadPart) / f;
    g_rate.work += (double)(swap.QuadPart - g_rate.end.QuadPart) / f;
    g_rate.n++;
    g_rate.end = done;
    if (t < 0.5) return;
    g_rate.fps = (float)(g_rate.n / t);
    g_rate.ms = (float)(g_rate.work * 1000.0 / g_rate.n);
    g_rate.since = done;
    g_rate.n = 0;
    g_rate.work = 0;
}

void tm_dx7_rate(float* fps, float* ms) {
    *fps = g_rate.fps;
    *ms = g_rate.ms;
}

static DWORD g_frames;              /* ausgegebene Bilder (uv_dump) */
uint32_t tm_dx7_frame_count(void) { return g_frames; }

static int gpu_wait(void) {
    static int on = -1;
    if (on < 0) on = getenv("TM_GPU") != NULL;
    return on;
}

static void present(void) {
    int cw, ch, vp[4];
    perf_open();
    LARGE_INTEGER t_start = perf_now();
    g_frames++;
    pool_watch();
    tm_glwin_client(&cw, &ch);
    int64_t t0 = tm_perf_begin();
    rgl_present(cw, ch, g_gamma_set ? g_gamma : NULL, tm_dx7_pixels, vp);
    tm_perf_part(PART_PRESENT, t0);
    int W, H;
    rgl_target_size(&W, &H);
    tm_display_view(vp[0], vp[1], vp[2], vp[3], W, H);
    t0 = tm_perf_begin();
    tm_ui_overlay(cw, ch);
    tm_perf_part(PART_UI, t0);
    if (t0 && gpu_wait()) {
        t0 = tm_perf_begin();
        rgl_finish();
        tm_perf_part(PART_GPU, t0);
    }
    t0 = tm_perf_begin();
    tm_glwin_swap();
    tm_perf_part(PART_SWAP, t0);
    LARGE_INTEGER t_swap = perf_now();
    frame_limit();
    LARGE_INTEGER t_done = perf_now();
    rate_frame(t_start, t_swap, t_done);
    if (g_pf) perf_frame(t_start, t_swap, t_done);
    tm_grafik_frame();
    clear_sides();
}

/* ------------------------------------------------------------ Shims
 * Jede Methode ist ein Shim (hcom.h): Arg0 = this (Gastadresse), Zeiger-
 * Argumente sind Gastadressen (GP), Objekte gehen als Gastadresse zurueck
 * (GVA). Abgeraeumt wird mit der Argumentzahl aus dx7_vt.h (SDK-Header). */
#define RET_DD(m, v)   HC_RET(v, k_argc_IDirectDraw7[VT_IDirectDraw7_##m] + 1)
#define RET_S(m, v)    HC_RET(v, k_argc_IDirectDrawSurface7[VT_IDirectDrawSurface7_##m] + 1)
#define RET_PAL(m, v)  HC_RET(v, k_argc_IDirectDrawPalette[VT_IDirectDrawPalette_##m] + 1)
#define RET_CLIP(m, v) HC_RET(v, k_argc_IDirectDrawClipper[VT_IDirectDrawClipper_##m] + 1)
#define RET_GC(m, v)   HC_RET(v, k_argc_IDirectDrawGammaControl[VT_IDirectDrawGammaControl_##m] + 1)
#define RET_D3D(m, v)  HC_RET(v, k_argc_IDirect3D7[VT_IDirect3D7_##m] + 1)
#define RET_DEV(m, v)  HC_RET(v, k_argc_IDirect3DDevice7[VT_IDirect3DDevice7_##m] + 1)
#define A(i)           HC_ARG(i)
#define OBJ(T, i)      GP(T*, HC_ARG(i))
#define PUT(i, v)      do { if (HC_ARG(i)) G32(HC_ARG(i)) = (uint32_t)(v); } while (0)

static uint32_t g_vt_dd, g_vt_surf, g_vt_pal, g_vt_clip, g_vt_gc, g_vt_d3d, g_vt_dev;

/* Nicht nachgebaute Methoden: ein Shim je Slot; die Schnittstelle (und damit
 * die Argumentzahl) folgt aus der vtable des Objekts. Melden sich einmal. */
static void stub_slot(int slot) {
    static int seen[8][64];
    uint32_t vt = HC_ARG(0) ? G32(HC_ARG(0)) : 0;
    const char* n = "?";
    int k = 7, argc = 0;
#define IF(v, name, kk) if (vt == v) { n = #name; k = kk; argc = slot < VT_N_##name ? k_argc_##name[slot] : 0; }
    IF(g_vt_dd, IDirectDraw7, 0) else IF(g_vt_surf, IDirectDrawSurface7, 1) else IF(g_vt_d3d, IDirect3D7, 2)
    else IF(g_vt_dev, IDirect3DDevice7, 3) else IF(g_vt_pal, IDirectDrawPalette, 4) else IF(g_vt_clip, IDirectDrawClipper, 5)
    else IF(g_vt_gc, IDirectDrawGammaControl, 6)
#undef IF
    if (slot < 64 && !seen[k][slot]++) LOG("nicht nachgebaut: %s Slot %d (sub_%08X)\n", n, slot, g_cur_func);
    HC_RET(DDERR_UNSUPPORTED, argc + 1);
}
#define DX7_STUB(i) static void stub##i(void) { stub_slot(i); }
DX7_STUB(0) DX7_STUB(1) DX7_STUB(2) DX7_STUB(3) DX7_STUB(4) DX7_STUB(5) DX7_STUB(6) DX7_STUB(7) DX7_STUB(8) DX7_STUB(9) DX7_STUB(10) DX7_STUB(11) DX7_STUB(12) DX7_STUB(13) DX7_STUB(14)
DX7_STUB(15) DX7_STUB(16) DX7_STUB(17) DX7_STUB(18) DX7_STUB(19) DX7_STUB(20) DX7_STUB(21) DX7_STUB(22) DX7_STUB(23) DX7_STUB(24) DX7_STUB(25) DX7_STUB(26) DX7_STUB(27) DX7_STUB(28)
DX7_STUB(29) DX7_STUB(30) DX7_STUB(31) DX7_STUB(32) DX7_STUB(33) DX7_STUB(34) DX7_STUB(35) DX7_STUB(36) DX7_STUB(37) DX7_STUB(38) DX7_STUB(39) DX7_STUB(40) DX7_STUB(41) DX7_STUB(42)
DX7_STUB(43) DX7_STUB(44) DX7_STUB(45) DX7_STUB(46) DX7_STUB(47) DX7_STUB(48)
static const hc_fn k_stubs[49] = {
    stub0, stub1, stub2, stub3, stub4, stub5, stub6, stub7, stub8, stub9, stub10, stub11, stub12, stub13, stub14,
    stub15, stub16, stub17, stub18, stub19, stub20, stub21, stub22, stub23, stub24, stub25, stub26, stub27, stub28,
    stub29, stub30, stub31, stub32, stub33, stub34, stub35, stub36, stub37, stub38, stub39, stub40, stub41, stub42,
    stub43, stub44, stub45, stub46, stub47, stub48 };

/* vtable aus (Slot, Shim)-Paaren, Rest Stubs */
typedef struct { int slot; hc_fn fn; } meth_t;
static uint32_t make_vt(const meth_t* m, int nm, int nslots) {
    hc_fn fns[64];
    for (int i = 0; i < nslots; i++) fns[i] = k_stubs[i];
    for (int i = 0; i < nm; i++) fns[m[i].slot] = m[i].fn;
    return hc_vtable(fns, nslots);
}

static int iid_is(const GUID* g, const GUID* const* ok) {
    if (!g) return 0;
    for (; *ok; ok++) if (IsEqualGUID(g, *ok)) return 1;
    return 0;
}

/* Gastspeicher fuer Strukturen, die an Rueckrufe des Spiels gehen */
static GDDSURFACEDESC2* g_cb_desc;
static DDPIXELFORMAT* g_cb_pf;
static D3DDEVICEDESC7* g_cb_dev;

/* ------------------------------------------------------------ Palette, Clipper */
static void pal_release(pal_t* t) { if (t && --t->ref <= 0) hc_free(t); }
static void clip_release(clip_t* c) { if (c && --c->ref <= 0) hc_free(c); }

static void pal_QueryInterface(void) { pal_t* t = OBJ(pal_t, 0); t->ref++; PUT(2, GVA(t)); RET_PAL(QueryInterface, DD_OK); }
static void pal_AddRef(void) { RET_PAL(AddRef, ++OBJ(pal_t, 0)->ref); }
static void pal_Release(void) {
    pal_t* t = OBJ(pal_t, 0);
    LONG r = t->ref - 1;
    pal_release(t);
    RET_PAL(Release, r > 0 ? r : 0);
}
static void pal_GetCaps(void) { PUT(1, DDPCAPS_8BIT | DDPCAPS_ALLOW256); RET_PAL(GetCaps, DD_OK); }
static void pal_GetEntries(void) {                   /* (this, flags, base, n, entries) */
    pal_t* t = OBJ(pal_t, 0);
    DWORD base = A(2), n = A(3);
    PALETTEENTRY* e = GP(PALETTEENTRY*, A(4));
    if (base + n > 256 || !e) RET_PAL(GetEntries, DDERR_INVALIDPARAMS);
    memcpy(e, t->e + base, n * sizeof *e);
    RET_PAL(GetEntries, DD_OK);
}
static void pal_SetEntries(void) {
    pal_t* t = OBJ(pal_t, 0);
    DWORD base = A(2), n = A(3);
    const PALETTEENTRY* e = GP(const PALETTEENTRY*, A(4));
    if (base + n > 256 || !e) RET_PAL(SetEntries, DDERR_INVALIDPARAMS);
    memcpy(t->e + base, e, n * sizeof *e);
    RET_PAL(SetEntries, DD_OK);
}

static void clip_QueryInterface(void) { clip_t* c = OBJ(clip_t, 0); c->ref++; PUT(2, GVA(c)); RET_CLIP(QueryInterface, DD_OK); }
static void clip_AddRef(void) { RET_CLIP(AddRef, ++OBJ(clip_t, 0)->ref); }
static void clip_Release(void) {
    clip_t* c = OBJ(clip_t, 0);
    LONG r = c->ref - 1;
    clip_release(c);
    RET_CLIP(Release, r > 0 ? r : 0);
}
static void clip_GetHWnd(void) { PUT(1, OBJ(clip_t, 0)->hwnd); RET_CLIP(GetHWnd, DD_OK); }
static void clip_SetHWnd(void) { OBJ(clip_t, 0)->hwnd = A(2); RET_CLIP(SetHWnd, DD_OK); }
static void clip_IsClipListChanged(void) { PUT(1, FALSE); RET_CLIP(IsClipListChanged, DD_OK); }

/* ------------------------------------------------------------ Surface */
static surf_t* surf_new(int kind, const GDDSURFACEDESC2* d) {
    surf_t* s = hc_alloc(sizeof *s);
    s->vtbl = g_vt_surf;
    s->ref = 1;
    s->kind = kind;
    s->d = *d;
    s->d.dwSize = sizeof s->d;
    if (!(s->d.dwFlags & DDSD_PIXELFORMAT) || kind == K_PRIMARY || kind == K_BACK) {
        if (kind != K_ZBUF) pf_xrgb8888(&s->d.ddpfPixelFormat);
        s->d.dwFlags |= DDSD_PIXELFORMAT;
    }
    s->d.dwFlags |= DDSD_WIDTH | DDSD_HEIGHT | DDSD_CAPS;
    if (kind == K_TEX || kind == K_PLAIN) {
        DWORD bits = s->d.ddpfPixelFormat.dwRGBBitCount ? s->d.ddpfPixelFormat.dwRGBBitCount : 32;
        s->d.lPitch = (LONG)(((s->d.dwWidth * bits / 8) + 3) & ~3u);
        s->d.dwFlags |= DDSD_PITCH;
        s->mem = hc_alloc((uint32_t)s->d.lPitch * s->d.dwHeight);   /* Lock gibt ihn dem Spiel */
        s->dirty = 1;
    } else if (kind != K_ZBUF) {
        s->d.lPitch = (LONG)(s->d.dwWidth * 4);
        s->d.dwFlags |= DDSD_PITCH;
    }
    return s;
}

static void surf_release(surf_t* s);
static void surf_free(surf_t* s) {
    if (s == g_rt) g_rt = NULL;
    if (s == g_prim) g_prim = NULL;
    if (s->tex) rgl_tex_free(s->tex);
    surf_release(s->back);
    surf_release(s->z);
    pal_release(s->pal);
    clip_release(s->clip);
    hc_free(s->mem);
    hc_free(s);
}
static void surf_release(surf_t* s) { if (s && --s->ref <= 0) surf_free(s); }

/* IDirectDrawGammaControl auf der Primary (Vollbild-Gamma des Spiels):
 * dieselbe Tabelle wie Get/SetDeviceGammaRamp, wirkt im Shader. Ein Objekt,
 * ohne Referenzzaehlung. */
typedef struct { uint32_t vtbl; } gamma_t;
static gamma_t* g_gamma_obj;
static void gc_QueryInterface(void) { PUT(2, A(0)); RET_GC(QueryInterface, DD_OK); }
static void gc_AddRef(void) { RET_GC(AddRef, 1); }
static void gc_Release(void) { RET_GC(Release, 1); }
static void gc_GetGammaRamp(void) {                  /* (this, flags, LPDDGAMMARAMP) red, green, blue hintereinander */
    WORD* r = GP(WORD*, A(2));
    if (r) tm_dx7_get_gamma(r);
    RET_GC(GetGammaRamp, DD_OK);
}
static void gc_SetGammaRamp(void) {
    const WORD* r = GP(const WORD*, A(2));
    if (r) tm_dx7_set_gamma(r);
    RET_GC(SetGammaRamp, DD_OK);
}

static void s_QueryInterface(void) {
    static const GUID* const ok[] = { &IID_IUnknown, &IID_IDirectDrawSurface, &IID_IDirectDrawSurface2, &IID_IDirectDrawSurface3,
                                      &IID_IDirectDrawSurface4, &IID_IDirectDrawSurface7, NULL };
    surf_t* s = OBJ(surf_t, 0);
    const GUID* iid = GP(const GUID*, A(1));
    if (iid && IsEqualGUID(iid, &IID_IDirectDrawGammaControl) && s->kind == K_PRIMARY) {
        PUT(2, GVA(g_gamma_obj));
        RET_S(QueryInterface, DD_OK);
    }
    if (iid_is(iid, ok)) {
        s->ref++;
        PUT(2, GVA(s));
        RET_S(QueryInterface, DD_OK);
    }
    LOG("Surface::QueryInterface %08lX abgelehnt\n", iid ? (unsigned long)iid->Data1 : 0ul);
    PUT(2, 0);
    RET_S(QueryInterface, E_NOINTERFACE);
}
static void s_AddRef(void) { RET_S(AddRef, ++OBJ(surf_t, 0)->ref); }
static void s_Release(void) {
    surf_t* s = OBJ(surf_t, 0);
    LONG r = s->ref - 1;
    surf_release(s);
    RET_S(Release, r > 0 ? r : 0);
}
static void s_AddAttachedSurface(void) {
    surf_t *s = OBJ(surf_t, 0), *z = OBJ(surf_t, 1);
    if (!z || z->kind != K_ZBUF) RET_S(AddAttachedSurface, DDERR_CANNOTATTACHSURFACE);
    z->ref++;
    surf_release(s->z);
    s->z = z;
    RET_S(AddAttachedSurface, DD_OK);
}

static void rect_of(const surf_t* s, const RECT* r, int out[4]) {
    if (r) { out[0] = r->left; out[1] = r->top; out[2] = r->right; out[3] = r->bottom; }
    else { out[0] = 0; out[1] = 0; out[2] = (int)s->d.dwWidth; out[3] = (int)s->d.dwHeight; }
}

static void mem_fill(surf_t* s, const int r[4], DWORD v) {
    unsigned bpp = s->d.ddpfPixelFormat.dwRGBBitCount / 8;
    for (int y = r[1] < 0 ? 0 : r[1]; y < r[3] && y < (int)s->d.dwHeight; y++) {
        BYTE* row = s->mem + (size_t)y * s->d.lPitch;
        for (int x = r[0] < 0 ? 0 : r[0]; x < r[2] && x < (int)s->d.dwWidth; x++) {
            if (bpp == 4) ((uint32_t*)row)[x] = v;
            else if (bpp == 2) ((uint16_t*)row)[x] = (uint16_t)v;
            else if (bpp == 1) row[x] = (BYTE)v;
            else { row[x * 3] = (BYTE)v; row[x * 3 + 1] = (BYTE)(v >> 8); row[x * 3 + 2] = (BYTE)(v >> 16); }
        }
    }
    s->dirty = 1;
}

/* Blt-Kern (auch fuer shims.c, tm_dx7_blt): fill = Fuellfarbe bzw. -tiefe */
static HRESULT blt(surf_t* d, const RECT* dr, surf_t* src, const RECT* sr, DWORD fl, DWORD fill) {
    int dst[4], srr[4];
    rect_of(d, dr, dst);
    if (d->kind == K_PRIMARY) {                     /* Bildausgabe im Fenstermodus */
        if (src && (src->kind == K_BACK || src == d->back)) { present(); return DD_OK; }
        LOG("Blt auf die Primary ohne Back Buffer als Quelle\n");
        return DD_OK;
    }
    if (fl & DDBLT_COLORFILL) {
        if (d->kind == K_BACK) rgl_clear(dst[0], dst[1], dst[2], dst[3], 1, 0, 0xFF000000u | fill, 1.0f);
        else if (d->mem) mem_fill(d, dst, fill);
        return DD_OK;
    }
    if (fl & DDBLT_DEPTHFILL) {
        if (d->kind == K_ZBUF && g_rt && g_rt->z == d) {
            int W, H;
            rgl_target_size(&W, &H);
            rgl_clear(0, 0, W, H, 0, 1, 0, fill == 0 ? 0.0f : 1.0f);
        }
        return DD_OK;
    }
    if (!src) return DDERR_INVALIDPARAMS;
    rect_of(src, sr, srr);
    if (d->kind == K_BACK && src->mem) {
        uint32_t* px = to_bgra(src);
        if (px) rgl_blit(px, (int)src->d.dwWidth, (int)src->d.dwHeight, srr, dst, 1);
        free(px);
        return DD_OK;
    }
    if (d->mem && src->mem && d->d.ddpfPixelFormat.dwRGBBitCount == src->d.ddpfPixelFormat.dwRGBBitCount) {
        unsigned bpp = d->d.ddpfPixelFormat.dwRGBBitCount / 8;
        int dw = dst[2] - dst[0], dh = dst[3] - dst[1], sw = srr[2] - srr[0], sh = srr[3] - srr[1];
        for (int y = 0; y < dh; y++) {
            int dy = dst[1] + y, sy = srr[1] + (sh ? y * sh / dh : 0);
            if (dy < 0 || dy >= (int)d->d.dwHeight || sy < 0 || sy >= (int)src->d.dwHeight) continue;
            for (int x = 0; x < dw; x++) {
                int dx = dst[0] + x, sx = srr[0] + (sw ? x * sw / dw : 0);
                if (dx < 0 || dx >= (int)d->d.dwWidth || sx < 0 || sx >= (int)src->d.dwWidth) continue;
                memcpy(d->mem + (size_t)dy * d->d.lPitch + (size_t)dx * bpp, src->mem + (size_t)sy * src->d.lPitch + (size_t)sx * bpp, bpp);
            }
        }
        d->dirty = 1;
        return DD_OK;
    }
    LOG("Blt-Fall nicht nachgebaut (Ziel %d, Quelle %d, Flags 0x%lX)\n", d->kind, src->kind, (unsigned long)fl);
    return DD_OK;
}

static void s_Blt(void) {                            /* (this, LPRECT dst, src, LPRECT srcr, flags, LPDDBLTFX) */
    const GDDBLTFX* fx = GP(const GDDBLTFX*, A(5));
    RET_S(Blt, blt(OBJ(surf_t, 0), GP(const RECT*, A(1)), OBJ(surf_t, 2), GP(const RECT*, A(3)), A(4), fx ? fx->dwFillColor : 0));
}
static void s_BltFast(void) {                        /* (this, x, y, src, LPRECT srcr, flags) */
    surf_t* s = OBJ(surf_t, 3);
    const RECT* sr = GP(const RECT*, A(4));
    if (!s) RET_S(BltFast, DDERR_INVALIDPARAMS);
    int r[4];
    rect_of(s, sr, r);
    RECT d = { (LONG)A(1), (LONG)A(2), (LONG)A(1) + r[2] - r[0], (LONG)A(2) + r[3] - r[1] };
    RET_S(BltFast, blt(OBJ(surf_t, 0), &d, s, sr, DDBLT_WAIT, 0));
}
static void s_Flip(void) { present(); RET_S(Flip, DD_OK); }

static void s_GetAttachedSurface(void) {             /* (this, LPDDSCAPS2, out) */
    surf_t* s = OBJ(surf_t, 0);
    const DDSCAPS2* caps = GP(const DDSCAPS2*, A(1));
    surf_t* r = NULL;
    if (caps && (caps->dwCaps & (DDSCAPS_BACKBUFFER | DDSCAPS_FLIP))) r = s->back;
    else if (caps && (caps->dwCaps & DDSCAPS_ZBUFFER)) r = s->z;
    if (!r) { PUT(2, 0); RET_S(GetAttachedSurface, DDERR_NOTFOUND); }
    r->ref++;
    PUT(2, GVA(r));
    RET_S(GetAttachedSurface, DD_OK);
}
static void s_GetCaps(void) {
    DDSCAPS2* c = GP(DDSCAPS2*, A(1));
    if (c) *c = OBJ(surf_t, 0)->d.ddsCaps;
    RET_S(GetCaps, DD_OK);
}
static void s_GetClipper(void) {
    surf_t* s = OBJ(surf_t, 0);
    if (!s->clip) RET_S(GetClipper, DDERR_NOCLIPPERATTACHED);
    s->clip->ref++;
    PUT(1, GVA(s->clip));
    RET_S(GetClipper, DD_OK);
}
static void s_GetColorKey(void) {                    /* (this, flags, LPDDCOLORKEY) */
    surf_t* s = OBJ(surf_t, 0);
    DDCOLORKEY* ck = GP(DDCOLORKEY*, A(2));
    if ((A(1) & DDCKEY_SRCBLT) && ck) { *ck = s->ck[0]; RET_S(GetColorKey, DD_OK); }
    RET_S(GetColorKey, DDERR_NOCOLORKEY);
}
static void s_GetPalette(void) {
    surf_t* s = OBJ(surf_t, 0);
    if (!s->pal) RET_S(GetPalette, DDERR_NOPALETTEATTACHED);
    s->pal->ref++;
    PUT(1, GVA(s->pal));
    RET_S(GetPalette, DD_OK);
}
static void s_GetPixelFormat(void) {
    DDPIXELFORMAT* pf = GP(DDPIXELFORMAT*, A(1));
    if (pf) *pf = OBJ(surf_t, 0)->d.ddpfPixelFormat;
    RET_S(GetPixelFormat, DD_OK);
}
static void s_GetSurfaceDesc(void) {
    GDDSURFACEDESC2* d = GP(GDDSURFACEDESC2*, A(1));
    if (d) copy_sized(d, &OBJ(surf_t, 0)->d, sizeof(GDDSURFACEDESC2));
    RET_S(GetSurfaceDesc, DD_OK);
}
static void s_IsLost(void) { RET_S(IsLost, DD_OK); }
static void s_Restore(void) { RET_S(Restore, DD_OK); }

/* Primary/Back Buffer: Speicher in Surface-Groesse, Zielbild oben links. */
static int ensure_mem(surf_t* s) {
    if (!s->mem) s->mem = hc_alloc((uint32_t)s->d.lPitch * s->d.dwHeight);
    return s->mem != NULL;
}

/* Lock-Kern: Zeiger auf den Speicher (Gastspeicher), NULL bei Fehler. */
static BYTE* lock(surf_t* s, DWORD fl, HRESULT* hr) {
    *hr = DD_OK;
    if (s->kind == K_ZBUF) { *hr = DDERR_UNSUPPORTED; return NULL; }
    if ((s->kind == K_PRIMARY || s->kind == K_BACK) && ensure_mem(s) && !(fl & DDLOCK_WRITEONLY)) {
        int W, H;
        rgl_target_size(&W, &H);
        if (W > 0 && H > 0 && (DWORD)W <= s->d.dwWidth && (DWORD)H <= s->d.dwHeight) {
            int64_t t0 = tm_perf_begin();
            rgl_read((uint32_t*)s->mem, s->d.lPitch / 4);
            tm_perf_end(PERF_READBACK, t0);
        }
    }
    if (!s->mem) { *hr = DDERR_OUTOFMEMORY; return NULL; }
    s->lockfl = fl;
    return s->mem;
}

static void unlock(surf_t* s) {
    if (s->kind == K_TEX || s->kind == K_PLAIN) { s->dirty = 1; return; }
    if ((s->kind == K_BACK || s->kind == K_PRIMARY) && s->mem && !(s->lockfl & DDLOCK_READONLY)) {
        int W, H;
        rgl_target_size(&W, &H);
        if (W > 0 && H > 0) {
            uint32_t* px = malloc((size_t)W * H * 4);
            if (px) {
                for (int y = 0; y < H && (DWORD)y < s->d.dwHeight; y++)
                    memcpy(px + (size_t)y * W, s->mem + (size_t)y * s->d.lPitch, (size_t)W * 4);
                int a[4] = { 0, 0, W, H };
                rgl_blit(px, W, H, a, a, 0);
                free(px);
            }
        }
    }
}

static void s_Lock(void) {                           /* (this, LPRECT, LPDDSURFACEDESC2, flags, HANDLE) */
    surf_t* s = OBJ(surf_t, 0);
    const RECT* r = GP(const RECT*, A(1));
    GDDSURFACEDESC2* d = GP(GDDSURFACEDESC2*, A(2));
    HRESULT hr;
    BYTE* mem = lock(s, A(3), &hr);
    if (!mem || !d) RET_S(Lock, mem ? DDERR_INVALIDPARAMS : hr);
    GDDSURFACEDESC2 out = s->d;
    out.lpSurface = GVA(r ? mem + (size_t)r->top * s->d.lPitch + (size_t)r->left * (s->d.ddpfPixelFormat.dwRGBBitCount / 8) : mem);
    out.dwFlags |= DDSD_LPSURFACE | DDSD_PITCH;
    copy_sized(d, &out, sizeof out);
    RET_S(Lock, DD_OK);
}
static void s_Unlock(void) { unlock(OBJ(surf_t, 0)); RET_S(Unlock, DD_OK); }

static void s_SetClipper(void) {
    surf_t* s = OBJ(surf_t, 0);
    clip_t* c = OBJ(clip_t, 1);
    if (c) c->ref++;
    clip_release(s->clip);
    s->clip = c;
    RET_S(SetClipper, DD_OK);
}
static void s_SetColorKey(void) {
    /* Das Spiel setzt Schluessel, schaltet COLORKEYENABLE aber nie ein
     * (Bestandsaufnahme): nur merken. */
    surf_t* s = OBJ(surf_t, 0);
    const DDCOLORKEY* ck = GP(const DDCOLORKEY*, A(2));
    if ((A(1) & DDCKEY_SRCBLT) && ck) s->ck[0] = *ck;
    RET_S(SetColorKey, DD_OK);
}
static void s_SetPalette(void) {
    surf_t* s = OBJ(surf_t, 0);
    pal_t* p = OBJ(pal_t, 1);
    if (p) p->ref++;
    pal_release(s->pal);
    s->pal = p;
    s->dirty = 1;
    RET_S(SetPalette, DD_OK);
}
static dd_t* g_last_dd;
static void s_GetDDInterface(void) {
    if (!g_last_dd) RET_S(GetDDInterface, DDERR_GENERIC);
    g_last_dd->ref++;
    PUT(1, GVA(g_last_dd));
    RET_S(GetDDInterface, DD_OK);
}
static void s_PageLock(void) { RET_S(PageLock, DD_OK); }
static void s_PageUnlock(void) { RET_S(PageUnlock, DD_OK); }
static void s_SetPriority(void) { RET_S(SetPriority, DD_OK); }
static void s_GetPriority(void) { PUT(1, 0); RET_S(GetPriority, DD_OK); }
static void s_SetLOD(void) { RET_S(SetLOD, DD_OK); }
static void s_GetLOD(void) { PUT(1, 0); RET_S(GetLOD, DD_OK); }
static void s_GetBltStatus(void) { RET_S(GetBltStatus, DD_OK); }
static void s_GetFlipStatus(void) { RET_S(GetFlipStatus, DD_OK); }

/* ------------------------------------------------------------ IDirectDraw7 */
/* notify = 0: ohne Benachrichtigung (texrep legt so seine HD-Seiten an). */
static HRESULT create_surface(const GDDSURFACEDESC2* sd, surf_t** out, int notify) {
    GDDSURFACEDESC2 d;
    memset(&d, 0, sizeof d);
    *out = NULL;
    if (!sd) return DDERR_INVALIDPARAMS;
    memcpy(&d, sd, sd->dwSize && sd->dwSize < sizeof d ? sd->dwSize : sizeof d);   /* auch DDSURFACEDESC (v1) */
    DWORD caps = (d.dwFlags & DDSD_CAPS) ? d.ddsCaps.dwCaps : 0;
    surf_t* s;
    if (caps & DDSCAPS_PRIMARYSURFACE) {
        if (g_fullscreen && g_mode_w) { d.dwWidth = g_mode_w; d.dwHeight = g_mode_h; }
        else desktop(&d.dwWidth, &d.dwHeight);
        s = g_prim = surf_new(K_PRIMARY, &d);
        if ((d.dwFlags & DDSD_BACKBUFFERCOUNT) && d.dwBackBufferCount >= 1) {
            GDDSURFACEDESC2 b = d;
            b.dwFlags &= ~DDSD_BACKBUFFERCOUNT;
            b.dwBackBufferCount = 0;
            b.ddsCaps.dwCaps = (caps & ~(DDSCAPS_PRIMARYSURFACE | DDSCAPS_FRONTBUFFER | DDSCAPS_VISIBLE)) | DDSCAPS_BACKBUFFER;
            s->back = surf_new(K_BACK, &b);
        }
    } else if (caps & DDSCAPS_ZBUFFER) {
        s = surf_new(K_ZBUF, &d);
    } else if (caps & DDSCAPS_3DDEVICE) {
        s = surf_new(K_BACK, &d);
    } else {
        if (!d.dwWidth || !d.dwHeight) return DDERR_INVALIDPARAMS;
        s = surf_new((caps & DDSCAPS_TEXTURE) ? K_TEX : K_PLAIN, &d);
    }
    if (notify && (caps & DDSCAPS_TEXTURE)) tm_texrep_invalidate();   /* neue Spiel-Texturen: HD-Zuordnung verwerfen */
    *out = s;
    return DD_OK;
}

static void dd_CreateSurface(void) {                 /* (this, LPDDSURFACEDESC2, out, outer) */
    surf_t* s;
    HRESULT hr = create_surface(GP(const GDDSURFACEDESC2*, A(1)), &s, 1);
    PUT(2, GVA(s));
    RET_DD(CreateSurface, hr);
}

static d3d_t* g_d3d_obj;
static const GUID* const k_dd_iids[] = { &IID_IUnknown, &IID_IDirectDraw, &IID_IDirectDraw2, &IID_IDirectDraw4, &IID_IDirectDraw7, NULL };

static HRESULT dd_qi(dd_t* dd, const GUID* iid, uint32_t* out) {
    if (iid_is(iid, k_dd_iids)) {
        dd->ref++;
        *out = GVA(dd);
        return DD_OK;
    }
    if (iid && IsEqualGUID(iid, &IID_IDirect3D7)) {
        g_d3d_obj->ref++;
        *out = GVA(g_d3d_obj);
        return DD_OK;
    }
    LOG("DirectDraw::QueryInterface %08lX abgelehnt\n", iid ? (unsigned long)iid->Data1 : 0ul);
    *out = 0;
    return E_NOINTERFACE;
}
static void dd_release(dd_t* dd) {
    if (--dd->ref <= 0 && dd != g_last_dd) hc_free(dd);     /* das Haupt-Objekt bleibt (GetDDInterface) */
}
static void dd_QueryInterface(void) {
    uint32_t o;
    HRESULT hr = dd_qi(OBJ(dd_t, 0), GP(const GUID*, A(1)), &o);
    PUT(2, o);
    RET_DD(QueryInterface, hr);
}
static void dd_AddRef(void) { RET_DD(AddRef, ++OBJ(dd_t, 0)->ref); }
static void dd_Release(void) {
    dd_t* dd = OBJ(dd_t, 0);
    LONG r = dd->ref - 1;
    dd_release(dd);
    RET_DD(Release, r > 0 ? r : 0);
}
static void dd_Compact(void) { RET_DD(Compact, DD_OK); }
static void dd_CreateClipper(void) {                 /* (this, flags, out, outer) */
    clip_t* c = hc_alloc(sizeof *c);
    c->vtbl = g_vt_clip;
    c->ref = 1;
    PUT(2, GVA(c));
    RET_DD(CreateClipper, DD_OK);
}
static void dd_CreatePalette(void) {                 /* (this, flags, entries, out, outer) */
    pal_t* t = hc_alloc(sizeof *t);
    const PALETTEENTRY* e = GP(const PALETTEENTRY*, A(2));
    t->vtbl = g_vt_pal;
    t->ref = 1;
    if (e) memcpy(t->e, e, sizeof t->e);
    PUT(3, GVA(t));
    RET_DD(CreatePalette, DD_OK);
}

static const DWORD k_modes[][2] = {
    { 320, 240 }, { 400, 300 }, { 512, 384 }, { 640, 400 }, { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1152, 864 },
    { 1280, 720 }, { 1280, 960 }, { 1280, 1024 }, { 1366, 768 }, { 1600, 900 }, { 1600, 1200 }, { 1680, 1050 },
    { 1920, 1080 }, { 1920, 1200 }, { 2560, 1080 }, { 2560, 1440 }, { 3440, 1440 }, { 3840, 2160 } };

static void dd_EnumDisplayModes(void) {              /* (this, flags, LPDDSURFACEDESC2 filter, ctx, callback) */
    const GDDSURFACEDESC2* filt = GP(const GDDSURFACEDESC2*, A(2));
    uint32_t ctx = A(3), cb = A(4);
    DWORD list[32][2], n = 0, dw, dh;
    int gw, gh;
    for (size_t i = 0; i < sizeof k_modes / sizeof k_modes[0]; i++) { list[n][0] = k_modes[i][0]; list[n][1] = k_modes[i][1]; n++; }
    desktop(&dw, &dh);
    tm_display_size(&gw, &gh);
    list[n][0] = dw; list[n][1] = dh; n++;
    list[n][0] = (DWORD)gw; list[n][1] = (DWORD)gh; n++;
    static const DWORD bpps[] = { 16, 32 };     /* wie unter dgVoodoo: Geraeteflags ohne 24 Bit */
    for (int b = 0; b < 2; b++) {
        for (DWORD i = 0; i < n; i++) {
            int dup = 0;
            for (DWORD k = 0; k < i; k++) dup |= list[k][0] == list[i][0] && list[k][1] == list[i][1];
            if (dup) continue;
            GDDSURFACEDESC2* d = g_cb_desc;
            memset(d, 0, sizeof *d);
            d->dwSize = sizeof *d;
            d->dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PITCH | DDSD_PIXELFORMAT | DDSD_REFRESHRATE;
            d->dwWidth = list[i][0];
            d->dwHeight = list[i][1];
            pf_xrgb8888(&d->ddpfPixelFormat);
            if (bpps[b] == 16) {
                d->ddpfPixelFormat.dwRGBBitCount = 16;
                d->ddpfPixelFormat.dwRBitMask = 0xF800;
                d->ddpfPixelFormat.dwGBitMask = 0x07E0;
                d->ddpfPixelFormat.dwBBitMask = 0x001F;
            }
            d->lPitch = (LONG)(d->dwWidth * bpps[b] / 8);
            d->dwRefreshRate = 60;
            if (filt && (filt->dwFlags & DDSD_WIDTH) && filt->dwWidth != d->dwWidth) continue;
            if (filt && (filt->dwFlags & DDSD_HEIGHT) && filt->dwHeight != d->dwHeight) continue;
            uint32_t args[2] = { GVA(d), ctx };
            if (hc_call_guest(cb, 2, args) == DDENUMRET_CANCEL) RET_DD(EnumDisplayModes, DD_OK);
        }
    }
    RET_DD(EnumDisplayModes, DD_OK);
}

static void dd_GetCaps(void) {                       /* (this, LPDDCAPS hal, LPDDCAPS hel) */
    void* hal = GP(void*, A(1));
    void* hel = GP(void*, A(2));
    if (hal) copy_sized(hal, k_ddcaps_hal, sizeof k_ddcaps_hal);
    if (hel) copy_sized(hel, k_ddcaps_hel, sizeof k_ddcaps_hel);
    RET_DD(GetCaps, DD_OK);
}
static void dd_GetDisplayMode(void) {
    GDDSURFACEDESC2* sd = GP(GDDSURFACEDESC2*, A(1));
    GDDSURFACEDESC2 d;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    d.dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PITCH | DDSD_PIXELFORMAT | DDSD_REFRESHRATE;
    if (g_fullscreen && g_mode_w) { d.dwWidth = g_mode_w; d.dwHeight = g_mode_h; }
    else desktop(&d.dwWidth, &d.dwHeight);
    pf_xrgb8888(&d.ddpfPixelFormat);
    d.lPitch = (LONG)d.dwWidth * 4;
    d.dwRefreshRate = 60;
    if (sd) copy_sized(sd, &d, sizeof d);
    RET_DD(GetDisplayMode, DD_OK);
}
static void dd_GetFourCCCodes(void) { PUT(1, 0); RET_DD(GetFourCCCodes, DD_OK); }
static void dd_GetMonitorFrequency(void) { PUT(1, 60); RET_DD(GetMonitorFrequency, DD_OK); }
static void dd_GetVerticalBlankStatus(void) { PUT(1, TRUE); RET_DD(GetVerticalBlankStatus, DD_OK); }
static void dd_Initialize(void) { RET_DD(Initialize, DD_OK); }
static void dd_RestoreDisplayMode(void) { RET_DD(RestoreDisplayMode, DD_OK); }

static void dd_SetCooperativeLevel(void) {           /* (this, HWND, flags) */
    uint32_t h = A(1);
    DWORD fl = A(2);
    if (!tm_glwin_ours(h)) RET_DD(SetCooperativeLevel, DD_OK);
    g_fullscreen = (fl & DDSCL_FULLSCREEN) != 0;
    /* Vollbild ohne Moduswechsel: randloses Fenster ueber den ganzen Monitor
     * (wie bisher dgVoodoo mit ScalingMode = stretched_ar). */
    g_wnd = h;
    if (g_fullscreen) tm_glwin_fullscreen(h);
    if (!rgl_ready()) {
        if (!tm_glwin_create(h) || !rgl_init(tm_glwin_getproc())) {
            LOG("OpenGL nicht verfuegbar\n");
            RET_DD(SetCooperativeLevel, DDERR_GENERIC);
        }
        tm_glwin_vsync(g_vsync);
    }
    LOG("SetCooperativeLevel 0x%lX: %s\n", (unsigned long)fl, g_fullscreen ? "Vollbild (randloses Fenster)" : "Fenster");
    RET_DD(SetCooperativeLevel, DD_OK);
}
static void dd_SetDisplayMode(void) {                /* (this, w, h, bpp, rate, flags) */
    g_mode_w = A(1);
    g_mode_h = A(2);
    g_mode_bpp = A(3);
    LOG("SetDisplayMode %lux%lux%lu (kein echter Moduswechsel)\n", (unsigned long)g_mode_w, (unsigned long)g_mode_h, (unsigned long)g_mode_bpp);
    RET_DD(SetDisplayMode, DD_OK);
}
static void dd_WaitForVerticalBlank(void) { RET_DD(WaitForVerticalBlank, DD_OK); }
static void dd_GetAvailableVidMem(void) {            /* (this, LPDDSCAPS2, total, free) */
    PUT(2, 256u << 20);                              /* wie dgVoodoo VRAM = 256 */
    PUT(3, 251u << 20);
    RET_DD(GetAvailableVidMem, DD_OK);
}
static void dd_RestoreAllSurfaces(void) { RET_DD(RestoreAllSurfaces, DD_OK); }
static void dd_TestCooperativeLevel(void) { RET_DD(TestCooperativeLevel, DD_OK); }
static void dd_GetDeviceIdentifier(void) {           /* (this, LPDDDEVICEIDENTIFIER2, flags) */
    DDDEVICEIDENTIFIER2* id = GP(DDDEVICEIDENTIFIER2*, A(1));
    if (id) {
        memset(id, 0, sizeof *id);
        strcpy(id->szDriver, "tm_recomp");
        strcpy(id->szDescription, "TechnoMage OpenGL");
    }
    RET_DD(GetDeviceIdentifier, DD_OK);
}

static dd_t* dd_new(void) {
    dd_t* d = hc_alloc(sizeof *d);
    d->vtbl = g_vt_dd;
    d->ref = 1;
    return d;
}

/* ------------------------------------------------------------ IDirect3D7 */
static void d3d_QueryInterface(void) { d3d_t* p = OBJ(d3d_t, 0); p->ref++; PUT(2, GVA(p)); RET_D3D(QueryInterface, DD_OK); }
static void d3d_AddRef(void) { RET_D3D(AddRef, ++OBJ(d3d_t, 0)->ref); }
static void d3d_Release(void) { LONG r = --OBJ(d3d_t, 0)->ref; RET_D3D(Release, r > 0 ? r : 0); }

static void d3d_EnumDevices(void) {                  /* (this, callback, ctx) */
    uint32_t cb = A(1), ctx = A(2);
    static const char n0[] = "TechnoMage OpenGL RGB", m0[] = "Software RGB Device";
    static const char n1[] = "TechnoMage OpenGL HAL", m1[] = "HAL";
    static const char n2[] = "TechnoMage OpenGL TnL HAL", m2[] = "TnL HAL";
    const char* names[3][2] = { { n0, m0 }, { n1, m1 }, { n2, m2 } };
    const unsigned char* descs[3] = { k_d3ddesc_rgb, k_d3ddesc_hal, k_d3ddesc_tnl };
    for (int i = 0; i < 3; i++) {
        memcpy(g_cb_dev, descs[i], sizeof *g_cb_dev);
        uint32_t args[4] = { hc_str(names[i][0]), hc_str(names[i][1]), GVA(g_cb_dev), ctx };
        if (hc_call_guest(cb, 4, args) == D3DENUMRET_CANCEL) break;
    }
    RET_D3D(EnumDevices, D3D_OK);
}

static d3ddev_t* dev_new(surf_t* rt);
static void d3d_CreateDevice(void) {                 /* (this, REFCLSID, render target, out) */
    surf_t* s = OBJ(surf_t, 2);
    if (!s || !rgl_ready()) RET_D3D(CreateDevice, DDERR_GENERIC);
    if (!rgl_target((int)s->d.dwWidth, (int)s->d.dwHeight)) RET_D3D(CreateDevice, DDERR_GENERIC);
    /* Retro: Das Spiel legt sein Fenster in 640x480 an und hat es jetzt fertig */
    if (!g_fullscreen) tm_glwin_window(g_wnd);
    g_rt = s;
    d3ddev_t* d = g_dev = dev_new(s);
    PUT(3, GVA(d));
    LOG("CreateDevice %lux%lu, Z-Puffer %s\n", (unsigned long)s->d.dwWidth, (unsigned long)s->d.dwHeight, s->z ? "ja" : "nein");
    RET_D3D(CreateDevice, D3D_OK);
}

/* Z-Formate wie dgVoodoo (Bestandsaufnahme): Flags, Bits, Stencil-Tiefe, Z-Maske, Stencil-Maske */
static const DWORD k_zfmt[][5] = {
    { DDPF_ZBUFFER, 16, 0, 0x0000FFFF, 0 },
    { DDPF_ZBUFFER, 24, 0, 0x00FFFFFF, 0 },
    { DDPF_ZBUFFER | DDPF_STENCILBUFFER, 32, 8, 0x00FFFFFF, 0xFF000000 },
    { DDPF_ZBUFFER, 32, 0, 0x00FFFFFF, 0 },
    { DDPF_ZBUFFER, 32, 0, 0xFFFFFFFF, 0 } };

static void d3d_EnumZBufferFormats(void) {           /* (this, REFCLSID, callback, ctx) */
    uint32_t cb = A(2), ctx = A(3);
    for (size_t i = 0; i < sizeof k_zfmt / sizeof k_zfmt[0]; i++) {
        DDPIXELFORMAT* pf = g_cb_pf;
        memset(pf, 0, sizeof *pf);
        pf->dwSize = sizeof *pf;
        pf->dwFlags = k_zfmt[i][0];
        pf->dwZBufferBitDepth = k_zfmt[i][1];
        pf->dwStencilBitDepth = k_zfmt[i][2];
        pf->dwZBitMask = k_zfmt[i][3];
        pf->dwStencilBitMask = k_zfmt[i][4];
        uint32_t args[2] = { GVA(pf), ctx };
        if (hc_call_guest(cb, 2, args) == D3DENUMRET_CANCEL) break;
    }
    RET_D3D(EnumZBufferFormats, D3D_OK);
}
static void d3d_EvictManagedTextures(void) { RET_D3D(EvictManagedTextures, D3D_OK); }

/* ------------------------------------------------------------ IDirect3DDevice7 */
/* Texturformate wie dgVoodoo in derselben Reihenfolge (Bestandsaufnahme,
 * analysis/zensus1.log): Flags, Bits/FourCC, R, G, B, A */
static const DWORD k_texfmt[][6] = {
    { DDPF_RGB | DDPF_PALETTEINDEXED8, 8, 0, 0, 0, 0 },
    { DDPF_RGB, 16, 0x7C00, 0x03E0, 0x001F, 0 },
    { DDPF_RGB | DDPF_ALPHAPIXELS, 16, 0x7C00, 0x03E0, 0x001F, 0x8000 },
    { DDPF_RGB | DDPF_ALPHAPIXELS, 16, 0x0F00, 0x00F0, 0x000F, 0xF000 },
    { DDPF_RGB, 16, 0xF800, 0x07E0, 0x001F, 0 },
    { DDPF_RGB, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0 },
    { DDPF_RGB | DDPF_ALPHAPIXELS, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000 },
    { DDPF_BUMPDUDV, 16, 0x00FF, 0xFF00, 0, 0 },
    { DDPF_BUMPDUDV | DDPF_BUMPLUMINANCE, 16, 0x001F, 0x03E0, 0xFC00, 0 },
    { DDPF_BUMPDUDV | DDPF_BUMPLUMINANCE, 32, 0x000000FF, 0x0000FF00, 0x00FF0000, 0 },
    { DDPF_FOURCC, MAKEFOURCC('D', 'X', 'T', '1'), 0, 0, 0, 0 },
    { DDPF_FOURCC, MAKEFOURCC('D', 'X', 'T', '2'), 0, 0, 0, 0 },
    { DDPF_FOURCC, MAKEFOURCC('D', 'X', 'T', '3'), 0, 0, 0, 0 },
    { DDPF_FOURCC, MAKEFOURCC('D', 'X', 'T', '4'), 0, 0, 0, 0 },
    { DDPF_FOURCC, MAKEFOURCC('D', 'X', 'T', '5'), 0, 0, 0, 0 },
    { DDPF_LUMINANCE, 8, 0xFF, 0, 0, 0 },
    { DDPF_ALPHA, 8, 0, 0, 0, 0 },
    { DDPF_LUMINANCE | DDPF_ALPHAPIXELS, 16, 0xFF, 0, 0, 0xFF00 },
    { DDPF_FOURCC, MAKEFOURCC('U', 'Y', 'V', 'Y'), 0, 0, 0, 0 },
    { DDPF_FOURCC, MAKEFOURCC('Y', 'U', 'Y', '2'), 0, 0, 0, 0 } };

static void dev_EnumTextureFormats(void) {           /* (this, callback, ctx) */
    uint32_t cb = A(1), ctx = A(2);
    for (size_t i = 0; i < sizeof k_texfmt / sizeof k_texfmt[0]; i++) {
        DDPIXELFORMAT* pf = g_cb_pf;
        memset(pf, 0, sizeof *pf);
        pf->dwSize = sizeof *pf;
        pf->dwFlags = k_texfmt[i][0];
        if (pf->dwFlags & DDPF_FOURCC) pf->dwFourCC = k_texfmt[i][1];
        else pf->dwRGBBitCount = k_texfmt[i][1];
        pf->dwRBitMask = k_texfmt[i][2];
        pf->dwGBitMask = k_texfmt[i][3];
        pf->dwBBitMask = k_texfmt[i][4];
        pf->dwRGBAlphaBitMask = k_texfmt[i][5];
        uint32_t args[2] = { GVA(pf), ctx };
        if (hc_call_guest(cb, 2, args) == D3DENUMRET_CANCEL) break;
    }
    RET_DEV(EnumTextureFormats, D3D_OK);
}

static void dev_QueryInterface(void) { d3ddev_t* d = OBJ(d3ddev_t, 0); d->ref++; PUT(2, GVA(d)); RET_DEV(QueryInterface, D3D_OK); }
static void dev_AddRef(void) { RET_DEV(AddRef, ++OBJ(d3ddev_t, 0)->ref); }
static void dev_Release(void) {
    d3ddev_t* d = OBJ(d3ddev_t, 0);
    LONG r = --d->ref;
    if (r <= 0) {
        for (int i = 0; i < 8; i++) surf_release(d->tex[i]);
        hc_free(d);
    }
    RET_DEV(Release, r > 0 ? r : 0);
}
static void dev_GetCaps(void) {
    void* d = GP(void*, A(1));
    if (d) memcpy(d, k_d3ddesc_hal, sizeof(D3DDEVICEDESC7));
    RET_DEV(GetCaps, D3D_OK);
}
static void dev_BeginScene(void) { RET_DEV(BeginScene, D3D_OK); }
static void dev_EndScene(void) { RET_DEV(EndScene, D3D_OK); }
static void dev_GetDirect3D(void) { g_d3d_obj->ref++; PUT(1, GVA(g_d3d_obj)); RET_DEV(GetDirect3D, D3D_OK); }
static void dev_GetRenderTarget(void) {
    d3ddev_t* d = OBJ(d3ddev_t, 0);
    d->rt->ref++;
    PUT(1, GVA(d->rt));
    RET_DEV(GetRenderTarget, D3D_OK);
}
static void dev_Clear(void) {                        /* (this, count, LPD3DRECT, flags, color, z, stencil) */
    DWORD n = A(1), fl = A(3);
    const D3DRECT* r = GP(const D3DRECT*, A(2));
    D3DCOLOR c = A(4);
    uint32_t zbits = A(5);
    float z;
    memcpy(&z, &zbits, 4);
    int color = (fl & D3DCLEAR_TARGET) != 0, depth = (fl & D3DCLEAR_ZBUFFER) != 0;
    if (!n || !r) {
        int W, H;
        rgl_target_size(&W, &H);
        rgl_clear(0, 0, W, H, color, depth, c, z);
    } else {
        for (DWORD i = 0; i < n; i++) rgl_clear(r[i].x1, r[i].y1, r[i].x2, r[i].y2, color, depth, c, z);
    }
    RET_DEV(Clear, D3D_OK);
}
static void dev_SetTransform(void) { RET_DEV(SetTransform, D3D_OK); }
static void dev_SetViewport(void) {
    const D3DVIEWPORT7* vp = GP(const D3DVIEWPORT7*, A(1));
    if (vp) OBJ(d3ddev_t, 0)->vp = *vp;
    RET_DEV(SetViewport, D3D_OK);
}
static void dev_GetViewport(void) {
    D3DVIEWPORT7* vp = GP(D3DVIEWPORT7*, A(1));
    if (vp) *vp = OBJ(d3ddev_t, 0)->vp;
    RET_DEV(GetViewport, D3D_OK);
}
static void dev_SetMaterial(void) { RET_DEV(SetMaterial, D3D_OK); }
static void dev_SetLight(void) { RET_DEV(SetLight, D3D_OK); }
static void dev_LightEnable(void) { RET_DEV(LightEnable, D3D_OK); }
static void dev_SetRenderState(void) {               /* (this, state, value) */
    DWORD st = A(1);
    if (st < 256) OBJ(d3ddev_t, 0)->rs[st] = A(2);
    RET_DEV(SetRenderState, D3D_OK);
}
static void dev_GetRenderState(void) {
    DWORD st = A(1);
    PUT(2, st < 256 ? OBJ(d3ddev_t, 0)->rs[st] : 0);
    RET_DEV(GetRenderState, D3D_OK);
}
static void dev_PreLoad(void) { RET_DEV(PreLoad, D3D_OK); }
static void dev_GetTexture(void) {                   /* (this, stage, out) */
    d3ddev_t* d = OBJ(d3ddev_t, 0);
    DWORD stage = A(1);
    surf_t* s = stage < 8 ? d->tex[stage] : NULL;
    if (s) s->ref++;
    PUT(2, GVA(s));
    RET_DEV(GetTexture, D3D_OK);
}
static void dev_SetTexture(void) {                   /* (this, stage, surface) */
    d3ddev_t* d = OBJ(d3ddev_t, 0);
    DWORD stage = A(1);
    if (stage >= 8) RET_DEV(SetTexture, DDERR_INVALIDPARAMS);
    surf_t* s = OBJ(surf_t, 2);
    if (s) s->ref++;
    surf_release(d->tex[stage]);
    d->tex[stage] = s;
    RET_DEV(SetTexture, D3D_OK);
}
static void dev_GetTextureStageState(void) {         /* (this, stage, type, out) */
    DWORD stage = A(1), t = A(2);
    PUT(3, stage < 8 && t < 32 ? OBJ(d3ddev_t, 0)->tss[stage][t] : 0);
    RET_DEV(GetTextureStageState, D3D_OK);
}
static void dev_SetTextureStageState(void) {         /* (this, stage, type, value) */
    DWORD stage = A(1), t = A(2);
    if (stage < 8 && t < 32) OBJ(d3ddev_t, 0)->tss[stage][t] = A(3);
    RET_DEV(SetTextureStageState, D3D_OK);
}
static void dev_ValidateDevice(void) { PUT(1, 1); RET_DEV(ValidateDevice, D3D_OK); }

static void dev_Load(void) {                         /* (this, dst, LPPOINT, src, LPRECT, flags) */
    surf_t *d = OBJ(surf_t, 1), *s = OBJ(surf_t, 3);
    if (!d || !s || !d->mem || !s->mem) RET_DEV(Load, DDERR_INVALIDPARAMS);
    if (A(2) || A(4) || d->d.dwWidth != s->d.dwWidth || d->d.dwHeight != s->d.dwHeight ||
        d->d.ddpfPixelFormat.dwRGBBitCount != s->d.ddpfPixelFormat.dwRGBBitCount) {
        LOG("Load mit Teilbereich/anderem Format nicht nachgebaut\n");
        RET_DEV(Load, DDERR_UNSUPPORTED);
    }
    for (DWORD y = 0; y < d->d.dwHeight; y++)
        memcpy(d->mem + (size_t)y * d->d.lPitch, s->mem + (size_t)y * s->d.lPitch,
               (size_t)d->d.dwWidth * (d->d.ddpfPixelFormat.dwRGBBitCount / 8));
    if (s->pal && !d->pal) { s->pal->ref++; d->pal = s->pal; }
    d->dirty = 1;
    RET_DEV(Load, D3D_OK);
}

/* Zustaende -> rgl_state (Werte laut d3dtypes.h) */
static int map_cmp(DWORD c) {
    switch (c) {
    case D3DCMP_NEVER: return RGL_CMP_NEVER;
    case D3DCMP_LESS: return RGL_CMP_LESS;
    case D3DCMP_EQUAL: return RGL_CMP_EQUAL;
    case D3DCMP_LESSEQUAL: return RGL_CMP_LEQUAL;
    case D3DCMP_GREATER: return RGL_CMP_GREATER;
    case D3DCMP_NOTEQUAL: return RGL_CMP_NOTEQUAL;
    case D3DCMP_GREATEREQUAL: return RGL_CMP_GEQUAL;
    default: return RGL_CMP_ALWAYS;
    }
}
static int map_blend(DWORD b) {
    switch (b) {
    case D3DBLEND_ZERO: return RGL_BF_ZERO;
    case D3DBLEND_ONE: return RGL_BF_ONE;
    case D3DBLEND_SRCCOLOR: return RGL_BF_SRCCOLOR;
    case D3DBLEND_INVSRCCOLOR: return RGL_BF_INVSRCCOLOR;
    case D3DBLEND_SRCALPHA: return RGL_BF_SRCALPHA;
    case D3DBLEND_INVSRCALPHA: return RGL_BF_INVSRCALPHA;
    case D3DBLEND_DESTALPHA: return RGL_BF_DESTALPHA;
    case D3DBLEND_INVDESTALPHA: return RGL_BF_INVDESTALPHA;
    case D3DBLEND_DESTCOLOR: return RGL_BF_DESTCOLOR;
    case D3DBLEND_INVDESTCOLOR: return RGL_BF_INVDESTCOLOR;
    case D3DBLEND_SRCALPHASAT: return RGL_BF_SRCALPHASAT;
    default: return RGL_BF_ONE;
    }
}
static int map_op(DWORD o) {
    switch (o) {
    case D3DTOP_DISABLE: return RGL_OP_DISABLE;
    case D3DTOP_SELECTARG1: return RGL_OP_ARG1;
    case D3DTOP_SELECTARG2: return RGL_OP_ARG2;
    case D3DTOP_MODULATE: return RGL_OP_MODULATE;
    case D3DTOP_MODULATE2X: return RGL_OP_MODULATE2X;
    case D3DTOP_MODULATE4X: return RGL_OP_MODULATE4X;
    case D3DTOP_ADD: return RGL_OP_ADD;
    case D3DTOP_ADDSIGNED: return RGL_OP_ADDSIGNED;
    case D3DTOP_SUBTRACT: return RGL_OP_SUBTRACT;
    default: {
        static int warned;
        if (!warned++) LOG("Textur-Operation %lu nicht nachgebaut (MODULATE)\n", (unsigned long)o);
        return RGL_OP_MODULATE;
    }
    }
}
static int map_arg(DWORD a) {
    int r;
    switch (a & D3DTA_SELECTMASK) {
    case D3DTA_TEXTURE: r = RGL_ARG_TEXTURE; break;
    case D3DTA_TFACTOR: r = RGL_ARG_TFACTOR; break;
    default: r = RGL_ARG_DIFFUSE; break;          /* DIFFUSE, CURRENT (Stufe 0), SPECULAR */
    }
    if (a & D3DTA_COMPLEMENT) r |= RGL_ARG_COMPLEMENT;
    if (a & D3DTA_ALPHAREPLICATE) r |= RGL_ARG_ALPHAREP;
    return r;
}

static void build_state(d3ddev_t* d, rgl_state* s) {
    memset(s, 0, sizeof *s);
    surf_t* t = d->tex[0];
    int64_t t0 = tm_perf_begin();
    if (t) t = tm_texrep_get(t);
    tm_perf_end(PERF_HD, t0);
    s->tex = tex_of(t);
    const DWORD* ts = d->tss[0];
    s->linear_mag = ts[D3DTSS_MAGFILTER] != D3DTFG_POINT;
    s->linear_min = ts[D3DTSS_MINFILTER] != D3DTFN_POINT;
    /* Texturfilter=0: Spieltexturen ohne Glaettung ("blockig"); HD-Ersatz
     * (Schrift, texrep.c) behaelt den Filter des Spiels */
    if (!tm_dx7_tex_filter && t == d->tex[0]) s->linear_mag = s->linear_min = 0;
    s->cop = map_op(ts[D3DTSS_COLOROP]);
    s->carg1 = map_arg(ts[D3DTSS_COLORARG1]);
    s->carg2 = map_arg(ts[D3DTSS_COLORARG2]);
    s->aop = map_op(ts[D3DTSS_ALPHAOP]);
    s->aarg1 = map_arg(ts[D3DTSS_ALPHAARG1]);
    s->aarg2 = map_arg(ts[D3DTSS_ALPHAARG2]);
    s->tfactor = d->rs[D3DRENDERSTATE_TEXTUREFACTOR];
    s->zenable = d->rs[D3DRENDERSTATE_ZENABLE] != D3DZB_FALSE && d->rt && d->rt->z;
    s->zwrite = d->rs[D3DRENDERSTATE_ZWRITEENABLE] != 0;
    s->zfunc = map_cmp(d->rs[D3DRENDERSTATE_ZFUNC]);
    s->blend = d->rs[D3DRENDERSTATE_ALPHABLENDENABLE] != 0;
    DWORD sb = d->rs[D3DRENDERSTATE_SRCBLEND], db = d->rs[D3DRENDERSTATE_DESTBLEND];
    if (sb == D3DBLEND_BOTHSRCALPHA) { sb = D3DBLEND_SRCALPHA; db = D3DBLEND_INVSRCALPHA; }
    else if (sb == D3DBLEND_BOTHINVSRCALPHA) { sb = D3DBLEND_INVSRCALPHA; db = D3DBLEND_SRCALPHA; }
    s->src = map_blend(sb);
    s->dst = map_blend(db);
    s->atest = d->rs[D3DRENDERSTATE_ALPHATESTENABLE] != 0;
    s->afunc = map_cmp(d->rs[D3DRENDERSTATE_ALPHAFUNC]);
    s->aref = (int)(d->rs[D3DRENDERSTATE_ALPHAREF] & 255);
}

/* Wie 0x5318BF..0x531C8E fuer texturierte Flaechen mit Filter (+7 Bit 2) */
void tm_dx7_mesh_state(rgl_state* s, uint32_t tex, uint32_t src, uint32_t dst) {
    static d3ddev_t d;
    int blend = src != 0;
    if (!g_dev) { memset(s, 0, sizeof *s); return; }
    d = *g_dev;
    d.tex[0] = GP(surf_t*, tex);
    d.tss[0][D3DTSS_COLOROP] = D3DTOP_MODULATE;
    d.tss[0][D3DTSS_COLORARG1] = D3DTA_TEXTURE;
    d.tss[0][D3DTSS_ALPHAOP] = blend ? D3DTOP_MODULATE : D3DTOP_SELECTARG1;
    d.tss[0][D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
    d.tss[0][D3DTSS_MAGFILTER] = D3DTFG_LINEAR;
    d.tss[0][D3DTSS_MINFILTER] = D3DTFN_LINEAR;
    d.rs[D3DRENDERSTATE_ALPHATESTENABLE] = 1;
    d.rs[D3DRENDERSTATE_ALPHAREF] = blend ? 1 : 0x40;
    d.rs[D3DRENDERSTATE_ZWRITEENABLE] = !blend;
    d.rs[D3DRENDERSTATE_ZFUNC] = D3DCMP_LESSEQUAL;
    d.rs[D3DRENDERSTATE_ALPHABLENDENABLE] = (DWORD)blend;
    if (blend) {
        d.rs[D3DRENDERSTATE_SRCBLEND] = src;
        d.rs[D3DRENDERSTATE_DESTBLEND] = dst;
    }
    build_state(&d, s);
}

static int map_prim(D3DPRIMITIVETYPE t) {
    switch (t) {
    case D3DPT_POINTLIST: return RGL_POINTS;
    case D3DPT_LINELIST: return RGL_LINES;
    case D3DPT_LINESTRIP: return RGL_LINE_STRIP;
    case D3DPT_TRIANGLELIST: return RGL_TRIANGLES;
    case D3DPT_TRIANGLESTRIP: return RGL_TRIANGLE_STRIP;
    case D3DPT_TRIANGLEFAN: return RGL_TRIANGLE_FAN;
    default: return -1;
    }
}

#define FVF_GAME (D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1)
static rgl_vertex* g_vbuf;
static size_t g_vcap;

/* Andere FVF in das Format des Spiels umsetzen (nur XYZRHW-Eckpunkte). */
static const rgl_vertex* to_game_fvf(DWORD fvf, const BYTE* v, DWORD n) {
    if (fvf == FVF_GAME) return (const rgl_vertex*)v;
    if ((fvf & D3DFVF_POSITION_MASK) != D3DFVF_XYZRHW) {
        static int warned;
        if (!warned++) LOG("FVF 0x%lX ohne XYZRHW nicht nachgebaut\n", (unsigned long)fvf);
        return NULL;
    }
    if (n > g_vcap) { free(g_vbuf); g_vcap = n * 2; g_vbuf = malloc(g_vcap * sizeof *g_vbuf); }
    if (!g_vbuf) return NULL;
    unsigned stride = 16 + ((fvf & D3DFVF_NORMAL) ? 12 : 0) + ((fvf & D3DFVF_DIFFUSE) ? 4 : 0) + ((fvf & D3DFVF_SPECULAR) ? 4 : 0) +
                      8 * ((fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT);
    for (DWORD i = 0; i < n; i++) {
        const BYTE* p = v + (size_t)i * stride;
        rgl_vertex* o = &g_vbuf[i];
        memcpy(o, p, 16);
        p += 16 + ((fvf & D3DFVF_NORMAL) ? 12 : 0);
        o->color = 0xFFFFFFFFu;
        if (fvf & D3DFVF_DIFFUSE) { memcpy(&o->color, p, 4); p += 4; }
        if (fvf & D3DFVF_SPECULAR) p += 4;
        o->u = o->v = 0;
        if ((fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT) memcpy(&o->u, p, 8);
    }
    return g_vbuf;
}

/* TM_UVDUMP=Sekunden: ein Bild lang alle texturierten Eckpunkte (Bildposition,
 * u/v in Texeln einer 256er-Seite, Filter) ins Log, zur Untersuchung der
 * Kachelnaehte. */
static void uv_dump(D3DPRIMITIVETYPE t, const rgl_vertex* v, DWORD n, const rgl_state* s) {
    static int state = -1;
    static DWORD at, frame;
    if (state < 0) {
        const char* e = getenv("TM_UVDUMP");
        state = e ? 0 : 2;
        at = GetTickCount() + (e ? (DWORD)atoi(e) * 1000u : 0);
    }
    if (state == 2) return;
    if (state == 0) {
        if ((int)(GetTickCount() - at) < 0) return;
        state = 1;
        frame = g_frames;
    }
    if (g_frames != frame) { state = 2; return; }
    if (!s->tex) return;
    LOG("uv prim %d n %lu tex %u lin %d/%d\n", (int)t, (unsigned long)n, s->tex, s->linear_mag, s->linear_min);
    for (DWORD i = 0; i < n; i++)
        LOG("uv   %8.2f %8.2f  z %.4f  u %8.3f v %8.3f  c %08X\n", v[i].x, v[i].y, v[i].z, v[i].u * 256.0f, v[i].v * 256.0f, v[i].color);
}

/* Kachelkanten (NOTES "Kachelkanten", 30.10.2026): Boden- und Wandkacheln
 * liegen als Rechtecke auf Texturseiten, mit u/v = n,1 .. n+31,1. Der
 * bilineare Filter liest am Rand bis zu 40 % des Texels n-1 der Nachbarkachel
 * mit; bei hoher Aufloesung ein sichtbarer Streifen, der in Bewegung
 * flackert. Fuer Dreiecke, deren Ecken auf den Ecken eines achsenparallelen
 * Texturrechtecks von 31 oder 63 Texeln liegen, wird das Lesen auf die
 * Texelmitten innerhalb des Rechtecks begrenzt. Andere Modelle (Texturen
 * ueber mehrere Dreiecke hinweg) bleiben unveraendert. */
int tm_dx7_depth = 1;
int tm_dx7_tile_clamp = 1;
int tm_dx7_tex_filter = 1;
static float* g_clamp;
static DWORD g_clamp_cap;

static int tile_side(float d) {
    return (d >= 30.5f && d <= 31.5f) || (d >= 62.5f && d <= 63.5f);
}

static const float* tile_clamp(D3DPRIMITIVETYPE t, const rgl_vertex* v, DWORD n, int tw, int th) {
    if (!tm_dx7_tile_clamp || t != D3DPT_TRIANGLELIST || n % 3 || tw <= 0 || th <= 0) return NULL;
    if (n > g_clamp_cap) {
        free(g_clamp);
        g_clamp_cap = n * 2;
        g_clamp = malloc((size_t)g_clamp_cap * 4 * sizeof(float));
        if (!g_clamp) { g_clamp_cap = 0; return NULL; }
    }
    int any = 0;
    for (DWORD i = 0; i < n; i += 3) {
        float u[3], w[3], u0 = 1e9f, u1 = -1e9f, w0 = 1e9f, w1 = -1e9f;
        for (int k = 0; k < 3; k++) {
            u[k] = v[i + k].u * (float)tw;
            w[k] = v[i + k].v * (float)th;
            if (u[k] < u0) u0 = u[k];
            if (u[k] > u1) u1 = u[k];
            if (w[k] < w0) w0 = w[k];
            if (w[k] > w1) w1 = w[k];
        }
        int rect = tile_side(u1 - u0) && tile_side(w1 - w0);
        for (int k = 0; k < 3 && rect; k++)
            rect = (fabsf(u[k] - u0) < 0.05f || fabsf(u[k] - u1) < 0.05f) &&
                   (fabsf(w[k] - w0) < 0.05f || fabsf(w[k] - w1) < 0.05f);
        float c[4] = { -1e4f, -1e4f, 1e4f, 1e4f };
        if (rect) {
            /* n,1 .. n+31,1: Texel n .. n+30, gelesen zwischen deren Mitten */
            c[0] = (floorf(u0) + 0.5f) / (float)tw;
            c[1] = (floorf(w0) + 0.5f) / (float)th;
            c[2] = (floorf(u1) - 0.5f) / (float)tw;
            c[3] = (floorf(w1) - 0.5f) / (float)th;
            any = 1;
        }
        for (int k = 0; k < 3; k++) memcpy(g_clamp + (i + k) * 4, c, sizeof c);
    }
    return any ? g_clamp : NULL;
}

/* Marke der neuen Menues (ui.c) in einer Dreiecksliste: davor, dann das Menue,
 * dann der Rest. Rueckgabe 1 = erledigt. */
static HRESULT draw(d3ddev_t* d, D3DPRIMITIVETYPE t, DWORD fvf, const void* v, DWORD n);
static int draw_ui(d3ddev_t* d, D3DPRIMITIVETYPE t, const rgl_vertex* v, DWORD n) {
    if (t != D3DPT_TRIANGLELIST) return 0;
    DWORD a = 0, b;
    while (a + 2 < n && !tm_ui_is_mark(v[a].x, v[a].y)) a += 3;
    if (a + 2 >= n) return 0;
    for (b = a; b + 2 < n && tm_ui_is_mark(v[b].x, v[b].y); ) b += 3;
    float z = v[a].z;
    if (a) draw(d, t, FVF_GAME, v, a);
    tm_boden_end();                         /* Das Menue schreibt keine Tiefe: Boden vorher */
    if (tm_ui_marked() && !tm_vergleich_on()) tm_ui_draw(z);
    if (b < n) draw(d, t, FVF_GAME, v + b, n - b);
    return 1;
}

/* Ein Befehl kann 2D (Anzeige, Zeiger) und Welt enthalten, das Spiel buendelt
 * nach Textur. Kantenglaettung und vier Texturproben gelten nur fuer die Welt:
 * dieselbe Regel je Dreieck wie scale_2d in d3dhook.c, Reihenfolge bleibt. */
static void draw_split(int prim, const rgl_vertex* v, int n, rgl_state* s, const float* clamp, const uint8_t* world) {
    int step = prim == RGL_TRIANGLES && n % 3 == 0 ? 3 : n, from = 0, was = 0;
    if (!rgl_calm() || !s->zenable || s->far_away || prim < RGL_TRIANGLES) step = 0;
    for (int i = 0; step && i < n; i += step) {
        int is = world && world[i];
        for (int k = 0; k < step && !is; k++) is = v[i + k].z >= Z_2D;
        if (i && is != was) {
            s->world = was;
            rgl_draw_clamp(prim, v + from, i - from, s, clamp ? clamp + 4 * from : NULL);
            from = i;
        }
        was = is;
    }
    s->world = was;
    rgl_draw_clamp(prim, v + from, n - from, s, clamp ? clamp + 4 * from : NULL);
}

static HRESULT draw(d3ddev_t* d, D3DPRIMITIVETYPE t, DWORD fvf, const void* v, DWORD n) {
    int prim = map_prim(t);
    if (prim < 0 || !n) return D3D_OK;
    const rgl_vertex* vv = to_game_fvf(fvf, v, n);
    if (!vv) return D3D_OK;
    if (tm_ui_marked() && draw_ui(d, t, vv, n)) return D3D_OK;
    rgl_state s;
    build_state(d, &s);
    tm_boden_before(&s);
    uv_dump(t, vv, n, &s);
    /* 2D gleichmaessig skalieren (Variante a, d3dhook.c) */
    /* Punktfilter: Groesse der Spieltextur (nicht der HD-Ersatz) fuer das
     * Ausrichten von u/v an den Texelkanten */
    const surf_t* gt = d->tex[0];
    int point = gt && !s.linear_mag && !s.linear_min;
    vv = tm_d3dhook_scale((int)t, FVF_GAME, vv, n, s.tex != 0,
                          point ? (int)gt->d.dwWidth : 0, point ? (int)gt->d.dwHeight : 0,
                          tm_persp_world(v, (unsigned)n));
    const float* clamp = gt && s.tex && (s.linear_mag || s.linear_min)
                       ? tile_clamp(t, vv, n, (int)gt->d.dwWidth, (int)gt->d.dwHeight) : NULL;
    /* Hintergrund (Himmel, Titelbild): kommt immer durch und liegt hinter allem */
    s.far_away = s.zenable && s.zfunc == RGL_CMP_ALWAYS;
    for (DWORD i = 0; i < n && s.far_away; i++) s.far_away = vv[i].z >= Z_BACK;
    /* z = Abstand / 4 / a + b (steady.c) */
    rgl_depth(tm_dx7_depth && G32(Z_DIST_A), *GP(const float*, Z_DIST_A) * 4.0f, *GP(const float*, Z_DIST_B));
    int64_t t0 = tm_perf_begin();
    draw_split(prim, vv, (int)n, &s, clamp, tm_persp_world(v, (unsigned)n));
    tm_perf_part(PART_GL, t0);
    g_draws++;
    g_draw_verts += n;
    tm_persp_drawn(v, (unsigned)n);
    return D3D_OK;
}

static void dev_DrawPrimitive(void) {                /* (this, type, fvf, vertices, n, flags) */
    draw(OBJ(d3ddev_t, 0), (D3DPRIMITIVETYPE)A(1), A(2), GP(const void*, A(3)), A(4));
    RET_DEV(DrawPrimitive, D3D_OK);
}

static void dev_DrawIndexedPrimitive(void) {         /* (this, type, fvf, vertices, nv, indices, ni, flags) */
    DWORD fvf = A(2), nv = A(4), ni = A(6);
    const WORD* idx = GP(const WORD*, A(5));
    const rgl_vertex* vv = to_game_fvf(fvf, GP(const BYTE*, A(3)), nv);
    if (!vv || !ni || !idx) RET_DEV(DrawIndexedPrimitive, D3D_OK);
    rgl_vertex* tmp = malloc(ni * sizeof *tmp);
    if (!tmp) RET_DEV(DrawIndexedPrimitive, DDERR_OUTOFMEMORY);
    for (DWORD i = 0; i < ni; i++) tmp[i] = idx[i] < nv ? vv[idx[i]] : vv[0];
    HRESULT hr = draw(OBJ(d3ddev_t, 0), (D3DPRIMITIVETYPE)A(1), FVF_GAME, tmp, ni);
    free(tmp);
    RET_DEV(DrawIndexedPrimitive, hr);
}

static d3ddev_t g_kept;

void tm_dx7_state_keep(void) {
    if (!g_dev) return;
    for (int i = 0; i < 8; i++) {           /* erst die neuen halten, dann die alten freigeben */
        if (g_dev->tex[i]) g_dev->tex[i]->ref++;
        surf_release(g_kept.tex[i]);
    }
    g_kept = *g_dev;
}

void tm_dx7_state_back(void) {
    if (!g_dev) return;
    for (int i = 0; i < 8; i++) {
        if (g_kept.tex[i]) g_kept.tex[i]->ref++;
        surf_release(g_dev->tex[i]);
        g_dev->tex[i] = g_kept.tex[i];
    }
    memcpy(g_dev->rs, g_kept.rs, sizeof g_kept.rs);
    memcpy(g_dev->tss, g_kept.tss, sizeof g_kept.tss);
    g_dev->vp = g_kept.vp;
}

static d3ddev_t* dev_new(surf_t* rt) {
    d3ddev_t* d = hc_alloc(sizeof *d);
    d->vtbl = g_vt_dev;
    d->ref = 1;
    d->rt = rt;
    /* Vorgaben laut Direct3D-7-Dokumentation; das Spiel setzt die
     * benutzten Zustaende beim Start ohnehin selbst (Bestandsaufnahme). */
    d->rs[D3DRENDERSTATE_ZENABLE] = rt->z ? D3DZB_TRUE : D3DZB_FALSE;
    d->rs[D3DRENDERSTATE_ZWRITEENABLE] = TRUE;
    d->rs[D3DRENDERSTATE_ZFUNC] = D3DCMP_LESSEQUAL;
    d->rs[D3DRENDERSTATE_SRCBLEND] = D3DBLEND_ONE;
    d->rs[D3DRENDERSTATE_DESTBLEND] = D3DBLEND_ZERO;
    d->rs[D3DRENDERSTATE_ALPHAFUNC] = D3DCMP_ALWAYS;
    d->rs[D3DRENDERSTATE_TEXTUREFACTOR] = 0xFFFFFFFFu;
    for (int i = 0; i < 8; i++) {
        d->tss[i][D3DTSS_COLOROP] = i ? D3DTOP_DISABLE : D3DTOP_MODULATE;
        d->tss[i][D3DTSS_COLORARG1] = D3DTA_TEXTURE;
        d->tss[i][D3DTSS_COLORARG2] = D3DTA_CURRENT;
        d->tss[i][D3DTSS_ALPHAOP] = i ? D3DTOP_DISABLE : D3DTOP_SELECTARG1;
        d->tss[i][D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
        d->tss[i][D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
        d->tss[i][D3DTSS_MAGFILTER] = D3DTFG_POINT;
        d->tss[i][D3DTSS_MINFILTER] = D3DTFN_POINT;
    }
    d->vp.dwWidth = rt->d.dwWidth;
    d->vp.dwHeight = rt->d.dwHeight;
    d->vp.dvMaxZ = 1.0f;
    return d;
}

/* ------------------------------------------------------------ vtables */
#define M(I, name, fn) { VT_##I##_##name, fn }
static const meth_t k_m_dd[] = {
    M(IDirectDraw7, QueryInterface, dd_QueryInterface), M(IDirectDraw7, AddRef, dd_AddRef), M(IDirectDraw7, Release, dd_Release),
    M(IDirectDraw7, Compact, dd_Compact), M(IDirectDraw7, CreateClipper, dd_CreateClipper),
    M(IDirectDraw7, CreatePalette, dd_CreatePalette), M(IDirectDraw7, CreateSurface, dd_CreateSurface),
    M(IDirectDraw7, EnumDisplayModes, dd_EnumDisplayModes), M(IDirectDraw7, GetCaps, dd_GetCaps),
    M(IDirectDraw7, GetDisplayMode, dd_GetDisplayMode), M(IDirectDraw7, GetFourCCCodes, dd_GetFourCCCodes),
    M(IDirectDraw7, GetMonitorFrequency, dd_GetMonitorFrequency), M(IDirectDraw7, GetVerticalBlankStatus, dd_GetVerticalBlankStatus),
    M(IDirectDraw7, Initialize, dd_Initialize), M(IDirectDraw7, RestoreDisplayMode, dd_RestoreDisplayMode),
    M(IDirectDraw7, SetCooperativeLevel, dd_SetCooperativeLevel), M(IDirectDraw7, SetDisplayMode, dd_SetDisplayMode),
    M(IDirectDraw7, WaitForVerticalBlank, dd_WaitForVerticalBlank), M(IDirectDraw7, GetAvailableVidMem, dd_GetAvailableVidMem),
    M(IDirectDraw7, RestoreAllSurfaces, dd_RestoreAllSurfaces), M(IDirectDraw7, TestCooperativeLevel, dd_TestCooperativeLevel),
    M(IDirectDraw7, GetDeviceIdentifier, dd_GetDeviceIdentifier),
};
static const meth_t k_m_surf[] = {
    M(IDirectDrawSurface7, QueryInterface, s_QueryInterface), M(IDirectDrawSurface7, AddRef, s_AddRef),
    M(IDirectDrawSurface7, Release, s_Release), M(IDirectDrawSurface7, AddAttachedSurface, s_AddAttachedSurface),
    M(IDirectDrawSurface7, Blt, s_Blt), M(IDirectDrawSurface7, BltFast, s_BltFast), M(IDirectDrawSurface7, Flip, s_Flip),
    M(IDirectDrawSurface7, GetAttachedSurface, s_GetAttachedSurface), M(IDirectDrawSurface7, GetBltStatus, s_GetBltStatus),
    M(IDirectDrawSurface7, GetCaps, s_GetCaps), M(IDirectDrawSurface7, GetClipper, s_GetClipper),
    M(IDirectDrawSurface7, GetColorKey, s_GetColorKey), M(IDirectDrawSurface7, GetFlipStatus, s_GetFlipStatus),
    M(IDirectDrawSurface7, GetPalette, s_GetPalette), M(IDirectDrawSurface7, GetPixelFormat, s_GetPixelFormat),
    M(IDirectDrawSurface7, GetSurfaceDesc, s_GetSurfaceDesc), M(IDirectDrawSurface7, IsLost, s_IsLost),
    M(IDirectDrawSurface7, Lock, s_Lock), M(IDirectDrawSurface7, Restore, s_Restore), M(IDirectDrawSurface7, SetClipper, s_SetClipper),
    M(IDirectDrawSurface7, SetColorKey, s_SetColorKey), M(IDirectDrawSurface7, SetPalette, s_SetPalette),
    M(IDirectDrawSurface7, Unlock, s_Unlock), M(IDirectDrawSurface7, GetDDInterface, s_GetDDInterface),
    M(IDirectDrawSurface7, PageLock, s_PageLock), M(IDirectDrawSurface7, PageUnlock, s_PageUnlock),
    M(IDirectDrawSurface7, SetPriority, s_SetPriority), M(IDirectDrawSurface7, GetPriority, s_GetPriority),
    M(IDirectDrawSurface7, SetLOD, s_SetLOD), M(IDirectDrawSurface7, GetLOD, s_GetLOD),
};
static const meth_t k_m_pal[] = {
    M(IDirectDrawPalette, QueryInterface, pal_QueryInterface), M(IDirectDrawPalette, AddRef, pal_AddRef),
    M(IDirectDrawPalette, Release, pal_Release), M(IDirectDrawPalette, GetCaps, pal_GetCaps),
    M(IDirectDrawPalette, GetEntries, pal_GetEntries), M(IDirectDrawPalette, SetEntries, pal_SetEntries),
};
static const meth_t k_m_clip[] = {
    M(IDirectDrawClipper, QueryInterface, clip_QueryInterface), M(IDirectDrawClipper, AddRef, clip_AddRef),
    M(IDirectDrawClipper, Release, clip_Release), M(IDirectDrawClipper, GetHWnd, clip_GetHWnd),
    M(IDirectDrawClipper, SetHWnd, clip_SetHWnd), M(IDirectDrawClipper, IsClipListChanged, clip_IsClipListChanged),
};
static const meth_t k_m_gc[] = {
    M(IDirectDrawGammaControl, QueryInterface, gc_QueryInterface), M(IDirectDrawGammaControl, AddRef, gc_AddRef),
    M(IDirectDrawGammaControl, Release, gc_Release), M(IDirectDrawGammaControl, GetGammaRamp, gc_GetGammaRamp),
    M(IDirectDrawGammaControl, SetGammaRamp, gc_SetGammaRamp),
};
static const meth_t k_m_d3d[] = {
    M(IDirect3D7, QueryInterface, d3d_QueryInterface), M(IDirect3D7, AddRef, d3d_AddRef), M(IDirect3D7, Release, d3d_Release),
    M(IDirect3D7, EnumDevices, d3d_EnumDevices), M(IDirect3D7, CreateDevice, d3d_CreateDevice),
    M(IDirect3D7, EnumZBufferFormats, d3d_EnumZBufferFormats), M(IDirect3D7, EvictManagedTextures, d3d_EvictManagedTextures),
};
static const meth_t k_m_dev[] = {
    M(IDirect3DDevice7, QueryInterface, dev_QueryInterface), M(IDirect3DDevice7, AddRef, dev_AddRef),
    M(IDirect3DDevice7, Release, dev_Release), M(IDirect3DDevice7, GetCaps, dev_GetCaps),
    M(IDirect3DDevice7, EnumTextureFormats, dev_EnumTextureFormats), M(IDirect3DDevice7, BeginScene, dev_BeginScene),
    M(IDirect3DDevice7, EndScene, dev_EndScene), M(IDirect3DDevice7, GetDirect3D, dev_GetDirect3D),
    M(IDirect3DDevice7, GetRenderTarget, dev_GetRenderTarget), M(IDirect3DDevice7, Clear, dev_Clear),
    M(IDirect3DDevice7, SetTransform, dev_SetTransform), M(IDirect3DDevice7, SetViewport, dev_SetViewport),
    M(IDirect3DDevice7, GetViewport, dev_GetViewport), M(IDirect3DDevice7, SetMaterial, dev_SetMaterial),
    M(IDirect3DDevice7, SetLight, dev_SetLight), M(IDirect3DDevice7, SetRenderState, dev_SetRenderState),
    M(IDirect3DDevice7, GetRenderState, dev_GetRenderState), M(IDirect3DDevice7, PreLoad, dev_PreLoad),
    M(IDirect3DDevice7, DrawPrimitive, dev_DrawPrimitive), M(IDirect3DDevice7, DrawIndexedPrimitive, dev_DrawIndexedPrimitive),
    M(IDirect3DDevice7, GetTexture, dev_GetTexture), M(IDirect3DDevice7, SetTexture, dev_SetTexture),
    M(IDirect3DDevice7, GetTextureStageState, dev_GetTextureStageState),
    M(IDirect3DDevice7, SetTextureStageState, dev_SetTextureStageState), M(IDirect3DDevice7, ValidateDevice, dev_ValidateDevice),
    M(IDirect3DDevice7, Load, dev_Load), M(IDirect3DDevice7, LightEnable, dev_LightEnable),
};
#undef M
#define MAKE_VT(arr, I) make_vt(arr, (int)(sizeof arr / sizeof arr[0]), VT_N_##I)

/* ------------------------------------------------------------ Einstieg */
static void init_once(void) {
    if (g_vt_dd) return;
    g_vt_dd = MAKE_VT(k_m_dd, IDirectDraw7);
    g_vt_surf = MAKE_VT(k_m_surf, IDirectDrawSurface7);
    g_vt_pal = MAKE_VT(k_m_pal, IDirectDrawPalette);
    g_vt_clip = MAKE_VT(k_m_clip, IDirectDrawClipper);
    g_vt_gc = MAKE_VT(k_m_gc, IDirectDrawGammaControl);
    g_vt_d3d = MAKE_VT(k_m_d3d, IDirect3D7);
    g_vt_dev = MAKE_VT(k_m_dev, IDirect3DDevice7);
    g_d3d_obj = hc_alloc(sizeof *g_d3d_obj);
    g_d3d_obj->vtbl = g_vt_d3d;
    g_gamma_obj = hc_alloc(sizeof *g_gamma_obj);
    g_gamma_obj->vtbl = g_vt_gc;
    g_cb_desc = hc_alloc(sizeof *g_cb_desc);
    g_cb_pf = hc_alloc(sizeof *g_cb_pf);
    g_cb_dev = hc_alloc(sizeof *g_cb_dev);
}

void tm_dx7_config(int fps, int vsync) {
    g_fps = fps;
    g_vsync = vsync;
    g_next_frame.QuadPart = 0;
    if (rgl_ready()) tm_glwin_vsync(vsync);
}

void tm_dx7_window(int full, int w, int h) {
    if (!g_wnd) return;
    if (full) tm_glwin_fullscreen(g_wnd);
    else tm_glwin_window(g_wnd);
    tm_glwin_cursor(!full);                          /* wie das Spiel beim Start: im Vollbild kein Zeiger des Systems */
    LOG("%s %dx%d\n", full ? "Vollbild (randloses Fenster), Aufloesung" : "Fenster", w, h);
}

static void surf_resize(surf_t* s, unsigned w, unsigned h) {
    if (!s) return;
    s->d.dwWidth = w;
    s->d.dwHeight = h;
    if (s->kind == K_ZBUF) return;
    s->d.lPitch = (LONG)(w * 4);
    hc_free(s->mem);                                 /* ensure_mem legt ihn bei Bedarf neu an */
    s->mem = NULL;
}

/* g_fullscreen bleibt, wie das Spiel gestartet ist: danach richtet sich, ob es
 * per Flip oder Blt ausgibt. Im Fenster ist seine Primary so gross wie der
 * Bildschirm. */
void tm_dx7_resize(unsigned w, unsigned h) {
    if (!g_rt) return;
    if (g_fullscreen) {
        g_mode_w = w;
        g_mode_h = h;
        surf_resize(g_prim, w, h);
        if (g_prim && g_prim->back != g_rt) surf_resize(g_prim->back, w, h);
    }
    surf_resize(g_rt, w, h);
    surf_resize(g_rt->z, w, h);
    if (g_dev) {
        g_dev->vp.dwWidth = w;
        g_dev->vp.dwHeight = h;
    }
    rgl_target((int)w, (int)h);
}

static HRESULT create_dd(const GUID* iid, uint32_t* out) {
    init_once();
    dd_t* d = dd_new();
    if (!g_last_dd) {
        g_last_dd = d;
        d->ref++;                           /* Haupt-Objekt bleibt bestehen (GetDDInterface) */
    }
    HRESULT hr = dd_qi(d, iid, out);
    dd_release(d);
    return hr;
}

/* CoCreateInstance(CLSID_DirectDraw): iid = Gastadresse der IID */
HRESULT tm_dx7_create(uint32_t iid, uint32_t* out) {
    return create_dd(GP(const GUID*, iid), out);
}

/* Exporte der "ddraw.dll" (shims.c GetProcAddress) */
static void x_DirectDrawCreate(void) {               /* (GUID*, LPDIRECTDRAW* out, outer) */
    uint32_t o = 0;
    HRESULT hr = create_dd(&IID_IDirectDraw, &o);
    PUT(1, o);
    HC_RET(hr, 3);
}
static void x_DirectDrawCreateEx(void) {             /* (GUID*, LPVOID* out, REFIID, outer) */
    uint32_t o = 0;
    HRESULT hr = create_dd(GP(const GUID*, A(2)), &o);
    PUT(1, o);
    HC_RET(hr, 4);
}
static void x_DirectDrawEnumerateExA(void) {         /* (callback, ctx, flags); callback(GUID*, desc, name, ctx, HMONITOR) */
    uint32_t args[5] = { 0, hc_str("TechnoMage OpenGL"), hc_str("display"), A(1), 0 };
    hc_call_guest(A(0), 5, args);
    HC_RET(DD_OK, 3);
}
static void x_DirectDrawEnumerateA(void) {           /* (callback, ctx); callback(GUID*, desc, name, ctx) */
    uint32_t args[4] = { 0, hc_str("TechnoMage OpenGL"), hc_str("display"), A(1) };
    hc_call_guest(A(0), 4, args);
    HC_RET(DD_OK, 2);
}

uint32_t tm_dx7_export(const char* name) {
    init_once();
    if (!strcmp(name, "DirectDrawCreate")) return hc_shim_va(x_DirectDrawCreate);
    if (!strcmp(name, "DirectDrawCreateEx")) return hc_shim_va(x_DirectDrawCreateEx);
    if (!strcmp(name, "DirectDrawEnumerateExA")) return hc_shim_va(x_DirectDrawEnumerateExA);
    if (!strcmp(name, "DirectDrawEnumerateA")) return hc_shim_va(x_DirectDrawEnumerateA);
    LOG("GetProcAddress(ddraw, \"%s\") nicht nachgebaut\n", name);
    return 0;
}

/* GDI-Gamma (shims.c): wirkt nur auf das Spielbild, nicht auf den Monitor. */
static int gamma_log(void) {
    static int on = -1;
    if (on < 0) on = getenv("TM_GAMMA_LOG") != NULL;
    return on;
}

int tm_dx7_set_gamma(const WORD* ramp) {
    if (gamma_log()) LOG("SetDeviceGammaRamp R %u %u %u\n", ramp[0], ramp[128], ramp[255]);
    for (int i = 0; i < 768; i++) g_gamma[i] = (uint8_t)(ramp[i] >> 8);
    int ident = 1;
    for (int c = 0; c < 3 && ident; c++)
        for (int i = 0; i < 256; i++)
            if (g_gamma[c * 256 + i] != i) { ident = 0; break; }
    g_gamma_set = !ident;
    return 1;
}

int tm_dx7_get_gamma(WORD* ramp) {
    for (int c = 0; c < 3; c++)
        for (int i = 0; i < 256; i++)
            ramp[c * 256 + i] = (WORD)((g_gamma_set ? g_gamma[c * 256 + i] : i) * 257);
    if (gamma_log()) LOG("GetDeviceGammaRamp R %u %u\n", ramp[128], ramp[255]);
    return 1;
}

/* ------------------------------------------------------------ Host-Schnittstelle
 * Fuer texrep.c, d3dhook.c und die Video-Umleitung in shims.c: dieselben
 * Surfaces ohne den Umweg ueber COM. */
tm_surf* tm_dx7_surf(uint32_t va) { return GP(tm_surf*, va); }
uint32_t tm_dx7_surf_va(const tm_surf* s) { return GVA(s); }

tm_surf* tm_dx7_new_surface(unsigned w, unsigned h, const DDPIXELFORMAT* pf, int texture) {
    init_once();
    GDDSURFACEDESC2 d;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
    d.dwWidth = w;
    d.dwHeight = h;
    d.ddsCaps.dwCaps = texture ? DDSCAPS_TEXTURE : DDSCAPS_OFFSCREENPLAIN;
    d.ddpfPixelFormat = *pf;
    surf_t* s;
    return SUCCEEDED(create_surface(&d, &s, 0)) ? s : NULL;
}

void tm_dx7_release(tm_surf* s) { surf_release(s); }

void tm_dx7_pixel_format(const tm_surf* s, DDPIXELFORMAT* pf) { *pf = s->d.ddpfPixelFormat; }

BYTE* tm_dx7_lock(tm_surf* s, int read, LONG* pitch) {
    HRESULT hr;
    BYTE* p = lock(s, read ? DDLOCK_READONLY : DDLOCK_WRITEONLY, &hr);
    if (pitch) *pitch = s->d.lPitch;
    return p;
}

void tm_dx7_unlock(tm_surf* s) { unlock(s); }

void tm_dx7_size(const tm_surf* s, unsigned* w, unsigned* h) { *w = s->d.dwWidth; *h = s->d.dwHeight; }

HRESULT tm_dx7_blt(tm_surf* d, const RECT* dr, tm_surf* s, const RECT* sr, DWORD fl, DWORD fill) {
    return blt(d, dr, s, sr, fl, fill);
}

void tm_dx7_flip(tm_surf* prim) { (void)prim; present(); }
