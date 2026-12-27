/*
 * Neuer Boden (PLAN-Renderer.md Phase 3, NOTES "Neuer Renderer, Phase 3").
 *
 * Das Original (FUN_004482e0) schiebt ein Fenster von hoechstens 48x48 Kacheln
 * ueber die Karte und rechnet jede Ecke auf der CPU. Hier liegt die ganze Karte
 * als Netz auf der Grafikkarte. Je Bild waehlt die CPU nur aus, was zu sehen
 * ist, nach den Regeln des Originals:
 *  - Eine Flaeche zaehlt, wenn sie zur Kamera zeigt, ein Viereck, wenn eine
 *    seiner Haelften das tut (dann werden beide gezeichnet).
 *  - Nichts, was im Mittel naeher als 51 Tiefenfaecher zu 8 Einheiten ist.
 *  - Reihenfolge fuer deckende Flaechen: Texturseite, darin von nah nach fern;
 *    bei gleicher Tiefe gewinnt die spaetere. Durchscheinende von fern nach nah.
 *
 * Bildlage aus derselben genauen Kamera wie steady.c, Tiefe aus der gerundeten
 * Kameramatrix des Spiels: Schatten und Figuren kommen weiter vom Spiel und
 * liegen damit hoechstens wenige Einheiten davor.
 *
 * Karte: [0x59D7A4], je Kachel 8 Byte (Zeilen in z). Modelle: 0x80A41C.
 * Aufbau aus FUN_004482e0 gelesen. Eckpunkte kommen aus dem Speicher des
 * Spiels, doppelte Flaechen sind dort schon ausgeblendet (gamefix.c
 * tm_tile_tick).
 *
 * Fugenlos: Beim Laden vergroessert das Spiel jede deckende Flaeche um 2 %
 * (FUN_005109e0), damit keine Risse entstehen. Mit genauer Tiefe wuerden die
 * ueberlappenden Raender flimmern. Hier wird das zurueckgerechnet; danach liegen
 * gemeinsame Ecken wieder aufeinander und werden eine. Liegt eine Ecke mitten
 * auf der Kante einer anderen Flaeche, wird diese Kante dort geteilt. Manche
 * Modelle haben selbst Luecken (Dreamertown: bis 37 Einheiten), die auch die
 * Vergroesserung nicht ganz verdeckt; sie werden mit Dreiecken geschlossen.
 *
 * Bewegte Flaechen (+0xF des Modells): wandernde Texturen (Bit 4), Wellen des
 * Wassers (Bit 8) und pulsierendes Licht (Bit 0x10) aendern nur Texturstelle
 * und Farbe. Ihre Ecken werden je Bild neu berechnet, soweit sie zu sehen sind,
 * mit den Zahlen des Originals (0x447F10, 0x448130, 0x447710, 0x447BA0).
 *
 * Lampen (Phase 5): Flaechen auf Kacheln, die eine Lichtquelle erreicht, werden
 * ebenso je Bild gerechnet, wie in FUN_004482e0 (0x448a30 je Kachel, danach je
 * Ecke). Das Spiel legt nur Tabellen fuer Lampen in seinem Fenster an; hier
 * zaehlen alle, deshalb wird die Tabelle (0x44b7xx) selbst gerechnet.
 *
 * Aenderungen im Spiel (Phase 6): Tueren, Bruecken und Schalter tauschen
 * einzelne Kacheln (FUN_00446910 mit ~90 Aufrufern). Nur sie und die Kacheln,
 * an die sie stossen (Naht), werden neu gebaut; die alten Flaechen bleiben im
 * Netz und kommen beim Zurueckschalten wieder.
 * Blitze, Lava und Wetter schreiben die Lichttabellen (FUN_004471b0): dann nur
 * neue Farben. Drei Level (Krypta, Hive, Turm) schalten beim Laufen zwischen
 * zwei Ebenen der Karte um (MAP_UPPER): auch das nur geaenderte Kacheln.
 * Alles neu gibt es nur bei neuer Karte oder neuen Modellen.
 *
 * Kartenrand (Phase 8): Im breiten Bild sieht man ueber das Ende der Karte, der
 * Boden brach dort vor dem einfarbigen Hintergrund gerade ab. Ist die Karte
 * ringsum mit flachen Kacheln geschlossen, geht sie jetzt nach aussen weiter
 * (add_rim). Nur ein Bild: Karte, Hoehen und Kollision des Spiels bleiben.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "boden.h"
#include "display.h"
#include "dx7.h"
#include "guest.h"
#include "plat.h"
#include "stadt.h"
#include "steady.h"

void tm_tile_tick(void);            /* gamefix.c */

#define MAP_CELLS  0x0059D7A4u      /* Zeiger, 8 Byte je Kachel */
#define MAP_UPPER  0x0059D7A8u      /* nicht 0: Hoehe und Modell aus dem zweiten Wort */
#define MAP_W      0x0055F418u
#define MAP_H      0x0055F41Cu
#define MODELS     0x0080A41Cu
#define MODELS_N   1024u
#define LIGHT      0x0097D180u      /* 2 Tabellen zu 256 * 4 int16, 4096 = 1 */
#define LIGHT_LEN  0x1000u
#define BRIGHT     0x00804718u      /* Farbe beim Umwandeln: min(2i, 255) */
#define PULSE      0x0059D798u      /* 3 int16: Farbe dieses Bildes zwischen den beiden */
#define SCROLL     0x005913F4u      /* Zeiger, je 0x28 Byte; +0x1A: Versatz der Texturstelle */
#define WAVE       0x0097D0C0u      /* 64 int8, eine Schwingung */
#define WAVE_TIME  0x0097E360u      /* 64 je Schritt in der Tabelle */
#define PAGES      0x008055A8u      /* Zeiger auf die Texturseiten, je 0x34 Byte, Textur +0x30 */
#define PAGE_COUNT 0x008055B4u
#define BLEND_ALPHA 0x005816B4u     /* je Mischart (0..3) */
#define BLEND_SRC  0x005816C8u
#define BLEND_DST  0x005816D8u
#define CAM_MATS   0x014F6D00u
#define CAM_POS    0x014F6C80u
#define CAM_DIST   0x00558E34u
#define CENTER_X   0x014FC7A0u
#define CENTER_Y   0x014FC7A4u
#define FOCAL      0x014FC7A8u
#define PRIM_NEXT  0x0059DE10u
#define TABLE      0x00795840u      /* Tiefenlisten, wie vergleich.c */
#define TABLE_LEN  0x00004000u
#define TABLE_NO   0x0059CB1Cu
#define ZONES      0x0097B440u      /* 16 Bodenarten zu 0xE Byte, Bit 0: Lampen wirken */
#define ZONE_SIZE  0xEu
#define LAMPS      0x0097B340u      /* Zeiger auf die Lichtquellen */
#define LAMP_COUNT 0x00978E04u
#define LAMP_MODE  0x0097D150u      /* Bit 1: Lampen beleuchten Ecken */
#define MAX_LAMPS  64
#define WORLD_NOW  0x00563C6Cu
#define STAGE_NOW  0x00563C70u
#define FADE_START 0x0097E18Cu      /* int16, ab hier blendet das Original aus */

#define TILE       2048
#define CHUNK      8                /* Kacheln je Seite eines Kartenteils */
#define TRI_SIZE   0x24u
#define QUAD_SIZE  0x30u
#define NEAREST    51.0f            /* erstes gezeichnetes Tiefenfach */
#define BUCKET     8.0f             /* Einheiten je Tiefenfach */
#define BUCKETS    4096
#define MAX_PAGE   128
#define MOVE_SCROLL 4               /* Bits in +0xF einer Modellflaeche */
#define MOVE_WAVE  8
#define MOVE_PULSE 0x10

typedef struct {
    float n[2][3], d[2];            /* Ebenen der beiden Haelften */
    float mid[3];
    uint32_t vert, vert_end;        /* Ecken im Netz */
    uint32_t index, index_end;      /* Dreiecke in g_tri */
    uint32_t rim, rim_end;          /* Fuellung von Luecken an offenen Kanten, ebenso */
    uint32_t rim_vert, rim_vert_end;    /* und ihre Ecken */
    uint32_t color[4];
    uint32_t src;                   /* Flaeche des Modells im Speicher des Spiels */
    uint32_t tile;                  /* Nummer der Kachel */
    int32_t at[4];                  /* Nummern in g_point */
    uint8_t uv[4][2];
    uint8_t corners, page, blend;   /* 3 oder 4; blend: 0 deckend, sonst Mischart + 1 */
    uint8_t turn, set;              /* Drehung der Kachel, Lichttabelle */
    uint8_t dead;                   /* gehoert zu einem frueheren Zustand der Kachel */
    uint8_t rim_copy;               /* liegt jenseits des Kartenrands, tile ist das Vorbild; Lampen wirken nicht */
    uint32_t move;                  /* 0 = steht still, sonst Nummer in g_move + 1 */
} face_t;
/* Zustand einer Kachel: die sichtbaren Bits ihrer beiden Woerter, Pruefsumme der
 * Kacheln ringsum (ihre Ecken teilen Kanten und schliessen Luecken) und ihre
 * Flaechen mit deren Kasten */
typedef struct { uint32_t key[2], around, from, to; int32_t next; float lo[3], hi[3]; } state_t;
/* Bewegte Flaeche: was die Rechnung des Originals braucht */
typedef struct {
    int32_t x[4], z[4];             /* Ort auf den Wellen */
    uint8_t flags, scroll;
} move_t;
typedef struct { float w[4]; int half; } mix_t;     /* Anteil der Ecken der Flaeche, Haelfte fuer die Kachelkanten */
typedef struct { float pos[3], first[3], sum[3]; int n; uint8_t open, used; int32_t next; } point_t;
typedef struct { float lo[3], hi[3]; uint32_t from, to; } chunk_t;
typedef struct { uint32_t va, len; } span_t;

int tm_boden_on, tm_boden_rim;

static face_t* g_face;
static uint32_t g_nface, g_capface;
static rgl_mesh_vertex* g_vert;
static uint32_t g_nvert, g_capvert;
static int32_t* g_vert_at;          /* je Ecke im Netz: Nummer in g_point */
static uint32_t g_capvert_at;
static uint32_t* g_tri;
static uint32_t g_ntri, g_captri;
static move_t* g_move;
static uint32_t g_nmove, g_capmove;
static mix_t* g_mix;                /* je Ecke im Netz */
static uint32_t g_capmix;
static point_t* g_point;            /* verschmolzene Ecken */
static uint32_t g_npoint, g_cappoint;
static chunk_t* g_chunk;
static uint32_t g_nchunk, g_capchunk;
static state_t* g_state;
static uint32_t g_nstate, g_capstate;
static uint32_t g_first_faces;      /* Flaechen nach dem vollstaendigen Bau */
static int32_t *g_now, *g_first;    /* je Kachel: Zustand, der gilt, und Liste aller (-1: keiner) */
static uint8_t* g_changed;          /* je Kachel: 1 geaendert, 2 stoesst an eine geaenderte, 3 in der Naehe */
static uint8_t g_used[MODELS_N];    /* Modell: 1 lesbar, 2 nicht */
static uint32_t* g_hue;             /* Farben der Ecken fuer die Grafikkarte */
static uint32_t g_caphue;
static struct { unsigned built, patched, recolored; double patch_ms, recolor_ms; } g_stat;

/* Kopie von allem, woraus das Netz entstanden ist */
static span_t* g_span;
static uint32_t g_nspan, g_capspan;
static uint8_t* g_copy;
static uint32_t g_ncopy, g_capcopy;
static uint32_t g_w;                /* Breite der Karte */
static uint32_t g_upper;            /* 1: das Netz zeigt die zweite Ebene */
static int g_rim;                   /* tm_boden_rim beim Bauen */

