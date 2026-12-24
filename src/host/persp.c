/*
 * Perspektivisch korrekte Texturen ("Jiggeln", NOTES "Wackelnde Geometrie").
 *
 * Das Spiel sammelt seine Polygone als PS1-Grafikbefehle in einer nach Tiefe
 * sortierten Liste. FUN_00530e60 ruft je Eintrag eine Umwandlungsfunktion aus
 * der Tabelle 0x5816E8 (bzw. 0x581750) auf, die die Eckpunkte im Format
 * XYZRHW|DIFFUSE|TEX1 (28 Byte) an den Schreibzeiger 0x804FA4 im Puffer
 * 0x8055A0 haengt. rhw steht dort fest auf 1,0 (einmal gesetzt bei 0x530DB8):
 * Texturen werden affin gezogen und verzerren bei Bewegung.
 *
 * Die Eintraege der texturierten Typen fuehren je Eckpunkt die Kameratiefe
 * als int16 mit (die Umwandlung benutzt sie nur mit Flag +7 & 4 fuer z).
 * Lift-Patch um den Aufruf der Umwandlung (0x531D0E, 0x531CC3):
 * tm_persp_begin(eintrag) / tm_persp_end() ordnet jedem geschriebenen
 * Eckpunkt ueber seine Bildposition die Tiefe zu und setzt rhw = 1/Tiefe.
 * Nach dem Zeichnen setzt tm_persp_drawn rhw wieder auf 1,0, damit andere
 * Schreiber des Puffers den Originalwert sehen.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "persp.h"
#include "steady.h"
#include "guest.h"

#define VB_BASE  0x008055A0u       /* Eckpunktpuffer des Spiels */
#define VB_WRITE 0x00804FA4u       /* Schreibzeiger */
#define VSTRIDE  28u

int tm_persp_on = 1;
int tm_persp_arg = -1;

/* Lage von Bildposition (x/y int16) und Tiefe (int16) je Eckpunkt, aus den
 * Umwandlungsfunktionen gelesen (NOTES "Jiggeln"). Nur die Typen mit
 * Farbverlauf: Bei FT4 (0x2C, Tiefe +0x30..+0x36) sind die Tiefen nicht
 * gefuellt (gemessen 169..32639, Kopf der Spielfigur zerrissen); FT3 (0x24,
 * +0x28..+0x2C) ist ungeprueft. */
typedef struct { uint8_t type, n, xy[4], z[4]; } layout_t;
static const layout_t k_layout[] = {
    { 0x34, 3, { 0x10, 0x1C, 0x28 },       { 0x30, 0x32, 0x34 } },         /* GT3 */
    { 0x3C, 4, { 0x10, 0x1C, 0x28, 0x34 }, { 0x3C, 0x3E, 0x40, 0x42 } },   /* GT4 */
};
#define NLAYOUT (int)(sizeof k_layout / sizeof k_layout[0])
#define ZRATIO  8                   /* groesseres Tiefenverhaeltnis im Polygon: nicht anfassen */

static uint32_t g_entry, g_v0;

/* Je Eckpunkt im Puffer: gehoert sicher zur Welt. Mit Flag +7 & 4 rechnet das
 * Spiel z aus dem Abstand jeder Ecke; das tut es nur fuer die Welt, 2D (auch
 * Mauszeiger, Kompass, Karte) liegt immer als Ganzes in einer Ebene
 * (NOTES "Flackernder Baumstamm"). */
#define MARKS 8192u
static uint8_t g_world[MARKS];

/* TM_PERSP_DUMP=Sekunden: ein Bild lang (TM_PERSP_DUMP_N=Bilder: so viele)
 * alle GT3/GT4-Eintraege ins Log (Bildposition, Tiefe, u/v, Ergebnis), zur
 * Untersuchung von Fehlbildern. */
