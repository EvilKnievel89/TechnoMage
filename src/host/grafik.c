/*
 * Anzeige-Einstellungen im laufenden Spiel: Retro/Modern, Fenster/Vollbild,
 * Aufloesung, VSync, Bildrate (NOTES "Anzeige im laufenden Spiel umschalten").
 *
 * Umgeschaltet wird nur zwischen zwei Bildern (tm_grafik_frame, direkt nach der
 * Ausgabe): Das Spiel hat dann nichts halb gezeichnet.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "grafik.h"
#include "boden.h"
#include "display.h"
#include "dx7.h"
#include "persp.h"
#include "plat.h"
#include "port.h"
#include "rgl.h"
#include "settings.h"
#include "steady.h"
#include "texrep.h"
#include "view.h"

#define SEC "Anzeige"

static tm_grafik_set g_run;             /* full, w, h: siehe tm_grafik_get */
static tm_grafik_set g_new;
static int g_pending;

static int ini_int(const char* key, int def) {
    return (int)GetPrivateProfileIntA(SEC, key, def, tm_settings_path());
}

static void ini_put(const char* key, const char* v) {
    WritePrivateProfileStringA(SEC, key, v, tm_settings_path());
}

static void ini_put_int(const char* key, int v) {
    char b[16];
    snprintf(b, sizeof b, "%d", v);
    ini_put(key, b);
}

/* Verbesserung aus der Datei; bei Retro immer aus. Umgebungsvariable: Testhilfe. */
static int improve(const char* key, const char* env) {
    const char* e = getenv(env);
    return e ? atoi(e) != 0 : !g_run.retro && ini_int(key, 1) != 0;
}

/* Kantenglaettung: am PC eine Verbesserung wie die anderen (Vorgabe an), am Handy
 * eine Option im Menue (Vorgabe aus). Zum Testen: TM_KANTENGLAETTUNG=0|1|2 (2 auch
 * auf OpenGL ES ausserhalb von Android), TM_KANTENWEG=kopie|fxaa, TM_LAUB=0. */
static int smooth(void) {
    const char* e = getenv("TM_KANTENGLAETTUNG");
    int mobile = tm_plat_mobile(), on = e ? atoi(e) : !g_run.retro && g_run.smooth;
    return on && mobile ? 2 : on;
}

/* Die Texturfilterung ist keine Verbesserung: Das Original glaettet auch. Sie
 * folgt deshalb in beiden Faellen der Datei. */
static void load_quality(void) {
    tm_persp_on = tm_persp_arg >= 0 ? tm_persp_arg : improve("Perspektive", "TM_PERSPEKTIVE");
    tm_dx7_tile_clamp = improve("Kachelkanten", "TM_KACHELKANTEN");
    tm_dx7_tex_filter = getenv("TM_TEXTURFILTER") ? atoi(getenv("TM_TEXTURFILTER")) != 0 : ini_int("Texturfilter", 1) != 0;
    tm_dx7_depth = improve("GenaueTiefe", "TM_TIEFE");
    tm_boden_init(improve("NeuerBoden", "TM_BODEN"));
    const char* e = getenv("TM_KANTENWEG");
    rgl_smooth = smooth();
    rgl_way = !e ? 0 : !strcmp(e, "kopie") ? 1 : !strcmp(e, "fxaa") ? 2 : 0;
    e = getenv("TM_LAUB");
    rgl_cover = !e || atoi(e);
    rgl_many = improve("RuhigeTexturen", "TM_RUHIGE_TEXTUREN");
    tm_boden_rim = improve("Kartenrand", "TM_KARTENRAND");
    tm_steady_init(improve("RuhigeEcken", "TM_RUHIGE_ECKEN"));
    tm_texrep_on = !g_run.retro;
    tm_dx7_pixels = g_run.retro;
    fprintf(stderr, "[grafik] %s, Perspektive %s, Kachelkanten %s, Tiefe %s, Texturfilter %s, HD-Schrift %s\n",
            g_run.retro ? "Retro" : "Modern", tm_persp_on ? "an" : "aus", tm_dx7_tile_clamp ? "an" : "aus", tm_dx7_depth ? "genau" : "alt",
            tm_dx7_tex_filter ? "an" : "aus", tm_texrep_on ? "an" : "aus");
}

