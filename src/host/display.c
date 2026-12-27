/*
 * Anzeige: Fenster/Vollbild und Aufloesung aus TechnoMage.ini (Phase 5, Weg B).
 * Ohne Angabe: Vollbild in Desktop-Aufloesung (Fenster ohne Groesse: 640x480).
 * Adressen und Herleitung: NOTES.md, Phase 5.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "display.h"
#include "view.h"
#include "dx7.h"
#include "grafik.h"
#include "guest.h"
#include "port.h"
#include "plat.h"
#include "settings.h"

#define GAME_WIDTH    0x0055B7BCu   /* Datenvorgabe 640 */
#define GAME_HEIGHT   0x0055B7C0u   /* Datenvorgabe 480 */
#define GAME_WINDOWED 0x0059CAF0u   /* TECHMAGE.CFG WINDOWED=1 setzt 1 */

static unsigned g_height;           /* 0 = Originalaufloesung, Brennweite unveraendert */
static int g_out_w = 640, g_out_h = 480;    /* gewaehlte Aufloesung; das Spiel rechnet bei Retro mit 640x480 */
int tm_view_arg = -1;               /* --sichtweite N, -1 = aus TechnoMage.ini */
static int g_logical;               /* tm_logical_proj */
static int g_hud_edge = 1;          /* [Anzeige] HUD: 1 = Rand, 0 = Mitte (4:3) */
static float g_center_dx;           /* tm_logical_proj(2): Bildmitte nach rechts */

uint32_t tm_focal(uint32_t f) {
    return g_height && !g_logical ? (uint32_t)(((uint64_t)f * g_height + 240) / 480) : f;
}

uint32_t tm_ref_width(uint32_t w) {
    return g_height ? 640u : w;
}

uint32_t tm_ref_height(uint32_t h) {
    return g_height ? 480u : h;
}

/* 2D-Abbildung (d3dhook.c): x' = ox + x*s, y' = y*s mit s = H/480,
 * ox = (B - 640*s)/2. Hier die Umkehrung fuer Mauspositionen im Client. */
static int g_vx, g_vy, g_vw, g_vh, g_vW, g_vH;

void tm_display_view(int x, int y, int w, int h, int W, int H) {
    g_vx = x; g_vy = y; g_vw = w; g_vh = h; g_vW = W; g_vH = H;
}

uint32_t tm_mouse_lparam(uint32_t lp) {
    /* Eigener Renderer: Bild skaliert/mittig im Fenster -> Bildpixel */
    if (g_vw > 0 && g_vh > 0 && (g_vx || g_vy || g_vw != g_vW || g_vh != g_vH)) {
        int x = ((int)(int16_t)(lp & 0xFFFF) - g_vx) * g_vW / g_vw;
        int y = ((int)(int16_t)(lp >> 16) - g_vy) * g_vH / g_vh;
        lp = ((uint32_t)(uint16_t)y << 16) | (uint16_t)x;
    }
    if (!g_height) return lp;
    float s = (float)G32(GAME_HEIGHT) / 480.0f;
    float ox = ((float)G32(GAME_WIDTH) - 640.0f * s) * 0.5f;
    int x = (int)floorf(((float)(int16_t)(lp & 0xFFFF) - ox) / s);
    int y = (int)((float)(int16_t)(lp >> 16) / s);
    return ((uint32_t)(uint16_t)y << 16) | (uint16_t)x;
}

/* Breite eines Randes neben dem 4:3-Bereich im 640x480-Raum, aufgerundet;
 * 0 bei 4:3, schmaleren Bildern und ohne eigene Aufloesung. */
static int side_margin(void) {
    if (!g_height) return 0;
    float dx = ((float)G32(GAME_WIDTH) * 480.0f / (float)G32(GAME_HEIGHT) - 640.0f) * 0.5f;
    return dx > 0.0f ? (int)ceilf(dx) : 0;
}

uint32_t tm_mouse_left(uint32_t x) {
    int v = (int16_t)(x & 0xFFFF), left = -side_margin();
    return (uint32_t)(v < left ? left : v);
}

uint32_t tm_mouse_width(uint32_t w) {
    return w + (uint32_t)side_margin();
}