uint32_t tm_dx7_frame_count(void);
static int dump_active(void) {
    static int state = -1;
    static DWORD at;
    static uint32_t frame, last, count = 1;
    if (state < 0) {
        const char* e = getenv("TM_PERSP_DUMP");
        const char* n = getenv("TM_PERSP_DUMP_N");
        if (n && atoi(n) > 0) count = (uint32_t)atoi(n);
        state = e ? 0 : 2;
        at = GetTickCount() + (e ? (DWORD)atoi(e) * 1000u : 0);
    }
    if (state == 2) return 0;
    if (state == 0) {
        if ((int)(GetTickCount() - at) < 0) return 0;
        state = 1;
        frame = last = tm_dx7_frame_count();
        fprintf(stderr, "[pdump] Bild %u\n", frame);
    }
    uint32_t now = tm_dx7_frame_count();
    if (now - frame >= count) { state = 2; return 0; }
    if (now != last) { last = now; fprintf(stderr, "[pdump] Bild %u\n", now); }
    return 1;
}

/* TM_PERSP_LOG=1: Statistik je Typ alle 10 s */
static int g_log = -1;
static struct { unsigned calls, flag4, ok, bad, unmatched; int zmin, zmax; } g_stat[NLAYOUT];
static DWORD g_last;

static void stats(void) {
    DWORD now = GetTickCount();
    if (now - g_last < 10000) return;
    g_last = now;
    for (int i = 0; i < NLAYOUT; i++) {
        if (!g_stat[i].calls) continue;
        fprintf(stderr, "[persp] Typ %02X: %u Eintraege (Flag4 %u), gesetzt %u, Tiefe ungueltig %u, ohne Zuordnung %u, Tiefe %d..%d\n",
                k_layout[i].type, g_stat[i].calls, g_stat[i].flag4, g_stat[i].ok, g_stat[i].bad, g_stat[i].unmatched,
                g_stat[i].zmin, g_stat[i].zmax);
    }
    memset(g_stat, 0, sizeof g_stat);
}

void tm_persp_begin(uint32_t entry) {
    g_entry = entry;
    g_v0 = G32(VB_WRITE);
}

