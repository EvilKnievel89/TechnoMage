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
#include "view.h"
#include "display.h"
#include "guest.h"
#include "hcom.h"
#include "menu.h"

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

/* ---- Polygonspeicher ---- */

/* 0x598B54 zeigt auf 0x25800 Byte fuer alle Polygone eines Bildes; niemand
 * prueft das Ende. Mit 32 Kacheln waren in Welt 4 bis zu 92 % belegt, deshalb
 * hier ein eigener, groesserer Speicher. Der des Originals bleibt unbenutzt. */
uint32_t tm_view_pool(uint32_t orig) {
    uint8_t* p = hc_alloc(TM_VIEW_POOL + 16);
    if (!p) return orig;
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

static int32_t beside(int32_t v, int32_t to) {
    return to + (int16_t)(uint16_t)(uint32_t)(v - to);
}

unsigned tm_view_unwrap(int32_t p[][3], int n) {
    unsigned moved = 0;
    if (!g_tile && n < 3) return 0;
    for (int i = g_tile ? 0 : 1; i < n; i++)
        for (int k = 0; k < 3; k += 2) {
            int32_t v = beside(p[i][k], g_tile ? g_at[k / 2] : p[0][k]);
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

void tm_view_lights(int on, uint32_t esp) {
    static uint32_t saved;
    if (!on) {
        if (saved) G32(TILES) = saved;
        saved = 0;
        return;
    }
    uint32_t n = G32(TILES);
    if (!g_orig || n <= g_orig || !G32(LIGHT_MODE))
        return;
    int32_t x = (int32_t)G32(esp), z = (int32_t)G32(esp + 4);
    uint32_t w = n;
    while (w > g_orig) {
        int32_t d = (int32_t)(n - w) * (TILE / 2);
        if (lights_fit(x + d, z + d, (int32_t)w * TILE)) break;
        w -= 2;
    }
    if (w < g_orig) w = g_orig;
    if (w == n) return;
    G32(esp) = (uint32_t)(x + (int32_t)(n - w) * (TILE / 2));
    G32(esp + 4) = (uint32_t)(z + (int32_t)(n - w) * (TILE / 2));
    G32(TILES) = w;
    saved = n;
}

/* ---- Figuren ---- */

/* Figuren weiter weg als +0xD8 (meist 13 Kacheln, 0 = immer da) ueberspringt
 * FUN_00457e10 ganz: Sie bewegen sich nicht und werden nicht gezeichnet. Der
 * Umkreis waechst hier mit dem Fenster, nur fuer diesen Vergleich. Der Wert
 * der Figur bleibt, denn neue Figuren erben ihn (0x45CDB7), und er steht im
 * Spielstand. */
uint32_t tm_view_reach(uint32_t reach) {
    uint32_t n = G32(TILES);
    if (!g_orig || n <= g_orig || (int32_t)reach <= 0 || reach > 32 * TILE) return reach;
    return reach * n / g_orig;
}
