/*
 * Figuren, Modelle und Lampensterne in der Ferne (PLAN-Renderer.md Phase 7,
 * NOTES "Neuer Renderer, Phase 7").
 *
 * Das Spiel ueberspringt alles, was weiter als +0xD8 (meist 13 Kacheln) von der
 * Kameramitte weg ist: Es denkt nicht, bewegt sich nicht und wird nicht
 * gezeichnet. Der neue Boden reicht weiter. Hier werden die uebersprungenen
 * Objekte zusaetzlich gezeichnet, ohne sie zu wecken: Jedes wird in eigenen
 * Speicher kopiert, und nur die Kopie geht an die Zeichenroutinen des Spiels.
 * Die Objekte selbst, die Liste der wachen (0x8169E0) und die Tabelle bleiben
 * unberuehrt. Was die Routinen sonst noch schreiben (Zufallszahlen,
 * Zwischenwerte, Eckpunktpuffer), steht danach wieder wie zuvor.
 *
 * Ebenso gezeichnet wird, was wach ist, aber ausserhalb des Kachelfensters
 * steht (Aufzuege, Plattformen: +0xD8 = 0).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "fern.h"
#include "view.h"
#include "boden.h"
#include "stadt.h"
#include "steady.h"
#include "display.h"
#include "guest.h"
#include "hcom.h"
#include "menu.h"
#include "shot.h"
#include "vergleich.h"

#define TILE        2048
#define TABLE       0x00810C80u     /* Zeiger auf die Tabelle aller Objekte */
#define TABLE_N     0x008169C0u
#define OBJECTS     384             /* Plaetze des Spiels */
#define SIZE        0x114u          /* ein Objekt */
#define CAM_AT      0x014F6C80u     /* Kameramitte, 3 x int32 */
#define MAP_W       0x0055F418u     /* Karte in Kacheln */
#define MAP_H       0x0055F41Cu
#define CELLS       0x0059D7A4u     /* Zeiger auf die Kacheln, je 8 Byte */
#define STEP        0x00DE8F60u     /* Zeitschritt des Bildes, 4096 = 1 */
#define CLOCK       0x0059F758u     /* Uhr der Schwingungen */
#define SINE        0x00586A30u     /* Sinus und Kosinus, je int16, 4096 Winkel */
#define MODEL_LIST  0x0080EEC0u     /* Zeiger auf die Modelle des Bildes */
#define MODEL_N     0x0080DFA0u
#define MODEL_MAX   64u
#define MODELS      0x0080E0C0u     /* Typ 4: Zeiger je Nummer */
#define MODELS_LIVE 0x008100E0u     /* Typ 6: bewegte Modelle */

/* Zeichenroutinen ueber die Thunks des Spiels (dort sitzen die Lift-Patches) */
#define DRAW_FIGURE 0x00401910u     /* FUN_0045a820(Objekt) */
#define DRAW_SHADOW 0x004024C8u     /* FUN_0045c500(Objekt) */
#define DRAW_STAR   0x00402239u     /* FUN_00424a40(Ort, Groesse, r, g, b, Art, Strahlen) */
#define DRAW_MODELS 0x00511D90u     /* zeichnet und leert die Modellliste */
#define GROUND      0x004012A8u     /* FUN_0045e3a0(Ort, wohin): Hoehe des Bodens, Rueckgabe Wasser */

/* Felder und Bits eines Objekts */
#define F_DC        0xDCu
#define DC_HIDDEN   0x00000800u
#define DC_DYING    0x00000080u
#define DC_DELETE   0x00040000u
#define DC_PLAY     0x00020000u     /* Animation laeuft */
#define DC_AWAKE    0x00000200u
#define DC_OFF      0x01080000u     /* abgeschaltet; in diesem Bild angelegt */
#define F_E0        0xE0u
#define E0_PART     0x00008000u     /* haengt an einem anderen Objekt (+0x6C) */
#define E0_SCREEN   0x00001000u     /* Lage im Bild ist vorgegeben */
#define E0_DRAWN    0x00000800u
#define E0_WINDOW   0x00000400u
#define E0_BLINK    0x00000040u

