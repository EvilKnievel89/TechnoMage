/*
 * Ruhige Eckpunkte ("Jiggeln Teil 2", NOTES "Ruhige Eckpunkte").
 *
 * Das Spiel projiziert seine Punkte und schneidet das Ergebnis auf ganze
 * Bildpunkte ab (int16 in der Zeichenliste). Bei Kamerabewegung springt jede
 * Ecke deshalb fuer sich von Punkt zu Punkt. Hier wird jeder projizierte Punkt
 * zusaetzlich ungerundet gerechnet und gemerkt; beim Zeichnen bekommen die
 * Eckpunkte der Welt diese Stelle. Das Spiel selbst sieht weiter seine ganzen
 * Zahlen (Ausblenden, Treffer, Maus unveraendert).
 *
 * Damit zwischen Netzen, die sich auf einem ganzen Bildpunkt trafen, keine
 * Luecken entstehen, gelten Punkte als einer, die im Raum hoechstens WELD
 * Einheiten auseinander liegen: Das Spiel rundet die Matrix jedes Netzes ab,
 * dieselbe Ecke liegt in zwei Netzen also nicht genau gleich. Anders als die
 * Vorlage nur Punkte aus verschiedenen Netzen: Innerhalb eines Netzes ist
 * dieselbe Ecke genau gleich, und bei hoher Aufloesung sind 12 Einheiten
 * mehrere Bildpunkte (feine Teile von Modellen wuerden zusammengezogen).
 *
 * Figuren sind flache Bilder an ganzen Bildpunkten um einen projizierten
 * Punkt. Sie werden um dessen Nachkommateil verschoben, sonst zitterten sie
 * auf dem ruhigen Boden.
 *
 * Verfahren und Adressen nach TechnoMageRecomp (github.com/GameRecomp),
 * games/technomage/src/steady.rs, MIT-Lizenz; hier neu in C und an die echte
 * Aufloesung (tm_focal, tm_center_x/y) und persp.c angepasst.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "steady.h"
#include "display.h"
#include "vergleich.h"
#include "boden.h"
#include "view.h"
#include "perf.h"
#include "guest.h"

/* Register der Projektion (Nachbau der PS1-Befehle RTPS/RTPT) */
static const uint32_t k_point[3] = { 0x014FC688u, 0x014FC690u, 0x014FC68Cu };  /* Zeiger auf 3 x int16 */
static const uint32_t k_place[3] = { 0x014FC660u, 0x014FC658u, 0x014FC65Cu };  /* Zeiger auf Ergebnis x/y int16 */
#define R_MATRIX   0x014FC67Cu     /* Zeiger auf 9 x int16, 4096 = 1 */
#define R_TRANS    0x014FC754u     /* 3 x int32 */
#define R_CENTER_X 0x014FC7A0u
#define R_CENTER_Y 0x014FC7A4u
#define R_SCALE    0x014FC7A8u     /* halbe Brennweite */

#define HERO       0x0059142Cu     /* Zeiger auf die Spielfigur */
#define PRIM_NEXT  0x0059DE10u     /* Schreibzeiger des Polygon-Pools */

/* z eines Eckpunkts = Tabellenplatz / a + b bzw. Abstand / 4 / a + b */
#define Z_LAYER_A  0x005816A0u
#define Z_LAYER_B  0x0080558Cu
#define Z_DIST_A   0x005816A4u
#define Z_DIST_B   0x00805590u

#define FARTHEST   65536.0f        /* weiter weg rechnet das Spiel mit diesem Abstand */
#define WELD       12.0f           /* dieselbe Ecke: bis etwa 8 Einheiten, verschiedene ab 16 */
#define SQUARE     64.0f           /* Suchfeld, groesser als WELD */
#define POLYGON    400.0f          /* tiefer ist kein Polygon der Welt */
#define Z_2D       0.17f           /* wie d3dhook.c: davor liegt die 2D-Ebene */
#define LAST_LAYER 1023.0f         /* Hintergrundbild */
#define VSTRIDE    28u
#define MAX_POINTS (1u << 18)      /* falls lange nichts gezeichnet wird */
#define END        0xFFFFFFFFu