/* Auswahl des Bildes */
typedef struct { uint32_t face; uint16_t bucket; } pick_t;
static pick_t *g_pick, *g_sort;
static uint64_t* g_lit;             /* je Kachel: ein Bit je Lampe in g_lamp */
static uint32_t* g_index;
static uint32_t g_nindex;
static rgl_mesh_part g_part[MAX_PAGE + 1024];
static uint32_t g_part_tex[MAX_PAGE + 1024];
static uint8_t g_part_blend[MAX_PAGE + 1024];
static rgl_mesh_vertex* g_live;     /* Ecken der bewegten Flaechen dieses Bildes */
static uint32_t g_nlive, g_caplive;
static int g_sent;                  /* Liste und bewegte Ecken liegen auf der Grafikkarte */
static int g_nsolid, g_npart;
static rgl_mesh_view g_view;

static int g_ready;                 /* Auswahl fuer dieses Bild liegt vor */
static int g_due;                   /* noch zu zeichnen: 1 deckend, 2 durchscheinend */
static int g_both;                  /* Vergleich: das Original zeichnet seine Kacheln zusaetzlich */
static int g_window;                /* Vergleich: nur, was das Original undurchsichtig zeichnet */
static int g_few;                   /* Testhilfe TM_FIGUREN=0: Figuren nur im alten Umkreis */
static uint32_t g_from, g_to;       /* Eintraege des Originals fuer Kacheln */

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

void tm_boden_init(int on) {
    const char* was = getenv("TM_VERGLEICH_WAS");
    /* "tiefe" vergleicht zwei Tiefen, das Netz kennt nur die neue */
    int depth = getenv("TM_VERGLEICH") && (!was || !strcmp(was, "tiefe"));
    tm_boden_on = on && !depth;
    g_both = getenv("TM_VERGLEICH") && was && !strcmp(was, "boden");
    g_window = getenv("TM_BODEN_FENSTER") != NULL;
    was = getenv("TM_FIGUREN");
    g_few = was && *was == '0';
}

/* Alt/Neu zum Vergleichen, nicht in der Fassung fuer Spieler: F10 liegt neben
 * den Tasten zum Speichern und Laden. Dort geht [Anzeige] NeuerBoden=0. */
void tm_boden_key(int play) {
#ifdef TM_SPIELCODE_DLL
    if (!getenv("TM_BODEN_TASTE")) return;
#endif
    if (!play && !tm_stadt_on()) return;    /* F8 trinkt im Spiel das Gegengift */
    tm_boden_on = !tm_boden_on;
    fprintf(stderr, "[boden] %s\n", tm_boden_on ? "neu" : "alt");
}

/* ------------------------------------------------------------ Netz bauen */

/* Was von einer Kachel zu sehen ist: Lichtgruppe und Bodenart immer aus dem
 * ersten Wort, Hoehe, Drehung und Modell je nach MAP_UPPER. Der Rest aendert
 * sich im Spiel (Bit 2 des zweiten Worts: versperrt), ohne dass man es sieht. */
#define SEEN_FORM  0xFFC00FF0u
#define SEEN_LIGHT 0x0000000Fu

static void seen_of(const uint32_t cell[2], uint32_t upper, uint32_t seen[2]) {
    seen[0] = cell[0] & SEEN_LIGHT;
    seen[1] = cell[upper != 0] & SEEN_FORM;
}

/* Sichtbar geaenderte Kacheln: Anzahl, in g_changed vermerkt */
static uint32_t changed_cells(void) {
    const uint8_t* now = GP(const uint8_t*, g_span[0].va);
    uint32_t len = g_span[0].len, n = 0, upper = G32(MAP_UPPER) != 0;
    if (upper == g_upper && !memcmp(now, g_copy, len)) return 0;
    memset(g_changed, 0, len / 8);
    for (uint32_t i = 0; i < len; i += 8) {
        uint32_t cell[2], a[2], b[2];
        memcpy(cell, now + i, 8);
        seen_of(cell, upper, a);
        memcpy(cell, g_copy + i, 8);
        seen_of(cell, g_upper, b);
        if (a[0] == b[0] && a[1] == b[1]) continue;
        g_changed[i / 8] = 1;
        n++;
    }
    memcpy(g_copy, now, len);
    g_upper = upper;
    return n;
}

static int remember(uint32_t va, uint32_t len) {
    if (!grow((void**)&g_span, &g_capspan, g_nspan + 1, sizeof *g_span) || !grow((void**)&g_copy, &g_capcopy, g_ncopy + len, 1)) return 0;
    g_span[g_nspan].va = va;
    g_span[g_nspan++].len = len;
    memcpy(g_copy + g_ncopy, GP(const void*, va), len);
    g_ncopy += len;
    return 1;
}

/* Was neu gemacht werden muss. */
enum { SAME_MAP, NEW_LIGHT, NEW_MAP };
static int compare(void) {
    uint8_t* c = g_copy;
    int light = 0;
    if (!g_nspan || g_rim != tm_boden_rim || g_span[0].va != G32(MAP_CELLS) || g_w != G32(MAP_W) || g_span[0].len != g_w * G32(MAP_H) * 8) return NEW_MAP;
    for (uint32_t i = 1; i < g_nspan; i++) {
        c += g_span[i - 1].len;
        if (!memcmp(GP(const void*, g_span[i].va), c, g_span[i].len)) continue;
        if (g_span[i].va != LIGHT && g_span[i].va != BRIGHT) {
            fprintf(stderr, "[boden] geaendert: 0x%08X (Stueck %u, %u Byte)\n", g_span[i].va, i, g_span[i].len);
            return NEW_MAP;
        }
        memcpy(c, GP(const void*, g_span[i].va), g_span[i].len);
        light = 1;
    }
    return light ? NEW_LIGHT : SAME_MAP;
}

static int readable(uint32_t va, uint32_t len) {
    return va >= 0x10000u && tm_plat_guest_readable(va, len);
}

static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

/* turn wie local_228 in FUN_004482e0 */
static uint32_t bright(int v, uint32_t lit) {
    v = v * (int)lit >> 12;
    v = v < 0 ? 0 : v > 0xFFF ? 0xFFF : v;
    return G8(BRIGHT + (uint32_t)(v >> 5));
}

/* Farbe der Lichttabelle fuer eine Ecke (Adresse, 3 int16) */
static uint32_t light_at(uint32_t normal, uint32_t set, int turn) {
    uint32_t spin = (uint32_t)-turn & 3u;
    if (normal && spin) normal = (spin * 0x40u + normal) & 0xFFu;
    return LIGHT + set * 0x800u + normal * 8;
}

static uint32_t corner_color(uint32_t normal, uint32_t lit, uint32_t set, int turn) {
    uint32_t c = 0, from = light_at(normal, set, turn);
    for (uint32_t k = 0; k < 3; k++) c = c << 8 | bright((int16_t)G16(from + 2 * k), lit);
    return c;                       /* 0x00RRGGBB */
}

/* Kachelkanten wie tile_clamp in dx7.c, in Texeln einer 256er-Seite */
static int side(int d) { return d == 31 || d == 63; }
static void tile_rect(const uint8_t u[3], const uint8_t v[3], float c[4]) {
    int u0 = 255, u1 = 0, v0 = 255, v1 = 0, ok = 1;
    for (int k = 0; k < 3; k++) {
        if (u[k] < u0) u0 = u[k];
        if (u[k] > u1) u1 = u[k];
        if (v[k] < v0) v0 = v[k];
        if (v[k] > v1) v1 = v[k];
    }
    ok = side(u1 - u0) && side(v1 - v0);
    for (int k = 0; k < 3 && ok; k++) ok = (u[k] == u0 || u[k] == u1) && (v[k] == v0 || v[k] == v1);
    c[0] = ok ? ((float)u0 + 0.5f) / 256.0f : -1e4f;
    c[1] = ok ? ((float)v0 + 0.5f) / 256.0f : -1e4f;
    c[2] = ok ? ((float)u1 - 0.5f) / 256.0f : 1e4f;
    c[3] = ok ? ((float)v1 - 0.5f) / 256.0f : 1e4f;
}

static void plane(face_t* f, int half, const float* a, const float* b, const float* c) {
    float u[3], v[3];
    for (int k = 0; k < 3; k++) { u[k] = b[k] - a[k]; v[k] = c[k] - a[k]; }
    float* n = f->n[half];
    for (int k = 0; k < 3; k++) n[k] = u[(k + 1) % 3] * v[(k + 2) % 3] - u[(k + 2) % 3] * v[(k + 1) % 3];
    float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (len > 0) for (int k = 0; k < 3; k++) n[k] /= len;
    f->d[half] = n[0] * a[0] + n[1] * a[1] + n[2] * a[2];
}

/* ---- Ecken verschmelzen */
#define SAME       5.0f             /* je Achse; nach dem Zurueckrechnen gemessen: 96 % unter 2, Rest bis 4 */
#define CELL       256.0f
#define SLOTS      65536u
static int32_t g_slot[SLOTS];

static uint32_t slot_of(const int c[3]) {
    uint32_t n = (uint32_t)c[0] * 0x9E3779B1u ^ (uint32_t)c[1] * 0x85EBCA77u ^ (uint32_t)c[2] * 0xC2B2AE3Du;
    return (n ^ n >> 16) & (SLOTS - 1);
}

/* Felder, die der Kasten lo..hi beruehrt, je Achse hoechstens zwei: Anzahl */
static int slots_of(const float lo[3], const float hi[3], uint32_t out[8]) {
    int a[3], b[3], n = 0;
    for (int k = 0; k < 3; k++) { a[k] = (int)floorf(lo[k] / CELL); b[k] = (int)floorf(hi[k] / CELL); }
    for (int i = 0; i < 8; i++) {
        int c[3], ok = 1;
        for (int k = 0; k < 3; k++) {
            c[k] = i >> k & 1 ? b[k] : a[k];
            if (i >> k & 1 && a[k] == b[k]) ok = 0;
        }
        if (!ok) continue;
        uint32_t s = slot_of(c);
        for (int k = 0; k < n; k++) if (out[k] == s) ok = 0;
        if (ok) out[n++] = s;
    }
    return n;
}

static int32_t point_at(const float p[3]) {
    float lo[3], hi[3];
    uint32_t s[8];
    for (int k = 0; k < 3; k++) { lo[k] = p[k] - SAME; hi[k] = p[k] + SAME; }
    int n = slots_of(lo, hi, s);
    int32_t best = -1;
    float least = 1e9f;
    for (int i = 0; i < n; i++)
        for (int32_t j = g_slot[s[i]]; j >= 0; j = g_point[j].next) {
            const float* q = g_point[j].first;
            float x = fabsf(p[0] - q[0]), y = fabsf(p[1] - q[1]), z = fabsf(p[2] - q[2]);
            if (x > SAME || y > SAME || z > SAME || x + y + z >= least) continue;
            least = x + y + z;
            best = j;
        }
    if (best < 0) {
        if (!grow((void**)&g_point, &g_cappoint, g_npoint + 1, sizeof *g_point)) return -1;
        int c[3];
        point_t* o = &g_point[best = (int32_t)g_npoint++];
        memset(o, 0, sizeof *o);
        for (int k = 0; k < 3; k++) { o->first[k] = p[k]; c[k] = (int)floorf(p[k] / CELL); }
        uint32_t t = slot_of(c);
        o->next = g_slot[t];
        g_slot[t] = best;
    }
    for (int k = 0; k < 3; k++) g_point[best].sum[k] += p[k];
    g_point[best].n++;
    return best;
}

/* Helligkeit der Ecke k aus dem Lichtwort des Modells */
static uint32_t intensity(uint32_t lit, int corners, int k) {
    return corners == 4 ? (lit >> (4 * k) & 15) * 0x200u : (lit >> (5 * k) & 31) * 0x100u;
}

/* Kachel, zu der die naechsten Flaechen gehoeren: sie selbst (-1) oder ihr Vorbild */
static int32_t g_copy_of = -1;

/* Eine Flaeche des Modells: Ecken je 8 Byte (x, y, z, Normale), danach je Ecke
 * ein Wort (u, v, Zusatz; Zusatz der zweiten = Texturseite, der letzten = Licht) */