static uint32_t g_copy;             /* Gastspeicher fuer OBJECTS Kopien */
static uint32_t g_from[OBJECTS];    /* Kopie i stammt von */
static uint32_t g_n;
static uint32_t g_model[OBJECTS];
static uint32_t g_nmodel;
static uint64_t g_time;             /* Summe der Zeitschritte: Uhr fuer das Pulsieren */
static struct { unsigned figures, parts, models, stars, deep, full; } g_count;

static int32_t  s32(uint32_t va) { return (int32_t)G32(va); }
static int16_t  s16(uint32_t va) { return (int16_t)G16(va); }
static int8_t   s8(uint32_t va)  { return (int8_t)G8(va); }

int tm_fern_mode(void) {
    static int on = -1;
    if (on < 0) {
        const char* v = getenv("TM_FERN");
        on = !(v && *v == '0');
    }
    if (!on || tm_stadt_on()) return 0;
    return tm_boden_play() ? 2 : tm_view_wide() ? 1 : 0;
}

/* ---- Sichern und zuruecksetzen ---- */

static const struct { uint32_t va, len; } k_keep[] = {
    { 0x0058AA30u, 8 },             /* Zufallszahlen */
    { STEP, 4 },
    { 0x014FC5D0u, 0x1FC },         /* Register und Puffer der Projektion */
    { 0x014F6CF8u, 6 },
    { 0x014F6DB4u, 12 },
    { 0x0097E180u, 12 },            /* zuletzt nachgeschlagene Kachel */
    { 0x0097E340u, 4 },
    { 0x0097D154u, 4 },
    { 0x0097D178u, 4 },
};
static uint8_t g_kept[0x1FC + 64];

static void keep(int back) {
    uint32_t at = 0;
    for (size_t i = 0; i < sizeof k_keep / sizeof k_keep[0]; i++) {
        uint8_t* p = GP(uint8_t*, k_keep[i].va);
        if (back) memcpy(p, g_kept + at, k_keep[i].len);
        else memcpy(g_kept + at, p, k_keep[i].len);
        at += k_keep[i].len;
    }
}

/* ---- Auswahl ---- */

static float g_m[9], g_t[3];
static float g_lens, g_mid[2];
static float g_unit;                /* eine Einheit der Karte aus Sicht der Kamera */

static void camera(void) {
    tm_steady_view(g_m, g_t);
    g_lens = 2.0f * (float)(int32_t)tm_focal(G32(0x014FC7A8u));
    g_mid[0] = (float)(int32_t)tm_center_x(G32(0x014FC7A0u));
    g_mid[1] = (float)(int32_t)tm_center_y(G32(0x014FC7A4u));
    g_unit = sqrtf(g_m[6] * g_m[6] + g_m[7] * g_m[7] + g_m[8] * g_m[8]);
}

/* Ist etwas im Umkreis size um diesen Ort im Bild? Hinter dem letzten Tiefenfach
 * (1024 zu 8 Einheiten) zeichnet das Spiel nichts mehr. */
static int in_picture(uint32_t place, float size) {
    float o[3], edge[2] = { (float)s32(0x014F6CE8u), (float)s32(0x014F6CECu) };
    for (int r = 0; r < 3; r++) {
        o[r] = g_t[r];
        for (uint32_t k = 0; k < 3; k++) o[r] += g_m[3 * r + k] * (float)(int32_t)(G32(place + 4 * k) - G32(CAM_AT + 4 * k));
    }
    size *= g_unit;
    if (o[2] < 256.0f) return 0;
    for (int k = 0; k < 2; k++) {
        float at = g_mid[k] + g_lens * o[k] / o[2], r = g_lens * size / o[2];
        if (at + r < 0 || at - r > edge[k]) return 0;
    }
    if (o[2] - size > 8192.0f) { g_count.deep++; return 0; }
    return 1;
}

static int in_window(uint32_t o) {
    int32_t x = s32(o + 0x20), z = s32(o + 0x28);
    return x >= s32(0x0097D174u) && x <= s32(0x0097D0A0u) && z >= s32(0x0097BD60u) && z <= s32(0x0097BE80u);
}