/* ---- Genaue Kamera ----
 * Das Spiel legt den Zoom in die Kameramatrix (int16, 4096 = 1). Bei Zoom 250
 * bleiben fuer die Drehung nur -250..250, und die Verschiebung jedes Netzes
 * ist auf ganze Einheiten der Kamera gerundet, jede davon groesser als ein
 * Bildpunkt (NOTES "Kamerafahrt", Jiggeln). Mit genauer Kamera wird jede
 * Matrix des Spiels, die aus der Kamera entsteht, daneben in Kommazahlen
 * gerechnet und beim Projizieren an ihren gerundeten Werten wiedererkannt. */
typedef struct { int16_t m[9]; int32_t t[3]; float fm[9], ft[3]; } exact_t;
#define EXACT_MAX  512u
#define WELD_EXACT 1.0f            /* gemeinsame Ecken liegen hier fast genau gleich */
#define CAM_MATS   0x014F6D00u
#define CAM_POS    0x014F6C80u
#define CAM_DIST   0x00558E34u
static int g_exact;
static exact_t g_ex[EXACT_MAX];    /* 0..3 = Kamera selbst */
static uint32_t g_nex;
static float g_rest[3];
static struct { int32_t t[3]; float ft[3]; } g_tile;

int tm_steady_on = 1;
int tm_steady_arg = -1;

typedef struct { float scale, cx, cy; } lens_t;
typedef struct { uint32_t pixel; float at[3]; uint32_t lens, mesh; } point_t;
typedef struct { float dx, dy, dist; int ok; } moved_t;
typedef struct { uint32_t from, to; int kind; moved_t by; } span_t;
typedef struct { int16_t m[9]; int32_t t[3]; uint32_t scale, cx, cy; } regs_t;

/* Punkte des laufenden Bildes */
static point_t* g_pt;
static uint32_t g_npt, g_cappt;
static lens_t* g_lens;
static uint32_t g_nlens, g_caplens;
static regs_t g_regs;
static float g_m[9], g_t[3];
static uint32_t g_mesh;                 /* Kennzahl der Register: gleich = selbes Netz */

/* Ergebnis fuer das Zeichnen: verschmolzene Punkte, nach Bildpunkt auffindbar */
static point_t* g_p;
static uint32_t *g_of, *g_next, *g_head;
static float (*g_w)[4];                 /* erst Summe und Anzahl, dann x, y, Abstand */
static uint32_t g_np, g_capp, g_nhead, g_caphead;
static int g_shift;

static span_t* g_span;
static uint32_t g_nspan, g_capspan;
static moved_t g_last, g_hero;
static struct { uint32_t from, points, object; int kind, hero; } g_open[8];
static int g_depth;

static int32_t g_in[3][3];
static int g_n;
static unsigned g_moved;                /* Punkte, die view.c zurueckgeholt hat */
static int g_drawing;
static float g_zmax, g_per, g_near;

/* TM_RUHIGE_ECKEN_LOG=1: Statistik alle 10 s */
static int g_log = -1;
static struct { unsigned exact, half, plain, frames, points, kept, welded, spans, verts, moved, chars, odd, dropped; float off; LONGLONG ticks; } g_stat;

static int grow(void** p, uint32_t* cap, uint32_t need, size_t size) {
    if (need <= *cap) return 1;
    uint32_t n = *cap ? *cap : 1024;
    while (n < need) n *= 2;
    void* q = realloc(*p, n * size);
    if (!q) return 0;
    *p = q;
    *cap = n;
    return 1;
}

static float gf(uint32_t va) { return *GP(const float*, va); }

