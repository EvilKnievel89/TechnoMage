/*
 * Sichtweite: groesseres Kachelfenster und Figuren in der Ferne
 * (NOTES "Sichtweite").
 *
 * Das Spiel gibt der Projektion jeden Punkt als int16, gerechnet ab der
 * Kamera. Eine Kachel ist 2048 breit, nach 16 Kacheln laeuft der Wert also
 * ueber, und die Ecke liegt auf der anderen Seite der Kamera: Streifen quer
 * durch das Bild, auf dem Kopf stehende Figuren. Hier wird der Punkt so
 * zurueckgeholt, wie er gemeint war, und noch einmal projiziert:
 *  - Kacheln (FUN_004482e0): Die Lage der Kachel steht dort auch als int32,
 *    kein Teil einer Kachel ist 16 Kacheln von ihr entfernt.
 *  - Alles andere: Der erste von drei Punkten ist die Mitte und liegt im
 *    Fenster (hoechstens 16 Kacheln weit), die beiden anderen gehoeren zu ihm.
 *    Die Groesse von Figuren misst das Spiel an zwei Punkten 9698 Einheiten
 *    links und rechts davon; die laufen schon ab gut 11 Kacheln ueber.
 *
 * Dass Figuren weit aussen auf dem Kopf stehen und nur in 13 Kacheln Umkreis
 * leben, ist aus TechnoMageRecomp (github.com/GameRecomp, MIT-Lizenz,
 * Copyright (c) 2026 GameRecomp) bekannt; die Korrektur hier ist eine andere.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "view.h"
#include "display.h"
#include "guest.h"
#include "hcom.h"
#include "menu.h"
#include "shot.h"
#include "boden.h"
#include "steady.h"
#include "stadt.h"
#include "fern.h"

#define TILES     0x0055F420u      /* Kachelfenster N x N */
#define TILE      2048

/* Projektion, siehe steady.c */
#define R_MATRIX   0x014FC67Cu
#define R_TRANS    0x014FC754u
#define R_CENTER_X 0x014FC7A0u
#define R_CENTER_Y 0x014FC7A4u
#define R_SCALE    0x014FC7A8u
static const uint32_t k_place[3] = { 0x014FC660u, 0x014FC658u, 0x014FC65Cu };
static const uint32_t k_dist[3]  = { 0x014FC638u, 0x014FC640u, 0x014FC63Cu };
#define CAM_AT     0x014F6C80u     /* Ort der Kamera, 3 x int32 */
#define FARTHEST  0x10000          /* weiter weg rechnet das Spiel mit diesem Abstand */

int tm_view_tiles_max;             /* gewuenschtes Fenster in Kacheln, 0 = Original */
static uint32_t g_orig;            /* Fenster, das der Level eigentlich wollte */

/* ---- Kachelfenster ---- */

uint32_t tm_view_tiles(uint32_t half) {
    uint32_t n = half * 2;
    g_orig = n < 20 ? 20 : n > 48 ? 48 : n;
    if (tm_view_tiles_max <= 0 || (uint32_t)tm_view_tiles_max <= g_orig)
        return half;
    fprintf(stderr, "[anzeige] Sichtweite %u statt %u Kacheln\n", (unsigned)tm_view_tiles_max / 2 * 2, g_orig);
    return (uint32_t)tm_view_tiles_max / 2;
}

/* Im laufenden Level nach einer Aenderung von tm_view_tiles_max: den Setter des
 * Spiels noch einmal mit dem Wunsch des Levels rufen. */
void tm_view_apply(void) {
    if (!g_orig) return;                /* noch kein Level */
    uint32_t want = tm_view_tiles_max > (int)g_orig ? (uint32_t)tm_view_tiles_max / 2 * 2 : g_orig;
    uint32_t half = g_orig / 2;
    if (G32(TILES) != want) tm_menu_call(0x004476A0u, 1, &half);
}

int tm_view_wide(void) { return g_orig && G32(TILES) > g_orig; }

/* ---- Polygonspeicher ---- */

/* 0x598B54 zeigt auf 0x25800 Byte fuer alle Polygone eines Bildes; niemand
 * prueft das Ende. Mit 32 Kacheln waren in Welt 4 bis zu 92 % belegt, deshalb
 * hier ein eigener, groesserer Speicher. Der des Originals bleibt unbenutzt. */
static uint32_t g_pool_len = 0x25800u;

uint32_t tm_view_pool_left(void) {
    uint32_t used = G32(0x0059DE10u) - G32(0x00598B54u);
    return used < g_pool_len ? g_pool_len - used : 0;
}

