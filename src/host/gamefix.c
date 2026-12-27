/*
 * Spiellogik-Korrekturen (Host-Patches aus run_lift.py, Begruendung in
 * NOTES.md).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "guest.h"
#include "settings.h"
#include "plat.h"

/* Treffer-Blinken (FUN_00457e10, 0x458D75): Solange die Schutzzeit +0x100
 * laeuft, schaltet das Original Bit 0x40 in +0xE0 ("dieses Bild nicht
 * zeichnen") bei jedem Bild um. Wird nicht jedes Spielbild angezeigt, bleibt
 * die Figur fuer die ganze Schutzzeit unsichtbar (NOTES "Figur nach Treffer
 * unsichtbar"). Hier haengt das Bit an der Echtzeit: Wechsel alle 1/30 s,
 * also so wie im Original bei 30 fps (Spielschritt 0x1000 = 1/30 s). */
#define BLINK_HZ 30

uint32_t tm_blink_flags(uint32_t flags) {
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;
    if (!freq.QuadPart)
        QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&now);
    uint64_t phase = (uint64_t)now.QuadPart * BLINK_HZ / (uint64_t)freq.QuadPart;
    return (flags & ~0x40u) | ((phase & 1) ? 0x40u : 0u);
}

/* Hauptmenue-Lautstaerke (FUN_00525090, Lift-Patch 0x5250AC): Das Original
 * setzt dort in jedem Bild FUN_0051b230(0x7F, 0x7F, 0x7F), also Effekte, Musik
 * und Sprache auf voll, egal was in den Optionen steht (Meldung des Nutzers:
 * Musik im Hauptmenue immer laut). Stattdessen gelten die Werte aus den
 * Optionen (0x563C74/78/7C, wie beim Levelstart an 0x4516B6). Die drei
 * Argumente liegen bei esp. */
void tm_menu_volumes(uint32_t esp) {
    volatile uint32_t* arg = GP(volatile uint32_t*, esp);
    arg[0] = G32(0x00563C74u);
    arg[1] = G32(0x00563C78u);
    arg[2] = G32(0x00563C7Cu);
}

/* CD-Suche (FUN_004262f0, 0x4266AE und 0x42678D, NOTES "CD-Pruefung"): statt
 * GetLogicalDrives. Ohne Laufwerke findet die Suche nichts und das Spiel nimmt
 * den Weg "keine CD": Wurzel leer, Filme aus MOV\ im Spielordner. */
uint32_t tm_cd_drives(void) {
    return 0;
}

/* Testhilfe Schadenszahlen (Lift-Patch 0x4506AC, vor dem Zeichnen der Zahlen
 * FUN_00518eb0): TM_DIGIT_TEST=1 legt alle 2 s ueber der Spielfigur
 * ([0x59142C]) eine Zahl an (FUN_00519840 wie bei 0x526716: Objekt, Wert, 2). */
int tm_digit_test(void) {
    static int on = -1;
    static DWORD last;
    if (on < 0) on = GetEnvironmentVariableA("TM_DIGIT_TEST", NULL, 0) > 0;
    if (!on || !G32(0x0059142Cu)) return 0;
    DWORD now = GetTickCount();
    if (now - last < 2000) return 0;
    last = now;
    return 1;
}

/* Spielstand direkt laden (--laden N, NOTES "Spielstand direkt laden"). Das
 * Spiel kennt dafuer keinen Schluessel. Ablauf:
 * 1. tm_load_cfg (Lift-Patch nach dem Einlesen von TECHMAGE.CFG, 0x426681):
 *    LEVEL=1, STAGE=1, MOVIES=0 wie TECHMAGE.CFG.startlevel, also direkt
 *    ins Level (Globals 0x563C6C/0x563C70/0x564B14, FUN_0040f4a0).
 * 2. tm_load_tick (jedes Spielbild, Lift-Patch 0x4506AC): laeuft das Level
 *    seit 2 s (Spielfigur [0x59142C] da, Modus 0x563C84 = 0x800), einmal F12
 *    an das Spielfenster ([0x80552C]) schicken.
 * 3. tm_quickload_slot (F12-Zweig 0x4273F0, sonst fest Platz 10): fuer diesen
 *    einen Tastendruck Platz N. */