static uint32_t pixel(int x, int y) {
    return (uint32_t)(uint16_t)x | (uint32_t)(uint16_t)y << 16;
}

static void place(const lens_t* l, const float at[3], float* x, float* y) {
    float by = l->scale / (at[2] < FARTHEST ? at[2] : FARTHEST);
    *x = at[0] * by + l->cx;
    *y = at[1] * by + l->cy;
}

/* Matrixwert vor dem Abschneiden: Das Spiel rundet ab, dieselbe Zahl steht in
 * zwei um 180 Grad gedrehten Kacheln als -365 und 364. Die Mitte dessen, was
 * er gewesen sein kann, ist in beiden 364,5. 0 und 1 sind genau. */
static float uncut(int16_t v) {
    return v == 0 || v == 4096 || v == -4096 ? (float)v / 4096.0f : ((float)v + 0.5f) / 4096.0f;
}

void tm_steady_init(int on) {
    tm_steady_on = tm_steady_arg >= 0 ? tm_steady_arg != 0 : on;
    g_log = getenv("TM_RUHIGE_ECKEN_LOG") != NULL;
    fprintf(stderr, "[ruhig] Ruhige Eckpunkte %s\n", tm_steady_on ? "an" : "aus");
}

static void apply(const float m[9], const float v[3], float o[3]) {
    for (int r = 0; r < 3; r++) o[r] = m[3 * r] * v[0] + m[3 * r + 1] * v[1] + m[3 * r + 2] * v[2];
}

void tm_steady_camera(const float m[4][9], const float rest[3]) {
    g_exact = m != NULL && tm_steady_on;
    g_nex = 0;
    if (!g_exact) return;
    const float back[3] = { -rest[0], -rest[1], -rest[2] };
    for (uint32_t i = 0; i < 4; i++) {
        exact_t* e = &g_ex[i];
        for (uint32_t k = 0; k < 9; k++) e->m[k] = (int16_t)G16(CAM_MATS + 32 * i + 2 * k);
        memcpy(e->fm, m[i], sizeof e->fm);
        e->t[0] = e->t[1] = 0;
        e->t[2] = (int32_t)G32(CAM_DIST);
        apply(m[i], back, e->ft);          /* ungedreht: Punkt minus Kameraort */
        e->ft[2] += (float)e->t[2];
    }
    memcpy(g_rest, rest, sizeof g_rest);
    memset(&g_tile, 0, sizeof g_tile);
    g_nex = 4;
}

void tm_steady_play(int on) {
    static const float rest[3] = { 0, 0, 0 };
    float m[4][9];
    if (!on) {
        if (g_exact) tm_steady_camera(NULL, NULL);
        return;
    }
    for (uint32_t i = 0; i < 4; i++)
        for (uint32_t k = 0; k < 9; k++) m[i][k] = uncut((int16_t)G16(CAM_MATS + 32 * i + 2 * k));
    tm_steady_camera(m, rest);
}

int tm_steady_view(float m[9], float t[3]) {
    if (g_exact) {
        memcpy(m, g_ex[0].fm, sizeof g_ex[0].fm);
        memcpy(t, g_ex[0].ft, sizeof g_ex[0].ft);
        return 1;
    }
    for (uint32_t k = 0; k < 9; k++) m[k] = uncut((int16_t)G16(CAM_MATS + 2 * k));
    t[0] = t[1] = 0;
    t[2] = (float)(int32_t)G32(CAM_DIST);
    return 0;
}

static const exact_t* exact_of(const int16_t m[9], const int32_t t[3]) {
    for (uint32_t i = g_nex; i-- > 0;)
        if (!memcmp(g_ex[i].t, t, sizeof g_ex[i].t) && !memcmp(g_ex[i].m, m, sizeof g_ex[i].m)) return &g_ex[i];
    return NULL;
}

