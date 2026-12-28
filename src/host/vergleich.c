/*
 * Pruefwerkzeug fuer den Umbau der Weltdarstellung (vergleich.h).
 *
 * Bildvergleich: Ein Bild des Spiels steht vollstaendig in der Tiefenliste.
 * FUN_00530e60 wandelt sie um und zeichnet sie; der Lauf haengt nur vom
 * Speicher des Spiels und den Zustaenden des Geraets ab. Beides wird vorher
 * gemerkt und vor jeder Wiederholung zurueckgesetzt. So entsteht derselbe
 * Augenblick mehrmals, ohne dass die Uhr eine Rolle spielt.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vergleich.h"
#include "boden.h"
#include "dx7.h"
#include "guest.h"
#include "hcom.h"
#include "menu.h"
#include "perf.h"
#include "persp.h"
#include "rgl.h"
#include "shot.h"
#include "view.h"

#define DATA_FROM 0x00558000u      /* .data (mit BSS), .idata, _GMDATA */
#define DATA_TO   0x0150C000u
#define PAGE      4096u
#define DRAW_LIST 0x00530E60u
#define POOL      0x00598B54u
#define PRIM_NEXT 0x0059DE10u
#define TABLE     0x00795840u      /* Tiefenlisten: je 1024 Eintraege zu 16 Byte */
#define TABLE_LEN 0x00004000u
#define TABLE_NO  0x0059CB1Cu      /* welche gerade gefuellt wird */

static uint8_t *g_data, *g_pool;    /* Stand vor dem Zeichnen */
static double g_now;                /* Zeitpunkt aus der Liste, 0 = keiner */
static int g_end;                   /* nach dem naechsten Vergleich beenden */
static char g_want[32], g_name[32]; /* Rundreise: Vergleich im naechsten Bild; Name der Bilder */
static int g_busy;

static int due(const char** list, const char* env, double* at) {
    if (!*list && !(*list = getenv(env))) *list = "";
    if (!**list) return 0;
    double s = strtod(*list, NULL);
    if (tm_test_ms() < (unsigned)(s * 1000.0)) return 0;
    const char* c = strchr(*list, ',');
    *list = c ? c + 1 : "";
    *at = s;
    return 1;
}

static int keep(void) {
    if (!g_data) g_data = malloc(DATA_TO - DATA_FROM);
    if (!g_data) return 0;
    memcpy(g_data, GP(void*, DATA_FROM), DATA_TO - DATA_FROM);
    return 1;
}

static void put_back(void) {
    uint8_t* to = GP(uint8_t*, DATA_FROM);
    for (uint32_t o = 0; o < DATA_TO - DATA_FROM; o += PAGE)
        if (memcmp(to + o, g_data + o, PAGE)) memcpy(to + o, g_data + o, PAGE);
}

/* ------------------------------------------------------------ Teststellen */

#define START_PTR 0x007FD55Cu       /* Eintrag in der Abschnittsliste, fuer "Neues Spiel" */
#define LEVELS    0x00563C90u       /* je 8 Byte: Name, Welt, Abschnitt, Stufe */
#define MOVIES    0x00564B14u
#define MAP_UPPER 0x0059D7A8u      /* Ebene der Karte, siehe boden.c */
#define PLAYER    0x0059142Cu
#define CAM_ANGLE 0x00598AB0u

/* TM_START=Welt/Abschnitt: "Neues Spiel" beginnt dort, ohne Film. Der Eintrag
 * des Spiels bleibt, nur mit anderem Ort: Dahinter stehen Anfangsstufe (+6) und
 * Gegenstaende, die der Levelliste fehlen (Stufe 0 gab einen Helden mit -1 HP). */