void tm_grafik_init(void) {
    char v[16];
    GetPrivateProfileStringA(SEC, "Grafik", "Modern", v, sizeof v, tm_settings_path());
    g_run.retro = !_stricmp(v, "Retro");
    if (!g_run.retro && _stricmp(v, "Modern"))
        fprintf(stderr, "[grafik] Grafik=%s unbekannt (Retro|Modern), nehme Modern\n", v);
    g_run.fps = ini_int("FPS", 60);
    if (g_run.fps < 0) g_run.fps = 0;
    g_run.vsync = ini_int("VSync", 0) != 0;
    g_run.show_fps = ini_int("FPSAnzeige", 0) != 0;
    GetPrivateProfileStringA(SEC, "AkkuAnzeige", "Pause", v, sizeof v, tm_settings_path());
    g_run.show_dev = !_stricmp(v, "Aus") ? TM_DEV_OFF : !_stricmp(v, "Immer") ? TM_DEV_ALWAYS : TM_DEV_PAUSE;
    g_run.smooth = ini_int("Kantenglaettung", !tm_plat_mobile()) != 0;
    g_run.bright = ini_int("Bildschirmhelligkeit", 0);
    if (g_run.bright < 0 || g_run.bright > 10) g_run.bright = 0;
    if (g_run.bright) tm_plat_brightness(g_run.bright);
    tm_dx7_config(g_run.fps, g_run.vsync);
    tm_plat_want_rate(g_run.fps);
    fprintf(stderr, "[grafik] FPS %d, VSync %d\n", g_run.fps, g_run.vsync);
    load_quality();
}

int tm_grafik_retro(void) { return g_run.retro; }

void tm_grafik_get(tm_grafik_set* s) {
    if (g_pending) { *s = g_new; return; }
    *s = g_run;
    s->full = !tm_display_windowed();
    tm_display_output(&s->w, &s->h);
}

void tm_grafik_save(const tm_grafik_set* s) {
    tm_grafik_set old;
    tm_grafik_get(&old);
    ini_put("Modus", s->full ? "Vollbild" : "Fenster");
    ini_put_int("Breite", s->w);
    ini_put_int("Hoehe", s->h);
    ini_put("Grafik", s->retro ? "Retro" : "Modern");
    ini_put_int("VSync", s->vsync);
    ini_put_int("FPS", s->fps);
    ini_put_int("FPSAnzeige", s->show_fps);
    ini_put_int("Bildschirmhelligkeit", s->bright);
    if (tm_plat_mobile()) ini_put_int("Kantenglaettung", s->smooth);
    ini_put("AkkuAnzeige", s->show_dev == TM_DEV_OFF ? "Aus" : s->show_dev == TM_DEV_ALWAYS ? "Immer" : "Pause");
    if (old.retro && !s->retro) {               /* zurueck zu Modern: alles an, ausser was
                                                 * jemand fuer mehr Tempo abgeschaltet hat (README) */
        ini_put("Perspektive", "1");
        ini_put("RuhigeEcken", "1");
        ini_put("Kachelkanten", "1");
        ini_put("GenaueTiefe", "1");
        ini_put("NeuerBoden", "1");
        ini_put("Kartenrand", "1");
        ini_put("Texturfilter", "1");
        ini_put("HUD", "Rand");
        ini_put("Sichtweite", "");
    }
    fprintf(stderr, "[grafik] gespeichert: %s, %dx%d, %s, VSync %d, FPS %d (Anzeige %d)\n", s->full ? "Vollbild" : "Fenster", s->w, s->h,
            s->retro ? "Retro" : "Modern", s->vsync, s->fps, s->show_fps);
    g_new = *s;
    g_pending = 1;
}

void tm_grafik_frame(void) {
    if (!g_pending) return;
    tm_grafik_set old;
    g_pending = 0;
    tm_grafik_get(&old);
    const tm_grafik_set n = g_new;
    if (n.fps != old.fps || n.vsync != old.vsync) tm_dx7_config(n.fps, n.vsync);
    if (n.fps != old.fps) tm_plat_want_rate(n.fps);
    g_run = n;
    if (n.retro != old.retro) load_quality();
    rgl_smooth = smooth();
    if (n.full != old.full || n.w != old.w || n.h != old.h || n.retro != old.retro)
        tm_display_change(!n.full, n.w, n.h, n.full != old.full || (!n.full && (n.w != old.w || n.h != old.h)));
}

static void add_rate(int* hz, int* n, int max, int v) {
    int i = 0;
    while (i < *n && hz[i] < v) i++;
    if (*n >= max || (i < *n && hz[i] == v)) return;
    memmove(hz + i + 1, hz + i, (size_t)(*n - i) * sizeof *hz);
    hz[i] = v;
    ++*n;
}

int tm_grafik_rates(int* hz, int max) {
    int all[64], n = 0, k;
    const char* t = getenv("TM_RATEN");         /* Testhilfe: "60,120,180" statt des Bildschirms */
    if (t) for (k = 0; k < 64 && *t; k++) { all[k] = atoi(t); t += strcspn(t, ","); t += *t != 0; }
    else k = tm_plat_rates(all, 64);
    max--;                                      /* Platz fuer 0 */
    add_rate(hz, &n, max, 60);
    if (g_run.fps > 0) add_rate(hz, &n, max, g_run.fps);
    for (int i = 0; i < k; i++) {
        /* 59 und 60, 143 und 144 ...: derselbe Modus einmal mit 1000/1001 */
        int twin = 0;
        for (int j = 0; j < k; j++) twin |= all[j] == all[i] + 1;
        if (!twin && all[i] >= 24 && all[i] <= TM_FPS_MAX) add_rate(hz, &n, max, all[i]);
    }
    if (g_run.fps == 0) hz[n++] = 0;
    return n;
}