/* Rechnet wie das Spiel (damit die gerundeten Werte stimmen) und genau. */
void tm_steady_product(uint32_t a, uint32_t b) {
    if (!g_exact || g_nex >= EXACT_MAX) return;
    int16_t am[9], bm[9];
    int32_t at[3], bt[3];
    for (uint32_t k = 0; k < 9; k++) { am[k] = (int16_t)G16(a + 2 * k); bm[k] = (int16_t)G16(b + 2 * k); }
    for (uint32_t k = 0; k < 3; k++) { at[k] = (int32_t)G32(a + 0x14 + 4 * k); bt[k] = (int32_t)G32(b + 0x14 + 4 * k); }
    const exact_t* f = exact_of(am, at);
    if (!f) return;
    exact_t* e = &g_ex[g_nex];
    float v[3] = { (float)bt[0], (float)bt[1], (float)bt[2] };
    apply(f->fm, v, e->ft);
    for (int r = 0; r < 3; r++) {
        e->t[r] = at[r];
        e->ft[r] += f->ft[r];
        for (int k = 0; k < 3; k++) e->t[r] += (int32_t)((uint32_t)am[3 * r + k] * (uint32_t)bt[k]) >> 12;
        for (int c = 0; c < 3; c++) {
            int sum = 0;
            float fs = 0;
            for (int k = 0; k < 3; k++) {
                sum += (int16_t)(am[3 * r + k] * bm[3 * k + c] >> 12);
                fs += f->fm[3 * r + k] * (float)bm[3 * k + c] / 4096.0f;
            }
            e->m[3 * r + c] = (int16_t)sum;
            e->fm[3 * r + c] = fs;
        }
    }
    g_nex++;
}

/* x, y, z = gerundete Verschiebung; die Kachel relativ zur Kamera steht noch
 * im Eingang der Projektion. */
void tm_steady_tile(uint32_t x, uint32_t y, uint32_t z) {
    if (!g_exact) return;
    uint32_t p = G32(0x014FC688u);
    float v[3];
    for (uint32_t k = 0; k < 3; k++) v[k] = (float)(int16_t)G16(p + 2 * k);
    apply(g_ex[0].fm, v, g_tile.ft);
    for (int k = 0; k < 3; k++) g_tile.ft[k] += g_ex[0].ft[k];
    g_tile.t[0] = (int32_t)x; g_tile.t[1] = (int32_t)y; g_tile.t[2] = (int32_t)z;
}

/* Register der Projektion in Kommazahlen, wenn sie aus der Kamera stammen */
static int exact_registers(const regs_t* r) {
    const exact_t* e = exact_of(r->m, r->t);
    if (e) {
        memcpy(g_m, e->fm, sizeof g_m);
        memcpy(g_t, e->ft, sizeof g_t);
        return 1;
    }
    for (int i = 0; i < 4; i++)
        if (!memcmp(g_ex[i].m, r->m, sizeof r->m)) {
            memcpy(g_m, g_ex[i].fm, sizeof g_m);
            if (memcmp(g_tile.t, r->t, sizeof r->t)) return 2;     /* Verschiebung nur gerundet */
            memcpy(g_t, g_tile.ft, sizeof g_t);
            return 1;
        }
    return 0;
}

/* ---- Punkte merken ---- */

void tm_steady_before(int n) {
    g_n = 0;
    /* Im logischen Modus (Mauszeiger, Kompass, Schadenszahlen) entsteht 2D. */
    if (tm_logical_active()) return;
    for (int i = 0; i < n; i++) {
        uint32_t p = G32(k_point[i]);
        for (int k = 0; k < 3; k++) g_in[i][k] = (int16_t)G16(p + 2u * (uint32_t)k);
    }
    g_moved = tm_view_unwrap(g_in, n);
    g_n = n;
}

