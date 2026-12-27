/*
 * Kamerafahrt durch Dreamertown hinter dem Hauptmenue (Wunsch des Nutzers,
 * 26.12.2026; NOTES "Kamerafahrt hinter dem Hauptmenue").
 *
 * Statt des Titelbilds laeuft Dreamertown bei Tag (Welt 1, Abschnitt 1) als
 * gewoehnlicher Abschnitt. Hinein geht es mit der Aktion "Neues Spiel" des
 * Originals (0x5245B0) mit diesem Startpunkt und ohne Film. Hinaus geht es wie
 * mit "Zum Hauptmenue" im Pausemenue (0x450B80, Eintrag 4) ins Titelbild; erst
 * von dort startet das neue Spiel. Fuer das Spiel sieht das so aus, als haette
 * jemand kurz gespielt und waere ins Hauptmenue zurueckgegangen.
 *
 * Je Bild:
 *  - Eingabe: Das Spiel haelt sich fuer angehalten (0x59DE34 = 1), damit die
 *    Tastentabelle der Menues gilt. Ab 0x4502FC laeuft die Welt.
 *  - Held, Kamera des Spiels, Ausloeser, Gespraeche, Zeitgeber, Automap,
 *    Umhang und Statusanzeige entfallen (Patches in run_lift.py).
 *  - Der Held bleibt unsichtbar am Startpunkt: Bit 0x80000 in +0xDC,
 *    FUN_00457e10 ueberspringt ihn dann ganz.
 *  - Die Welt richtet sich allein nach der Kamera (0x14F6C80..88), nicht nach
 *    dem Helden.
 *  - Es wird nie gespeichert: Zaehler fuers Vorschaubild auf 0, keine F-Tasten.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "guest.h"
#include "menu.h"
#include "plat.h"
#include "port.h"
#include "settings.h"
#include "stadt.h"
#include "steady.h"
#include "vergleich.h"

#define GAME_MODE     0x00563C84u
#define PAUSE_FLAGS   0x0059DE34u
#define PAUSED        0x0059DE38u
#define SHOT_FRAMES   0x0059DE14u
#define PLAYER        0x0059142Cu
#define MOVIES        0x00564B14u
#define MENU_CUR      0x0059E28Cu
#define START_NO      0x007FD558u   /* Startpunkt des Hauptmenues: Nummer und Eintrag */
#define START_PTR     0x007FD55Cu
#define LEVELS        0x00563C90u   /* je 8 Byte: Name, Welt, Abschnitt, Stufe */
#define TOWN_DAY      1u
#define WORLD_NOW     0x00563C6Cu
#define STAGE_NOW     0x00563C70u
#define S_OPTIONS     0x00564620u   /* "OPTIONS", Musik des Titelbilds */
#define CAM_ANGLE     0x00598AB0u
#define CAM_ANGLE_SET 0x0059A2F0u
#define CAM_MATRICES  0x014F6D00u   /* 4 zu 32 Byte: 3x3 int16, Verschiebung; Winkel + 0, 90, 180, 270 Grad */
#define CAM_COPY      0x014F6DA0u
#define CAM_CURRENT   0x014FC740u
#define SAVE_BUF      0x00558DA0u   /* Zeiger; bis 0x73C4 feste Felder, danach je Abschnitt */
#define SAVE_SIZE     0x73C4
#define TILE          2048.0f

static int g_wanted, g_on, g_failed;
static double g_start;
static uint32_t g_before[4];      /* Welt und Abschnitt vor der Stadt */
static uint8_t g_save[SAVE_SIZE]; /* Spielstandspuffer vor der Stadt */

static double seconds(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER t;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / (double)f.QuadPart;
}

/* ------------------------------------------------------------ Bahn
 * Stuetzpunkte in Kacheln, Blickrichtung in Grad, Zoom (0x1A0 = wie im Spiel,
 * groesser = naeher), Neigung (0x1000 = wie im Spiel, kleiner = flacher), Dauer bis zum naechsten Punkt in Sekunden. Geschlossen. */