static void set_rhw(uint32_t e, uint32_t v0, uint32_t v1) {
    if (g_log < 0) g_log = getenv("TM_PERSP_LOG") != NULL;
    uint8_t type = G8(e + 0xF) & 0xFC;
    int li = -1;
    for (int i = 0; i < NLAYOUT; i++)
        if (k_layout[i].type == type) li = i;
    if (li < 0) return;                            /* rhw bleibt 1,0 */
    const layout_t* L = &k_layout[li];
    int16_t ex[4], ey[4], ez[4];
    int valid = 1, plane = 0;
    for (int k = 0; k < L->n; k++) {
        ex[k] = (int16_t)G16(e + L->xy[k]);
        ey[k] = (int16_t)G16(e + L->xy[k] + 2);
        ez[k] = (int16_t)G16(e + L->z[k]);
    }
    /* w = 1/Tiefe je Ecke. Nicht jede Routine fuellt bei GT4 die vierte Tiefe
     * (z. B. 0x515BB1, Drache: +0x42 bleibt Rest aus frueheren Bildern, Flackern).
     * Ohne Flag 4 (dann benutzt auch das Spiel die Tiefen nicht) kommt w der
     * vierten Ecke deshalb aus der Ebene der ersten drei: w ist bei
     * Perspektive linear in der Bildposition, fuer ebene Vierecke also exakt. */
    float w[4], wlo = 1e30f, whi = 0.0f;
    for (int k = 0; k < L->n; k++)
        w[k] = ez[k] > 0 ? 1.0f / (float)ez[k] : 0.0f;
    if (L->n == 4 && !(G8(e + 7) & 4)) {
        float ax = (float)(ex[1] - ex[0]), ay = (float)(ey[1] - ey[0]);
        float bx = (float)(ex[2] - ex[0]), by = (float)(ey[2] - ey[0]);
        float cx = (float)(ex[3] - ex[0]), cy = (float)(ey[3] - ey[0]);
        float det = ax * by - bx * ay;
        if (det != 0.0f) {
            float s1 = (cx * by - bx * cy) / det, s2 = (ax * cy - cx * ay) / det;
            w[3] = w[0] + s1 * (w[1] - w[0]) + s2 * (w[2] - w[0]);
        } else
            w[3] = 0.0f;
        plane = 1;
    }
    for (int k = 0; k < L->n; k++) {
        if (w[k] < wlo) wlo = w[k];
        if (w[k] > whi) whi = w[k];
    }
    if (ez[0] <= 0 || ez[1] <= 0 || ez[2] <= 0 || (!plane && L->n == 4 && ez[3] <= 0)
        || wlo <= 0.0f || whi > wlo * ZRATIO) valid = 0;
    if (dump_active()) {
        fprintf(stderr, "[pdump] %08X typ %02X f7 %02X n %u gueltig %d:", e, type,
                G8(e + 7), (v1 - v0) / VSTRIDE, valid);
        for (int k = 0; k < L->n; k++)
            fprintf(stderr, " (%d,%d z%d uv%u,%u)", ex[k], ey[k], ez[k],
                    G8(e + L->xy[k] + 4), G8(e + L->xy[k] + 5));
        fprintf(stderr, " roh");
        for (int k = 0; k < (L->n == 4 ? 0x44 : 0x34); k += 4)
            fprintf(stderr, " %08X", G32(e + k));
        fprintf(stderr, "\n");
    }
    if (g_log) {
        g_stat[li].calls++;
        if (G8(e + 7) & 4) g_stat[li].flag4++;
        for (int k = 0; k < L->n; k++) {
            if (plane && k == 3) continue;
            if (!g_stat[li].zmin || ez[k] < g_stat[li].zmin) g_stat[li].zmin = ez[k];
            if (ez[k] > g_stat[li].zmax) g_stat[li].zmax = ez[k];
        }
        if (!valid) g_stat[li].bad++;
        stats();
    }
    if (!valid) return;
    /* Erst alle Eckpunkte zuordnen, dann schreiben: ganz oder gar nicht. */
    float rhw[16];
    unsigned nv = (v1 - v0) / VSTRIDE;
    if (nv > 16) return;
    for (unsigned i = 0; i < nv; i++) {
        const float* p = GP(const float*, v0 + i * VSTRIDE);
        int k = 0;
        while (k < L->n && !((float)ex[k] == p[0] && (float)ey[k] == p[1])) k++;
        if (k == L->n) {
            if (g_log) g_stat[li].unmatched++;
            return;
        }
        rhw[i] = 64.0f * w[k];
    }
    for (unsigned i = 0; i < nv; i++)
        GP(float*, v0 + i * VSTRIDE)[3] = rhw[i];
    if (g_log) g_stat[li].ok++;
}

void tm_persp_end(void) {
    uint32_t e = g_entry, v1 = G32(VB_WRITE), v0 = g_v0;
    g_entry = 0;
    if (!e) return;
    /* Die Umwandlung leert vorher ggf. Punkte/Linien und setzt den Zeiger zurueck. */
    if (v1 < v0) v0 = G32(VB_BASE);
    if (v1 <= v0 || (v1 - v0) % VSTRIDE) return;
    int world = (G8(e + 7) & 4) != 0;
    for (uint32_t i = (v0 - G32(VB_BASE)) / VSTRIDE; i < (v1 - G32(VB_BASE)) / VSTRIDE && i < MARKS; i++)
        g_world[i] = (uint8_t)world;
    if (tm_persp_on) set_rhw(e, v0, v1);
    tm_steady_entry(e, v0, v1, world);            /* danach: set_rhw sucht ganze Bildpunkte */
}

const uint8_t* tm_persp_world(const void* v, unsigned n) {
    return GVA(v) == G32(VB_BASE) && n <= MARKS ? g_world : NULL;
}

void tm_persp_drawn(const void* v, unsigned n) {
    if (GVA(v) != G32(VB_BASE)) return;
    memset(g_world, 0, n < MARKS ? n : MARKS);
    if (!tm_persp_on) return;
    for (unsigned i = 0; i < n; i++)
        ((float*)((uint8_t*)v + (size_t)i * VSTRIDE))[3] = 1.0f;
}