static int registers(void) {
    regs_t r;
    memset(&r, 0, sizeof r);               /* Fuellbytes fuer memcmp */
    uint32_t m = G32(R_MATRIX);
    for (uint32_t k = 0; k < 9; k++) r.m[k] = (int16_t)G16(m + 2 * k);
    for (uint32_t k = 0; k < 3; k++) r.t[k] = (int32_t)G32(R_TRANS + 4 * k);
    r.scale = tm_focal(G32(R_SCALE));
    r.cx = tm_center_x(G32(R_CENTER_X));
    r.cy = tm_center_y(G32(R_CENTER_Y));
    if (g_nlens && !memcmp(&r, &g_regs, sizeof r)) return 1;
    g_regs = r;
    g_mesh = 2166136261u;                  /* FNV-1a */
    for (size_t k = 0; k < sizeof r; k++) g_mesh = (g_mesh ^ ((const uint8_t*)&r)[k]) * 16777619u;
    for (int k = 0; k < 9; k++) g_m[k] = uncut(r.m[k]);
    for (int k = 0; k < 3; k++) g_t[k] = (float)r.t[k];
    if (g_exact) {
        int how = exact_registers(&r);
        *(how == 1 ? &g_stat.exact : how == 2 ? &g_stat.half : &g_stat.plain) += 1;
    }
    lens_t l = { 2.0f * (float)(int32_t)r.scale, (float)(int32_t)r.cx, (float)(int32_t)r.cy };
    if (g_nlens && !memcmp(&g_lens[g_nlens - 1], &l, sizeof l)) return 1;
    if (!grow((void**)&g_lens, &g_caplens, g_nlens + 1, sizeof *g_lens)) return 0;
    g_lens[g_nlens++] = l;
    return 1;
}

static void note(const int32_t p[3], int x, int y, int far_out) {
    point_t q;
    for (int r = 0; r < 3; r++)
        q.at[r] = g_m[3 * r] * (float)p[0] + g_m[3 * r + 1] * (float)p[1] + g_m[3 * r + 2] * (float)p[2] + g_t[r];
    if (q.at[2] < 1.0f) return;            /* hinter der Kamera */
    float px, py;
    const lens_t* l = &g_lens[g_nlens - 1];
    place(l, q.at, &px, &py);
    /* Das Spiel schneidet Nachkommastellen ab: beim Ergebnis, beim Punkt aus
     * Sicht der Kamera und bei der Matrix (weit weg von der Mitte mehr). Was
     * weiter abweicht, passte nicht in seine 16 Bit. */
    float ax = fabsf((float)x), ay = fabsf((float)y);
    float cut = 1.0f + (float)(abs(p[0]) + abs(p[1]) + abs(p[2])) / 8192.0f;
    if (g_exact) cut = 3.0f * cut + (float)(abs(p[0]) + abs(p[1]) + abs(p[2])) / 2048.0f;
    float off = 1.0f + cut * (l->scale + (ax > ay ? ax : ay)) / q.at[2];
    if (!far_out && (fabsf(px - (float)x) > off || fabsf(py - (float)y) > off)) { g_stat.dropped++; return; }
    if (g_npt >= MAX_POINTS || !grow((void**)&g_pt, &g_cappt, g_npt + 1, sizeof *g_pt)) return;
    q.pixel = pixel(x, y);
    q.lens = g_nlens - 1;
    q.mesh = g_mesh;
    g_pt[g_npt++] = q;
}

void tm_steady_after(void) {
    int far_out[3] = { 0 };
    for (int i = 0; i < g_n; i++)
        if (g_moved >> i & 1 || tm_view_near(i)) far_out[i] = tm_view_project(i, g_in[i]);
    if (g_n == 1 && g_moved) tm_view_single();
    if (!g_n || !tm_steady_on || !registers()) return;
    for (int i = 0; i < g_n; i++) {
        uint32_t to = G32(k_place[i]);
        note(g_in[i], (int16_t)G16(to), (int16_t)G16(to + 2), far_out[i]);
    }
    g_n = 0;
}

/* ---- Figuren ---- */