int tm_load_slot = 0;                   /* 0 = aus */
static int g_load_pending;

void tm_load_cfg(void) {
    tm_gore_after_cfg();
    if (!tm_load_slot) return;
    G32(0x00563C6Cu) = 1;               /* LEVEL */
    G32(0x00563C70u) = 1;               /* STAGE */
    G32(0x00564B14u) = 0;               /* MOVIES */
}

void tm_load_tick(void) {
    static int done;
    static DWORD since;
    if (!tm_load_slot || done) return;
    if (!G32(0x0059142Cu) || G32(0x00563C84u) != 0x800) { since = 0; return; }
    DWORD now = GetTickCount();
    if (!since) since = now;
    if (now - since < 2000) return;
    done = 1;
    g_load_pending = 1;
    fprintf(stderr, "[laden] Spielstand %d (TMN_%02d.TSG) wird geladen\n", tm_load_slot, tm_load_slot);
    tm_plat_post(G32(0x0080552Cu), WM_KEYDOWN, VK_F12, 0x00580001);
    /* auch loslassen, sonst bliebe F12 im eigenen DirectInput gedrueckt (dinput.c) */
    tm_plat_post(G32(0x0080552Cu), WM_KEYUP, VK_F12, 0xC0580001);
}

uint32_t tm_quickload_slot(void) {
    if (!g_load_pending) return 10;
    g_load_pending = 0;
    return (uint32_t)tm_load_slot;
}

/* Doppelte Flaechen in Kachelmodellen (NOTES "Doppelte Flaechen").
 * Kachelmodelle: Tabelle 0x80A41C (FUN_004482e0, Index = Kacheleintrag >> 22).
 * Modell: Byte 0 Dreiecke (+4, je 0x24 Byte), Byte 1 Vierecke (+8, je 0x30
 * Byte). Ecke k bei +8k: x, y, z int16; +0x20..+0x2F Texturdaten.
 * In den Leveldaten gibt es Vierecke, die mit einem anderen Viereck desselben
 * Modells die Texturdaten und mindestens drei Ecken teilen (Hoehle, Modell
 * 113: alte Fassung einer Wandflaeche mit einer Ecke auf anderer Hoehe). Beide
 * landen im Z-Puffer an derselben Stelle und flackern bei Bewegung.
 * Korrektur (tm_tile_tick, jedes Spielbild): nach jedem Laden der Modelle von
 * jedem Paar das Viereck behalten, dessen abweichende Ecken naeher an anderen
 * Ecken des Modells liegen; das andere auf eine Ecke zusammenfalten (Flaeche 0,
 * FUN_004482e0 verwirft es). Abschaltbar mit TM_TILE_FIX=0.
 * Messhilfe TM_TILE_SCAN=1: 15 s nach Levelstart alle Paare ausgeben;
 * TM_TILE_ADDR=hex: Modell mit diesem Viereck ganz ausgeben. */
#define TILE_TAB  0x0080A41Cu
#define TILE_N    1024
#define TILE_TOL  8                     /* gleiche Ecke: bis 8 Einheiten je Achse (Fund: 1..2) */
#define QSIZE     0x30u
#define TSIZE     0x24u

static int corner_eq(const uint8_t* a, const uint8_t* b) {
    const int16_t *p = (const int16_t*)a, *q = (const int16_t*)b;
    for (int k = 0; k < 3; k++)
        if (abs(p[k] - q[k]) > TILE_TOL) return 0;
    return 1;
}