void tm_test_start(void) {
    unsigned w, s;
    const char* v = getenv("TM_START");
    if (!v || sscanf(v, "%u/%u", &w, &s) != 2) return;
    for (uint32_t e = LEVELS; G32(e); e += 8)
        if (G8(e + 4) == w && G8(e + 5) == s) {
            uint32_t n = G32(START_PTR);
            if (!n || n == e) { fprintf(stderr, "[start] kein Eintrag\n"); return; }
            G8(n + 4) = (uint8_t)w;
            G8(n + 5) = (uint8_t)s;
            fprintf(stderr, "[start] %u/%u Stufe %u\n", w, s, G8(n + 6));
            G32(MOVIES) = 0;
            return;
        }
}

/* TM_ORT=x,z[,Grad];...: der Held steht je 2 s an diesen Stellen (Kacheln),
 * ab dem ersten Bild im Level. Vor der Kamera des Spiels aufrufen. */
void tm_test_place(void) {
    static const char* list;
    static int last = -1;
    static DWORD first;
    if (!list && !(list = getenv("TM_ORT"))) list = "";
    uint32_t p = G32(PLAYER);
    if (!*list || !p) return;
    if (!first) first = GetTickCount();
    DWORD t = GetTickCount() - first;
    int want = (int)(t / 2000), i = 0;
    /* TM_ORT_BILD=1: je Ort ein Bild vgl_ort_<Nummer>_a.ppm, nach dem letzten Ende */
    static int seen = -1;
    if (last >= 0 && seen != last && t % 2000 > 1500 && getenv("TM_ORT_BILD")) {
        seen = last;
        snprintf(g_want, sizeof g_want, "ort_%d", last);
        const char* q = list;
        for (int k = 0; q && k <= last; k++) if ((q = strchr(q, ';')) != NULL) q++;
        g_end = !q;
        return;
    }
    const char* s = list;
    for (const char* q; i < want && (q = strchr(s, ';')) != NULL; i++) s = q + 1;
    float x, z, deg;
    int n = sscanf(s, "%f,%f,%f", &x, &z, &deg);
    if (n < 2 || i == last) return;
    last = i;
    int w = (int)G32(0x0055F418u), h = (int)G32(0x0055F41Cu), tx = (int)x, tz = (int)z;
    if (tx < 0 || tz < 0 || tx >= w || tz >= h) return;
    G32(p + 0x20) = (uint32_t)(int32_t)(x * 2048);
    G32(p + 0x24) = (G32(G32(0x0059D7A4u) + (uint32_t)(tz * w + tx) * 8 + 4) >> 4 & 0x3Fu) * 0x200u;
    G32(p + 0x28) = (uint32_t)(int32_t)(z * 2048);
    if (n > 2) G32(CAM_ANGLE) = (uint32_t)(int32_t)(deg / 360 * 4096) & 0xFFFu;
    fprintf(stderr, "[ort] %d: %.1f,%.1f\n", i, x, z);
}

/* TM_RUNDE=1/1,2/4,...: nacheinander in diese Abschnitte, durch den Tuerwechsel
 * des Spiels (0x40257C: Welt, Abschnitt, Startpunkt, Richtung; -1 = wie bisher).
 * In jedem vier Vergleiche, die Kamera je ein Viertel weiter, danach jede Liste
 * von Kartenaenderungen (Tueren, Bruecken: 0x446910) einmal und ein fuenfter. */
#define MAP_SWAPS  0x0059D828u      /* je 0x28 Byte: Name, +0x20 Anzahl Kacheln */
#define MAP_NSWAPS 0x0059D82Cu

#define MUTEX_NAME 0x005645E4u

/* Held in das Kartenstueck k von 3x3: zur bebauten Kachel naechst der Mitte */
static int go_to(int k) {
    int w = (int)G32(0x0055F418u), h = (int)G32(0x0055F41Cu), cx = w * (2 * (k % 3) + 1) / 6, cz = h * (2 * (k / 3) + 1) / 6, best = -1, least = 1 << 30;
    uint32_t cells = G32(0x0059D7A4u), p = G32(PLAYER);
    for (int i = 0; i < w * h; i++) {
        int x = i % w - cx, z = i / w - cz, d = x * x + z * z;
        if (!(G32(cells + (uint32_t)i * 8) >> 22) || d >= least || abs(x) > w / 6 || abs(z) > h / 6) continue;
        least = d;
        best = i;
    }
    if (best < 0) return 0;
    G32(p + 0x20) = (uint32_t)((best % w + 1) * 2048);
    G32(p + 0x24) = (G32(cells + (uint32_t)best * 8 + 4) >> 4 & 0x3Fu) * 0x200u;
    G32(p + 0x28) = (uint32_t)((best / w + 1) * 2048);
    G32(CAM_ANGLE) = (uint32_t)(k * 1024 + 512) & 0xFFFu;
    fprintf(stderr, "[runde] Ort %d: %d,%d\n", k, best % w, best / w);
    return 1;
}