/* 2D-Abbildung, Kehrwert: Bildpixel -> 640x480-Raum. */
static float to_log_x(float x) {
    float s = (float)G32(GAME_HEIGHT) / 480.0f;
    return (x - ((float)G32(GAME_WIDTH) - 640.0f * s) * 0.5f) / s;
}

static float to_log_y(float y) {
    return y * 480.0f / (float)G32(GAME_HEIGHT);
}

uint32_t tm_log_x(uint32_t x) {
    return g_height ? (uint32_t)(int)to_log_x((float)(int16_t)x) : x;
}

uint32_t tm_log_y(uint32_t y) {
    return g_height ? (uint32_t)(int)to_log_y((float)(int16_t)y) : y;
}

/* Logischer Projektionsmodus (Mauszeiger, FUN_00517a00): Brennweite wie bei
 * 640x480 und Bildmitte im 640x480-Raum, damit das Ergebnis in der 2D-Ebene
 * liegt und vom Host wie diese skaliert wird. */
void tm_logical_proj(int on) {
    g_logical = on && g_height;
    g_center_dx = on == 2 && g_logical ? (float)tm_hud_dx() : 0.0f;
}

int tm_logical_active(void) {
    return g_logical;
}

uint32_t tm_center_x(uint32_t c) {
    return g_logical ? (uint32_t)(int)(to_log_x((float)(int32_t)c) + g_center_dx) : c;
}

/* ---- HUD an den Bildraendern (NOTES "HUD an den Raendern") ----
 * 2D liegt im 640x480-Raum, mittig in 4:3 (x' = ox + x*s). Ein logisches x
 * um -dx bzw. +dx verschoben landet um ox weiter links bzw. rechts, also mit
 * gleichem Abstand am echten Bildrand. dx = (480*B/H - 640)/2, 0 bei 4:3 und
 * schmaleren Bildern. */
int tm_hud_dx(void) {
    if (!g_height || !g_hud_edge) return 0;
    float dx = ((float)G32(GAME_WIDTH) * 480.0f / (float)G32(GAME_HEIGHT) - 640.0f) * 0.5f;
    return dx > 0.0f ? (int)dx : 0;
}

/* Trankroehren: sub_0041B530 legt ihre x-Positionen beim Levelstart an
 * (0x14DF9E0/E4/E8/EC/F0, Roehren, Fuellstaende, Blasen). FUN_0041baa0 liest
 * sie beim Zeichnen; dort (Lift-Patches) kommt der Versatz nach links dazu.
 * Ebenso an 0x41C389 die zwei Zahlen darueber beim Stufenaufstieg. */
uint32_t tm_hud_left(uint32_t x) {
    return (uint32_t)((int32_t)x - tm_hud_dx());
}

/* Lebensbalken des Bosses am rechten Rand (FUN_0042ddb0 bei 0x42F9F6). */
uint32_t tm_hud_right(uint32_t x) {
    return (uint32_t)((int32_t)x + tm_hud_dx());
}

/* Teile des Rucksacks, die von ausserhalb des 4:3-Bilds hereingleiten, von
 * `from` nach `to` (640x480-Raum): am Anfang um den vollen Versatz weiter
 * draussen, in der Endlage unveraendert. from < to: von links. */
uint32_t tm_hud_slide(uint32_t x, int from, int to) {
    int dx = tm_hud_dx();
    if (!dx) return x;
    float f = (float)((int32_t)x - to) / (float)(from - to);
    if (f <= 0.0f) return x;
    if (f > 1.0f) f = 1.0f;
    int d = (int)((float)dx * f + 0.5f);
    return (uint32_t)((int32_t)x + (from < to ? -d : d));
}

/* Waffenfeld und die drei Felder darunter (FUN_00433510, x nach +0x68 der
 * Feldobjekte, Lift-Patches an den vier Speicherstellen): Im Spiel stehen sie
 * bei 75/1000 der Breite (48), im Rucksack gleiten sie nach 372/1000 (238)
 * neben die Werteleisten. Der Versatz folgt dieser Bewegung: voll im Spiel
 * (und links davon, beim Ausblenden), keiner im Rucksack. Das Spiel liest x
 * von dort auch fuer Mausklicks auf die Felder. */