static const uint8_t* tile_model(uint32_t m) {
    uint32_t mp = G32(TILE_TAB + m * 4);
    if (mp < 0x00400000u || mp >= 0x20000000u) return NULL;
    if (!tm_plat_guest_readable(mp, 16)) return NULL;
    const uint8_t* md = GP(const uint8_t*, mp);
    if (!md[1] || !*(const uint32_t*)(md + 8)) return NULL;
    return md;
}

/* Zahl gleicher Ecken zweier Vierecke; Bit k in *odd = Ecke k von a ohne Partner in b */
static int quad_match(const uint8_t* a, const uint8_t* b, int* odd) {
    int same = 0;
    *odd = 0;
    for (int k = 0; k < 4; k++) {
        int l = 0;
        while (l < 4 && !corner_eq(a + 8 * k, b + 8 * l)) l++;
        if (l < 4) same++; else *odd |= 1 << k;
    }
    return same;
}

static void print_quad(const char* tag, unsigned i, uint32_t addr) {
    const uint8_t* p = GP(const uint8_t*, addr);
    fprintf(stderr, "[kachel]   %s%u @0x%08X:", tag, i, addr);
    for (int k = 0; k < 4; k++) {
        const int16_t* c = (const int16_t*)(p + 8 * k);
        fprintf(stderr, " (%d,%d,%d n%u)", c[0], c[1], c[2], p[8 * k + 6]);
    }
    fprintf(stderr, " Rest");
    for (int k = 0x20; k < 0x30; k += 4) fprintf(stderr, " %08X", *(const uint32_t*)(p + k));
    fprintf(stderr, "\n");
}

/* Abstand (Quadrat) der abweichenden Ecken von q zur naechsten Ecke eines
 * anderen Vierecks oder Dreiecks des Modells (ohne q und partner), Maximum */
static int64_t odd_dist(const uint8_t* md, const uint8_t* q, const uint8_t* partner, int odd) {
    int64_t worst = 0;
    const uint8_t* qs = GP(const uint8_t*, *(const uint32_t*)(md + 8));
    const uint8_t* ts = GP(const uint8_t*, *(const uint32_t*)(md + 4));
    for (int k = 0; k < 4; k++) {
        if (!(odd & 1 << k)) continue;
        const int16_t* c = (const int16_t*)(q + 8 * k);
        int64_t best = INT64_MAX;
        for (int set = 0; set < 2; set++) {
            unsigned n = set ? md[0] : md[1], nc = set ? 3 : 4, sz = set ? TSIZE : QSIZE;
            const uint8_t* base = set ? ts : qs;
            if (!base) continue;
            for (unsigned i = 0; i < n; i++) {
                const uint8_t* o = base + i * sz;
                if (o == q || o == partner) continue;
                for (unsigned l = 0; l < nc; l++) {
                    const int16_t* d = (const int16_t*)(o + 8 * l);
                    int64_t dx = c[0] - d[0], dy = c[1] - d[1], dz = c[2] - d[2];
                    int64_t dd = dx * dx + dy * dy + dz * dz;
                    if (dd < best) best = dd;
                }
            }
        }
        if (best > worst) worst = best;
    }
    return worst;
}

/* fix = 1: Paare korrigieren (gefaltete Vierecke in g_fixed merken),
 * fix = 0: nur ausgeben (TM_TILE_SCAN). */
#define FIXED_MAX 64
static uint32_t g_fixed[FIXED_MAX];
static int g_nfixed;