#define IN_FRONT   0x0055B7B0u     /* WM_ACTIVATEAPP; 0: das Spiel wartet */

static int g_awake;

/* Nur hier, nach dem Abholen der Meldungen: Mitten im Bild wuerde das Spiel eine
 * Zeichenliste, die es nicht gezeichnet hat, ein zweites Mal fuellen (Schleife) */
void tm_test_awake(void) {
    if (g_awake) G32(IN_FRONT) = 1;
}

/* Rundreisen duerfen nebeneinander laufen: eigener Name fuer die Sperre des
 * Spiels gegen einen zweiten Start (0x44FC61), und weiter ohne Fokus */
void tm_test_init(void) {
    if (!getenv("TM_RUNDE")) return;
    g_awake = 1;
    snprintf(GP(char*, MUTEX_NAME), 8, "T%u", (unsigned)(GetTickCount() % 1000000));
}

void tm_test_tour(void) {
    static const char* list;
    static unsigned w, s;
    static int step, asked;
    static DWORD from;
    if (!list && !(list = getenv("TM_RUNDE"))) list = "";
    if (!*list && !asked) return;
    DWORD now = GetTickCount(), t = now - from;
    if (!asked) {
        if (sscanf(list, "%u/%u", &w, &s) != 2) { list = ""; return; }
        const char* c = strchr(list, ',');
        list = c ? c + 1 : "";
        fprintf(stderr, "[runde] nach %u/%u\n", w, s);
        uint32_t to[4] = { w, s, 0, 0 };
        if (G32(0x00563C6Cu) != w || G32(0x00563C70u) != s) tm_menu_call(0x0040257Cu, 4, to);
        asked = 1;
        step = 0;
        from = now;
        return;
    }
    if (!step) {                            /* angekommen? */
        if (G32(0x00563C6Cu) == w && G32(0x00563C70u) == s && t > 1000 && G32(PLAYER)) { step = 1; from = now; }
        else if (t > 15000) { fprintf(stderr, "[runde] %u/%u nicht erreicht\n", w, s); asked = 0; }
        return;
    }
    const char* halt = getenv("TM_RUNDE_HALT");
    if (halt && !*list) {                   /* zum Messen im letzten Abschnitt bleiben; 2: Licht aendert sich je Bild */
        for (uint32_t i = 0; *halt == '2' && i < 512; i++) G16(0x0097D180u + i * 8) ^= 0x40;
        if (now - from > 5000) { from = now; tm_boden_report(); }
        return;
    }
    if (getenv("TM_RUNDE_ORTE")) {          /* neun Orte statt vier Blickrichtungen */
        static int placed;
        if (placed != step) {
            placed = step;
            from = now;
            if (step < 10 && !go_to(step - 1)) { step++; return; }
        }
        if (step < 10) {
            if (now - from < 700) return;
            snprintf(g_want, sizeof g_want, "%u_%u_%d", w, s, step++);
            return;
        }
        if (now - from < 100) return;
        placed = 0;
        step = 7;
    }
    if (step < 7 && t < 500) return;
    if (getenv("TM_RUNDE_UMBAU")) {         /* keine Bilder: jede Aenderungsliste, umgebaut gegen neu gebaut */
        size_t len = (size_t)G32(0x0055F418u) * G32(0x0055F41Cu) * 8;
        void *cells = GP(void*, G32(0x0059D7A4u)), *was = malloc(len);
        for (uint32_t i = 0; was && i < G32(MAP_NSWAPS); i++) {
            uint32_t name = G32(MAP_SWAPS) + i * 0x28;
            char text[33];
            snprintf(text, sizeof text, "%.32s", GP(const char*, name));
            memcpy(was, cells, len);
            tm_menu_call(0x00402090u, 1, &name);
            if (memcmp(was, cells, len)) tm_boden_check(text, was, G32(MAP_UPPER));
        }
        if (was) {                          /* die andere Ebene der Karte */
            uint32_t upper = G32(MAP_UPPER);
            memcpy(was, cells, len);
            G32(MAP_UPPER) = !upper;
            tm_boden_check("Ebene", was, upper);
            G32(MAP_UPPER) = upper;
        }
        free(was);
        step = 7;
    }
    from = now;
    if (step <= 4) {
        snprintf(g_want, sizeof g_want, "%u_%u_%c", w, s, "abcd"[step - 1]);
    } else if (step == 5) {
        for (uint32_t i = 0; i < G32(MAP_NSWAPS); i++) {
            uint32_t name = G32(MAP_SWAPS) + i * 0x28;
            fprintf(stderr, "[runde] Kacheln %.32s: %u\n", GP(const char*, name), G32(name + 0x20));
            tm_menu_call(0x00402090u, 1, &name);
        }
        /* und ein anderes Licht: Tabellen 0x97D180, je 3 int16 */
        for (uint32_t i = 0; i < 512; i++) G16(0x0097D180u + i * 8) = (uint16_t)((int16_t)G16(0x0097D180u + i * 8) / 2);
    } else if (step == 6) snprintf(g_want, sizeof g_want, "%u_%u_e", w, s);
    else {
        tm_boden_report();
        asked = 0;
        if (!*list) { fprintf(stderr, "[runde] fertig\n"); fflush(stderr); _Exit(0); }
    }
    step++;
    if (step >= 2 && step <= 4) G32(CAM_ANGLE) = (G32(CAM_ANGLE) + 1024) & 0xFFFu;
}