uint32_t tm_view_pool(uint32_t orig) {
    uint8_t* p = hc_alloc(TM_VIEW_POOL + 16);
    if (!p) return orig;
    g_pool_len = TM_VIEW_POOL;
    return (GVA(p) + 15u) & ~15u;
}

/* ---- Ueberlauf ---- */

static int g_tile;                 /* gerade in einer Kachel von FUN_004482e0 */
static int32_t g_at[2];            /* deren Lage zur Kamera, wie das Netz gedreht */

void tm_view_tile(int32_t x, int32_t z, uint32_t turn) {
    static const int8_t k[4][4] = { { 1, 0, 0, 1 }, { 0, -1, 1, 0 }, { -1, 0, 0, -1 }, { 0, 1, -1, 0 } };
    const int8_t* t = k[turn & 3];
    g_at[0] = t[0] * x + t[1] * z;
    g_at[1] = t[2] * x + t[3] * z;
    g_tile = 1;
}

void tm_view_tile_end(void) { g_tile = 0; }

/* Figur oder ihr Schatten: Alle ihre Punkte liegen bei ihrem Ort (int32). Nur
 * noetig, wenn sie weiter als 16 Kacheln von der Kamera weg sein kann. */
static uint32_t g_object;

/* Zeigt dieses Bild Figuren und Modelle bis zum Bildrand? */
static int far_on(void) { return tm_boden_far() || tm_fern_mode() == 2; }

void tm_view_object(uint32_t object) { g_object = object && far_on() ? object : 0; }

/* Erst jetzt lesen: Teile einer Figur erben den Ort waehrend des Zeichnens */
static int32_t object_at(int k) {
    return (int32_t)(G32(g_object + 0x20 + 4 * (uint32_t)k) - G32(CAM_AT + 4 * (uint32_t)k));
}

static int32_t beside(int32_t v, int32_t to) {
    return to + (int16_t)(uint16_t)(uint32_t)(v - to);
}

unsigned tm_view_unwrap(int32_t p[][3], int n) {
    unsigned moved = 0;
    int known = g_tile || g_object != 0;
    if (!known && n < 3) return 0;
    for (int i = known ? 0 : 1; i < n; i++)
        for (int k = 0; k < 3; k += 2) {
            int32_t v = beside(p[i][k], g_tile ? g_at[k / 2] : g_object ? object_at(k) : p[0][k]);
            if (v != p[i][k]) {
                p[i][k] = v;
                moved |= 1u << i;
            }
        }
    return moved;
}

/* Ergebnis der Projektion, das nicht in int16 passt: Das Spiel schneidet es
 * ab, die Ecke springt auf eine andere Seite des Bildes und die Flaeche legt
 * sich quer darueber (NOTES "Flackernder Baumstamm"). Das trifft Ecken dicht
 * vor oder hinter der Kamera, umso eher, je hoeher die Aufloesung ist. Sie
 * bleiben hier in ihrer Richtung vom Bildmittelpunkt aus stehen. EDGE haelt
 * Produkte zweier Abstaende (Umlaufsinn einer Flaeche) unter 2^31. */
#define EDGE 16000

/* Ein einzelner Punkt wurde zurueckgeholt: FUN_0045a820 nimmt seine Tiefe auch
 * von hier und ohne Pruefung als Platz in der Tiefenliste (1024 zu 8 Einheiten). */
void tm_view_single(void) {
    uint32_t dist = G32(G32(k_dist[0])) * 4;
    G32(0x014FC72Cu) = dist < 8191 ? dist : 8191;
}

int tm_view_near(int i) {
    /* Weiter weg passt es immer: at < 2^17, also scale * at / dist < 2^15 */
    return (int64_t)(int32_t)G32(G32(k_dist[i])) <= 2 * (int64_t)(int32_t)tm_focal(G32(R_SCALE));
}

/* Wie FUN_0053bcf0, mit dessen Rundung, aber ohne dessen Groessengrenzen.
 * Rueckgabe 1: Die Stelle liegt weiter aussen, als hier eingetragen ist. */
