/*
 * Gleiches Spieltempo bei jeder Bildrate (NOTES "Spieltempo").
 *
 * Das Spiel misst je Bild ganze Millisekunden, macht daraus einen Schritt
 * (0x1000 = 1/30 s) und rechnet ueberall "Schritt * K >> 12". Beides rundet
 * in jedem Bild ab: Bei K = 16 bleiben bei 60 Bildern/s 7 von 7,68 uebrig,
 * bei 180 aber 2 von 2,56, und bei K = 6 dort gar nichts mehr.
 *
 * Massstab ist das Tempo bei 60 Bildern/s (Schritt 1966 = 16 ms). Der Schritt
 * wird genau gemessen, und jede dieser Stellen bekommt ueber die Bilder
 * verteilt so viel, wie sie bei 60 Bildern/s in derselben Zeit bekaeme.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "guest.h"
#include "tempo.h"

#define STEP       0x00DE8F60u  /* Mittel ueber 16 Bilder, damit rechnet das Spiel */
#define USE_QPC    0x00E69380u  /* 0: timeGetTime (ms) */
#define QPC_FREQ   0x00F0B200u  /* 64 Bit */
#define LAST_TIME  0x014DBC60u  /* 64 Bit, Zeit des letzten Bilds */

#define STEP_60    1966         /* 16 * 0x64000 / 0xD05, der Schritt des Originals bei 60 Bildern/s */
#define STEP_MIN   0x180u       /* Original 0x200 = 240 Bilder/s; 240 braucht hier 491 */
#define STEP_MAX   0x2000u      /* wie das Original */

static double   g_dt = -1.0;    /* Sekunden seit dem letzten Bild */
static double   g_rest;         /* beim Schritt weggerundet */
static uint32_t g_step;         /* zuletzt gesetztes Mittel, 0 = noch keins */
static int64_t  g_from, g_to;   /* dieses Bild auf der Zeitachse, in 1/1966 eines 60stels */

static int tempo_on(void) {
    static int on = -1;
    if (on < 0) {
        const char* v = getenv("TM_TEMPO");     /* Testhilfe: 0 = wie das Original */
        on = !(v && v[0] == '0');
        if (!on) fprintf(stderr, "[tempo] Ausgleich aus (TM_TEMPO=0)\n");
    }
    return on;
}

static uint64_t g64(uint32_t a) { return (uint64_t)G32(a) | (uint64_t)G32(a + 4) << 32; }

void tm_tempo_measure(uint32_t now_lo, uint32_t now_hi) {
    int64_t d = (int64_t)(((uint64_t)now_hi << 32 | now_lo) - g64(LAST_TIME));
    int64_t f = G32(USE_QPC) ? (int64_t)g64(QPC_FREQ) : 1000;
    g_dt = d >= 0 && f > 0 ? (double)d / (double)f : -1.0;
}

uint32_t tm_tempo_step(uint32_t orig) {
    double s;
    if (!tempo_on() || g_dt < 0.0 || g_dt > 1.0) return orig;   /* lange Pause: begrenzt das Spiel selbst */
    s = g_dt * (STEP_60 * 60.0) + g_rest;
    g_rest = s - (double)(uint32_t)s;
    return (uint32_t)s;
}

uint32_t tm_tempo_min(uint32_t step) {
    if (!tempo_on()) return 0x200u;
    return (int32_t)step < (int32_t)STEP_MIN ? STEP_MIN : step;
}

void tm_tempo_set(uint32_t mean) {
    if ((int32_t)mean < (int32_t)STEP_MIN) mean = STEP_MIN;
    if (mean > STEP_MAX) mean = STEP_MAX;
    g_step = mean;
    g_from = g_to % STEP_60;
    g_to = g_from + mean;
}

/* Anteil dieses Bilds an "p >> shift". Nur wenn p wirklich ein Vielfaches des
 * Schritts ist. Einzelne Funktionen setzen den Schritt voruebergehend fest
 * (0x4175B8), dann rechnet das Spiel wie bisher. */
static int share(int32_t p, int shift, int32_t* out) {
    int32_t step = (int32_t)g_step;
    int64_t per60, a, b;
    if (!step || !tempo_on() || G32(STEP) != g_step || p % step) return 0;
    per60 = ((int64_t)(p / step) * STEP_60) >> shift;           /* je Bild bei 60 Bildern/s */
    a = per60 * g_from;
    b = per60 * g_to;
    a = (a >= 0 ? a : a - (STEP_60 - 1)) / STEP_60;             /* abgerundet, auch negativ */
    b = (b >= 0 ? b : b - (STEP_60 - 1)) / STEP_60;
    b -= a;
    if (b > (INT32_MAX >> shift) || b < (INT32_MIN >> shift)) return 0;
    *out = (int32_t)b;
    return 1;
}

uint32_t tm_tempo_part(uint32_t product, int shift) {
    int32_t n;
    return share((int32_t)product, shift, &n) ? (uint32_t)(n * (1 << shift)) : product;
}

/* Division mit Vorzeichen: Bei negativen Werten hat das Spiel hier schon
 * 2^shift - 1 addiert, damit zur Null gerundet wird. */
uint32_t tm_tempo_part_div(uint32_t product, int shift) {
    int32_t n, p = (int32_t)product;
    if (p >= 0) return tm_tempo_part(product, shift);
    p -= (1 << shift) - 1;
    return p > INT32_MIN / 2 && share(-p, shift, &n) ? (uint32_t)(-n * (1 << shift)) : product;
}

int32_t tm_tempo_taken(int32_t product) {
    return (int32_t)tm_tempo_part((uint32_t)product, 12) >> 12;
}