/* ------------------------------------------------------------ Bildvergleich */

static int* setting(const char** name) {
    static const char* what;
    if (!what && !(what = getenv("TM_VERGLEICH_WAS"))) what = "tiefe";
    *name = what;
    if (!strcmp(what, "tiefe")) return &tm_dx7_depth;
    if (!strcmp(what, "sammeln")) return &rgl_queue;
    if (!strcmp(what, "kanten")) return &tm_dx7_tile_clamp;
    if (!strcmp(what, "perspektive")) return &tm_persp_on;
    if (!strcmp(what, "boden")) return &tm_boden_on;
    if (!strcmp(what, "glatt")) return &rgl_smooth;
    if (!strcmp(what, "laub")) return &rgl_cover;
    if (!strcmp(what, "texturen")) return &rgl_many;
    return NULL;
}

int tm_vergleich_on(void) { return g_busy; }

void tm_vergleich_before(void) {
    static const char* list;
    double s;
    g_now = 0;
    g_name[0] = 0;
    if (g_want[0]) {
        memcpy(g_name, g_want, sizeof g_name);
        g_want[0] = 0;
        s = tm_test_ms() / 1000.0;
    } else if (!due(&list, "TM_VERGLEICH", &s)) return;
    if (!g_pool) g_pool = malloc(TM_VIEW_POOL);
    if (!g_pool || !keep()) return;
    memcpy(g_pool, GP(void*, G32(POOL)), TM_VIEW_POOL);
    tm_dx7_state_keep();
    g_now = s > 0 ? s : 0.001;
    if (!g_name[0]) snprintf(g_name, sizeof g_name, "%g", g_now);
}