void tm_steady_char_begin(int kind, uint32_t object) {
    if (g_depth < (int)(sizeof g_open / sizeof g_open[0])) {
        g_open[g_depth].from = G32(PRIM_NEXT);
        g_open[g_depth].points = g_npt;
        g_open[g_depth].kind = kind;
        g_open[g_depth].hero = object == G32(HERO);
        g_open[g_depth].object = kind == TM_STEADY_CAPE ? 0 : object;
        tm_view_object(g_open[g_depth].object);
    }
    g_depth++;
}

void tm_steady_char_end(void) {
    if (g_depth <= 0) return;
    if (--g_depth >= (int)(sizeof g_open / sizeof g_open[0])) return;
    tm_view_object(g_depth ? g_open[g_depth - 1].object : 0);
    if (!tm_steady_on) return;
    span_t s = { g_open[g_depth].from, G32(PRIM_NEXT), g_open[g_depth].kind };
    /* Der erste projizierte Punkt traegt die Figur. Weitere Teile (erst die
     * Beine, daran Rumpf und Kopf) haben keinen eigenen und gehen mit. Ein
     * Schatten projiziert seine eigene Mitte (FUN_0045c500): beim Springen und
     * unter Modellen liegt er woanders als die letzte Figur. */
    s.by = g_last;
    if (s.kind != TM_STEADY_CAPE && g_open[g_depth].points < g_npt) {
        const point_t* p = &g_pt[g_open[g_depth].points];
        float x, y;
        place(&g_lens[p->lens], p->at, &x, &y);
        s.by.dx = x - (float)(int16_t)p->pixel;
        s.by.dy = y - (float)(int16_t)(p->pixel >> 16);
        s.by.dist = p->at[2];
        s.by.ok = 1;
        if (s.kind == TM_STEADY_FIGURE) {
            g_last = s.by;
            if (g_open[g_depth].hero) g_hero = g_last;
        }
    }
    if (s.to <= s.from || !grow((void**)&g_span, &g_capspan, g_nspan + 1, sizeof *g_span)) return;
    g_span[g_nspan++] = s;
}

static const moved_t* moved_of(uint32_t e) {
    for (uint32_t i = 0; i < g_nspan; i++)
        if (e >= g_span[i].from && e < g_span[i].to) {
            const moved_t* m = g_span[i].kind == TM_STEADY_CAPE ? &g_hero : &g_span[i].by;
            return m->ok ? m : NULL;
        }
    return NULL;
}

/* ---- Verschmelzen ---- */

static uint32_t slot(uint32_t number) { return (number * 0x9E3779B1u) >> g_shift; }

static int chains_clear(uint32_t points) {
    uint32_t n = 1024;
    int bits = 10;
    while (n < points) { n *= 2; bits++; }
    if (!grow((void**)&g_head, &g_caphead, n, sizeof *g_head)) return 0;
    memset(g_head, 0xFF, n * sizeof *g_head);
    g_nhead = n;
    g_shift = 32 - bits;
    return 1;
}

static void chain(uint32_t i, uint32_t number) {
    uint32_t s = slot(number);
    g_next[i] = g_head[s];
    g_head[s] = i;
}

static uint32_t root(uint32_t i) {
    while (g_of[i] != i) i = g_of[i] = g_of[g_of[i]];
    return i;
}

static uint32_t square(float v) { return (uint32_t)(int32_t)floorf(v * (1.0f / SQUARE)) & 0xFFFFu; }

/* Punkte verschiedener Netze, die naeher als WELD beieinander liegen (auch
 * ueber Dritte), kommen in ihre Mitte. Verglichen wird nur innerhalb der Suchfelder. */