static int add_face(uint32_t src, int nc, int tx, int cy, int tz, int turn, uint32_t set) {
    int cx = (tx + 1) * TILE, cz = (tz + 1) * TILE;
    const uint8_t* p = GP(const uint8_t*, src);
    const uint8_t* uv = p + 8 * nc;
    uint32_t page = (uint32_t)uv[6] | (uint32_t)uv[7] << 8;
    uint32_t lit = (uint32_t)uv[4 * nc - 2] | (uint32_t)uv[4 * nc - 1] << 8;
    int flags = p[0xF], semi = p[7] & 2;
    float mid[3], at[4][3];
    if (page >> 9 >= MAX_PAGE) return 1;
    if (!grow((void**)&g_face, &g_capface, g_nface + 1, sizeof *g_face)) return 0;
    face_t* f = &g_face[g_nface];
    memset(f, 0, sizeof *f);
    f->page = (uint8_t)(page >> 9);
    f->corners = (uint8_t)nc;
    f->src = src;
    f->rim_copy = g_copy_of >= 0;
    f->tile = f->rim_copy ? (uint32_t)g_copy_of : (uint32_t)tz * g_w + (uint32_t)tx;
    f->turn = (uint8_t)turn;
    f->set = (uint8_t)set;
    f->blend = semi ? (uint8_t)((page >> 5 & 3) + 1) : 0;
    uint32_t alpha = semi ? G32(BLEND_ALPHA + 4 * (page >> 5 & 3)) : 0xFF000000u;
    move_t* mv = NULL;
    if (flags & (MOVE_SCROLL | MOVE_WAVE | MOVE_PULSE)) {
        if (!grow((void**)&g_move, &g_capmove, g_nmove + 1, sizeof *g_move)) return 0;
        mv = &g_move[g_nmove++];
        memset(mv, 0, sizeof *mv);
        mv->flags = (uint8_t)flags;
        mv->scroll = p[0x17];
        f->move = g_nmove;
    }
    for (int k = 0; k < nc; k++) {
        const int16_t* s = (const int16_t*)(p + 8 * k);
        for (int a = 0; a < 3; a++) {
            at[k][a] = (float)s[a];
            mid[a] = k ? (mid[a] + at[k][a]) / 2 : at[k][a];    /* die Mitte, die FUN_005109e0 nimmt */
        }
    }
    for (int k = 0; k < nc; k++) {
        float x, z, q[3];
        if (!semi) for (int a = 0; a < 3; a++) at[k][a] = mid[a] + (at[k][a] - mid[a]) * (2048.0f / 2088.0f);
        x = at[k][0];
        z = at[k][2];
        q[0] = (float)cx + (turn == 0 ? x : turn == 1 ? -z : turn == 2 ? -x : z);
        q[1] = (float)cy + at[k][1];
        q[2] = (float)cz + (turn == 0 ? z : turn == 1 ? x : turn == 2 ? -z : -x);
        if ((f->at[k] = point_at(q)) < 0) return 0;
        f->color[k] = alpha | corner_color(p[8 * k + 6], intensity(lit, nc, k), set, turn);
        if (mv) {
            /* Das Original zaehlt die Kacheln ab dem Rand seines Fensters, das 16
             * Kacheln vor der Kamera beginnt; mitten auf der Karte kommt dies heraus */
            const int16_t* m = (const int16_t*)(p + 8 * k);
            mv->x[k] = m[0] + (tx + tz + 32) * TILE;
            mv->z[k] = m[2] + (tz + 16) * TILE;
        }
        f->uv[k][0] = uv[4 * k];
        f->uv[k][1] = uv[4 * k + 1];
    }
    g_nface++;
    return 1;
}

/* ---- Dreiecke ausgeben */
/* Die fertigen Ecken nach Feldern geordnet, damit die Suche an den Kanten schnell ist */
typedef struct { float pos[3]; int32_t at; } near_t;
static near_t* g_near;
static uint32_t g_capnear, g_near_at[SLOTS + 1];

/* Ecken abgeschalteter Flaechen zaehlen nicht mit.
 * first: Punkte davor stehen schon im Netz und bleiben, wo sie sind */
static int sort_points(uint32_t first) {
    if (!grow((void**)&g_near, &g_capnear, g_npoint + 1, sizeof *g_near)) return 0;
    for (uint32_t i = first; i < g_npoint; i++)
        for (int k = 0; k < 3; k++) g_point[i].pos[k] = g_point[i].sum[k] / (float)g_point[i].n;
    for (uint32_t i = 0; i < g_npoint; i++) g_point[i].used = 0;
    for (uint32_t i = 0; i < g_nface; i++)
        for (int k = 0; !g_face[i].dead && k < g_face[i].corners; k++) g_point[g_face[i].at[k]].used = 1;
    uint32_t n = 0;
    for (uint32_t s = 0; s < SLOTS; s++) {
        g_near_at[s] = n;
        for (int32_t j = g_slot[s]; j >= 0; j = g_point[j].next) {
            if (!g_point[j].used) continue;
            memcpy(g_near[n].pos, g_point[j].pos, sizeof g_near[n].pos);
            g_near[n++].at = j;
        }
    }
    g_near_at[SLOTS] = n;
    return 1;
}

/* Kanten ohne fremde Ecke: jede kommt mehrmals vor */
#define CLEAR      65536u
static struct { int32_t a, b; } g_clear[CLEAR];

typedef struct { int32_t at; float c[4], u, v; mix_t mix; } corner_t;
#define ON_EDGE    12

static unsigned g_split;

/* Ecken, die innen auf der Strecke a-b liegen, nach Abstand von a */
static int on_edge(int32_t ia, int32_t ib, int32_t out[ON_EDGE], float where[ON_EDGE]) {
    const float *a = g_point[ia].pos, *b = g_point[ib].pos;
    float d[3], len = 0;
    int n = 0;
    int32_t least = ia < ib ? ia : ib, most = ia < ib ? ib : ia;
    uint32_t key = ((uint32_t)least * 0x9E3779B1u ^ (uint32_t)most * 0x85EBCA77u) >> 16;
    if (g_clear[key].a == least && g_clear[key].b == most) return 0;
    for (int k = 0; k < 3; k++) { d[k] = b[k] - a[k]; len += d[k] * d[k]; }
    if (len < 16 * SAME * SAME) return 0;
    int steps = (int)(sqrtf(len) / (CELL - 4 * SAME)) + 1;
    for (int i = 0; i < steps; i++) {
        float lo[3], hi[3];
        uint32_t s[8];
        for (int k = 0; k < 3; k++) {
            float p = a[k] + d[k] * (float)i / (float)steps, q = a[k] + d[k] * (float)(i + 1) / (float)steps;
            lo[k] = (p < q ? p : q) - 2 * SAME;
            hi[k] = (p < q ? q : p) + 2 * SAME;
        }
        int m = slots_of(lo, hi, s);
        for (int j = 0; j < m; j++)
            for (uint32_t y = g_near_at[s[j]]; y < g_near_at[s[j] + 1]; y++) {
                const float* p = g_near[y].pos;
                int32_t o = g_near[y].at;
                if (o == ia || o == ib) continue;
                float t = ((p[0] - a[0]) * d[0] + (p[1] - a[1]) * d[1] + (p[2] - a[2]) * d[2]) / len, off = 0;
                if (t <= 0 || t >= 1 || t * t * len < SAME * SAME || (1 - t) * (1 - t) * len < SAME * SAME) continue;
                for (int k = 0; k < 3; k++) { float e = p[k] - a[k] - t * d[k]; off += e * e; }
                if (off > SAME * SAME) continue;
                int x = n;
                for (int k = 0; k < n; k++) if (out[k] == o) x = -1;
                if (x < 0 || n == ON_EDGE) continue;
                for (; x > 0 && where[x - 1] > t; x--) { out[x] = out[x - 1]; where[x] = where[x - 1]; }
                out[x] = o;
                where[x] = t;
                n++;
            }
    }
    if (!n) { g_clear[key].a = least; g_clear[key].b = most; }
    return n;
}

static uint32_t put(face_t* f, const corner_t* c, const float clamp[4]) {
    rgl_mesh_vertex v;
    memset(&v, 0, sizeof v);
    memcpy(v.pos, g_point[c->at].pos, sizeof v.pos);
    for (int k = 0; k < 4; k++) v.color |= (uint32_t)(c->c[k] + 0.5f) << (8 * k);
    v.u = (c->u + 0.1f) / 256.0f;
    v.v = (c->v + 0.1f) / 256.0f;
    memcpy(v.clamp, clamp, sizeof v.clamp);
    /* Die Haelfte zaehlt nur, wo die Texturstelle wandert */
    for (uint32_t i = f->vert; i < g_nvert; i++)
        if (!memcmp(&g_vert[i], &v, sizeof v) && !memcmp(g_mix[i].w, c->mix.w, sizeof c->mix.w) &&
            (!f->move || g_mix[i].half == c->mix.half)) return i;
    if (!grow((void**)&g_vert, &g_capvert, g_nvert + 1, sizeof *g_vert) ||
        !grow((void**)&g_mix, &g_capmix, g_nvert + 1, sizeof *g_mix) ||
        !grow((void**)&g_vert_at, &g_capvert_at, g_nvert + 1, sizeof *g_vert_at)) return 0xFFFFFFFFu;
    g_vert[g_nvert] = v;
    g_vert_at[g_nvert] = c->at;
    g_mix[g_nvert] = c->mix;
    return g_nvert++;
}

/* Dreieck; edge[i]: auf der Kante i -> i+1 koennen noch fremde Ecken liegen */
static int put_triangle(face_t* f, const corner_t c[3], unsigned edges, const float clamp[4]) {
    for (int i = 0; i < 3; i++) {
        int32_t on[ON_EDGE];
        float t[ON_EDGE];
        const corner_t *a = &c[i], *b = &c[(i + 1) % 3], *o = &c[(i + 2) % 3];
        int n = edges >> i & 1 ? on_edge(a->at, b->at, on, t) : 0;
        if (!n) continue;
        unsigned next = (edges >> ((i + 1) % 3) & 1) << 1, last = (edges >> ((i + 2) % 3) & 1) << 2;
        corner_t part[3] = { *a, *a, *o };
        for (int j = 0; j <= n; j++) {
            part[0] = part[1];
            part[1] = *b;
            if (j < n) {
                if (on[j] == o->at) continue;
                part[1].at = on[j];
                for (int k = 0; k < 4; k++) part[1].c[k] = a->c[k] + (b->c[k] - a->c[k]) * t[j];
                for (int k = 0; k < 4; k++) part[1].mix.w[k] = a->mix.w[k] + (b->mix.w[k] - a->mix.w[k]) * t[j];
                part[1].u = a->u + (b->u - a->u) * t[j];
                part[1].v = a->v + (b->v - a->v) * t[j];
                g_split++;
            }
            if (!put_triangle(f, part, (j == n ? next : 0) | (j == 0 ? last : 0), clamp)) return 0;
        }
        return 1;
    }
    if (!grow((void**)&g_tri, &g_captri, g_ntri + 3, sizeof *g_tri)) return 0;
    for (int k = 0; k < 3; k++)
        if ((g_tri[g_ntri++] = put(f, &c[k], clamp)) == 0xFFFFFFFFu) return 0;
    return 1;
}

static int put_face(face_t* f, chunk_t* c) {
    static const uint8_t k_two[2][3] = { { 0, 1, 2 }, { 1, 3, 2 } };
    f->vert = g_nvert;
    f->index = g_ntri;
    for (int h = 0; h < f->corners - 2; h++) {
        corner_t q[3];
        uint8_t u[3], v[3];
        float clamp[4];
        for (int k = 0; k < 3; k++) {
            int i = k_two[h][k];
            q[k].at = f->at[i];
            memset(&q[k].mix, 0, sizeof q[k].mix);
            q[k].mix.w[i] = 1;
            q[k].mix.half = h;
            for (int a = 0; a < 4; a++) q[k].c[a] = (float)(f->color[i] >> (8 * a) & 0xFFu);
            q[k].u = u[k] = f->uv[i][0];
            q[k].v = v[k] = f->uv[i][1];
        }
        tile_rect(u, v, clamp);
        plane(f, h, g_point[q[0].at].pos, g_point[q[1].at].pos, g_point[q[2].at].pos);
        if (!put_triangle(f, q, 7, clamp)) return 0;
    }
    if (f->corners == 3) { memcpy(f->n[1], f->n[0], sizeof f->n[0]); f->d[1] = f->d[0]; }
    f->vert_end = g_nvert;
    f->index_end = g_ntri;
    for (int k = 0; k < f->corners; k++)
        for (int a = 0; a < 3; a++) {
            float p = g_point[f->at[k]].pos[a];
            f->mid[a] += p / (float)f->corners;
            if (p < c->lo[a]) c->lo[a] = p;
            if (p > c->hi[a]) c->hi[a] = p;
        }
    return 1;
}