typedef struct { float x, z, yaw, zoom, high, sec; } point_t;
static const point_t k_path[] = {
    { 35, 60,    0, 250, 3200, 16 },    /* Weststrasse nach Norden */
    { 34, 46,  -20, 250, 3100, 15 },
    { 39, 34,  -55, 250, 3200, 15 },    /* Nordplatz */
    { 51, 30,  -95, 250, 3200, 15 },
    { 61, 38, -140, 250, 3100, 15 },    /* Teiche */
    { 64, 51, -180, 250, 3100, 16 },    /* Oststrasse */
    { 59, 63, -225, 250, 3100, 15 },
    { 47, 66, -280, 250, 3200, 15 },    /* Suedstrasse */
};
#define PATH_N ((int)(sizeof k_path / sizeof k_path[0]))

static float spline(float a, float b, float c, float d, float t) {
    return 0.5f * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t * t * t);
}

static void path_at(float s, point_t* o) {
    float all = 0;
    for (int i = 0; i < PATH_N; i++) all += k_path[i].sec;
    s = fmodf(s, all);
    int i = 0;
    while (i < PATH_N - 1 && s >= k_path[i].sec) s -= k_path[i++].sec;
    float t = s / k_path[i].sec;
    const point_t* p[4];
    point_t q[4];
    for (int k = 0; k < 4; k++) {           /* je Runde eine volle Drehung */
        int n = i - 1 + k;
        q[k] = k_path[(n + PATH_N) % PATH_N];
        if (n < 0) q[k].yaw += 360;
        if (n >= PATH_N) q[k].yaw -= 360;
        p[k] = &q[k];
    }
#define AT(f) o->f = spline(p[0]->f, p[1]->f, p[2]->f, p[3]->f, t)
    AT(x); AT(z); AT(yaw); AT(zoom); AT(high);
#undef AT
}

/* ------------------------------------------------------------ Zustand */

int tm_stadt_wanted(void) { return g_wanted && !g_failed; }
int tm_stadt_on(void) { return g_on; }
void tm_stadt_off(void) {
    if (!g_on) return;
    g_on = 0;
    tm_steady_camera(NULL, NULL);
    G32(PAUSE_FLAGS) = 0;
    G32(PAUSED) = 0;
    /* Sterne um die vier Waffenplaetze (FUN_00434ac0, je 8 Byte, Zeit bei +4):
     * ohne die Spielanzeige laufen sie in der Stadt nicht ab und kaemen sonst
     * im naechsten Level nach. */
    for (uint32_t k = 0; k < 4; k++) G16(0x0097FA64u + 8 * k) = 0;
}

void tm_stadt_want(int on) {
    if (g_wanted == !!on) return;
    g_wanted = !!on;
    WritePrivateProfileStringA("Anzeige", "MenueHintergrund", on ? "Stadt" : "Bild", tm_settings_path());
}

void tm_stadt_init(void) {
    char v[16];
    /* auf dem Handy das Bild (Wunsch des Nutzers) */
    GetPrivateProfileStringA("Anzeige", "MenueHintergrund", tm_plat_mobile() ? "Bild" : "Stadt", v, sizeof v, tm_settings_path());
    g_wanted = !_stricmp(v, "Stadt");
}

int tm_stadt_enter(void) {
    uint32_t no = G32(START_NO), ptr = G32(START_PTR), movies = G32(MOVIES);
    DWORD t = GetTickCount();
    memcpy(g_save, GP(void*, G32(SAVE_BUF)), sizeof g_save);
    memcpy(g_before, GP(void*, WORLD_NOW), 8);
    memcpy(g_before + 2, GP(void*, 0x00598AB4u), 8);
    G32(START_NO) = 0;                      /* keine Zugaben spaeterer Startpunkte (0x52475B) */
    G32(START_PTR) = LEVELS + 8 * TOWN_DAY;
    G32(MOVIES) = 0;
    G32(MENU_CUR) = 0;
    tm_menu_main_action(TM_MAIN_NEW);
    tm_menu_call(0x00450E90u, 0, NULL);     /* gleich laden, ohne auf die Blende zu warten */
    G32(MOVIES) = movies;
    G32(START_NO) = no;
    G32(START_PTR) = ptr;
    if (G32(GAME_MODE) != 0x800u || !G32(PLAYER) || G32(WORLD_NOW) != 1 || G32(STAGE_NOW) != 1) {
        fprintf(stderr, "[stadt] nicht gestartet: Modus %X, Welt %u/%u\n", G32(GAME_MODE), G32(WORLD_NOW), G32(STAGE_NOW));
        g_failed = 1;
        return 0;
    }
    uint32_t music = S_OPTIONS;
    tm_menu_call(0x0051B4B0u, 1, &music);
    g_on = 1;
    G32(PAUSE_FLAGS) = 1;
    uint32_t p = G32(PLAYER);
    fprintf(stderr, "[stadt] geladen in %u ms, Held %d,%d,%d, Karte %ux%u\n", (unsigned)(GetTickCount() - t),
            (int)G32(p + 0x20), (int)G32(p + 0x24), (int)G32(p + 0x28), G32(0x0055F418u), G32(0x0055F41Cu));
    if (!g_start) g_start = seconds();
    return 1;
}