/* So weit vom Kartenrand, wie die Figurenschleife es fuer Licht und Hoehe verlangt */
static int on_map(uint32_t o) {
    int32_t x = s32(o + 0x20) - 0x400, z = s32(o + 0x28) - 0x400;
    return x >= TILE && z >= TILE && x < (s32(MAP_W) - 1) * TILE && z < (s32(MAP_H) - 1) * TILE;
}

static int named(uint32_t o, const char* name) {
    uint32_t t = G32(o + 0x68);
    return t && !strcmp(GP(const char*, t), name);
}

/* Schloesser (Rueckruf 0x43c0b0) sind versteckt, bis der Rueckruf das erste Mal
 * laeuft: Er zeigt sie an ihrem Platz, solange die zugehoerige Tuer zu ist. */
static int lock_shut(uint32_t o) {
    uint32_t name = G32(o + 0x70);
    if (G32(o + 0x58) != 0x0043C0B0u || !name || !(G32(o + 0x74) | G32(o + 0x7C))) return 0;
    for (uint32_t i = 0; i < G32(TABLE_N) && i < OBJECTS; i++) {
        uint32_t d = G32(G32(TABLE) + 4 * i);
        if (!(G32(d + F_DC) & DC_DELETE) && named(d, GP(const char*, name))) return G8(d + 0x72) == 0;
    }
    return 0;
}

/* Uebersprungen, weil zu weit weg: derselbe Vergleich wie bei 0x457ebf. Der
 * Abstand +0xD4 ist von diesem Bild; ein eben erst angelegtes Objekt hat dort 0. */
static int asleep(uint32_t o) { return s32(o + 0xD8) != 0 && s32(o + 0xD4) > s32(o + 0xD8); }

/* Hauptobjekt, das zu sehen waere, aber in diesem Bild nicht gezeichnet wurde? */
static int wanted(uint32_t o, int mode) {
    uint32_t type = G8(o + 0x10E), dc = G32(o + F_DC), e0 = G32(o + F_E0), think = G32(o + 0x58);
    if (type != 1 && type != 4 && type != 6) return 0;
    if (dc & (DC_OFF | DC_DYING | DC_DELETE) || G16(o + 0xF8) || e0 & E0_SCREEN) return 0;
    if (!G16(o + 0xEC) || !G16(o + 0xEE) || G16(o + 0xF2) != 0x8000u) return 0;    /* Groesse 0; befristet */
    if (asleep(o)) {
        if (dc & DC_HIDDEN && !lock_shut(o)) return 0;
    } else if (!(dc & DC_AWAKE) || dc & DC_HIDDEN || in_window(o)) return 0;
    if (type == 1) {
        if (s8(o + 4) < 0) return 0;
        /* Reste von Wirkungen (Explosion, Regentropfen, Laub) */
        if (!think && named(o, "UNKNOWN")) return 0;
        /* CASANDRA ist bis zum Angriff unsichtbar */
        if (think == 0x004E90B0u) return 0;
    }
    /* Laserstrahl: Lage und Laenge setzt erst der wache Werfer */
    if (think == 0x004C27A0u) return 0;
    if (type == 6 && e0 & 0x100) return 0;
    int64_t up = (int64_t)s32(o + 0x24) - s32(CAM_AT + 4);
    if (up <= -0x8000 || up >= 0x8000 || !on_map(o)) return 0;
    if (mode == 1 && !in_window(o)) return 0;
    return in_picture(o + 0x20, (float)(type == 1 ? 2 * TILE : 6 * TILE));
}

/* ---- Kopien ---- */

static uint32_t copy_of(uint32_t o) {
    for (uint32_t i = g_n; i-- > 0;)
        if (g_from[i] == o) return g_copy + SIZE * i;
    return 0;
}

static uint32_t copy(uint32_t o) {
    if (g_n >= OBJECTS) return 0;
    uint32_t c = g_copy + SIZE * g_n;
    memcpy(GP(void*, c), GP(const void*, o), SIZE);
    g_from[g_n++] = o;
    G32(c + 0x4C) = 0;                                  /* Klang und Licht gehoeren dem Objekt */
    G32(c + 0x54) = 0;
    G16(c + 0x100) = 0;                                 /* Blinken und Treffer laufen im Schlaf nicht ab */
    G8(c + 0x10F) = 0;
    G32(c + F_DC) &= ~DC_PLAY;
    G32(c + F_E0) &= ~(E0_DRAWN | E0_BLINK);
    return c;
}