/* ---- Flaechen, die wirklich aufeinander liegen (z. B. Aufdrucke auf einer Wand):
 * Das Original laesst die spaetere gewinnen. Mit genauer Tiefe entscheidet der
 * Rundungsfehler, deshalb bekommt jede eine eigene feste Ebene ein Stueck weiter
 * hinten. Vorne: hoehere Texturseite, darin die spaetere Flaeche. */
#define FLAT       8.0f             /* hoechster Abstand im Raum */
#define AREA       256.0f           /* kleinste gemeinsame Flaeche */
#define STEP       0.5f             /* Einheiten der Kameratiefe */
#define LEVELS     8

static int share(const face_t* f, int i, const face_t* o, int k) {
    static const uint8_t k_two[2][3] = { { 0, 1, 2 }, { 1, 3, 2 } };
    const float *n = f->n[i], *m = o->n[k];
    if (dot(n, m) < 0.98f) return 0;
    int drop = fabsf(n[0]) > fabsf(n[1]) ? (fabsf(n[0]) > fabsf(n[2]) ? 0 : 2) : (fabsf(n[1]) > fabsf(n[2]) ? 1 : 2);
    int x = (drop + 1) % 3, y = (drop + 2) % 3, count = 3;
    float way = n[drop] > 0 ? 1.0f : -1.0f, poly[10][2], next[10][2];
    for (int c = 0; c < 3; c++) {
        const float* p = g_point[o->at[k_two[k][c]]].pos;
        poly[c][0] = p[x];
        poly[c][1] = p[y];
    }
    for (int e = 0; e < 3 && count; e++) {              /* an den Kanten von f abschneiden */
        const float *a = g_point[f->at[k_two[i][e]]].pos, *b = g_point[f->at[k_two[i][(e + 1) % 3]]].pos;
        int out = 0;
        for (int c = 0; c < count; c++) {
            const float *p = poly[c], *q = poly[(c + 1) % count];
            float s = way * ((b[x] - a[x]) * (p[1] - a[y]) - (b[y] - a[y]) * (p[0] - a[x]));
            float t = way * ((b[x] - a[x]) * (q[1] - a[y]) - (b[y] - a[y]) * (q[0] - a[x]));
            if (s >= 0) { next[out][0] = p[0]; next[out++][1] = p[1]; }
            if ((s > 0 && t < 0) || (s < 0 && t > 0)) {
                next[out][0] = p[0] + (q[0] - p[0]) * s / (s - t);
                next[out++][1] = p[1] + (q[1] - p[1]) * s / (s - t);
            }
        }
        count = out;
        memcpy(poly, next, sizeof poly);
    }
    float area = 0, cx = 0, cy = 0;
    for (int c = 0; c < count; c++) {
        const float *p = poly[c], *q = poly[(c + 1) % count];
        area += p[0] * q[1] - p[1] * q[0];
        cx += p[0] / (float)count;
        cy += p[1] / (float)count;
    }
    if (count < 3 || fabsf(area) / 2 < AREA * fabsf(n[drop])) return 0;
    float at = (f->d[i] - n[x] * cx - n[y] * cy) / n[drop];
    return fabsf(m[drop] * at + m[x] * cx + m[y] * cy - o->d[k]) < FLAT;
}

typedef struct { float lo[3], hi[3]; } box_t;

static int apart(const box_t* a, const box_t* b) {
    for (int k = 0; k < 3; k++)
        if (a->lo[k] > b->hi[k] || b->lo[k] > a->hi[k]) return 1;
    return 0;
}

/* Nur innerhalb eines Modells (Flaechen from..to): Nachbarkacheln stossen aneinander */
static unsigned levels(uint32_t from, uint32_t to) {
    static uint8_t level[512];
    static uint16_t order[512];
    static box_t box[512];
    unsigned count = 0;
    uint32_t n = to - from;
    if (n > 512) n = 512;           /* je hoechstens 255 Dreiecke und 255 Vierecke */
    for (uint32_t i = 0; i < n; i++) {
        uint32_t j = i;
        for (; j > 0; j--) {
            const face_t *a = &g_face[from + order[j - 1]], *b = &g_face[from + i];
            if (a->page > b->page) break;
            order[j] = order[j - 1];
        }
        order[j] = (uint16_t)i;
    }
    for (uint32_t j = 0; j < n; j++) {
        const face_t* f = &g_face[from + order[j]];
        unsigned taken = 0;
        for (int a = 0; a < 3; a++) {
            box[j].lo[a] = 1e9f;
            box[j].hi[a] = -1e9f;
            for (int k = 0; k < f->corners; k++) {
                float p = g_point[f->at[k]].pos[a];
                if (p - FLAT / 2 < box[j].lo[a]) box[j].lo[a] = p - FLAT / 2;
                if (p + FLAT / 2 > box[j].hi[a]) box[j].hi[a] = p + FLAT / 2;
            }
        }
        for (uint32_t i = 0; i < j; i++) {
            const face_t* o = &g_face[from + order[i]];
            if (apart(&box[j], &box[i]) || taken >> level[i] & 1 || f->blend || o->blend) continue;
            int hit = 0;
            for (int a = 0; a < f->corners - 2 && !hit; a++)
                for (int b = 0; b < o->corners - 2 && !hit; b++) hit = share(f, a, o, b);
            if (hit) taken |= (2u << level[i]) - 1;     /* hinter allen, die sie verdecken */
        }
        int l = 0;
        while (l < LEVELS - 1 && taken >> l & 1) l++;
        level[j] = (uint8_t)l;
        count += l > 0;
        for (uint32_t v = f->vert; v < f->vert_end; v++) g_vert[v].back = STEP * (float)l;
    }
    return count;
}

/* ---- Luecken: offene Kante, neben der fremde offene Ecken liegen */
#define GAP        48.0f            /* so nah muss die Ecke an der Kante liegen */
#define GAP_BACK   1.0f             /* Einheiten der Kameratiefe */

typedef struct { int32_t a, b, n; } edge_t;

static edge_t* edge_of(edge_t* e, uint32_t mask, int32_t a, int32_t b) {
    int32_t lo = a < b ? a : b, hi = a < b ? b : a;
    uint32_t k = (uint32_t)lo * 0x9E3779B1u ^ (uint32_t)hi * 0x85EBCA77u;
    for (k = (k ^ k >> 15) & mask; e[k].n && (e[k].a != lo || e[k].b != hi); k = (k + 1) & mask) {}
    e[k].a = lo;
    e[k].b = hi;
    return &e[k];
}

/* Fremde offene Ecken neben der Kante, nach Abstand von a */
static int gap_beside(const face_t* f, int32_t ia, int32_t ib, int32_t out[ON_EDGE], float where[ON_EDGE]) {
    const float *a = g_point[ia].pos, *b = g_point[ib].pos;
    float d[3], len = 0;
    int n = 0;
    for (int k = 0; k < 3; k++) { d[k] = b[k] - a[k]; len += d[k] * d[k]; }
    if (len <= 0) return 0;
    int steps = (int)(sqrtf(len) / (CELL - 2 * GAP)) + 1;
    for (int i = 0; i < steps; i++) {
        float lo[3], hi[3];
        uint32_t s[8];
        for (int k = 0; k < 3; k++) {
            float p = a[k] + d[k] * (float)i / (float)steps, q = a[k] + d[k] * (float)(i + 1) / (float)steps;
            lo[k] = (p < q ? p : q) - GAP;
            hi[k] = (p < q ? q : p) + GAP;
        }
        int m = slots_of(lo, hi, s);
        for (int j = 0; j < m; j++)
            for (uint32_t y = g_near_at[s[j]]; y < g_near_at[s[j] + 1]; y++) {
                const float* p = g_near[y].pos;
                int32_t o = g_near[y].at;
                if (!g_point[o].open || o == ia || o == ib || o == f->at[0] || o == f->at[1] || o == f->at[2] ||
                    (f->corners == 4 && o == f->at[3])) continue;
                float t = ((p[0] - a[0]) * d[0] + (p[1] - a[1]) * d[1] + (p[2] - a[2]) * d[2]) / len, off = 0;
                t = t < 0 ? 0 : t > 1 ? 1 : t;
                for (int k = 0; k < 3; k++) { float e = p[k] - a[k] - t * d[k]; off += e * e; }
                if (off > GAP * GAP) continue;
                int x = n;
                for (int k = 0; k < n; k++) if (out[k] == o) x = -1;
                if (x < 0 || n == ON_EDGE) continue;
                for (; x > 0 && where[x - 1] > t; x--) { out[x] = out[x - 1]; where[x] = where[x - 1]; }
                out[x] = o;
                where[x] = t;
                n++;
            }
    }
    return n;
}

/* Zaehlt mit, wo offene Kanten sind: beim Umbau einzelner Kacheln nur ringsum */
static int counts(const face_t* f, uint32_t first) {
    return !f->blend && !f->dead && (!first || f->rim_copy || g_changed[f->tile]);
}

/* Fuer die Flaechen ab first */
static int fill_gaps(uint32_t first, unsigned* count) {
    uint32_t bits = 10, faces = g_nface;
    while (1u << bits < 2 * g_ntri) bits++;
    uint32_t mask = (1u << bits) - 1;
    edge_t* e = calloc((size_t)1 << bits, sizeof *e);
    if (!e) return 0;
    for (uint32_t i = 0; i < faces; i++)
        for (uint32_t t = g_face[i].index; counts(&g_face[i], first) && t < g_face[i].index_end; t += 3)
            for (int k = 0; k < 3; k++) edge_of(e, mask, g_vert_at[g_tri[t + k]], g_vert_at[g_tri[t + (k + 1) % 3]])->n++;
    for (uint32_t i = 0; i < g_npoint; i++) g_point[i].open = 0;
    for (uint32_t k = 0; k <= mask; k++)
        if (e[k].n == 1 && e[k].a != e[k].b) g_point[e[k].a].open = g_point[e[k].b].open = 1;
    for (uint32_t i = first; i < faces; i++) {
        face_t* f = &g_face[i];
        f->rim = f->rim_end = g_ntri;
        f->rim_vert = f->rim_vert_end = g_nvert;
        if (f->blend) continue;
        for (uint32_t t = f->index; t < f->index_end; t++) {
            uint32_t two[2] = { g_tri[t], g_tri[t % 3 == 2 ? t - 2 : t + 1] };
            int32_t a = g_vert_at[two[0]], b = g_vert_at[two[1]];
            int32_t near_by[ON_EDGE];
            float at[ON_EDGE];
            int n = a != b && edge_of(e, mask, a, b)->n == 1 ? gap_beside(f, a, b, near_by, at) : 0;
            if (!n) continue;
            uint32_t need = (uint32_t)n + 2;
            if (!grow((void**)&g_vert, &g_capvert, g_nvert + need, sizeof *g_vert) ||
                !grow((void**)&g_vert_at, &g_capvert_at, g_nvert + need, sizeof *g_vert_at) ||
                !grow((void**)&g_tri, &g_captri, g_ntri + 3 * (uint32_t)n, sizeof *g_tri) ||
                !grow((void**)&g_mix, &g_capmix, g_nvert + need, sizeof *g_mix)) { free(e); return 0; }
            const rgl_mesh_vertex *p = &g_vert[two[0]], *q = &g_vert[two[1]];
            for (int k = 0; k < n + 2; k++) {           /* a, Ecken der Reihe nach, b */
                rgl_mesh_vertex* v = &g_vert[g_nvert + (uint32_t)k];
                float w = k == 0 ? 0 : k == n + 1 ? 1 : at[k - 1];
                g_vert_at[g_nvert + (uint32_t)k] = k == 0 ? a : k == n + 1 ? b : near_by[k - 1];
                *v = *p;
                memcpy(v->pos, g_point[g_vert_at[g_nvert + (uint32_t)k]].pos, sizeof v->pos);
                v->back += GAP_BACK;
                v->u = p->u + (q->u - p->u) * w;
                v->v = p->v + (q->v - p->v) * w;
                v->color = 0;
                for (int c = 0; c < 32; c += 8) {
                    float from = (float)(p->color >> c & 0xFFu), to = (float)(q->color >> c & 0xFFu);
                    v->color |= (uint32_t)(from + (to - from) * w + 0.5f) << c;
                }
                const mix_t *from = &g_mix[two[0]], *to = &g_mix[two[1]];
                mix_t* m = &g_mix[g_nvert + (uint32_t)k];
                m->half = from->half;
                for (int c = 0; c < 4; c++) m->w[c] = from->w[c] + (to->w[c] - from->w[c]) * w;
                if (k < 2) continue;
                g_tri[g_ntri++] = g_nvert;
                g_tri[g_ntri++] = g_nvert + (uint32_t)k - 1;
                g_tri[g_ntri++] = g_nvert + (uint32_t)k;
            }
            g_nvert += need;
            ++*count;
        }
        f->rim_end = g_ntri;
        f->rim_vert_end = g_nvert;
    }
    free(e);
    return 1;
}