void tm_stadt_leave(void) {
    if (!g_on) return;
    tm_stadt_off();
    uint32_t no = G32(START_NO), ptr = G32(START_PTR), quit = 4;
    tm_menu_call(0x00450B80u, 1, &quit);
    G32(START_NO) = no;
    G32(START_PTR) = ptr;
    /* Das Spiel richtet eine Welt nur beim Wechsel in eine andere neu ein. Mit
     * dem Stand von vorher beginnt ein neues Spiel wie ohne die Stadt. */
    memcpy(GP(void*, G32(SAVE_BUF)), g_save, sizeof g_save);
    memcpy(GP(void*, WORLD_NOW), g_before, 8);
    memcpy(GP(void*, 0x00598AB4u), g_before + 2, 8);
}

/* ------------------------------------------------------------ je Bild */

void tm_stadt_input(void) {
    if (!g_on) return;
    G32(PAUSE_FLAGS) = 1;
    G32(PAUSED) = 1;
}

int tm_stadt_frame(void) {
    if (!g_on) return 0;
    G32(PAUSE_FLAGS) = 0;
    G32(PAUSED) = 0;
    G32(SHOT_FRAMES) = 0;
    uint32_t p = G32(PLAYER);
    if (p) G32(p + 0xDC) |= 0x80000u;
    return 1;
}

uint32_t tm_stadt_message(uint32_t msg) {
    return g_on && msg == WM_KEYDOWN ? WM_NULL : msg;
}

/* Hoehe des Bodens wie in FUN_00457e10: je Kachel 8 Byte ab [0x59D7A4]. */
static float ground(float x, float z) {
    int w = (int)G32(0x0055F418u), h = (int)G32(0x0055F41Cu), tx = (int)x, tz = (int)z;
    if (tx < 0 || tz < 0 || tx >= w || tz >= h) return 0;
    return (float)((G32(G32(0x0059D7A4u) + (uint32_t)(tz * w + tx) * 8 + 4) >> 4 & 0x3Fu) * 0x200u);
}

static void unit(float v[3]) {
    float n = 1.0f / sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int k = 0; k < 3; k++) v[k] *= n;
}

static void cross(const float a[3], const float b[3], float o[3]) {
    for (int k = 0; k < 3; k++) o[k] = a[(k + 1) % 3] * b[(k + 2) % 3] - a[(k + 2) % 3] * b[(k + 1) % 3];
}

/* Kameramatrizen wie FUN_0040c2b0, aber in Kommazahlen: Blick aus Winkel und
 * Neigung, Zoom als Massstab. Das Spiel bekommt sie gerundet, zum Zeichnen
 * rechnet steady.c mit den genauen. */