static uint32_t* pass(uint32_t arg, const char* tag, int w, int h) {
    put_back();
    memcpy(GP(void*, G32(POOL)), g_pool, TM_VIEW_POOL);
    tm_dx7_state_back();
    /* Violett zeigt Stellen, die niemand uebermalt */
    rgl_clear(0, 0, w, h, 1, 1, tag ? 0xFFFF00FFu : 0xFF000000u, 1.0f);
    tm_boden_begin();
    tm_menu_call(DRAW_LIST, 1, &arg);
    tm_boden_end();
    if (!tag) return NULL;
    uint32_t* px = malloc((size_t)w * h * 4);
    if (!px) return NULL;
    rgl_read(px, w);
    char name[1024];
    const char* dir = getenv("TM_SHOT_DIR");
    snprintf(name, sizeof name, "%s/vgl_%s_%s.ppm", dir ? dir : ".", g_name, tag);
    FILE* f = fopen(name, "wb");
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", w, h);
        for (size_t i = 0; i < (size_t)w * h; i++) {
            uint8_t c[3] = { (uint8_t)(px[i] >> 16), (uint8_t)(px[i] >> 8), (uint8_t)px[i] };
            fwrite(c, 1, 3, f);
        }
        fclose(f);
    }
    return px;
}

static void count(const char* what, const uint32_t* a, const uint32_t* b, size_t n) {
    size_t any = 0, more = 0;
    int most = 0;
    if (!a || !b) return;
    for (size_t i = 0; i < n; i++) {
        int d = 0;
        for (int k = 0; k < 24; k += 8) {
            int e = abs((int)(a[i] >> k & 255) - (int)(b[i] >> k & 255));
            if (e > d) d = e;
        }
        any += d != 0;
        more += d > 8;
        if (d > most) most = d;
    }
    fprintf(stderr, "[vergleich] %s, %s: %u von %u Punkten anders (%.4f %%), %u deutlich, groesste Abweichung %d\n",
            g_name, what, (unsigned)any, (unsigned)n, 100.0 * (double)any / (double)n, (unsigned)more, most);
}

void tm_vergleich_after(void) {
    if (!g_now) return;
    int w, h;
    uint32_t arg = TABLE + TABLE_LEN * (G32(TABLE_NO) + 1) - 16;    /* letzter Eintrag, wie bei 0x4281E0 */
    const char* name;
    int* set = setting(&name);
    int was = set ? *set : 0;
    rgl_target_size(&w, &h);
    g_busy = 1;
    uint32_t* a = pass(arg, "a", w, h);
    if (set) *set = was ? 0 : set == &rgl_smooth ? 2 : 1;      /* 2: auch auf OpenGL ES */
    uint32_t* b = pass(arg, "b", w, h);
    if (set) *set = was;
    uint32_t* c = pass(arg, "a2", w, h);
    g_busy = 0;
    char text[64];
    size_t n = (size_t)w * h, holes = 0;
    for (size_t i = 0; a && i < n; i++) holes += (a[i] & 0xFFFFFFu) == 0xFF00FFu;
    count("A gegen A", a, c, n);
    snprintf(text, sizeof text, "%s %d gegen %d", name, was, set ? !was : was);
    count(text, a, b, n);
    if (holes) fprintf(stderr, "[vergleich] %s: %u Punkte unbemalt\n", g_name, (unsigned)holes);
    free(a);
    free(b);
    free(c);
    pass(arg, NULL, w, h);                  /* und einmal fuer den Bildschirm (ohne Menue) */
    g_now = 0;
    if (g_end) { fflush(stderr); _Exit(0); }
}

/* ------------------------------------------------------------ Speicher um den Kachelzeichner */

static int g_watch, g_undo = -1;
static double g_watch_at;
static int64_t g_t0;

/* Gehoert zur Zeichenliste: Tiefenliste und Schreibzeiger (der Pool selbst
 * liegt ausserhalb des verglichenen Bereichs). */
static int is_list(uint32_t va) {
    uint32_t t = TABLE + TABLE_LEN * G32(TABLE_NO);
    return (va >= t && va < t + TABLE_LEN) || (va & ~3u) == PRIM_NEXT;
}