int tm_view_project(int i, const int32_t p[3]) {
    uint32_t m = G32(R_MATRIX);
    int64_t at[3];
    for (uint32_t r = 0; r < 3; r++) {
        int64_t s = 0;
        for (uint32_t k = 0; k < 3; k++) s += (int64_t)(int16_t)G16(m + 2 * (3 * r + k)) * p[k];
        at[r] = (s >> 12) + (int32_t)G32(R_TRANS + 4 * r);
    }
    int64_t dist = at[2] < 1 ? 1 : at[2] > FARTHEST ? FARTHEST : at[2];
    int64_t scale = 2 * (int64_t)(int32_t)tm_focal(G32(R_SCALE));
    int64_t mid[2] = { (int32_t)tm_center_x(G32(R_CENTER_X)), (int32_t)tm_center_y(G32(R_CENTER_Y)) };
    int64_t d[2] = { scale * at[0] / dist, scale * at[1] / dist };
    int64_t ax = d[0] < 0 ? -d[0] : d[0], ay = d[1] < 0 ? -d[1] : d[1], most = ax > ay ? ax : ay;
    uint32_t to = G32(k_place[i]);
    for (uint32_t k = 0; k < 2; k++)
        G16(to + 2 * k) = (uint16_t)(int16_t)((most > EDGE ? d[k] * EDGE / most : d[k]) + mid[k]);
    G32(G32(k_dist[i])) = (uint32_t)(dist >> 2);
    return most > EDGE;
}

/* ---- Lichter ---- */

/* FUN_0044b520 sammelt die Lichtquellen im Fenster in Puffer auf dem Stack von
 * FUN_004482e0, die fuer 16 reichen (Zeigertabelle 0x978E20 fuer 32), ohne
 * Grenzpruefung. Deshalb das groesste Fenster, in dem es nicht mehr sind,
 * mindestens das des Originals. Es liegt mittig im gezeichneten: Ursprung
 * (Argumente 1/2) verschieben, 0x55F420 fuer die Dauer des Aufrufs aendern. */
#define LIGHTS      0x0097B340u
#define LIGHT_COUNT 0x00978E04u
#define LIGHT_MODE  0x0097D150u

static int lights_fit(int32_t x, int32_t z, int32_t size) {
    int all = 0, near_ = 0;
    for (uint32_t i = 0; i < G32(LIGHT_COUNT) && i < 64; i++) {
        uint32_t l = G32(LIGHTS + 4 * i);
        if (!l) continue;
        int32_t r = (int16_t)G16(l + 0x12), lx = (int32_t)G32(l), lz = (int32_t)G32(l + 8);
        if (lx + r < x || x + size < lx - r || lz + r < z || z + size < lz - r) continue;
        all++;
        if (!(G8(l + 0x28) & 0x80)) near_++;
    }
    return all <= 32 && near_ <= 16;
}

static struct { int32_t x, z, size; int ok; } g_lights;    /* Fenster der letzten Sammlung */

int tm_view_light_window(int32_t* x, int32_t* z, int32_t* size) {
    *x = g_lights.x; *z = g_lights.z; *size = g_lights.size;
    return g_lights.ok;
}

void tm_view_lights(int on, uint32_t esp) {
    static uint32_t saved;
    if (!on) {
        g_lights.size = (int32_t)G32(TILES) * TILE;
        if (saved) G32(TILES) = saved;
        saved = 0;
        return;
    }
    uint32_t n = G32(TILES);
    int32_t x = (int32_t)G32(esp), z = (int32_t)G32(esp + 4);
    g_lights.x = x;
    g_lights.z = z;
    g_lights.ok = 1;
    if (!g_orig || n <= g_orig || !G32(LIGHT_MODE))
        return;
    uint32_t w = n;
    while (w > g_orig) {
        int32_t d = (int32_t)(n - w) * (TILE / 2);
        if (lights_fit(x + d, z + d, (int32_t)w * TILE)) break;
        w -= 2;
    }
    if (w < g_orig) w = g_orig;
    if (w == n) return;
    G32(esp) = (uint32_t)(g_lights.x = x + (int32_t)(n - w) * (TILE / 2));
    G32(esp + 4) = (uint32_t)(g_lights.z = z + (int32_t)(n - w) * (TILE / 2));
    G32(TILES) = w;
    saved = n;
}

/* ---- Figuren ---- */

/* Der neue Boden zeigt im Menueflug die ganze Karte (boden.c). Dort sollen auch
 * alle Figuren stehen: Fuer die Dauer der Figurenschleife gilt die Karte als
 * Fenster und der Umkreis als unbegrenzt, auch fuer die Rueckrufe der Figuren
 * (+0x58, +0x5C). Alles ausserhalb der Schleife sieht das Fenster des Originals. */
#define WINDOW     4
static const uint32_t k_window[WINDOW] = { 0x0097D174u, 0x0097BD60u, 0x0097D0A0u, 0x0097BE80u };   /* x, z von; x, z bis */
static int g_all;