static void matrices(float angle, float high, float zoom, const float rest[3]) {
    float m[4][9];
    static int told;
    int worst = 0;
    tm_menu_call(0x0040C2B0u, 0, NULL);
    for (uint32_t i = 0; i < 4; i++) {
        float a = (angle + 1024.0f * (float)i) * (6.28318531f / 4096.0f);
        float look[3] = { sinf(a), high / 4096.0f, cosf(a) }, up[3] = { 0, 1, 0 }, side[3], over[3];
        unit(look);
        cross(look, up, side);
        unit(side);
        cross(side, look, over);
        for (uint32_t k = 0; k < 3; k++) {
            m[i][k] = side[k] * -zoom / 4096.0f;
            m[i][3 + k] = over[k] * -zoom / 4096.0f;
            m[i][6 + k] = look[k] * -zoom / 4096.0f;
        }
        for (uint32_t k = 0; k < 9; k++) {
            int v = (int)lrintf(m[i][k] * 4096.0f), was = (int16_t)G16(CAM_MATRICES + 32 * i + 2 * k);
            if (abs(v - was) > worst) worst = abs(v - was);
            G16(CAM_MATRICES + 32 * i + 2 * k) = (uint16_t)(int16_t)v;
        }
    }
    if (!told++) fprintf(stderr, "[stadt] Kameramatrix: groesste Abweichung vom Spiel %d/4096\n", worst);
    memcpy(GP(void*, CAM_COPY), GP(void*, CAM_MATRICES), 18);
    memcpy(GP(void*, CAM_CURRENT), GP(void*, CAM_MATRICES), 18);
    tm_steady_camera(m, rest);
}

/* Testhilfe TM_STADT=x,z,Grad,Zoom,Neigung[;...]: Kamera steht je 2 s an diesen
 * Punkten (Neigung 4096 = wie im Spiel). */
static int test_point(point_t* p) {
    static point_t t[64];
    static int n = -1, last = -1;
    if (n < 0) {
        const char* s = getenv("TM_STADT");
        for (n = 0; s && n < 64 && sscanf(s, "%f,%f,%f,%f,%f", &t[n].x, &t[n].z, &t[n].yaw, &t[n].zoom, &t[n].high) == 5; n++)
            if (!(s = strchr(s, ';'))) { n++; break; } else s++;
    }
    if (!n) return 0;
    int i = (int)((seconds() - g_start) / 2.0) % n;
    if (i != last) fprintf(stderr, "[stadt] Testpunkt %d: %.1f,%.1f %.0f Grad, Zoom %.0f, Neigung %.0f\n", last = i, t[i].x, t[i].z, t[i].yaw, t[i].zoom, t[i].high);
    *p = t[i];
    return 1;
}

/* Testhilfe TM_STADT_TEMPO: Fahrt so viel schneller */
static float test_speed(void) {
    static float f;
    if (!f) f = getenv("TM_STADT_TEMPO") ? (float)atof(getenv("TM_STADT_TEMPO")) : 1.0f;
    return f;
}

int tm_stadt_camera(void) {
    static double last, clock, mean;
    static float y, y1;
    if (!g_on) {
        tm_test_tour();
        tm_test_place();
        return 0;
    }
    point_t p;
    double now = seconds() - g_start, dt = now - last;
    int fresh = dt < 0 || dt > 0.5 || getenv("TM_STADT");
    last = now;
    /* Bilder kommen nicht ganz gleichmaessig: gemittelte Schritte, die der
     * echten Zeit langsam folgen */
    if (fresh) { clock = now; mean = 1.0 / 60; }
    else {
        mean += (dt - mean) * 0.1;
        clock += mean + (now - clock - mean) * 0.05;
    }
    if (!test_point(&p)) path_at((float)clock * test_speed(), &p);
    float to = ground(p.x, p.z), step = 1.0f - expf((float)-dt / 0.8f);
    if (fresh) y = y1 = to;
    y1 += (to - y1) * step;                 /* zweimal, damit auch das Tempo nicht springt */
    y += (y1 - y) * step;
    uint32_t zoom = (uint32_t)lrintf(p.zoom), high = (uint32_t)lrintf(p.high);
    float angle = fmodf(p.yaw / 360.0f * 4096.0f + 16384.0f, 4096.0f);
    uint32_t turn = (uint32_t)lrintf(angle) & 0xFFFu;
    G32(CAM_ANGLE) = turn;
    tm_menu_call(0x0040C110u, 1, &turn);
    tm_menu_call(0x0040C150u, 1, &high);
    tm_menu_call(0x0040C130u, 1, &zoom);
    float at[3] = { p.x * TILE, y, p.z * TILE }, rest[3];
    for (uint32_t k = 0; k < 3; k++) {
        int32_t whole = (int32_t)lrintf(at[k]);
        G32(0x014F6C80u + 4 * k) = (uint32_t)whole;
        rest[k] = at[k] - (float)whole;
    }
    matrices(angle, p.high, p.zoom, rest);
    return 1;
}