static int fill(const point_t* in, uint32_t n, const lens_t* lenses) {
    g_np = 0;
    if (n > g_capp) {
        uint32_t c1 = g_capp, c2 = g_capp, c3 = g_capp, c4 = g_capp;
        if (!grow((void**)&g_p, &c1, n, sizeof *g_p) || !grow((void**)&g_of, &c2, n, sizeof *g_of) ||
            !grow((void**)&g_next, &c3, n, sizeof *g_next) || !grow((void**)&g_w, &c4, n, sizeof *g_w)) return 0;
        g_capp = c1;
    }
    if (!chains_clear(n)) return 0;
    const float weld = g_exact ? WELD_EXACT : WELD;
    for (uint32_t a = 0; a < n; a++) {
        const point_t* p = &in[a];
        uint32_t i = g_np, first = i;
        uint32_t x0 = square(p->at[0] - weld), x1 = square(p->at[0] + weld);
        uint32_t y0 = square(p->at[1] - weld), y1 = square(p->at[1] + weld);
        int same = 0;
        for (uint32_t cy = 0; cy < (y0 == y1 ? 1u : 2u) && !same; cy++)
            for (uint32_t cx = 0; cx < (x0 == x1 ? 1u : 2u) && !same; cx++)
                for (uint32_t j = g_head[slot((cx ? x1 : x0) | (cy ? y1 : y0) << 16)]; j != END; j = g_next[j]) {
                    const point_t* b = &g_p[j];
                    float dx = p->at[0] - b->at[0], dy = p->at[1] - b->at[1], dz = p->at[2] - b->at[2];
                    if (dx * dx + dy * dy + dz * dz > weld * weld || p->lens != b->lens) continue;
                    /* Netze projizieren eine Ecke je Flaeche neu: nur einmal behalten */
                    if (p->pixel == b->pixel && dx == 0.0f && dy == 0.0f && dz == 0.0f) { same = 1; break; }
                    if (p->mesh == b->mesh) continue;
                    uint32_t r = root(j);
                    if (first == i) first = r;
                    else if (r != first) {
                        uint32_t lo = r < first ? r : first, hi = r < first ? first : r;
                        g_of[hi] = lo;
                        first = lo;
                    }
                }
        if (same) continue;
        g_p[i] = *p;
        g_of[i] = first;
        chain(i, square(p->at[0]) | square(p->at[1]) << 16);
        g_np++;
    }
    memset(g_w, 0, g_np * sizeof *g_w);
    chains_clear(g_np);
    for (uint32_t i = 0; i < g_np; i++) {
        uint32_t r = g_of[i] = root(i);
        for (int k = 0; k < 3; k++) g_w[r][k] += g_p[i].at[k];
        g_w[r][3] += 1.0f;
        chain(i, g_p[i].pixel);
    }
    for (uint32_t i = 0; i < g_np; i++) {
        if (g_of[i] != i) continue;
        float at[3];
        for (int k = 0; k < 3; k++) at[k] = g_w[i][k] / g_w[i][3];
        place(&lenses[g_p[i].lens], at, &g_w[i][0], &g_w[i][1]);
        g_w[i][2] = at[2];
        g_stat.welded++;
    }
    return 1;
}

/* Ort der Ecke auf Bildpunkt (x, y) eines Polygons in etwa diesem Abstand;
 * off = wie weit der gefundene Punkt davon entfernt ist. */
static const float* find(int x, int y, float dist, float* off) {
    uint32_t want = pixel(x, y);
    const float* best = NULL;
    for (uint32_t i = g_np ? g_head[slot(want)] : END; i != END; i = g_next[i]) {
        if (g_p[i].pixel != want) continue;
        const float* w = g_w[g_of[i]];
        float d = fabsf(w[2] - dist);
        if (!best || d < *off) { best = w; *off = d; }
    }
    return best;
}

/* ---- Zeichnen ---- */