uint32_t tm_welt_rows(uint32_t rows) {
    static const char* list;
    if (g_undo < 0) g_undo = getenv("TM_SPEICHER_ZURUECK") != NULL;
    g_watch = due(&list, "TM_SPEICHER", &g_watch_at);
    if ((g_watch || g_undo) && !keep()) g_watch = g_undo = 0;
    g_t0 = tm_perf_begin();
    return tm_boden_rows(rows);
}

/* Was sich seit keep() geaendert hat, ohne die Zeichenliste. Rueckgabe: Worte */
static int g_models;                /* Arbeitslisten des Modellzeichners gelten nicht als Aenderung */

/* FUN_00511d90: Modellliste, Fade, Licht, Matrizen je Modell; vor jedem Lesen
 * neu geschrieben, sonst liest sie niemand (Verweise im erzeugten Code) */
static int is_model_work(uint32_t va) {
    static const uint32_t k[][2] = { { 0x0080D420u, 0x0080D7A0u }, { 0x0080DFC0u, 0x0080E0C0u }, { 0x0080E2C0u, 0x0080EAC0u },
        { 0x0080EEC0u, 0x0080EFC0u }, { 0x0080F0C0u, 0x0080F8C0u }, { 0x0080F8E0u, 0x008100E0u }, { 0x008103E8u, 0x008103F0u } };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) if (va >= k[i][0] && va < k[i][1]) return 1;
    return 0;
}

static uint32_t changes(int show, int undo, uint32_t* listed) {
    uint32_t from = 0, last = 0, words = 0;
    int lines = 0;
    *listed = 0;
    for (uint32_t va = DATA_FROM; va < DATA_TO; va += 4) {
        if (!(va & (PAGE - 1)) && !memcmp(GP(void*, va), g_data + (va - DATA_FROM), PAGE)) { va += PAGE - 4; continue; }
        uint32_t was;
        memcpy(&was, g_data + (va - DATA_FROM), 4);
        if (G32(va) == was) continue;
        if (is_list(va) || (g_models && is_model_work(va))) { ++*listed; continue; }
        words++;
        if (from && va - last > 16) {
            if (show && lines++ < 60) fprintf(stderr, "[speicher]   %08X..%08X\n", from, last + 3);
            from = 0;
        }
        if (!from) from = va;
        last = va;
        if (undo) G32(va) = was;
    }
    if (show && from) fprintf(stderr, "[speicher]   %08X..%08X\n", from, last + 3);
    return words;
}

void tm_welt_done(void) {
    uint32_t listed;
    tm_boden_done();
    tm_perf_part(PART_TILES, g_t0);
    if (!g_watch && !g_undo) return;
    uint32_t words = changes(g_watch, g_undo, &listed);
    if (!g_watch) return;
    fprintf(stderr, "[speicher] %g s, Welt %u/%u: Kachelzeichner aendert %u Worte ausser der Zeichenliste (%u Worte)%s\n", g_watch_at,
            G32(0x00563C6Cu), G32(0x00563C70u), words, listed, g_undo ? ", zurueckgesetzt" : "");
}

/* TM_SPEICHER_FERN=1: jeder Durchgang von fern.c, davor und danach. Meldet jede
 * Aenderung ausserhalb der Zeichenliste und alle 300 Bilder den Stand. */
void tm_speicher_fern(int after, const char* what) {
    static int on = -1;
    static unsigned passes, bad;
    uint32_t listed;
    if (on < 0) on = getenv("TM_SPEICHER_FERN") != NULL;
    if (!on || (!after && !keep())) return;
    if (!after) return;
    g_models = 1;
    uint32_t words = changes(0, 0, &listed);
    if (words && bad++ < 8) {
        fprintf(stderr, "[speicher] fern.c, %s: %u Worte geaendert\n", what, words);
        changes(1, 0, &listed);
    }
    g_models = 0;
    if (++passes % 300 == 0)
        fprintf(stderr, "[speicher] fern.c: %u Durchgaenge, %u mit Aenderungen ausser der Zeichenliste\n", passes, bad);
}