/* Farbe einer Ecke im Netz aus den Farben der Flaeche */
static uint32_t blend_color(const uint32_t color[4], int corners, const mix_t* x) {
    uint32_t out = 0;
    float c[4] = { 0 };
    for (int k = 0; k < corners; k++) {
        if (x->w[k] == 1) return color[k];
        for (int a = 0; a < 4; a++) c[a] += x->w[k] * (float)(color[k] >> (8 * a) & 0xFFu);
    }
    for (int a = 0; a < 4; a++) out |= (uint32_t)(c[a] + 0.5f) << (8 * a);
    return out;
}

static uint32_t* g_group;           /* erste Flaeche je Kachel */
static uint32_t g_ngroup, g_capgroup;
static int mark_group(void) {
    if (!grow((void**)&g_group, &g_capgroup, g_ngroup + 1, sizeof *g_group)) return 0;
    g_group[g_ngroup++] = g_nface;
    return 1;
}

static double ms_since(int64_t from) {
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (double)(t.QuadPart - from) * 1000.0 / (double)f.QuadPart;
}

static int64_t ticks(void) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

/* Ist das Modell lesbar? Beim ersten Mal auch merken, woraus es besteht. */
static int model_ok(uint32_t no) {
    uint32_t model = G32(MODELS + 4 * no);
    if (g_used[no]) return g_used[no] == 1;
    g_used[no] = 2;
    if (readable(model, 12)) {
        uint32_t nt = G8(model), nq = G8(model + 1), pt = G32(model + 4), pq = G32(model + 8);
        if ((!nt || readable(pt, nt * TRI_SIZE)) && (!nq || readable(pq, nq * QUAD_SIZE)) &&
            remember(model, 12) && (!nt || remember(pt, nt * TRI_SIZE)) && (!nq || remember(pq, nq * QUAD_SIZE))) g_used[no] = 1;
    }
    if (g_used[no] == 2) fprintf(stderr, "[boden] Welt %u/%u: Modell %u (0x%08X) nicht lesbar\n", G32(WORLD_NOW), G32(STAGE_NOW), no, model);
    return g_used[no] == 1;
}

#define AROUND     4                /* so viele Kacheln weit ragen Modelle hinaus */

static uint32_t around(int tx, int tz) {
    const uint32_t* cells = GP(const uint32_t*, G32(MAP_CELLS));
    int w = (int)g_w, h = (int)G32(MAP_H);
    uint32_t sum = 0, upper = G32(MAP_UPPER) != 0;
    for (int z = tz - AROUND; z <= tz + AROUND; z++)
        for (int x = tx - AROUND; x <= tx + AROUND; x++) {
            if (x < 0 || z < 0 || x >= w || z >= h) continue;
            sum = (sum ^ (cells[2 * (z * w + x) + (int)upper] & SEEN_FORM)) * 0x01000193u + 1;
            sum ^= sum >> 15;
        }
    return sum;
}

/* Stossen die Flaechen zweier Zustaende aneinander (oder liegen fast)? */
static int touch(const state_t* a, const state_t* b) {
    for (int k = 0; k < 3; k++)
        if (a->lo[k] > b->hi[k] + GAP + 2 * SAME || b->lo[k] > a->hi[k] + GAP + 2 * SAME) return 0;
    return 1;
}

/* Unveraenderte Kacheln, die an diesen Zustand der Kachel stossen, vormerken */
static void mark_touching(int tx, int tz, int32_t state) {
    int w = (int)g_w, h = (int)G32(MAP_H);
    if (state < 0) return;
    for (int z = tz < AROUND ? 0 : tz - AROUND; z <= tz + AROUND && z < h; z++)
        for (int x = tx < AROUND ? 0 : tx - AROUND; x <= tx + AROUND && x < w; x++) {
            uint32_t i = (uint32_t)(z * w + x);
            if (!g_changed[i] && g_now[i] >= 0 && touch(&g_state[g_now[i]], &g_state[state])) g_changed[i] = 2;
        }
}

/* Flaechen des Modells no auf der Kachel tx,tz */
static int add_model(uint32_t no, int tx, int cy, int tz, int turn, uint32_t set) {
    uint32_t model = G32(MODELS + 4 * no);
    for (uint32_t i = 0; i < G8(model); i++)
        if (!add_face(G32(model + 4) + i * TRI_SIZE, 3, tx, cy, tz, turn, set)) return 0;
    for (uint32_t i = 0; i < G8(model + 1); i++)
        if (!add_face(G32(model + 8) + i * QUAD_SIZE, 4, tx, cy, tz, turn, set)) return 0;
    return 1;
}

/* Kachel in ihrem jetzigen Zustand: einen bekannten wieder einschalten oder
 * die Flaechen anhaengen */
static int add_tile(int tx, int tz) {
    uint32_t tile = (uint32_t)tz * g_w + (uint32_t)tx, va = G32(MAP_CELLS) + tile * 8, seen[2];
    uint32_t words[2] = { G32(va), G32(va + 4) }, cell = words[G32(MAP_UPPER) != 0], no = cell >> 22, near_by;
    int32_t was = g_now[tile], n;
    seen_of(words, G32(MAP_UPPER), seen);
    if (was >= 0) for (uint32_t i = g_state[was].from; i < g_state[was].to; i++) g_face[i].dead = 1;
    g_now[tile] = -1;
    if (!no || !model_ok(no)) return 1;
    near_by = around(tx, tz);
    for (n = g_first[tile]; n >= 0; n = g_state[n].next)
        if (!memcmp(g_state[n].key, seen, sizeof seen) && g_state[n].around == near_by) {
            for (uint32_t i = g_state[n].from; i < g_state[n].to; i++) g_face[i].dead = 0;
            g_now[tile] = n;
            return 1;
        }
    if (!grow((void**)&g_state, &g_capstate, g_nstate + 1, sizeof *g_state) || !mark_group()) return 0;
    n = (int32_t)g_nstate++;
    memcpy(g_state[n].key, seen, sizeof seen);
    g_state[n].around = near_by;
    g_state[n].from = g_nface;
    int cy = (int)(cell >> 4 & 0x3Fu) * 0x200, turn = (int)(cell >> 10 & 3);
    if (!add_model(no, tx, cy, tz, turn, seen[0] >> 3 & 1)) return 0;
    g_state[n].to = g_nface;
    for (int a = 0; a < 3; a++) {
        g_state[n].lo[a] = 1e9f;
        g_state[n].hi[a] = -1e9f;
        for (uint32_t i = g_state[n].from; i < g_nface; i++)
            for (int k = 0; k < g_face[i].corners; k++) {
                float q = g_point[g_face[i].at[k]].first[a];
                if (q < g_state[n].lo[a]) g_state[n].lo[a] = q;
                if (q > g_state[n].hi[a]) g_state[n].hi[a] = q;
            }
    }
    g_state[n].next = g_first[tile];
    g_first[tile] = g_now[tile] = n;
    return 1;
}

static void send_colors(void) {
    if (!grow((void**)&g_hue, &g_caphue, g_nvert, sizeof *g_hue)) return;
    for (uint32_t i = 0; i < g_nvert; i++) g_hue[i] = g_vert[i].color;
    rgl_mesh_colors(g_hue, (int)g_nvert);
}

static unsigned g_stacked, g_open;

static int new_chunk(uint32_t from) {
    if (g_nface == from) return 1;
    if (!grow((void**)&g_chunk, &g_capchunk, g_nchunk + 1, sizeof *g_chunk)) return 0;
    chunk_t* c = &g_chunk[g_nchunk++];
    for (int k = 0; k < 3; k++) { c->lo[k] = 1e9f; c->hi[k] = -1e9f; }
    c->from = from;
    c->to = g_nface;
    return 1;
}

/* Flaechen der Kacheln mit g_changed == which (0: alle) anhaengen, je Kartenteil zusammen */
static int add_tiles(int which) {
    int w = (int)g_w, h = (int)G32(MAP_H);
    for (int bz = 0; bz < h; bz += CHUNK)
        for (int bx = 0; bx < w; bx += CHUNK) {
            uint32_t from = g_nface;
            for (int tz = bz; tz < bz + CHUNK && tz < h; tz++)
                for (int tx = bx; tx < bx + CHUNK && tx < w; tx++)
                    if ((!which || g_changed[tz * w + tx] == which) && !add_tile(tx, tz)) return 0;
            if (!new_chunk(from)) return 0;
        }
    return 1;
}

/* ---- Kartenrand */
#define RIM        16               /* Kacheln nach aussen; gerechnet: 8 reichen fuer 21:9, 16 fuer 32:9 */
enum { NO_TILE, FLAT_TILE, OTHER_TILE, OUTSIDE };

static uint32_t cell_word(int x, int z) {
    return G32(G32(MAP_CELLS) + ((uint32_t)z * g_w + (uint32_t)x) * 8 + (G32(MAP_UPPER) ? 4 : 0));
}

/* Ein ebenes Modell, das seine Kachel ganz bedeckt? */
static int flat_model(uint32_t no) {
    int lo[3] = { 32767, 32767, 32767 }, hi[3] = { -32768, -32768, -32768 };
    if (!no || !model_ok(no)) return NO_TILE;
    uint32_t model = G32(MODELS + 4 * no), nt = G8(model), nq = G8(model + 1);
    if (!nt && !nq) return NO_TILE;
    for (uint32_t i = 0; i < nt + nq; i++) {
        uint32_t p = i < nt ? G32(model + 4) + i * TRI_SIZE : G32(model + 8) + (i - nt) * QUAD_SIZE;
        for (uint32_t k = 0; k < (i < nt ? 3u : 4u); k++)
            for (uint32_t a = 0; a < 3; a++) {
                int v = (int16_t)G16(p + 8 * k + 2 * a);
                if (v < lo[a]) lo[a] = v;
                if (v > hi[a]) hi[a] = v;
            }
    }
    return hi[1] - lo[1] <= 64 && hi[0] - lo[0] >= 2000 && hi[2] - lo[2] >= 2000 ? FLAT_TILE : OTHER_TILE;
}

/* Level, deren aeusserste Kacheln leer sind, obwohl der Boden weitergehen soll:
 * nur der Canyon. Ueberall sonst (Himmel, Schlucht, Lava, Schnee) gehoert die
 * Leere zum Level. */
static int open_ground(void) {
    uint32_t s = G32(STAGE_NOW);
    return G32(WORLD_NOW) == 5 && s >= 1 && s <= 4;
}

/* Den Boden ueber das Ende der Karte hinaus fortsetzen. Vorbild ist eine der
 * naechsten Kacheln am Rand, welche, entscheidet der Ort (sonst entstuenden
 * Streifen). Im Canyon ergeben erst 2x2 Kacheln ein Muster: ganze Bloecke. */