static void tile_scan(int fix) {
    int models = 0, quads = 0, hits = 0;
    char ab[16];
    uint32_t want = GetEnvironmentVariableA("TM_TILE_ADDR", ab, sizeof ab) ? strtoul(ab, NULL, 16) : 0;
    if (fix) g_nfixed = 0;
    for (uint32_t m = 1; m < TILE_N; m++) {
        const uint8_t* md = tile_model(m);
        if (!md) continue;
        unsigned nq = md[1];
        uint32_t qp = *(const uint32_t*)(md + 8);
        const uint8_t* q = GP(const uint8_t*, qp);
        models++;
        quads += nq;
        if (!fix && want >= qp && want < qp + nq * QSIZE) {
            fprintf(stderr, "[kachel] Modell %u @0x%08X: %u Dreiecke @0x%08X, %u Vierecke @0x%08X\n",
                    m, GVA(md), md[0], *(const uint32_t*)(md + 4), nq, qp);
            for (unsigned i = 0; i < nq; i++) print_quad(qp + i * QSIZE == want ? "*" : "", i, qp + i * QSIZE);
        }
        for (unsigned i = 0; i < nq; i++)
            for (unsigned j = i + 1; j < nq; j++) {
                const uint8_t *a = q + i * QSIZE, *b = q + j * QSIZE;
                int odd_a, odd_b;
                int same = quad_match(a, b, &odd_a);
                if (same < 3 || memcmp(a + 0x20, b + 0x20, 0x10)) continue;  /* gleiche Textur */
                quad_match(b, a, &odd_b);
                hits++;
                if (!fix) {
                    fprintf(stderr, "[kachel] Modell %u Viereck %u/%u, %d gleiche Ecken\n", m, i, j, same);
                    print_quad("", i, qp + i * QSIZE);
                    print_quad("", j, qp + j * QSIZE);
                    continue;
                }
                /* behalten: kleinere Abweichung zu den Nachbarn; gleich -> das erste */
                int64_t da = odd_dist(md, a, b, odd_a), db = odd_dist(md, b, a, odd_b);
                unsigned drop = db < da ? i : j;
                int64_t dd = drop == i ? da : db, dk = drop == i ? db : da;
                fprintf(stderr, "[kachel] Modell %u: Viereck %u doppelt zu %u (Abstand zu Nachbarn %.0f statt %.0f), ausgeblendet\n",
                        m, drop, drop == i ? j : i, sqrt((double)dd), sqrt((double)dk));
                print_quad("", drop, qp + drop * QSIZE);
                uint8_t* d = GP(uint8_t*, qp + drop * QSIZE);
                for (int k = 1; k < 4; k++) memcpy(d + 8 * k, d, 6);
                if (g_nfixed < FIXED_MAX) g_fixed[g_nfixed++] = qp + drop * QSIZE;
            }
    }
    if (!fix)
        fprintf(stderr, "[kachel] %d Modelle, %d Vierecke, %d Paare mit >= 3 gleichen Ecken\n", models, quads, hits);
}

/* Kennung des geladenen Modellsatzes: Zeiger der Tabelle */
static uint32_t tile_fingerprint(void) {
    uint32_t h = 2166136261u;
    for (uint32_t m = 0; m < TILE_N; m++) h = (h ^ G32(TILE_TAB + m * 4)) * 16777619u;
    return h;
}

void tm_tile_tick(void) {
    static int fix = -1, scan = -1;
    static uint32_t fp;
    static DWORD since;
    if (fix < 0) {
        char v[8];
        fix = !(GetEnvironmentVariableA("TM_TILE_FIX", v, sizeof v) && v[0] == '0');
        scan = GetEnvironmentVariableA("TM_TILE_SCAN", NULL, 0) > 0;
    }
    if (!G32(0x0059142Cu)) return;
    if (fix) {
        /* neu pruefen, wenn sich die Tabelle geaendert hat oder ein gefaltetes
         * Viereck wieder Flaeche hat (Modelle neu geladen) */
        uint32_t f = tile_fingerprint();
        int again = f != fp;
        for (int k = 0; k < g_nfixed && !again; k++) {
            const uint8_t* d = GP(const uint8_t*, g_fixed[k]);
            again = memcmp(d, d + 8, 6) || memcmp(d, d + 16, 6) || memcmp(d, d + 24, 6);
        }
        if (again) {
            fp = f;
            tile_scan(1);
        }
    }
    if (scan) {
        DWORD now = GetTickCount();
        if (!since) since = now;
        if (now - since >= 15000) {
            scan = 0;
            tile_scan(0);
        }
    }
}