/* Eigene Farbe, die der Rueckruf setzt. Kurz nach dem Laden sind alle noch starr
 * (+0xF6 laeuft auch im Schlaf ab), dann ruft das Spiel ihn nicht. */
static void own_color(uint32_t c, uint8_t v) {
    if (!G16(c + 0xF4) && !G16(c + 0xF6)) G8(c + 0xC4) = G8(c + 0xC5) = G8(c + 0xC6) = v;
}

/* Nebelschwaden 0x49af30 und 0x49b190: Aussehen allein aus der Uhr +0x70 */
static void fog(uint32_t c) {
    int32_t clock = s32(c + 0x70), wave = s16(SINE + 4 * ((clock >> 2) & 0xFFF)), up = abs(wave), dim = 0x8000 - s32(0x005A07A4u);
    G16(c + 0x40) = (uint16_t)((wave >> 4) + s16(c + 0x78));
    if (G32(c + 0x58) == 0x0049B190u) { own_color(c, (uint8_t)((up * 60 >> 12) + 0x3C)); return; }
    G32(c + 0x24) = G32(c + 0xCC) + G32(c + 0x74);
    G16(c + 0xEC) = (uint16_t)((wave >> 8) + 0x320);
    G16(c + 0xF0) = (uint16_t)((s16(SINE + 4 * ((clock >> 1) & 0xFFF)) >> 8) + 0x320);
    G8(c + 0xC4) = (uint8_t)(((up * 60 >> 12) + 10) * dim >> 15);
    G8(c + 0xC5) = (uint8_t)(((up * 120 >> 12) + 10) * dim >> 15);
    G8(c + 0xC6) = (uint8_t)(((up * 40 >> 12) + 10) * dim >> 15);
}

/* Leute (0x457400), die noch nie gelaufen sind: Haltung wie FUN_00456a70 (geht)
 * bzw. FUN_00456b50 (steht), Gehende schauen zu ihrem naechsten Wegpunkt. */
static void person(uint32_t c) {
    int walks = G32(c + 0x6C) != 0 && G8(c + 0xAF) == 0;
    int8_t b0 = s8(c + 0xB0), b1 = s8(c + 0xB1), b2 = s8(c + 0xB2);
    if (walks) {
        if (b1 != -1) G8(c + 5) = (uint8_t)b1;
        else if (b0 != -1) G8(c + 5) = (uint8_t)b0;
        double x = (double)s32(c + 0x70) - s32(c + 0x20), z = (double)s32(c + 0x78) - s32(c + 0x28);
        if (x != 0 || z != 0) G16(c + 0x40) = (uint16_t)((int)floor(atan2(x, -z) * (2048.0 / 3.14159265358979) + 0.5) & 0xFFF);
    } else if (s8(c + 5) != G8(c + 0xB3))      /* wie 0x456b57: +0xB3 ohne Vorzeichen */
        G8(c + 5) = (uint8_t)(b0 != -1 && b0 != b1 ? b0 : b2 != -1 && b2 != b1 ? b2 : b1);
}

/* Speicherkristall: die Schwebehoehe setzt das Spiel erst nach dem Zeichnen
 * (0x50f442). Seine 20 Kacheln Umkreis reichen ueber das Fenster hinaus, er kann
 * also wach und trotzdem noch nie gezeichnet sein. */
static void hover(uint32_t c) {
    if (G32(c + 0x58) != 0x0050F320u) return;
    G32(c + 0x24) = G32(c + 0xC8) + 0xC00 + (uint32_t)(s16(SINE + 4 * (G16(c + 0x40) & 0xFFFu)) / 8);
}

/* Was das Spiel erst beim Aufwachen setzt: Licht und Hoehe der Kachel und das,
 * was der erste Aufruf des Rueckrufs am Aussehen aendert. */