static int add_rim(void) {
    int w = (int)g_w, h = (int)G32(MAP_H), W = w + 2 * RIM, H = h + 2 * RIM, ring = 0, even = 0, ok = 0, nedge = 0, open = open_ground();
    int size = open ? 2 : 1;
    uint8_t* kind = malloc((size_t)W * (size_t)H);
    int32_t* todo = malloc((size_t)W * (size_t)H * sizeof *todo);
    if (!kind || !todo) goto done;
    memset(kind, OUTSIDE, (size_t)W * (size_t)H);
#define KIND(x, z) kind[((z) + RIM) * W + (x) + RIM]
    for (int z = 0; z < h; z++)
        for (int x = 0; x < w; x++) {
            KIND(x, z) = (uint8_t)flat_model(cell_word(x, z) >> 22);
            if (x && z && x < w - 1 && z < h - 1) continue;
            ring++;
            even += KIND(x, z) == FLAT_TILE;
        }
    ok = 1;
    if (!open && even * 100 < ring * 95) goto done;
    if (open) {                                 /* leere Kacheln, die mit dem Rand zusammenhaengen */
        int n = 0;
        for (int z = -1; z <= h; z++)
            for (int x = -1; x <= w; x++)
                if (x < 0 || z < 0 || x == w || z == h) todo[n++] = (z + RIM) * W + x + RIM;
        while (n) {
            int i = todo[--n];
            const int next[4] = { i - 1, i + 1, i - W, i + W };
            for (int k = 0; k < 4; k++)         /* aussen ist schon alles OUTSIDE, also bleibt i im Feld */
                if (kind[next[k]] == NO_TILE) { kind[next[k]] = OUTSIDE; todo[n++] = next[k]; }
        }
    }
    /* Vorbilder: eben, gleich hoch, neben dem Ende */
    for (int z = 0; z + size <= h; z += size)
        for (int x = 0; x + size <= w; x += size) {
            int use = 1, beside = 0;
            for (int k = 0; k < size * size; k++)
                use &= KIND(x + k % size, z + k / size) == FLAT_TILE && !((cell_word(x + k % size, z + k / size) ^ cell_word(x, z)) & 0x3F0u);
            for (int b = -1; use && b <= size; b++)
                for (int a = -1; a <= size; a++) beside |= KIND(x + a, z + b) == OUTSIDE;
            if (use && beside) todo[nedge++] = z * w + x;
        }
    for (int bz = -RIM; nedge && bz < h + RIM; bz += CHUNK)
        for (int bx = -RIM; bx < w + RIM; bx += CHUNK) {
            uint32_t from = g_nface;
            for (int z = bz; z < bz + CHUNK && z < h + RIM; z += size)
                for (int x = bx; x < bx + CHUNK && x < w + RIM; x += size) {
                    int any = 0, best = 0, least = 1 << 30, count = 0, pick;
                    for (int k = 0; k < size * size; k++)
                        any |= x + k % size < w + RIM && z + k / size < h + RIM && KIND(x + k % size, z + k / size) == OUTSIDE;
                    if (!any) continue;
                    for (int i = 0; i < nedge; i++) {
                        int a = todo[i] % w - x, b = todo[i] / w - z, d = a * a + b * b;
                        if (d < least) { least = d; best = todo[i]; }
                    }
#define LIKE(i) (abs(todo[i] % w - best % w) <= 4 * size && abs(todo[i] / w - best / w) <= 4 * size && \
                 !((cell_word(todo[i] % w, todo[i] / w) ^ cell_word(best % w, best / w)) & 0x3F0u))
                    for (int i = 0; i < nedge; i++) count += LIKE(i);
                    uint32_t mix = ((uint32_t)(x + 64) * 0x9E3779B1u) ^ ((uint32_t)(z + 64) * 0x85EBCA77u);
                    mix = (mix ^ mix >> 15) * 0x2C1B3C6Du;
                    pick = (int)((mix ^ mix >> 13) % (uint32_t)count);
                    for (int i = 0; i < nedge; i++)
                        if (LIKE(i) && !pick--) { best = todo[i]; break; }
#undef LIKE
                    for (int k = 0; k < size * size; k++) {
                        int a = k % size, b = k / size, fx = best % w + a, fz = best / w + b;
                        if (x + a >= w + RIM || z + b >= h + RIM || KIND(x + a, z + b) != OUTSIDE) continue;
                        uint32_t c = cell_word(fx, fz);
                        if (!mark_group()) { ok = 0; goto done; }
                        g_copy_of = fz * w + fx;
                        ok = add_model(c >> 22, x + a, (int)(c >> 4 & 0x3Fu) * 0x200, z + b, (int)(c >> 10 & 3),
                                       G32(G32(MAP_CELLS) + (uint32_t)g_copy_of * 8) >> 3 & 1);
                        g_copy_of = -1;
                        if (!ok) goto done;
                    }
                }
            if (!new_chunk(from)) { ok = 0; goto done; }
        }
#undef KIND
done:
    free(kind);
    free(todo);
    return ok;
}

/* Das Netz bauen oder um die geaenderten Kacheln erweitern */
static int lay(int all) {
    int w = (int)g_w, h = (int)G32(MAP_H);
    uint32_t face0 = g_nface, point0 = g_npoint, chunk0 = g_nchunk;
    g_ngroup = 0;
    g_stacked = g_open = 0;
    if (all) {
        if (!add_tiles(0)) return 0;
        uint32_t own = g_nface;
        if (tm_boden_rim && !add_rim()) return 0;
        if (g_nface > own) fprintf(stderr, "[boden] Kartenrand: %u Flaechen dazu\n", g_nface - own);
    } else {
        for (int k = 0; k < 2; k++) {           /* was am alten und was am neuen Zustand liegt */
            for (int i = 0; i < w * h; i++) if (g_changed[i] == 1) mark_touching(i % w, i / w, g_now[i]);
            if (!add_tiles(k ? 2 : 1)) return 0;
        }
        for (int i = 0; i < w * h; i++) {       /* ringsum zaehlen die offenen Kanten */
            if (g_changed[i] != 1 && g_changed[i] != 2) continue;
            int x = i % w, z = i / w;
            for (int b = z < AROUND ? 0 : z - AROUND; b <= z + AROUND && b < h; b++)
                for (int a = x < AROUND ? 0 : x - AROUND; a <= x + AROUND && a < w; a++)
                    if (!g_changed[b * w + a]) g_changed[b * w + a] = 3;
        }
    }
    if (g_nface == face0 && !all) return 1;
    if (!sort_points(point0)) return 0;
    memset(g_clear, 0, sizeof g_clear);
    for (uint32_t i = chunk0; i < g_nchunk; i++)
        for (uint32_t j = g_chunk[i].from; j < g_chunk[i].to; j++)
            if (!put_face(&g_face[j], &g_chunk[i])) return 0;
    for (uint32_t i = 0; i < g_ngroup; i++) g_stacked += levels(g_group[i], i + 1 < g_ngroup ? g_group[i + 1] : g_nface);
    if (!fill_gaps(face0, &g_open)) return 0;
    free(g_pick);
    free(g_sort);
    free(g_index);
    g_pick = malloc((g_nface + 1) * sizeof *g_pick);
    g_sort = malloc((g_nface + 1) * sizeof *g_sort);
    g_index = malloc((size_t)(g_ntri + 1) * sizeof *g_index);
    if (!g_pick || !g_sort || !g_index) return 0;
    rgl_mesh_upload(g_vert, (int)g_nvert);
    send_colors();
    return 1;
}

static int build(void) {
    int w = (int)G32(MAP_W), h = (int)G32(MAP_H);
    uint32_t cells = G32(MAP_CELLS);
    int64_t t0 = ticks();
    g_w = (uint32_t)w;
    g_upper = G32(MAP_UPPER) != 0;
    g_rim = tm_boden_rim;
    g_nface = g_nvert = g_ntri = g_npoint = g_nchunk = g_nspan = g_ncopy = g_nmove = g_nstate = 0;
    g_split = 0;
    memset(g_slot, 0xFF, sizeof g_slot);
    memset(g_used, 0, sizeof g_used);
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024 || !readable(cells, (uint32_t)(w * h) * 8)) return 0;
    if (!remember(cells, (uint32_t)(w * h) * 8) || !remember(MODELS, 4 * MODELS_N) ||
        !remember(LIGHT, LIGHT_LEN) || !remember(BRIGHT, 256)) return 0;
    size_t n = (size_t)w * (size_t)h;
    free(g_lit);
    free(g_now);
    free(g_first);
    free(g_changed);
    g_lit = calloc(n, sizeof *g_lit);
    g_now = malloc(n * sizeof *g_now);
    g_first = malloc(n * sizeof *g_first);
    g_changed = calloc(n, 1);
    if (!g_lit || !g_now || !g_first || !g_changed) return 0;
    memset(g_now, 0xFF, n * sizeof *g_now);
    memset(g_first, 0xFF, n * sizeof *g_first);
    if (!lay(1)) return 0;
    g_stat.built++;
    g_first_faces = g_nface;
    fprintf(stderr, "[boden] Welt %u/%u, Karte %dx%d: %u Flaechen, %u Dreiecke, %u Ecken aus %u Punkten, %u Kanten geteilt, %u an Luecken, %u liegen auf, %u bewegt, %u Teile, %.1f ms\n",
            G32(WORLD_NOW), G32(STAGE_NOW), w, h, g_nface, g_ntri / 3, g_nvert, g_npoint, g_split, g_open, g_stacked, g_nmove, g_nchunk, ms_since(t0));
    return 1;
}

/* Geaenderte Kacheln (g_changed) neu bauen */
static int patch(uint32_t count) {
    uint32_t face0 = g_nface;
    int64_t t0 = ticks();
    if (!lay(0)) return 0;
    double ms = ms_since(t0);
    g_stat.patch_ms += ms;
    if (g_stat.patched++ < 20)
        fprintf(stderr, "[boden] %u Kacheln geaendert, %u Flaechen dazu (jetzt %u), %.1f ms\n", count, g_nface - face0, g_nface, ms);
    return 1;
}

/* Neue Lichttabelle: Farben aller Ecken */
static void recolor(void) {
    int64_t t0 = ticks();
    int any = 0;
    for (uint32_t j = 0; j < g_nface; j++) {
        face_t* f = &g_face[j];
        uint32_t lit = G16(f->src + 12u * f->corners - 2), diff = 0;
        for (int k = 0; k < f->corners; k++) {
            uint32_t c = (f->color[k] & 0xFF000000u) | corner_color(G8(f->src + 8 * (uint32_t)k + 6), intensity(lit, f->corners, k), f->set, f->turn);
            diff |= c ^ f->color[k];
            f->color[k] = c;
        }
        if (!diff) continue;
        any = 1;
        uint32_t from[2] = { f->vert, f->rim_vert }, to[2] = { f->vert_end, f->rim_vert_end };
        for (int r = 0; r < 2; r++)
            for (uint32_t i = from[r]; i < to[r]; i++) g_vert[i].color = blend_color(f->color, f->corners, &g_mix[i]);
    }
    if (any) send_colors();
    g_stat.recolored++;
    g_stat.recolor_ms += ms_since(t0);
}

void tm_boden_report(void) {
    fprintf(stderr, "[boden] Welt %u/%u: %u gebaut, %u mal Kacheln (%.1f ms im Mittel), %u mal Farben (%.2f ms im Mittel)\n", G32(WORLD_NOW), G32(STAGE_NOW),
            g_stat.built, g_stat.patched, g_stat.patched ? g_stat.patch_ms / g_stat.patched : 0,
            g_stat.recolored, g_stat.recolored ? g_stat.recolor_ms / g_stat.recolored : 0);
    memset(&g_stat, 0, sizeof g_stat);
}

/* ------------------------------------------------------------ Auswahl */

static void camera(void) {
    rgl_mesh_view* v = &g_view;
    tm_steady_view(v->m, v->t);
    for (uint32_t k = 0; k < 3; k++) {
        v->eye[k] = (float)(int32_t)G32(CAM_POS + 4 * k);
        v->depth[k] = (float)(int16_t)G16(CAM_MATS + 2 * (6 + k)) / 4096.0f;
    }
    v->depth[3] = (float)(int32_t)G32(CAM_DIST);
    v->scale = 2.0f * (float)(int32_t)tm_focal(G32(FOCAL));
    v->cx = (float)(int32_t)tm_center_x(G32(CENTER_X));
    v->cy = (float)(int32_t)tm_center_y(G32(CENTER_Y));
}