/* Testhilfe TM_FIGUREN=1: einmal je Sekunde, was die Figurenschleife zeichnet */
static void count_figures(void) {
    static int want = -1;
    static unsigned last;
    unsigned now = tm_test_ms() / 1000, all = G32(0x008169C0u), awake = 0, shown = 0, far_off = 0, deep = 0;
    float m[9], t[3];
    int w = (int)G32(0x014F6CE8u), h = (int)G32(0x014F6CECu);
    if (want < 0) want = getenv("TM_FIGUREN") != NULL;
    if (!want || now == last) return;
    last = now;
    tm_steady_view(m, t);
    for (unsigned i = 0; i < all && i < 384; i++) {
        uint32_t e = G32(G32(0x00810C80u) + 4 * i), flags = G32(e + 0xE0);
        awake += flags >> 10 & 1;
        if (!(flags & 0x800)) {
            /* im Bild, aber hinter dem letzten Tiefenfach des Spiels? */
            float o[3];
            for (int r = 0; r < 3; r++) {
                o[r] = t[r];
                for (uint32_t k = 0; k < 3; k++) o[r] += m[3 * r + k] * (float)(int32_t)(G32(e + 0x20 + 4 * k) - G32(CAM_AT + 4 * k));
            }
            float s = 2.0f * (float)(int32_t)tm_focal(G32(R_SCALE)) / o[2];
            deep += (flags & 0x400) && o[2] > 8192 && fabsf(o[0] * s) < (float)w / 2 && fabsf(o[1] * s) < (float)h / 2;
            continue;
        }
        shown++;
        far_off += abs((int32_t)(G32(e + 0x20) - G32(CAM_AT))) > 13 * TILE || abs((int32_t)(G32(e + 0x28) - G32(CAM_AT + 8))) > 13 * TILE;
    }
    fprintf(stderr, "[figuren] %u s: %u gesamt, %u im Fenster, %u im Bild, davon %u weiter als 13 Kacheln; %u Modelle; %u im Bild, aber zu weit weg\n",
            now, all, awake, shown, far_off, G32(0x0080DFA0u), deep);
}
static uint32_t g_window_was[WINDOW];

void tm_view_all(int on) {
    if (on ? !tm_boden_far() : !g_all) return;
    for (int i = 0; i < WINDOW; i++) {
        if (on) g_window_was[i] = G32(k_window[i]);
        G32(k_window[i]) = !on ? g_window_was[i] : i < 2 ? 0 : G32(i == 2 ? 0x0055F418u : 0x0055F41Cu) * TILE;
    }
    g_all = on;
    if (!on) count_figures();
}

/* Beginn der Ausblendung am Fensterrand (0x97E18C). FUN_00511d20 rechnet sie
 * fuer alles: Figuren und Schatten sollen fern zu sehen sein, Teilchen, Sterne
 * und Aufdrucke muessen dort weiter verschwinden, denn ihre Punkte laufen nach
 * 16 Kacheln ueber. Modelle rechnen mit int32 (0x511ECF). */
uint32_t tm_view_fade(uint32_t from) { return g_object ? 1024 * TILE : from; }
uint32_t tm_view_fade_model(uint32_t from) { return far_on() ? 1024 * TILE : from; }

/* Funken (FUN_0051bd80) kennen weder Fenster noch Ausblendung: zu weit weg = 1,
 * das Spiel entfernt sie dann wie die ausserhalb der Karte. */
int tm_view_spark(uint32_t spark) {
    if (!tm_boden_far()) return 0;
    for (uint32_t k = 0; k < 12; k += 8)
        if (abs((int32_t)(G32(spark + k) - G32(CAM_AT + k))) > 15 * TILE) return 1;
    return 0;
}

/* Figuren weiter weg als +0xD8 (meist 13 Kacheln, 0 = immer da) ueberspringt
 * FUN_00457e10 ganz: Sie bewegen sich nicht und werden nicht gezeichnet. Im
 * Spiel bleibt es dabei (Gegner wachen wie im Original auf, Entscheidung des
 * Nutzers); die fernen zeichnet fern.c. Im Menueflug waechst der Umkreis, nur
 * fuer diesen Vergleich: mit neuem Boden unbegrenzt, sonst mit dem Fenster. */
uint32_t tm_view_reach(uint32_t reach) {
    if ((int32_t)reach > 0 && g_all) return 0x7FFFFFFFu;
    if (!tm_stadt_on()) return reach;
    uint32_t n = G32(TILES);
    if (!g_orig || n <= g_orig || (int32_t)reach <= 0 || reach > 32 * TILE) return reach;
    return reach * n / g_orig;
}