static void wake_up(uint32_t c) {
    uint32_t think = G32(c + 0x58), e0 = G32(c + F_E0), at[2] = { c + 0x20, c + 0xC8 };
    int fresh = G8(c + 0x10E) == 1 && s8(c + 6) == -1;      /* noch nie gezeichnet */
    if (G32(c + F_DC) & DC_HIDDEN) {                        /* Schloss, siehe lock_shut */
        G32(c + F_DC) &= ~DC_HIDDEN;
        for (uint32_t k = 0; k < 3; k++) {
            G32(c + 0x20 + 4 * k) = G32(c + 0x74 + 4 * k);
            G16(c + 0x40 + 2 * k) = G16(c + 0x80 + 4 * k);
        }
        if (!on_map(c)) return;
    }
    int32_t cell = ((s32(c + 0x28) - 0x400) >> 11) * s32(MAP_W) + ((s32(c + 0x20) - 0x400) >> 11);
    G8(c + 0x112) = G8(G32(CELLS) + 8 * (uint32_t)cell) & 0xF;
    G32(c + 0xCC) = tm_menu_call(GROUND, 2, at);
    if (e0 & 0x2000000) G32(c + 0xC8) = G32(c + 0x24);
    switch (think) {
    case 0x004015EBu: if (fresh) person(c); break;
    case 0x0049CA40u: if (fresh) G32(c + 0x24) = G32(c + 0x80) + 0xCC; break;      /* Feen schweben */
    case 0x0049C300u: if (fresh) G32(c + 0x24) = G32(c + 0x80) + (G8(c + 0xAF) == 3 ? 0x800 : 0x1000); break;
    case 0x004BD190u: case 0x004E83B0u: case 0x004E8D40u: own_color(c, 0xFF); break;
    case 0x004D6C10u: /* Gespenst: leuchtend durchscheinend */
        own_color(c, 0xFF);
        if (!G16(c + 0xF4) && !G16(c + 0xF6)) G8(c + 0xC7) = 2;
        break;
    case 0x0049AF30u: case 0x0049B190u: fog(c); break;
    case 0x00435B80u:                                       /* Klingenfalle: steckt im Boden, bis der Held kommt (0x438510) */
        if ((G32(c + 0xE4) & 0x64000) == 0x40000 && G8(c + 0x74) == 5 && !G8(c + 0x75)) G32(c + 0x24) = G32(c + 0x88);
        break;
    case 0x00506A10u: own_color(c, 0x80); break;
    case 0x00474960u: G32(c + F_DC) &= ~0x2000u; break;     /* Sandwurm: kein Schatten */
    }
}

/* ---- Zeichnen ---- */

static void draw(uint32_t va, uint32_t c) { tm_menu_call(va, 1, &c); }

/* Rueckruf +0x5C, den das Spiel nach dem Zeichnen ruft: nur die, die selbst nur
 * zeichnen oder die Farbe der Kopie aendern. */
static void after(uint32_t c) {
    uint32_t f = G32(c + 0x5C);
    if (!(G32(c + F_E0) & E0_DRAWN)) return;
    if (f != 0x0043E3C0u && f != 0x004763A0u && f != 0x00442D20u && f != 0x00435F50u) return;
    if (f == 0x0043E3C0u) G32(c + 0x74) += (uint32_t)(g_time * 128 >> 12);
    if (f == 0x00435F50u) G32(c + 0x70) += (uint32_t)(g_time * 100 >> 12);
    tm_view_object(c);
    draw(f, c);
    tm_view_object(0);
}

/* Lampensterne, die FUN_0044b520 auslaesst, weil die Lampe ausserhalb ihres
 * Fensters steht. Ohne Funken und ohne Flackern, beides aendert die Lampe. */