static void stats(void) {
    static DWORD last;
    DWORD now = GetTickCount();
    if (!last) last = now;
    if (now - last < 10000 || !g_stat.frames) return;
    last = now;
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    unsigned n = g_stat.frames;
    fprintf(stderr, "[ruhig] je Bild: %u Punkte (%u einzeln, %u nach Verschmelzen, %u verworfen), %u Figurteile, "
            "%u Eckpunkte, davon %u versetzt, %u mit Figur, %u ohne Punkt; groesster Versatz %.2f; Vorbereitung %.3f ms\n",
            g_stat.points / n, g_stat.kept / n, g_stat.welded / n, g_stat.dropped / n, g_stat.spans / n,
            g_stat.verts / n, g_stat.moved / n, g_stat.chars / n, g_stat.odd / n, g_stat.off,
            (double)g_stat.ticks * 1000.0 / (double)f.QuadPart / n);
    if (g_exact) fprintf(stderr, "[ruhig] genaue Kamera, Netze je Bild: %u genau, %u nur Drehung, %u nicht\n",
                         g_stat.exact / n, g_stat.half / n, g_stat.plain / n);
    memset(&g_stat, 0, sizeof g_stat);
}

void tm_steady_frame(int begin) {
    static int64_t t_list;
    if (!begin) {
        tm_boden_end();
        tm_perf_part(PART_LIST, t_list);
        tm_vergleich_after();
        tm_boden_forget();
        g_drawing = 0;
        g_np = g_npt = g_nlens = g_nspan = 0;
        g_last.ok = g_hero.ok = 0;
        g_depth = 0;
        return;
    }
    tm_vergleich_before();
    tm_boden_begin();
    t_list = tm_perf_begin();
    g_drawing = 0;
    if (!tm_steady_on || !g_npt) return;
    int64_t t_fill = tm_perf_begin();
    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);
    if (!fill(g_pt, g_npt, g_lens)) return;
    QueryPerformanceCounter(&t1);
    tm_perf_part(PART_STEADY, t_fill);
    g_zmax = (LAST_LAYER - 0.5f) / gf(Z_LAYER_A) + gf(Z_LAYER_B);
    g_per = gf(Z_DIST_A) * 4.0f;
    g_near = gf(Z_DIST_B);
    g_drawing = 1;
    if (g_log > 0) {
        g_stat.frames++;
        g_stat.points += g_npt;
        g_stat.kept += g_np;
        g_stat.spans += g_nspan;
        g_stat.ticks += t1.QuadPart - t0.QuadPart;
        stats();
    }
}

void tm_steady_entry(uint32_t e, uint32_t v0, uint32_t v1, int world) {
    if (!g_drawing) return;
    /* Ein Polygon ist ganz Welt oder ganz 2D (wie d3dhook.c scale_2d). */
    for (uint32_t v = v0; v < v1; v += VSTRIDE) {
        float z = GP(const float*, v)[2];
        if ((z < Z_2D && !world) || z >= g_zmax) return;
    }
    const moved_t* fig = moved_of(e);
    for (uint32_t v = v0; v < v1; v += VSTRIDE) {
        float* p = GP(float*, v);
        int x = (int)p[0], y = (int)p[1];
        g_stat.verts++;
        if ((float)x != p[0] || (float)y != p[1] || x != (int16_t)x || y != (int16_t)y) continue;
        float dist = (p[2] - g_near) * g_per, off = 0.0f;
        const float* w = find(x, y, dist, &off);
        /* Ein echter Punkt gilt auch fuer Figuren, wenn er etwa so weit weg ist */
        if (fig && (!w || off >= fabsf(fig->dist - dist) + POLYGON)) {
            p[0] += fig->dx;
            p[1] += fig->dy;
            g_stat.chars++;
        } else if (w) {
            float d = fabsf(w[0] - p[0]) > fabsf(w[1] - p[1]) ? fabsf(w[0] - p[0]) : fabsf(w[1] - p[1]);
            if (d > g_stat.off) g_stat.off = d;
            p[0] = w[0];
            p[1] = w[1];
            g_stat.moved++;
        } else
            g_stat.odd++;
    }
}