uint32_t tm_hud_slot_x(uint32_t x) {
    int dx = tm_hud_dx();
    if (!dx) return x;
    float f = (238.0f - (float)(int16_t)x) / (238.0f - 48.0f);
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    return (uint32_t)(int32_t)((float)(int16_t)x - (float)dx * f + ((float)(int16_t)x >= 0.0f ? 0.5f : -0.5f));
}

/* Aufnahme-Symbol oben links (FUN_0041e3d0 bei 0x41C6B6, fliegt aus der Ecke
 * herein): x ist das 2. Argument auf dem Gaststack. Der Text daneben nimmt
 * seine Lage vom gezeichneten Symbol und wandert mit. */
void tm_hud_arg_x(uint32_t addr) {
    G32(addr) = (uint32_t)((int32_t)G32(addr) - tm_hud_dx());
}

/* Zeilenende der Textausgabe (FUN_0041ac70 bei 0x41B2B6): `max` ist das
 * bisher groesste, anfangs 0. Endet die erste Zeile links davon im sichtbaren
 * Rand, gilt ihr echtes Ende. */
uint32_t tm_text_end(uint32_t end, uint32_t max) {
    return !max && (int32_t)end < 0 && tm_hud_dx() ? 0x80000000u : max;
}

uint32_t tm_center_y(uint32_t c) {
    return g_logical ? (uint32_t)(int)to_log_y((float)(int32_t)c) : c;
}

uint32_t tm_iris_gap(uint32_t g) {
    int32_t v = (int32_t)g;
    if (v > 0) return g;
    if (!g_height) return 0;
    float s = (float)G32(GAME_HEIGHT) / 480.0f;
    float ox = ((float)G32(GAME_WIDTH) - 640.0f * s) * 0.5f;
    int left = (int)floorf(-ox / s);       /* echter linker Bildrand im 640x480-Raum */
    return v > left ? g : 0;
}

int tm_display_scaled(void) {
    return g_height != 0;
}

int tm_display_windowed(void) {
    return G32(GAME_WINDOWED) != 0;
}

void tm_display_size(int* w, int* h) {
    *w = (int)G32(GAME_WIDTH);
    *h = (int)G32(GAME_HEIGHT);
}

void tm_display_output(int* w, int* h) {
    *w = g_out_w;
    *h = g_out_h;
}

/* Bildgroesse des Spiels, Sichtweite und HUD passend zu gewaehlter Aufloesung
 * und Grafik (Retro/Modern). */
static void layout(void) {
    char ini[MAX_PATH], v[16];
    int retro = tm_grafik_retro(), w = retro ? 640 : g_out_w, h = retro ? 480 : g_out_h;
    _snprintf(ini, sizeof ini - 1, "%s", tm_settings_path());
    ini[sizeof ini - 1] = 0;
    G32(GAME_WIDTH) = (uint32_t)w;
    G32(GAME_HEIGHT) = (uint32_t)h;
    g_height = w == 640 && h == 480 ? 0u : (unsigned)h;
    GetPrivateProfileStringA("Anzeige", "HUD", "Rand", v, sizeof v, ini);
    g_hud_edge = _stricmp(v, "Mitte") != 0;
    if (g_hud_edge && _stricmp(v, "Rand"))
        fprintf(stderr, "[anzeige] HUD=%s unbekannt (Rand|Mitte), nehme Rand\n", v);
    /* leerer Eintrag = nicht angegeben (GetPrivateProfileInt gaebe 0 = Original) */
    GetPrivateProfileStringA("Anzeige", "Sichtweite", "", v, sizeof v, ini);
    int tiles = tm_view_arg >= 0 ? tm_view_arg : retro ? 0 : v[0] ? atoi(v) : -1;
    /* Sichtweite ohne Angabe: breiter als 4:3 (16:9, 21:9 ...) zeigt das Bild
     * seitlich mehr als das Bodenfenster des Originals, dann das Maximum. */
    if (tiles < 0) tiles = w * 3 > h * 4 ? TM_VIEW_MAX : 0;
    if (tiles > TM_VIEW_MAX && !getenv("TM_SICHT_TEST")) tiles = TM_VIEW_MAX;
    tm_view_tiles_max = tiles;
    fprintf(stderr, "[anzeige] %s %dx%d, Bild %dx%d, HUD %s (Versatz %d)\n", G32(GAME_WINDOWED) ? "Fenster" : "Vollbild",
            g_out_w, g_out_h, w, h, g_hud_edge ? "Rand" : "Mitte", tm_hud_dx());
}