static void stars(void) {
    static uint32_t place;                  /* Ort des Sterns, gelesen wie ein Objekt */
    int32_t x, z, size;
    if (!(G32(0x0097D150u) & 1) || !tm_view_light_window(&x, &z, &size)) return;
    if (!place && !(place = GVA(hc_alloc(0x40)))) return;
    for (uint32_t i = 0; i < G32(0x00978E04u) && i < 64; i++) {
        uint32_t l = G32(0x0097B340u + 4 * i);
        if (!l || G16(l + 0x28) & 0x100 || !G16(l + 0x2A)) continue;
        int32_t bright = s16(l + 0x1C), r = s16(l + 0x12), lx = s32(l), lz = s32(l + 8), wave = 0;
        if (bright <= 0) continue;
        if (!(lx + r < x || x + size < lx - r || lz + r < z || z + size < lz - r)) continue;
        if (G8(l + 0x17) == 5) wave = s16(SINE + 4 * (G32(CLOCK) & 0xFFFu)) >> 3;
        G32(place + 0x20) = (uint32_t)lx;
        G32(place + 0x24) = G32(l + 4) + (uint32_t)wave;
        G32(place + 0x28) = (uint32_t)lz;
        if (!in_picture(place + 0x20, TILE)) continue;
        uint32_t a[7] = { place + 0x20, (uint32_t)(int32_t)s16(l + 0x2C) };
        for (uint32_t k = 0; k < 3; k++) a[2 + k] = (uint32_t)((int32_t)G8(l + 0x30 + k) * bright >> 12);
        a[5] = (uint32_t)(int32_t)s16(l + 0x2A) | (G8(l + 0x17) == 5 ? 0x10u : 0u);
        a[6] = 3;
        tm_view_object(place);
        tm_menu_call(DRAW_STAR, 7, a);
        tm_view_object(0);
        g_count.stars++;
    }
}

/* Testhilfe TM_FIGUREN=1: einmal je Sekunde */
static void report(int mode) {
    static int want = -1;
    static unsigned last;
    unsigned now = tm_test_ms() / 1000;
    if (want < 0) want = getenv("TM_FIGUREN") != NULL;
    if (want && now != last) {
        int32_t reach = 0;                  /* weiteste Figur mit Umkreis, die das Spiel in diesem Bild bewegt */
        unsigned awake = 0;
        last = now;
        for (uint32_t i = 0; i < G32(TABLE_N) && i < OBJECTS; i++) {
            uint32_t o = G32(G32(TABLE) + 4 * i);
            if (!s32(o + 0xD8) || asleep(o) || G32(o + F_E0) & E0_PART) continue;
            awake++;
            if (s32(o + 0xD4) > reach) reach = s32(o + 0xD4);
        }
        fprintf(stderr, "[fern] %u s, Art %d: %u Figuren, %u Teile, %u Modelle, %u Sterne; %u hinter dem letzten Tiefenfach, %u ohne Platz; %u wach bis %.1f Kacheln\n",
                now, mode, g_count.figures, g_count.parts, g_count.models, g_count.stars, g_count.deep, g_count.full, awake, reach / (double)TILE);
    }
    memset(&g_count, 0, sizeof g_count);
}

#define RESERVE 0x20000u                    /* Platz fuer alles, was danach noch gezeichnet wird */

void tm_fern_figures(void) {
    int mode = tm_fern_mode();
    uint32_t step = G32(STEP);
    g_n = g_nmodel = 0;
    if (!mode) return;
    if (!g_copy && !(g_copy = GVA(hc_alloc(SIZE * OBJECTS)))) return;
    g_time += step;
    tm_speicher_fern(0, NULL);
    camera();
    keep(0);
    G32(STEP) = 0;                          /* sonst springt eine stehende Figur zwischen zwei Bildern */
    for (uint32_t i = 0; i < G32(TABLE_N) && i < OBJECTS; i++) {
        uint32_t o = G32(G32(TABLE) + 4 * i), c;
        if (G32(o + F_E0) & E0_PART) {
            /* Rumpf, Kopf, Fluegel stehen in der Tabelle direkt hinter der
             * Hauptfigur; ihre Lage rechnet das Spiel aus deren Kopie. */
            uint32_t up = copy_of(G32(o + 0x6C));
            if (!up || G32(o + F_DC) & (DC_OFF | DC_DELETE) || s8(o + 4) < 0 || s8(o + 5) < 0 || !(c = copy(o))) continue;
            G32(c + 0x6C) = up;
            draw(DRAW_FIGURE, c);
            draw(DRAW_SHADOW, c);
            g_count.parts++;
            continue;
        }
        if (!wanted(o, mode)) continue;
        if (tm_view_pool_left() < RESERVE) { g_count.full++; continue; }
        if (!(c = copy(o))) break;
        if (asleep(o)) wake_up(c);
        hover(c);
        G32(c + F_E0) |= E0_WINDOW;
        if (G8(c + 0x10E) == 1) {
            if (s8(c + 5) < 0) { g_n--; continue; }
            draw(DRAW_FIGURE, c);
            draw(DRAW_SHADOW, c);
            after(c);
            g_count.figures++;
        } else {
            draw(DRAW_SHADOW, c);
            G32(c + F_E0) |= E0_DRAWN;
            after(c);
            g_model[g_nmodel++] = c;
        }
    }
    if (mode == 2) stars();
    keep(1);
    tm_speicher_fern(1, "Figuren");
    if (!g_nmodel) report(mode);
}