/* Ort des Auges (Kamera im Nullpunkt), gemessen ab dem Kameraort des Spiels */
static int eye_of(float e[3]) {
    const float *m = g_view.m, *t = g_view.t;
    float c[9];
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 3; k++)
            c[3 * r + k] = m[3 * ((k + 1) % 3) + (r + 1) % 3] * m[3 * ((k + 2) % 3) + (r + 2) % 3] -
                           m[3 * ((k + 1) % 3) + (r + 2) % 3] * m[3 * ((k + 2) % 3) + (r + 1) % 3];
    float det = m[0] * c[0] + m[1] * c[3] + m[2] * c[6];
    if (fabsf(det) < 1e-12f) return 0;
    for (int r = 0; r < 3; r++) e[r] = -dot(c + 3 * r, t) / det + g_view.eye[r];
    return det > 0 ? 1 : -1;
}

/* Bildraender und Mindestabstand als Ebenen: a·p + b >= 0 ist drin (p ab eye) */
static void edges(float a[5][4]) {
    int w, h;
    rgl_target_size(&w, &h);
    const rgl_mesh_view* v = &g_view;
    float x[4], y[4], z[4];
    for (int k = 0; k < 4; k++) {
        float m0 = k < 3 ? v->m[k] : v->t[0], m1 = k < 3 ? v->m[3 + k] : v->t[1];
        z[k] = k < 3 ? v->m[6 + k] : v->t[2];
        x[k] = m0 * v->scale + (v->cx + 1.0f) * z[k];
        y[k] = m1 * v->scale + (v->cy + 1.0f) * z[k];
    }
    for (int k = 0; k < 4; k++) {
        a[0][k] = x[k];
        a[1][k] = (float)(w + 1) * z[k] - x[k];
        a[2][k] = y[k];
        a[3][k] = (float)(h + 1) * z[k] - y[k];
        a[4][k] = z[k];
    }
}

static int visible(const chunk_t* c, float a[5][4]) {
    for (int i = 0; i < 5; i++) {
        float s = a[i][3];
        for (int k = 0; k < 3; k++) s += a[i][k] * ((a[i][k] > 0 ? c->hi[k] : c->lo[k]) - g_view.eye[k]);
        if (s < 0) return 0;
    }
    return 1;
}

/* Vergleich im alten Fenster: alle Ecken naeher als der Beginn der Ausblendung */
static int in_window(const face_t* f) {
    float most = (float)(int16_t)G16(FADE_START);
    for (uint32_t i = f->vert; i < f->vert_end; i++)
        if (fabsf(g_vert[i].pos[0] - g_view.eye[0]) > most || fabsf(g_vert[i].pos[2] - g_view.eye[2]) > most) return 0;
    return 1;
}

/* ---- Lampen */

typedef struct { int32_t x, y, z; int intensity; uint32_t key[3]; int16_t ramp[64][3]; } lamp_t;
static lamp_t g_lamp[MAX_LAMPS];
static int g_nlamp;

/* Helligkeit nach Abstand, 64 Stufen zu 256 Einheiten, wie bei 0x44b7xx: innen
 * von der ersten zur zweiten Farbe, bis zum Rand auf 0 */
static void make_ramp(lamp_t* l) {
    int inner = 6 - ((int16_t)l->key[0] >> 11), outer = 6 - ((int16_t)(l->key[0] >> 16) >> 11);
    int n = inner > 0 ? 64 / inner : 0, all = outer > 0 ? 64 / outer : 0;
    memset(l->ramp, 0, sizeof l->ramp);
    for (int i = 0; i <= all && i < 64; i++)
        for (int k = 0; k < 3; k++) {
            int a = (int)(l->key[1] >> (8 * k) & 0xFFu), b = (int)(l->key[2] >> (8 * k) & 0xFFu);
            if (i > n) l->ramp[i][k] = (int16_t)(b * (((all - i) << 12) / (all - n)) >> 8);
            else {
                int w = n ? ((n - i) << 12) / n : 0;
                l->ramp[i][k] = (int16_t)((a * w >> 8) + (b * (0x1000 - w) >> 8));
            }
        }
}

/* Lichtquellen dieses Bildes und die Kacheln, die sie erreichen (0x448a30) */
static void lamps(void) {
    static int was;
    uint32_t w = g_w, h = G32(MAP_H);
    if (was) memset(g_lit, 0, (size_t)w * h * sizeof *g_lit);
    g_nlamp = was = 0;
    if (!(G32(LAMP_MODE) & 2)) return;
    for (uint32_t i = 0; i < G32(LAMP_COUNT) && i < MAX_LAMPS; i++) {
        uint32_t p = G32(LAMPS + 4 * i);
        if (!p || G16(p + 0x28) & 0x180 || !G16(p + 0x1C) || !G32(p + 0x10)) continue;
        lamp_t* l = &g_lamp[g_nlamp];
        uint32_t key[3] = { G32(p + 0x10), G32(p + 0x14) & 0xFFFFFFu, G32(p + 0x18) & 0xFFFFFFu };
        if (memcmp(key, l->key, sizeof key)) {
            memcpy(l->key, key, sizeof key);
            make_ramp(l);
        }
        l->x = (int32_t)G32(p);
        l->y = (int32_t)G32(p + 4);
        l->z = (int32_t)G32(p + 8);
        l->intensity = G16(p + 0x1C) & 0x1FFF;
        int32_t reach = (int16_t)G16(p + 0x12) + 0x600, far_ = reach + TILE;
        int32_t x0 = (l->x - far_) / TILE - 1, x1 = (l->x + far_) / TILE, z0 = (l->z - far_) / TILE - 1, z1 = (l->z + far_) / TILE;
        for (int32_t z = z0 < 0 ? 0 : z0; z <= z1 && z < (int32_t)h; z++)
            for (int32_t x = x0 < 0 ? 0 : x0; x <= x1 && x < (int32_t)w; x++) {
                int32_t a = abs((x + 1) * TILE - l->x), b = abs((z + 1) * TILE - l->z);
                int32_t most = a > b ? a : b, least = a > b ? b : a, q = ((least >> 1) + least) >> 2;
                if ((q >> 4) - (most >> 7) - (most >> 5) + q + most >= reach) continue;
                uint32_t cell = G32(G32(MAP_CELLS) + ((uint32_t)z * w + (uint32_t)x) * 8);
                if (G8(ZONES + (cell & 15u) * ZONE_SIZE) & 1) g_lit[(uint32_t)z * w + (uint32_t)x] |= 1ull << g_nlamp;
            }
        g_nlamp++;
        was = 1;
    }
}

static uint64_t lamps_on(const face_t* f) { return f->rim_copy ? 0 : g_lit[f->tile]; }

/* Farbe einer Ecke mit den Lampen ihrer Kachel */
static uint32_t lit_color(const face_t* f, int k) {
    uint32_t tx = f->tile % g_w, tz = f->tile / g_w, va = G32(MAP_CELLS) + f->tile * 8;
    uint32_t low = G32(va), cell = G32(MAP_UPPER) ? G32(va + 4) : low, c = f->color[k] >> 24;
    const int16_t* s = GP(const int16_t*, f->src + 8 * (uint32_t)k);
    int turn = (int)(cell >> 10 & 3), light = (int)intensity(G16(f->src + 12u * f->corners - 2), f->corners, k), sum[3];
    uint32_t from = light_at(G8(f->src + 8 * (uint32_t)k + 6), low >> 3 & 1, turn);
    for (uint32_t a = 0; a < 3; a++) sum[a] = (int16_t)G16(from + 2 * a) * light >> 12;
    uint64_t on = lamps_on(f);
    for (int i = 0; i < g_nlamp; i++) {
        if (!(on >> i & 1)) continue;
        const lamp_t* l = &g_lamp[i];
        int dx = (int16_t)((int32_t)(tx + 1) * TILE - l->x), dy = (int16_t)((int32_t)(cell >> 4 & 0x3Fu) * 0x200 - l->y);
        int dz = (int16_t)((int32_t)(tz + 1) * TILE - l->z);
        int x = abs(s[0] + (turn == 0 ? dx : turn == 1 ? dz : turn == 2 ? -dx : -dz)), y = abs(s[1] + dy);
        int z = abs(s[2] + (turn == 0 ? dz : turn == 1 ? -dx : turn == 2 ? -dz : dx));
        int most = x > y ? x : y;
        if (z > most) most = z;
        int q = (x + y + z - most) >> 2, d = (q >> 1) - (most >> 4) + q + most;
        if (d >= 0x4000) continue;
        for (int a = 0; a < 3; a++) sum[a] += l->ramp[d >> 8][a] * l->intensity >> 12;
    }
    for (int a = 0; a < 3; a++) c = c << 8 | bright(sum[a], 0x1000);
    return c;
}

/* Muss die Flaeche je Bild gerechnet werden? */
static int is_live(const face_t* f) { return f->move || lamps_on(f); }

/* Flaeche fuer dieses Bild rechnen: zwei Bereiche von Ecken in g_live.
 * at: wo sie dort beginnen */
static int make_live(const face_t* f, uint32_t at[2]) {
    static const uint8_t k_two[2][3] = { { 0, 1, 2 }, { 1, 3, 2 } };
    const move_t* m = f->move ? &g_move[f->move - 1] : NULL;
    const int flags = m ? m->flags : 0, moves = flags & (MOVE_SCROLL | MOVE_WAVE);
    uint32_t from[2] = { f->vert, f->rim_vert }, to[2] = { f->vert_end, f->rim_vert_end };
    uint8_t uv[2][4];
    uint32_t color[4];
    float clamp[2][4];
    int step = (int32_t)G32(WAVE_TIME) / 64;
    int shift = flags & MOVE_SCROLL ? (int16_t)G16(G32(SCROLL) + m->scroll * 0x28u + 0x1Au) : 0;
    if (!grow((void**)&g_live, &g_caplive, g_nlive + to[0] - from[0] + to[1] - from[1], sizeof *g_live)) return 0;
    for (int k = 0; k < f->corners; k++) {
        uint32_t w = (uint32_t)((f->uv[k][0] | f->uv[k][1] << 8) + shift);      /* ein Wort, wie im Original */
        uv[0][k] = (uint8_t)w;
        uv[1][k] = (uint8_t)(w >> 8);
        if (flags & MOVE_WAVE) {
            uv[0][k] = (uint8_t)(uv[0][k] + G8(WAVE + ((uint32_t)(m->x[k] / 200 + step) & 63u)));
            uv[1][k] = (uint8_t)(uv[1][k] + G8(WAVE + ((uint32_t)(m->z[k] / 200 + step) & 63u)));
        }
        color[k] = f->color[k];
        if (flags & MOVE_PULSE) {
            uint32_t light = intensity(G16(f->src + 12u * f->corners - 2), f->corners, k);
            color[k] >>= 24;
            for (uint32_t a = 0; a < 3; a++) color[k] = color[k] << 8 | bright((int16_t)G16(PULSE + 2 * a), light);
        } else if (lamps_on(f)) color[k] = lit_color(f, k);
    }
    for (int h = 0; moves && h < f->corners - 2; h++) {
        uint8_t u[3], v[3];
        for (int k = 0; k < 3; k++) { u[k] = uv[0][k_two[h][k]]; v[k] = uv[1][k_two[h][k]]; }
        tile_rect(u, v, clamp[h]);
    }
    for (int r = 0; r < 2; r++) {
        at[r] = g_nlive;
        for (uint32_t i = from[r]; i < to[r]; i++) {
            const mix_t* x = &g_mix[i];
            rgl_mesh_vertex* o = &g_live[g_nlive++];
            float u = 0, v = 0;
            *o = g_vert[i];
            o->color = blend_color(color, f->corners, x);
            if (!moves) continue;
            for (int k = 0; k < f->corners; k++) {
                u += x->w[k] * (float)uv[0][k];
                v += x->w[k] * (float)uv[1][k];
            }
            o->u = (u + 0.1f) / 256.0f;
            o->v = (v + 0.1f) / 256.0f;
            memcpy(o->clamp, clamp[x->half], sizeof o->clamp);
        }
    }
    return 1;
}