/* Stellen, an denen das Spiel sich die Bildgroesse beim Start (FUN_004262f0,
 * FUN_00427a10) und beim Levelstart (FUN_0041b530) gemerkt hat. Gefunden mit
 * einer Suche im Speicher bei zwei Aufloesungen, siehe NOTES. */
static void tell_game(uint32_t w, uint32_t h) {
    static const uint32_t pairs[] = { 0x14DB568u, 0x14DB570u, 0x14DB580u, 0x14DB588u,       /* Bildbereich, je Breite, Hoehe */
                                      0x0F5B308u, 0x0F5B310u, 0x0F5B320u, 0x0F5B328u,       /* dessen Kopien */
                                      0x0805500u };                                         /* D3DVIEWPORT7 */
    for (size_t i = 0; i < sizeof pairs / sizeof pairs[0]; i++) {
        G32(pairs[i]) = w;
        G32(pairs[i] + 4) = h;
    }
    G32(0x008053E4u) = w;                       /* DDSURFACEDESC2 des Spiels */
    G32(0x008053E0u) = h;
    G32(0x014FC7A0u) = w / 2;                   /* Bildmitte */
    G32(0x014FC7A4u) = h / 2;
    G32(0x00806140u) = w - 1;                   /* Zuschnitt 2D, wie FUN_00537c50(0, 0, w, h) */
    G32(0x00806144u) = 0;
    G32(0x00806148u) = h - 1;
    G32(0x0080614Cu) = 0;
    if (G32(0x014F6CE8u)) {                     /* Zuschnitt 3D, wie FUN_0040c0a0(0, 0, w, h); 0 = noch kein Level */
        G32(0x014F6CE8u) = w;
        G32(0x014F6CECu) = h;
    }
}

void tm_display_change(int window, int w, int h, int move) {
    uint32_t ow = G32(GAME_WIDTH), oh = G32(GAME_HEIGHT);
    G32(GAME_WINDOWED) = window != 0;
    g_out_w = w;
    g_out_h = h;
    layout();
    if (move) tm_dx7_window(!window, w, h);
    if (G32(GAME_WIDTH) != ow || G32(GAME_HEIGHT) != oh) {
        tell_game(G32(GAME_WIDTH), G32(GAME_HEIGHT));
        tm_dx7_resize(G32(GAME_WIDTH), G32(GAME_HEIGHT));
    }
    tm_view_apply();
}

void tm_display_init(const char* game_dir, unsigned res_w, unsigned res_h, int window) {
    char ini[MAX_PATH], modus[32];
    _snprintf(ini, sizeof ini - 1, "%s", tm_settings_path());
    ini[sizeof ini - 1] = 0;
    int have_ini = GetFileAttributesA(ini) != INVALID_FILE_ATTRIBUTES;
    unsigned w = 0, h = 0;
    int mode = -1;                       /* 1 = Fenster, 0 = Vollbild, -1 = nicht angegeben */
    if (have_ini) {
        GetPrivateProfileStringA("Anzeige", "Modus", "", modus, sizeof modus, ini);
        if (!_stricmp(modus, "Fenster"))
            mode = 1;
        else if (!_stricmp(modus, "Vollbild"))
            mode = 0;
        else if (modus[0])
            fprintf(stderr, "[anzeige] Modus=%s unbekannt (Fenster|Vollbild)\n", modus);
        w = GetPrivateProfileIntA("Anzeige", "Breite", 0, ini);
        h = GetPrivateProfileIntA("Anzeige", "Hoehe", 0, ini);
    }
    if (window >= 0)
        mode = window;
    if (res_w && res_h) {
        w = res_w;
        h = res_h;
    }
    /* Nichts angegeben: Vollbild in Desktop-Aufloesung (echte Pixel). */
    if (mode < 0)
        mode = 0;
    if (!(w && h) && mode == 0) {
        unsigned dw, dh;
        if (tm_plat_desktop(&dw, &dh, NULL)) {
            w = dw;
            h = dh;
        }
    }
    G32(GAME_WINDOWED) = (uint32_t)mode;
    if (w && h) {
        g_out_w = (int)w;
        g_out_h = (int)h;
    }
    layout();
}