/* Hoechstens so viel schreibt FUN_00511d90 fuer dieses Modell in den Polygonspeicher */
static uint32_t model_size(uint32_t c) {
    int live = G8(c + 0x10E) == 6;
    int32_t n = live ? s8(c + 0xA) : s16(c);
    if (n < 0 || n >= (live ? 0x40 : 0x80)) return 0;
    uint32_t m = G32((live ? MODELS_LIVE : MODELS) + 4 * (uint32_t)n);
    if (!m) return 0;
    uint32_t tri = G16(m), quad = G16(m + 2);
    return tri * (60 + 48) + quad * (76 + 56) + (live ? G16(m + 6) * 1200u : 0u) + 64;
}

/* Die Modelle dieses Bildes sind gezeichnet und die Liste ist leer: noch einmal,
 * mit den Kopien, hoechstens 64 auf einmal. */
void tm_fern_models(void) {
    static uint8_t* was;
    static uint32_t cap;
    if (!g_nmodel) return;
    /* Eckpunkte des zuletzt gezeichneten bewegten Modells: Angriffe von Bossen
     * lesen sie im naechsten Bild (FUN_004d3770). */
    uint32_t points = G32(0x0059D7F0u), len = points && G32(0x0059D7A0u) ? G16(G32(0x0059D7A0u) + 0x24) * 8u : 0;
    if (len > cap) {
        uint8_t* p = realloc(was, len);
        if (!p) { g_nmodel = 0; return; }
        was = p;
        cap = len;
    }
    tm_speicher_fern(0, NULL);
    if (len) memcpy(was, GP(const void*, points), len);
    keep(0);
    G32(STEP) = 0;
    tm_view_object(0);                      /* Ecken der Modelle zaehlen ab dem Modell */
    uint32_t left = tm_view_pool_left(), n = 0;
    for (uint32_t i = 0; i < g_nmodel; i++) {
        uint32_t c = g_model[i], size = model_size(c);
        if (!size) continue;
        if (left < RESERVE + size) { g_count.full++; continue; }
        left -= size;
        G32(c + F_E0) &= ~0x400000u;        /* sonst meldet das Modell Gelenke an die Boss-Logik */
        if (G8(c + 0x10E) == 6) {
            if (G8(c + 0xB) != G8(c + 0xC)) {   /* gewuenschte Animation noch nicht begonnen: ihr Anfang */
                G8(c + 0xD) = G8(c + 0xE) = 0;
                G16(c + 4) = 0x1000;
            }
            if (s8(c + 0xE) < 0) G8(c + 0xE) = 0;
        }
        G32(MODEL_LIST + 4 * n++) = c;
        g_count.models++;
        if (n == MODEL_MAX) {
            G32(MODEL_N) = n;
            tm_menu_call(DRAW_MODELS, 0, NULL);
            left = tm_view_pool_left();
            n = 0;
        }
    }
    if (n) {
        G32(MODEL_N) = n;
        tm_menu_call(DRAW_MODELS, 0, NULL);
    }
    keep(1);
    if (len) memcpy(GP(void*, points), was, len);
    tm_speicher_fern(1, "Modelle");
    g_nmodel = 0;
    report(tm_fern_mode());
}