static void add_part(uint32_t face) {
    const face_t* f = &g_face[face];
    uint32_t at[2];
    const int live = is_live(f);
    if (live && !make_live(f, at)) return;
    int p = g_npart - 1;
    if (p < 0 || g_part_tex[p] != f->page || g_part_blend[p] != f->blend || g_part[p].moving != live) {
        if (g_npart == (int)(sizeof g_part / sizeof g_part[0])) return;
        p = g_npart++;
        memset(&g_part[p], 0, sizeof g_part[p]);
        g_part[p].first = (int)g_nindex;
        g_part[p].moving = live;
        g_part_tex[p] = f->page;
        g_part_blend[p] = f->blend;
    }
    uint32_t n = f->index_end - f->index, r = f->rim_end - f->rim;
    memcpy(g_index + g_nindex, g_tri + f->index, n * sizeof *g_index);
    memcpy(g_index + g_nindex + n, g_tri + f->rim, r * sizeof *g_index);
    if (live) {
        for (uint32_t i = 0; i < n; i++) g_index[g_nindex + i] += at[0] - f->vert;
        for (uint32_t i = n; i < n + r; i++) g_index[g_nindex + i] += at[1] - f->rim_vert;
    }
    g_nindex += n + r;
    g_part[p].n += (int)(n + r);
}

#define PAGE_OF(i) (2 * g_face[i].page + is_live(&g_face[i]))

static void choose(void) {
    static uint32_t start[BUCKETS + 1], page_at[2 * MAX_PAGE + 1];  /* je Seite: feste, dann bewegte */
    float a[5][4], e[3];
    uint32_t n = 0;
    g_nindex = g_nlive = 0;
    g_nsolid = g_npart = g_sent = 0;
    int way = eye_of(e);
    if (!way) return;
    edges(a);
    lamps();
    const float base = g_view.depth[3] - dot(g_view.depth, g_view.eye);
    memset(start, 0, sizeof start);
    memset(page_at, 0, sizeof page_at);
    for (uint32_t i = 0; i < g_nchunk; i++) {
        if (!visible(&g_chunk[i], a)) continue;
        for (uint32_t j = g_chunk[i].from; j < g_chunk[i].to; j++) {
            const face_t* f = &g_face[j];
            if (f->dead) continue;
            if ((f->d[0] - dot(f->n[0], e)) * (float)way <= 0 && (f->d[1] - dot(f->n[1], e)) * (float)way <= 0) continue;
            float at = (dot(g_view.depth, f->mid) + base) / BUCKET;
            if (at < NEAREST || (g_window && !in_window(f))) continue;
            g_pick[n].face = j;
            g_pick[n].bucket = (uint16_t)(at < BUCKETS - 1 ? at : BUCKETS - 1);
            start[g_pick[n++].bucket + 1]++;
        }
    }
    for (int i = 0; i < BUCKETS; i++) start[i + 1] += start[i];
    for (uint32_t i = 0; i < n; i++) {                  /* nah nach fern */
        g_sort[start[g_pick[i].bucket]++] = g_pick[i];
        if (!g_face[g_pick[i].face].blend) page_at[PAGE_OF(g_pick[i].face) + 1]++;
    }
    for (int i = 0; i < 2 * MAX_PAGE; i++) page_at[i + 1] += page_at[i];
    uint32_t solid = page_at[2 * MAX_PAGE];
    for (uint32_t i = 0; i < n; i++)
        if (!g_face[g_sort[i].face].blend) g_pick[page_at[PAGE_OF(g_sort[i].face)]++] = g_sort[i];
    for (uint32_t i = 0; i < solid; i++) add_part(g_pick[i].face);
    g_nsolid = g_npart;
    for (uint32_t i = n; i-- > 0;)
        if (g_face[g_sort[i].face].blend) add_part(g_sort[i].face);
}

/* ------------------------------------------------------------ je Bild */

/* Karte, Modelle und Licht wie im Spiel; 0: Netz fehlt */
static int keep_up(void) {
    int what = compare();
    /* Sehr viele Zustaende gesammelt: neu anfangen, damit der Speicher nicht waechst */
    if (what != NEW_MAP && g_nface > 4 * g_first_faces + 4096) what = NEW_MAP;
    if (what != NEW_MAP) {
        uint32_t n = changed_cells();
        if (n && !patch(n)) return g_nspan = 0;
        if (what == NEW_LIGHT) recolor();
        return 1;
    }
    /* Doppelte Vierecke gleich ausblenden: Sonst kommen die Modelle erst nach
     * diesem Bild an die Reihe, und das Netz entstuende zweimal */
    tm_tile_tick();
    return build() || (g_nspan = 0);
}

/* Pruefhilfe: das Netz in Zahlen */
typedef struct { uint32_t faces, triangles, rims, open; double area; } sum_t;
static sum_t sum_up(void) {
    sum_t s = { 0 };
    uint32_t bits = 10;
    while (1u << bits < 2 * g_ntri) bits++;
    uint32_t mask = (1u << bits) - 1;
    edge_t* e = calloc((size_t)1 << bits, sizeof *e);
    if (!e) return s;
    for (uint32_t i = 0; i < g_nface; i++) {
        const face_t* f = &g_face[i];
        if (f->dead) continue;
        s.faces++;
        s.triangles += (f->index_end - f->index) / 3;
        s.rims += (f->rim_end - f->rim) / 3;
        for (uint32_t t = f->rim; t < f->rim_end; t += 3) {
            const float *a = g_vert[g_tri[t]].pos, *b = g_vert[g_tri[t + 1]].pos, *c = g_vert[g_tri[t + 2]].pos;
            float n[3];
            for (int k = 0; k < 3; k++) {
                int x = (k + 1) % 3, y = (k + 2) % 3;
                n[k] = (b[x] - a[x]) * (c[y] - a[y]) - (b[y] - a[y]) * (c[x] - a[x]);
            }
            s.area += sqrt(dot(n, n)) / 2;
        }
        for (uint32_t t = f->index; !f->blend && t < f->index_end; t += 3)
            for (int k = 0; k < 3; k++) edge_of(e, mask, g_vert_at[g_tri[t + k]], g_vert_at[g_tri[t + (k + 1) % 3]])->n++;
    }
    for (uint32_t k = 0; k <= mask; k++) s.open += e[k].n == 1 && e[k].a != e[k].b;
    free(e);
    return s;
}

static int same_sum(const char* name, const char* what, sum_t a, sum_t b) {
    int ok = a.faces == b.faces && a.triangles == b.triangles && a.rims == b.rims && a.open == b.open && fabs(a.area - b.area) <= 0.01 * b.area + 1000;
    if (!ok) fprintf(stderr, "[boden] %s, %s: %u/%u Flaechen, %u/%u Dreiecke, %u/%u Fuellung, %u/%u offene Kanten, %.0f/%.0f Inhalt der Fuellung\n",
                     name, what, a.faces, b.faces, a.triangles, b.triangles, a.rims, b.rims, a.open, b.open, a.area, b.area);
    return ok;
}

/* Nach einer Aenderung der Karte: Ist das umgebaute Netz dasselbe wie ein neues?
 * was, upper: Kacheln und Ebene vor der Aenderung. Die Karte des Spiels ist danach wie zuvor. */
void tm_boden_check(const char* name, const void* was, uint32_t upper) {
    if (!g_nspan) return;
    void* cells = GP(void*, g_span[0].va);
    uint32_t len = g_span[0].len, upper_now = G32(MAP_UPPER);
    uint8_t* now = malloc(len);
    if (!now) return;
    memcpy(now, cells, len);
    memcpy(cells, was, len);
    G32(MAP_UPPER) = upper;
    if (keep_up()) {
        sum_t before = sum_up(), after, back, fresh;
        memcpy(cells, now, len);
        G32(MAP_UPPER) = upper_now;
        keep_up();
        after = sum_up();
        memcpy(cells, was, len);
        G32(MAP_UPPER) = upper;
        keep_up();
        back = sum_up();
        memcpy(cells, now, len);
        G32(MAP_UPPER) = upper_now;
        build();
        fresh = sum_up();
        int ok = same_sum(name, "zurueck gegen vorher", back, before);
        ok &= same_sum(name, "umgebaut gegen neu", after, fresh);
        if (ok) fprintf(stderr, "[boden] %s: gleich\n", name);
    }
    memcpy(cells, now, len);
    G32(MAP_UPPER) = upper_now;
    free(now);
}

uint32_t tm_boden_rows(uint32_t rows) {
    g_ready = 0;
    g_from = g_to = G32(PRIM_NEXT);
    /* Ohne ruhige Eckpunkte sitzt alles andere auf ganzen Bildpunkten */
    int use = (tm_boden_on || g_both) && (tm_steady_on || tm_stadt_on()) && tm_dx7_depth && rgl_ready() && keep_up();
    /* Beim Vergleich soll das Original aussehen wie sonst */
    if (!tm_stadt_on()) tm_steady_play(use && !g_both);
    if (!use) return rows;
    camera();
    choose();
    g_ready = 1;
    return g_both ? rows : 0;
}

/* Im Menueflug laufen alle Figuren mit. Im Spiel wuerde das Gegner wecken, dort
 * zeichnet fern.c die fernen nur. */
int tm_boden_far(void) { return g_ready && !g_window && !g_few && tm_stadt_on(); }
int tm_boden_play(void) { return g_ready && !g_window && !g_few && !tm_stadt_on(); }

void tm_boden_done(void) { g_to = G32(PRIM_NEXT); }

/* Kacheln des Originals aus der Tiefenliste nehmen: alle, wenn der neue Boden
 * sie zeichnet, sonst (Vergleich im Fenster) nur die ausgeblendeten. */
static void unlink_tiles(int all) {
    uint32_t e = TABLE + TABLE_LEN * (G32(TABLE_NO) + 1) - 16, next;
    if (g_from == g_to) return;
    while ((next = G32(e)) != 0) {
        if (next >= g_from && next < g_to && (all || G8(next + 7) & 0x10)) G32(e) = G32(next);
        else e = next;
    }
}

void tm_boden_begin(void) {
    /* Fehlen die Kacheln des Originals in der Liste, zaehlt der Schalter erst ab
     * dem naechsten Bild (die Taste kommt zwischen Auswahl und Zeichnen an) */
    /* Laden (auch F12, zwischen Auswahl und Zeichnen) leert Liste und Pool: Die
     * Auswahl gehoert dann zu einer Karte, die es nicht mehr gibt */
    if (g_ready && G32(PRIM_NEXT) < g_to) {
        g_ready = 0;
        fprintf(stderr, "[boden] Auswahl verworfen: neue Karte geladen\n");
    }
    g_due = g_ready && (tm_boden_on || !g_both) ? 3 : 0;
    if (g_ready && g_both && (g_due || g_window)) unlink_tiles(g_due != 0);
}

static void draw(int from, int to) {
    if (!g_sent) rgl_mesh_frame(g_index, (int)g_nindex, g_live, (int)g_nlive);
    g_sent = 1;
    for (int i = from; i < to; i++) {
        uint32_t page = g_part_tex[i], b = g_part_blend[i], tex = 0;
        if (page < G32(PAGE_COUNT)) tex = G32(G32(PAGES) + page * 0x34u + 0x30u);
        tm_dx7_mesh_state(&g_part[i].s, tex, b ? G32(BLEND_SRC + 4 * (b - 1)) : 0, b ? G32(BLEND_DST + 4 * (b - 1)) : 0);
    }
    g_view.clamp = tm_dx7_tile_clamp;
    rgl_mesh_draw(&g_view, g_part + from, to - from);
}

void tm_boden_before(const rgl_state* s) {
    if (!g_due || !s->zenable || s->zfunc == RGL_CMP_ALWAYS) return;
    int due = g_due;
    g_due = s->blend ? 0 : due & 2;
    if (due & 1) draw(0, g_nsolid);
    if (due & 2 && s->blend) draw(g_nsolid, g_npart);
}

void tm_boden_forget(void) { g_ready = 0; }

void tm_boden_end(void) {
    int due = g_due;
    g_due = 0;
    if (due & 1) draw(0, g_nsolid);
    if (due & 2) draw(g_nsolid, g_npart);
}
