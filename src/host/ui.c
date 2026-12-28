/*
 * Neue Menues (ui.h, NOTES "Neue Menues"): Zustand, Bedienung und Aufbau der
 * Seiten. Gezeichnet wird mit ui_draw.c.
 *
 * Das Spiel entscheidet weiterhin, wann Haupt- und Pausemenue offen sind
 * (Tabelle in 0x59E290, Eintrag 0x59E28C != 0; menu.c tauscht die Tabellen).
 * Ist eine der beiden offen, uebernimmt tm_ui_frame Eingabe und Bild anstelle
 * von FUN_00453d90. Einstellungen und Speichern/Laden sind Seiten darueber:
 * das Spiel bleibt solange im Titelbild bzw. in der Pause, sein eigener
 * Speichern/Laden-Bildschirm (FUN_0044d520), die Optionen (FUN_00460720) und
 * die Tastenbelegung (FUN_00443eb0) laufen nicht mehr. F11 und das Ende des
 * Spiels oeffnen die Seite Speichern/Laden ueber tm_ui_saveload.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define DIRECTINPUT_VERSION 0x0700
#include <dinput.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audio.h"
#include "dinput_host.h"
#include "display.h"
#include "dx7.h"
#include "gamepad.h"
#include "grafik.h"
#include "guest.h"
#include "hcom.h"
#include "lang.h"
#include "menu.h"
#include "plat.h"
#include "port.h"
#include "rgl.h"
#include "settings.h"
#include "stadt.h"
#include "dolch.h"
#include "tasten.h"
#include "ui.h"
#include "ui_draw.h"
#include "vergleich.h"

#define T(de, en) tm_lang_text(de, en)

/* Gastadressen (Dekompilate: NOTES "Neue Menues") */
#define MENU_CUR      0x0059E28Cu   /* gewaehlter Eintrag, 0 = kein Menue */
#define MENU_TABLE    0x0059E290u
#define GAME_MODE     0x00563C84u   /* Bit 0 Titel, 0x200 Speichern/Laden, 0x800 Spiel, 0x40000 Abspann */
#define MODE_SEEN     0x00563C88u   /* -1: Modus neu einrichten (Tastentabellen) */
#define PAUSE_FLAGS   0x0059DE34u   /* Bit 0: Pause */
#define SHOT_FRAMES   0x0059DE14u   /* Vorschaubild wird aufgenommen */
#define PAD           0x00EE93A4u   /* neu gedrueckt: Richtungen, 0xC0 Wahl, 0x10 Abbruch, 0x800 Esc, 0x20 Entf */
#define MOUSE_BITS    0x0059CB10u   /* dasselbe von der Maus */
#define MOUSE_X       0x0059CB14u   /* int16, 640x480-Raum */
#define MOUSE_Y       0x0059CB16u
#define INPUT_FLAGS   0x0055B7B8u   /* 2 Zeiger sichtbar, 4/8/0x10 Maustasten, Bit 30 Mausrad dreht Kamera */
#define FORCE_FB      0x0055B828u
#define TICK          0x00DE8F60u   /* Bilddauer, 0x1000 = 1/25 s */
#define OT_INDEX      0x0059CB1Cu
#define PRIM_NEXT     0x0059DE10u
#define TITLE_IDLE    0x007FD564u   /* laeuft ab bis zum Abspann */
#define TITLE_ANIM    0x00580678u
#define PLAYER        0x0059142Cu
#define STATS         0x005913ACu
#define SAVE_OK       0x00563C68u
#define SAVE_BUF      0x00558DA0u
#define THUMB_BUF     0x00971180u
#define GAMMA         0x00558E4Cu
#define GAMMA_SLIDER  0x00564CFCu
#define KEY_TABLE     0x0055E8F8u   /* Eintraege 0x50 Byte (settings.c) */
#define KEY_DEFAULTS  0x0055E8BCu   /* je Aktion 4 Byte, dann Mausrad, Force Feedback */

/* ------------------------------------------------------------ Zustand */
enum { R_NONE, R_MAIN, R_PAUSE, R_SAVE, R_DEAD };     /* R_SAVE: F11, R_DEAD: Spiel zu Ende */
enum { P_ROOT, P_SET, P_SLOTS };
enum { TAB_VIEW, TAB_SOUND, TAB_KEYS, TAB_GAME, TAB_N };
enum { A_LOAD, A_SAVE, A_DEL, A_N };

typedef struct {
    uint8_t used, level, stage;
    int hp, hp_max, mana, mana_max;
    uint32_t time;
} slot_t;
enum { SLOTS = 10, QUICK = 9 };

static struct {
    int root, page, sel, root_sel, tab;
    int col;                /* Tastenbelegung: Spalte */
    int cap, cap_pad;       /* 1: wartet auf neue Taste bzw. neuen Knopf des Controllers */
    int hold;               /* nach der Aufnahme: warten, bis alles losgelassen ist */
    int act, ask, ask_sel;  /* Speichern/Laden: Aktion, Rueckfrage zu Aktion ask-1 */
    const char* msg;
    int gamma_max;
    int drag;
    int mx, my, rbtn;       /* letzte Mauslage, rechte Taste */
    int tab_key;
    DWORD now, page_since, sel_since;
    slot_t slot[SLOTS];
    int thumb_slot, thumb_new;
} g;

static int g_on;
static int g_mark;                          /* Marke fuer dieses Bild gesetzt */
static int g_mark_title;
static tm_menu_set g_set;
static tm_grafik_set g_disp, g_disp_saved;  /* Seite Anzeige: gewaehlt und gespeichert */
static int g_gamma_saved;
static int g_rate[32], g_rates;
static uint8_t* g_buf;                      /* Gastspeicher fuer Spielstandslisten */
static uint8_t g_thumb[160 * 120];
static char g_start[48];                    /* Name des Startpunkts, leer ohne INFERNAL_MENU */

static uint32_t call0(uint32_t va) { return tm_menu_call(va, 0, NULL); }
static uint32_t call1(uint32_t va, uint32_t a) { return tm_menu_call(va, 1, &a); }

static void sound(const char* name) {
    /* wie bei 0x5245E2: FUN_00519b40(Name) sucht den Ton, die uebrigen Werte
     * bleiben auf dem Stack liegen und gehoeren zu FUN_0051aad0 */
    uint32_t a[7] = { call1(0x00519B40u, hc_str(name)), 0x1000, 0xFFFFFFFFu, 0xFFFFFFFFu, 8, 0, 0 };
    tm_menu_call(0x0051AAD0u, 7, a);
}
#define SND_MOVE() sound("MENU_SELECT")
#define SND_OK()   sound("MENU_POSITIVE")
#define SND_BACK() sound("MENU_NEGATIVE")

static void go(int page, int sel) {
    g.page = page;
    g.sel = sel;
    g.cap = g.ask = g.drag = 0;
    g.msg = NULL;
    g.page_since = g.sel_since = g.now;
}

/* ------------------------------------------------------------ Trefferflaechen
 * Beim Zeichnen gemerkt, im naechsten Bild fuer die Maus benutzt. */
enum { H_ROW = 0, H_TAB = 100, H_ACT = 110, H_YES = 120, H_NO, H_DEC = 200, H_INC = 300, H_SLIDE = 400, H_COL0 = 500, H_COL1 = 600 };
static struct { int id; float x, y, w, h; } g_hit[96];
static int g_hits;

static void hit(int id, float x, float y, float w, float h) {
    if (g_hits < (int)(sizeof g_hit / sizeof g_hit[0])) {
        g_hit[g_hits].id = id;
        g_hit[g_hits].x = x, g_hit[g_hits].y = y, g_hit[g_hits].w = w, g_hit[g_hits].h = h;
        g_hits++;
    }
}

static int hit_at(float x, float y) {       /* zuletzt gemerkte liegen oben */
    for (int i = g_hits - 1; i >= 0; i--)
        if (x >= g_hit[i].x && x < g_hit[i].x + g_hit[i].w && y >= g_hit[i].y && y < g_hit[i].y + g_hit[i].h) return g_hit[i].id;
    return -1;
}

static int hit_pos(int id, float x) {       /* 0..1000 innerhalb der Flaeche */
    for (int i = 0; i < g_hits; i++)
        if (g_hit[i].id == id) {
            float f = (x - g_hit[i].x) / g_hit[i].w;
            return (int)((f < 0 ? 0 : f > 1 ? 1 : f) * 1000.0f + 0.5f);
        }
    return 0;
}

/* ------------------------------------------------------------ Tastenbelegung */
static const struct { const char* kfg; const char* de; const char* en; } k_act[] = {
    { "KFG_ACTION", "Aktion", "Action" },
    { "KFG_JUMP", "Springen", "Jump" },
    { "KFG_SPELL", "Zauberspruch", "Spell" },
    { "KFG_TOOL", "Werkzeug", "Tool" },
    { "KFG_CAML", "Kamera links", "Camera left" },
    { "KFG_CAMR", "Kamera rechts", "Camera right" },
    { "KFG_INVENTORY", "Rucksack", "Backpack" },
    { "KFG_MAP", "Karte", "Map" },
    { "KFG_QUESTLOG", "Questlog", "Quest log" },
    { "KFG_MOUSEWALK", "Laufen mit Maus", "Walk with mouse" },
};
#define N_ACT ((int)(sizeof k_act / sizeof k_act[0]))

static uint32_t key_entry(int i) {
    for (uint32_t e = KEY_TABLE; G32(e); e += 0x50)
        if (G16(e + 8) && !strcmp(GP(const char*, G32(e)), k_act[i].kfg)) return e;
    return 0;
}
#define BIND(e, col) ((e) + 0x2Au + 0x22u * (uint32_t)(col))        /* Geraet, Code */

static const struct { uint8_t dik; const char* de; const char* en; } k_keys[] = {
    { DIK_TAB, "Tab", "Tab" }, { DIK_LCONTROL, "Strg links", "Left Ctrl" }, { DIK_RCONTROL, "Strg rechts", "Right Ctrl" },
    { DIK_LSHIFT, "Umschalt links", "Left Shift" }, { DIK_RSHIFT, "Umschalt rechts", "Right Shift" },
    { DIK_LMENU, "Alt links", "Left Alt" }, { DIK_RMENU, "Alt Gr", "Right Alt" }, { DIK_SPACE, "Leertaste", "Space" },
    { DIK_BACK, "R\xFC" "cktaste", "Backspace" }, { DIK_CAPITAL, "Feststelltaste", "Caps Lock" },
    { DIK_INSERT, "Einfg", "Insert" }, { DIK_DELETE, "Entf", "Delete" }, { DIK_HOME, "Pos 1", "Home" }, { DIK_END, "Ende", "End" },
    { DIK_PRIOR, "Bild auf", "Page Up" }, { DIK_NEXT, "Bild ab", "Page Down" }, { DIK_LEFT, "Pfeil links", "Left" },
    { DIK_RIGHT, "Pfeil rechts", "Right" }, { DIK_UP, "Pfeil auf", "Up" }, { DIK_DOWN, "Pfeil ab", "Down" },
    { DIK_NUMPAD0, "Num 0", "Num 0" }, { DIK_NUMPAD1, "Num 1", "Num 1" }, { DIK_NUMPAD2, "Num 2", "Num 2" },
    { DIK_NUMPAD3, "Num 3", "Num 3" }, { DIK_NUMPAD4, "Num 4", "Num 4" }, { DIK_NUMPAD5, "Num 5", "Num 5" },
    { DIK_NUMPAD6, "Num 6", "Num 6" }, { DIK_NUMPAD7, "Num 7", "Num 7" }, { DIK_NUMPAD8, "Num 8", "Num 8" },
    { DIK_NUMPAD9, "Num 9", "Num 9" }, { DIK_DECIMAL, "Num Komma", "Num ." }, { DIK_ADD, "Num +", "Num +" },
    { DIK_SUBTRACT, "Num -", "Num -" }, { DIK_MULTIPLY, "Num *", "Num *" }, { DIK_DIVIDE, "Num /", "Num /" },
    { DIK_NUMPADENTER, "Num Eingabe", "Num Enter" }, { DIK_NUMLOCK, "Num", "Num Lock" }, { DIK_PAUSE, "Pause", "Pause" },
    { DIK_SCROLL, "Rollen", "Scroll Lock" },
};

/* Text einer Belegung. Buchstaben und Zeichen haengen von der Tastatur ab,
 * die fragt das Spiel selbst ab (FUN_00445960, Text vor dem Geraet). */
static const char* bind_text(uint32_t e, int col, char out[40]) {
    uint32_t b = BIND(e, col);
    int dev = G8(b), code = G8(b + 1);
    if (dev == 0) return "-";
    if (dev == 1)
        for (size_t i = 0; i < sizeof k_keys / sizeof k_keys[0]; i++)
            if (k_keys[i].dik == code) return T(k_keys[i].de, k_keys[i].en);
    if (dev == 2)
        return code == 8 ? T("Maus links", "Left mouse") : code == 4 ? T("Maus rechts", "Right mouse") : T("Maus Mitte", "Middle mouse");
    if (dev == 3) {
        snprintf(out, 40, T("Knopf %d", "Button %d"), code + 1);
        return out;
    }
    call1(0x00445960u, b - 0x20u);
    snprintf(out, 40, "%.31s", GP(const char*, b - 0x20u));
    return out[0] ? out : "?";
}

static int key_allowed(int dik) {           /* fest vergeben: Esc, Eingabe, F1 bis F12, Windows-Tasten */
    return dik != DIK_ESCAPE && dik != DIK_RETURN && !(dik >= DIK_F1 && dik <= DIK_F10) && dik != DIK_F11 && dik != DIK_F12 &&
           dik != DIK_LWIN && dik != DIK_RWIN && dik != DIK_APPS && dik != DIK_SYSRQ;
}

static int any_down(void) {
    if (tm_pad_down()) return 1;
    for (int k = 1; k < 256; k++)
        if (tm_di_key((unsigned)k)) return 1;
    return (G32(INPUT_FLAGS) & 0x1Cu) != 0;
}

/* Neue Belegung; war sie schon vergeben, bekommt die andere Stelle die alte. */
static void bind_set(int row, int col, int dev, int code) {
    uint32_t to = BIND(key_entry(row), col);
    for (uint32_t e = KEY_TABLE; G32(e); e += 0x50) {
        if (!G16(e + 8)) continue;
        for (int c = 0; c < 2; c++)
            if (G8(BIND(e, c)) == dev && G8(BIND(e, c) + 1) == code) {
                G8(BIND(e, c)) = G8(to);
                G8(BIND(e, c) + 1) = G8(to + 1);
            }
    }
    G8(to) = (uint8_t)dev;
    G8(to + 1) = (uint8_t)code;
}

/* Der Controller ist das zuletzt benutzte Geraet, und seine Bilder sind da. */
static int pad_shown(void) { return tm_keys_style() != TM_KEYS_KBD && ud_button_width(0, 40) > 0; }

/* Tastenbilder der Dialoge neu bestimmen (FUN_00445b80 traegt sie nach 0x14DFA60
 * ein, sonst nur beim Laden eines Levels). Es liest dafuer den Tastentext jeder
 * Belegung, den FUN_00445960 schreibt. */
static void binds_changed(void) {
    for (uint32_t e = KEY_TABLE; G32(e); e += 0x50)
        if (G16(e + 8))
            for (int c = 0; c < 2; c++) call1(0x00445960u, BIND(e, c) - 0x20u);
    call1(0x00445B80u, 0x014DFA60u);
}

/* Controller: "Laufen mit Maus" gibt es dort nicht, die Zeile steht fuer Menue. */
#define PAD_ROW_MENU (N_ACT - 1)
static uint32_t pad_row_bits(int row) {
    uint32_t e = row == PAD_ROW_MENU ? 0 : key_entry(row);
    return e ? G16(e + 8) : TM_PAD_MENU;
}

static void capture_pad(void) {
    uint32_t d = tm_pad_down(), bits = pad_row_bits(g.sel);
    if (!d) return;
    if (d & TM_PAD_DPAD) {                  /* nicht belegbar, bricht ab */
        SND_BACK();
    } else {
        int k = 0;
        while (!(d >> k & 1u)) k++;
        if (tm_pad_bind(bits, g.col, k)) {
            /* die Plaetze folgen der Reihenfolge der Knoepfe */
            g.col = tm_pad_button(bits, 0) != k;
            SND_OK();
        } else {
            g.msg = T("Diesen Knopf brauchen die Men\xFCs", "The menus need this button");
            SND_BACK();
        }
    }
    g.cap = 0;
    g.hold = 1;
}

/* Aufnahme: erst muss alles losgelassen sein, dann gilt die naechste Taste
 * oder der naechste Knopf. */
static void capture(void) {
    if (pad_shown() != g.cap_pad) {         /* zum anderen Geraet gegriffen: abbrechen */
        g.cap = 0;
        g.hold = 1;
        return;
    }
    if (g.cap == 1) {
        if (!any_down()) g.cap = 2;
        return;
    }
    if (g.cap_pad) { capture_pad(); return; }
    int dev = 0, code = 0;
    if (tm_di_key(DIK_ESCAPE)) {
        SND_BACK();
    } else {
        for (int k = 1; k < 256 && !dev; k++)
            if (tm_di_key((unsigned)k) && key_allowed(k)) dev = 1, code = k;
        uint32_t m = G32(INPUT_FLAGS) & 0x1Cu;
        if (!dev && m) dev = 2, code = m & 8 ? 8 : m & 4 ? 4 : 0x10;
        if (!dev) return;
        bind_set(g.sel, g.col, dev, code);
        binds_changed();
        SND_OK();
    }
    g.cap = 0;
    g.hold = 1;
}

static void bind_defaults(void) {
    uint32_t d = KEY_DEFAULTS;
    for (uint32_t e = KEY_TABLE; G32(e); e += 0x50) {
        if (!G16(e + 8)) continue;
        for (int c = 0; c < 2; c++, d += 2) {
            G8(BIND(e, c)) = G8(d);
            G8(BIND(e, c) + 1) = G8(d + 1);
        }
    }
    binds_changed();
}

/* Knoepfe des Controllers zu Aktions-Bits nebeneinander, Mitte cx: der from-te
 * bis hoechstens vor dem to-ten. Rueckgabe: Anzahl */
static int pad_buttons(uint32_t bits, int from, int to, float cx, float y, float h) {
    float w = 0;
    int n = from, k;
    for (; n < to && (k = tm_pad_button(bits, n)) >= 0; n++) w += ud_button_width(k, h) + (n > from ? 6.0f : 0.0f);
    float x = cx - w * 0.5f;
    for (int i = from; i < n; i++) {
        k = tm_pad_button(bits, i);
        ud_button(tm_keys_style() == TM_KEYS_PS, k, x, y, h);
        x += ud_button_width(k, h) + 6.0f;
    }
    return n - from;
}

/* ------------------------------------------------------------ Einstellungen */
enum { K_CHOICE, K_SLIDER, K_KEY, K_ACTION };
enum { V_MODE, V_RES, V_SCALE, V_GFX, V_SMOOTH, V_VSYNC, V_FPS, V_SHOW_FPS, V_SHOW_DEV, V_GAMMA, V_BRIGHT };     /* row_t.id je Seite */
enum { SO_OUT, SO_VOL };                /* SO_VOL + 0..2 */
enum { GA_LANG, GA_WHEEL, GA_VIB, GA_GORE, GA_VIDEO, GA_TOWN };
typedef struct { int id; const char* label; int kind, value, max; const char* text; } row_t;
#define ROW_MAX 12

static int gamma_get(void) {                /* wie 0x4606D0: Gamma = 0,5 + Regler/10 */
    float v;
    uint32_t b = G32(GAMMA);
    memcpy(&v, &b, 4);
    int r = (int)((v - 0.5f) * 10.0f + 0.5f);
    return r < 0 ? 0 : r > 20 ? 20 : r;
}

static int rate_index(void) {
    for (int i = 0; i < g_rates; i++)
        if (g_rate[i] == g_disp.fps) return i;
    return 0;
}

static const char* rate_text(void) {
    static char t[12];
    snprintf(t, sizeof t, "%d", g_disp.fps);
    return g_disp.fps ? t : T("Unbegrenzt", "Unlimited");
}

/* Handy: Bild in Prozent der Bildschirmgroesse rechnen, gespeichert wie sonst als
 * Breite und Hoehe. */
static const int k_scale[] = { 50, 75, 100 };
#define SCALE_N ((int)(sizeof k_scale / sizeof k_scale[0]))

static void screen_size(int* w, int* h) {
    unsigned dw = 0, dh = 0;
    if (!tm_plat_desktop(&dw, &dh, NULL) || !dw || !dh) dw = 1920, dh = 1080;
    *w = (int)(dw > dh ? dw : dh);          /* quer */
    *h = (int)(dw > dh ? dh : dw);
}

static int scale_index(void) {
    int w, h, best = SCALE_N - 1;
    screen_size(&w, &h);
    for (int i = 0; i < SCALE_N; i++)
        if (abs(g_disp.h - h * k_scale[i] / 100) < abs(g_disp.h - h * k_scale[best] / 100)) best = i;
    return best;
}

static void scale_set(int i) {
    int w, h;
    screen_size(&w, &h);
    g_disp.w = (w * k_scale[i] / 100 + 1) & ~1;
    g_disp.h = (h * k_scale[i] / 100 + 1) & ~1;
}

static const char* scale_text(void) {
    static char t[12];
    snprintf(t, sizeof t, "%d %%", k_scale[scale_index()]);
    return t;
}

static void gamma_set(int v) {
    G16(GAMMA_SLIDER) = (uint16_t)v;
    call0(0x004606D0u);
}

static int display_changed(void) {
    return g_disp.full != g_disp_saved.full || g_disp.w != g_disp_saved.w || g_disp.h != g_disp_saved.h ||
           g_disp.retro != g_disp_saved.retro || g_disp.vsync != g_disp_saved.vsync || g_disp.fps != g_disp_saved.fps ||
           g_disp.show_fps != g_disp_saved.show_fps || g_disp.show_dev != g_disp_saved.show_dev || g_disp.bright != g_disp_saved.bright ||
           g_disp.smooth != g_disp_saved.smooth || gamma_get() != g_gamma_saved;
}

static int rows(row_t* r) {
    int n = 0;
#define ROW(i, l, k, v, m, t) (r[n].id = (i), r[n].label = (l), r[n].kind = (k), r[n].value = (v), r[n].max = (m), r[n].text = (t), n++)
    const char* on[2] = { T("Aus", "Off"), T("An", "On") };
    const char* dev[3] = { on[0], T("Im Pausemen\xFC", "Paused"), T("Immer", "Always") };
    const char* gore[3] = { T("Keine", "None"), T("Original", "Original"), T("Mehr", "More") };
    int mobile = tm_plat_mobile();
    switch (g.tab) {
    case TAB_VIEW:
        if (mobile) {                       /* immer ganzer Bildschirm */
            ROW(V_SCALE, T("Renderaufl\xF6sung", "Render resolution"), K_CHOICE, scale_index(), SCALE_N - 1, scale_text());
        } else {
            ROW(V_MODE, T("Modus", "Mode"), K_CHOICE, g_disp.full, 1,
                g_disp.full ? T("Vollbildfenster", "Fullscreen window") : T("Fenster", "Window"));
            ROW(V_RES, T("Aufl\xF6sung", "Resolution"), K_CHOICE, tm_menu_res_find(g_disp.w, g_disp.h), tm_menu_res_count() - 1,
                tm_menu_res_text(tm_menu_res_find(g_disp.w, g_disp.h)));
        }
        ROW(V_GFX, T("Grafik", "Graphics"), K_CHOICE, !g_disp.retro, 1, g_disp.retro ? T("Retro", "Retro") : T("Modern", "Modern"));
        if (mobile && !g_disp.retro) ROW(V_SMOOTH, T("Kantengl\xE4ttung", "Anti-aliasing"), K_CHOICE, g_disp.smooth, 1, on[g_disp.smooth]);
        if (!mobile) ROW(V_VSYNC, "VSync", K_CHOICE, g_disp.vsync, 1, on[g_disp.vsync]);
        ROW(V_FPS, "FPS", K_CHOICE, rate_index(), g_rates - 1, rate_text());
        ROW(V_SHOW_FPS, T("FPS-Anzeige", "FPS display"), K_CHOICE, g_disp.show_fps, 1, on[g_disp.show_fps]);
        if (mobile) ROW(V_SHOW_DEV, T("Akku-Anzeige", "Battery display"), K_CHOICE, g_disp.show_dev, 2, dev[g_disp.show_dev]);
        if (mobile) ROW(V_BRIGHT, T("Helligkeit", "Brightness"), K_SLIDER, g_disp.bright, 10, g_disp.bright ? NULL : "Auto");
        else ROW(V_GAMMA, T("Helligkeit", "Brightness"), K_SLIDER, gamma_get(), g.gamma_max, NULL);
        break;
    case TAB_SOUND:
        ROW(SO_OUT, T("Ausgabe", "Output"), K_CHOICE, g_set.hrtf, 1, g_set.hrtf ? T("Kopfh\xF6rer", "Headphones") : T("Lautsprecher", "Speakers"));
        ROW(SO_VOL, T("Ger\xE4usche", "Sounds"), K_SLIDER, tm_menu_volume(0), 10, NULL);
        ROW(SO_VOL + 1, T("Musik", "Music"), K_SLIDER, tm_menu_volume(1), 10, NULL);
        ROW(SO_VOL + 2, T("Sprachausgabe", "Voices"), K_SLIDER, tm_menu_volume(2), 10, NULL);
        break;
    case TAB_KEYS:
        for (int i = 0; i < N_ACT; i++)
            ROW(i, i == PAD_ROW_MENU && pad_shown() ? T("Men\xFC", "Menu") : T(k_act[i].de, k_act[i].en), K_KEY, 0, 0, NULL);
        ROW(N_ACT, pad_shown() ? T("Controller: Vorgaben wiederherstellen", "Controller: restore defaults")
                        : T("Vorgaben wiederherstellen", "Restore defaults"), K_ACTION, 0, 0, NULL);
        break;
    default:
        ROW(GA_LANG, T("Sprache", "Language"), K_CHOICE, tm_lang_pos(g_set.lang), tm_lang_count() - 1, tm_lang_name(g_set.lang));
        if (!mobile) ROW(GA_WHEEL, T("Kamera per Mausrad", "Camera by mouse wheel"), K_CHOICE, (G32(INPUT_FLAGS) >> 30) & 1, 1, on[(G32(INPUT_FLAGS) >> 30) & 1]);
        ROW(GA_VIB, T("Vibration", "Vibration"), K_CHOICE, tm_pad_vibration(), 1, on[tm_pad_vibration()]);
        ROW(GA_GORE, T("Bluteffekte", "Blood effects"), K_CHOICE, tm_gore(), 2, gore[tm_gore()]);
        ROW(GA_VIDEO, T("Startvideos", "Startup videos"), K_CHOICE, tm_startvideos(), 1, on[tm_startvideos()]);
        ROW(GA_TOWN, T("Men\xFChintergrund", "Menu background"), K_CHOICE, tm_stadt_wanted(), 1, tm_stadt_wanted() ? "Dreamertown" : T("Bild", "Picture"));
        break;
    }
    return n;
#undef ROW
}

static void row_set(int id, int v) {
    switch (g.tab) {
    case TAB_VIEW:
        g.msg = NULL;
        switch (id) {
        case V_MODE: g_disp.full = v; break;
        case V_RES: tm_menu_res_size(v, &g_disp.w, &g_disp.h); break;
        case V_SCALE: scale_set(v); break;
        case V_GFX: g_disp.retro = !v; break;
        case V_SMOOTH: g_disp.smooth = v; break;
        case V_VSYNC: g_disp.vsync = v; break;
        case V_FPS: g_disp.fps = g_rate[v]; break;
        case V_SHOW_FPS: g_disp.show_fps = v; break;
        case V_SHOW_DEV: g_disp.show_dev = v; break;
        case V_BRIGHT: tm_plat_brightness(g_disp.bright = v); break;     /* sofort zu sehen */
        default: gamma_set(v); break;       /* schon beim Verstellen zu sehen */
        }
        break;
    case TAB_SOUND:
        if (id == SO_OUT) {
            g_set.hrtf = v;
            tm_audio_set_hrtf(v);
        } else {
            tm_menu_volume_set(id - SO_VOL, v);
        }
        break;
    case TAB_GAME:
        if (id == GA_LANG) {
            if (tm_lang_switch(tm_lang_at(v))) g_set.lang = tm_lang_at(v);
        } else if (id == GA_WHEEL) {
            G32(INPUT_FLAGS) = (G32(INPUT_FLAGS) & ~0x40000000u) | (v ? 0x40000000u : 0);
        } else if (id == GA_GORE) {
            tm_gore_set(v);
        } else if (id == GA_VIDEO) {
            tm_startvideos_set(v);
        } else if (id == GA_TOWN) {
            tm_stadt_want(v);
        } else {
            tm_pad_set_vibration(v);
        }
        break;
    default:
        break;
    }
}

static void row_step(const row_t* r, int d) {
    int v = r->value + d;
    if (r->kind == K_CHOICE) v = v < 0 ? r->max : v > r->max ? 0 : v;
    else if (r->kind == K_SLIDER) v = v < 0 ? 0 : v > r->max ? r->max : v;
    else return;
    if (v == r->value) return;
    row_set(r->id, v);
    SND_MOVE();
}

static void settings_open(void) {
    tm_menu_set_load(&g_set);
    tm_grafik_get(&g_disp);
    g_disp_saved = g_disp;
    g_gamma_saved = gamma_get();
    g_rates = tm_grafik_rates(g_rate, (int)(sizeof g_rate / sizeof g_rate[0]));
    g.gamma_max = gamma_get() > 10 ? 20 : 10;
    g.tab = TAB_VIEW;
    go(P_SET, 0);
}

/* Die Seite Anzeige gilt erst mit "Speichern"; die uebrigen Seiten wirken wie
 * bisher sofort. */
static void display_save(void) {
    if (display_changed()) {
        tm_grafik_save(&g_disp);
        g_disp_saved = g_disp;
        g_gamma_saved = gamma_get();
        tm_ini_save();
    }
    g.msg = T("Gespeichert", "Saved");
    SND_OK();
}

static void settings_close(void) {
    if (gamma_get() != g_gamma_saved) gamma_set(g_gamma_saved);
    if (g_disp.bright != g_disp_saved.bright) tm_plat_brightness(g_disp_saved.bright);
    tm_menu_set_save(&g_set);
    tm_ini_save();
    go(P_ROOT, g.root_sel);
}

/* ------------------------------------------------------------ Spielstaende */

static int can_save(void) {                 /* Bedingung wie in FUN_0044d520 */
    uint32_t p = G32(PLAYER);
    return (g.root == R_PAUSE || g.root == R_SAVE) && G32(SAVE_OK) && p && G16(p + 0x10C) && !G8(p + 0x110);
}

static int can(int act, int slot) {
    if (slot < 0 || slot >= SLOTS) return 0;
    if (act == A_SAVE) return can_save() && slot != QUICK;
    return g.slot[slot].used && (act == A_LOAD || slot != QUICK);
}

static void places(void);

static void slots_read(void) {
    memset(g_buf, 0, SLOTS * 0x1C);
    uint32_t a[2] = { GVA(g_buf), SLOTS };
    tm_menu_call(0x00429830u, 2, a);        /* Liste: je 0x1C Byte, belegt +0, Dateikopf ab +4 */
    for (int i = 0; i < SLOTS; i++) {
        const uint8_t* p = g_buf + i * 0x1C;
        slot_t* s = &g.slot[i];
        s->used = p[0] == 1;
        s->level = p[6];
        s->stage = p[7];
        s->hp = *(const int16_t*)(p + 8);
        s->hp_max = *(const int16_t*)(p + 10);
        s->mana = *(const int16_t*)(p + 12);
        s->mana_max = *(const int16_t*)(p + 14);
        s->time = *(const uint32_t*)(p + 20);
    }
    g.thumb_slot = -1;
    places();
}

static void thumb_read(void) {
    if (g.sel >= SLOTS || g.sel == g.thumb_slot) return;
    g.thumb_slot = g.sel;
    if (!g.slot[g.sel].used) return;
    uint32_t a[2] = { GVA(g_buf + 0x200), (uint32_t)g.sel };
    if (!(tm_menu_call(0x004298F0u, 2, a) & 0xFFu)) memset(g_buf + 0x200, 0, sizeof g_thumb);
    memcpy(g_thumb, g_buf + 0x200, sizeof g_thumb);
    g.thumb_new = 1;
}

static void act_fix(void) {                 /* gewaehlte Aktion passend zum Platz */
    if (g.sel >= SLOTS || can(g.act, g.sel)) return;
    for (int a = 0; a < A_N; a++)
        if (can(a, g.sel)) { g.act = a; return; }
}

static void slots_open(void) {
    slots_read();
    int sel = 0;
    uint32_t best = 0;
    g.act = can_save() ? A_SAVE : A_LOAD;
    /* Laden: der Stand mit der laengsten Spielzeit; Speichern: erster Platz */
    for (int i = 0; i < SLOTS && g.act == A_LOAD; i++)
        if (g.slot[i].used && g.slot[i].time >= best) best = g.slot[i].time, sel = i;
    go(P_SLOTS, sel);
    act_fix();
}

/* Wie FUN_0044d520, Aktion 1. Aus dem Titelbild faellt dazu Bit 0 weg. */
static int load_slot(int slot) {
    if (!call1(0x00429790u, (uint32_t)slot)) return 0;
    tm_stadt_off();
    G32(MENU_CUR) = 0;
    G32(PAUSE_FLAGS) = 0;
    G32(GAME_MODE) = (G32(GAME_MODE) & ~0x207u) | 0x800u;
    G32(0x0059DC34u) = 0;
    call1(0x00429580u, 3);
    call0(0x00519A60u);
    call0(0x0050FA70u);
    call0(0x00405200u);
    call1(0x00417740u, 1);
    G32(0x0055FBD0u) = 0;
    G32(0x0059DE1Cu) = 0;
    G32(0x0059D860u) = 0;
    call0(0x00450E90u);
    g.root = R_NONE;
    fprintf(stderr, "[menue] Spielstand %d geladen\n", slot + 1);
    return 1;
}

/* Zurueck ins Spiel: wie das Schliessen des Pausemenues mit Esc. */
static void resume(void) {
    static const uint32_t none[10];
    tm_menu_call(0x00453B90u, 10, none);
    G32(PAUSE_FLAGS) = 0;
    G32(MODE_SEEN) = 0xFFFFFFFFu;
    g.root = R_NONE;
}

/* Wie FUN_0044d520, Aktion 2; das Vorschaubild liegt schon in THUMB_BUF. */
static int save_slot(int slot) {
    uint32_t b = G32(SAVE_BUF), p = G32(PLAYER), st = G32(STATS);
    G8(b) = 160, G8(b + 1) = 120;
    G8(b + 2) = (uint8_t)G32(0x00563C6Cu);
    G8(b + 3) = (uint8_t)G32(0x00563C70u);
    G16(b + 4) = G16(p + 0x10C);
    G16(b + 6) = G16(st + 0x10);
    G16(b + 8) = G16(st + 0x14);
    G16(b + 10) = G16(st + 0x16);
    uint32_t cry = call1(0x0042B4F0u, hc_str("CRYSTAL_GREEN"));
    uint8_t bits = 0;
    for (uint32_t i = 0; i < 5 && cry; i++)
        if (G32(cry + 8 + 12 * i)) bits |= (uint8_t)(1u << i);
    G8(b + 12) = bits;
    G32(b + 16) = G32(b + 0x73C0);
    memcpy(GP(void*, b + 0x14), GP(const void*, THUMB_BUF), 160 * 120);
    if (!call1(0x004296F0u, (uint32_t)slot)) return 0;
    fprintf(stderr, "[menue] Spielstand %d gespeichert\n", slot + 1);
    uint32_t t[2] = { call1(0x00418210u, hc_str("GT_GAME_SAVED")), 0 };
    tm_menu_call(0x0041B490u, 2, t);
    resume();
    return 1;
}

static void slot_action(int act) {
    int ok;
    g.ask = 0;
    if (act == A_LOAD) {
        ok = load_slot(g.sel);
        if (!ok) g.msg = T("Laden fehlgeschlagen", "Loading failed");
    } else if (act == A_SAVE) {
        ok = save_slot(g.sel);
        if (!ok) g.msg = T("Speichern fehlgeschlagen", "Saving failed");
    } else {
        ok = (int)call1(0x004296B0u, (uint32_t)g.sel);
        if (!ok) g.msg = T("L\xF6schen fehlgeschlagen", "Deleting failed");
        else fprintf(stderr, "[menue] Spielstand %d geloescht\n", g.sel + 1);
        slots_read();
        act_fix();
    }
    if (ok) SND_OK(); else SND_BACK();
}

static void slot_start(int act) {
    if (!can(act, g.sel)) return;
    g.act = act;
    /* Rueckfrage, wenn etwas verloren ginge */
    if (act == A_DEL || (act == A_SAVE && g.slot[g.sel].used) || (act == A_LOAD && (g.root == R_PAUSE || g.root == R_SAVE))) {
        g.ask = act + 1;
        g.ask_sel = 1;
        SND_MOVE();
    } else {
        slot_action(act);
    }
}

static void slots_close(void) {
    if (g.root == R_SAVE) {
        resume();
    } else if (g.root == R_DEAD) {          /* wie FUN_0044e830(3): zum Titel */
        G32(GAME_MODE) = 1;
        G32(PAUSE_FLAGS) = 0;
        G32(0x0059DC34u) = 0;
        g.root = R_NONE;
        call0(0x00450E90u);
    } else {
        go(P_ROOT, g.root_sel);
    }
}

/* ------------------------------------------------------------ Hauptseiten */
enum { M_NEW, M_LOAD, M_SETTINGS, M_QUIT, M_N };        /* Haupt- und Pausemenue haben je vier Eintraege */

static const char* root_text(int i) {
    if (g.root == R_PAUSE)
        return i == 0 ? T("Weiterspielen", "Resume") : i == 1 ? T("Speichern und Laden", "Save and Load")
             : i == 2 ? T("Einstellungen", "Settings") : T("Zum Hauptmen\xFC", "Main Menu");
    return i == 0 ? T("Neues Spiel", "New Game") : i == 1 ? T("Spiel laden", "Load Game")
         : i == 2 ? T("Einstellungen", "Settings") : T("Spiel beenden", "Quit Game");
}

static void root_action(int i) {
    g.root_sel = i;
    SND_OK();
    if (i == M_SETTINGS) { settings_open(); return; }
    if (i == M_LOAD) { slots_open(); return; }
    /* wie FUN_00453d90 bei einer Aktion: Menue zu, Pause aus, Rueckruf */
    int pause = g.root == R_PAUSE;
    if (tm_stadt_on() && i == M_NEW) tm_stadt_leave();
    if (!pause && i == M_NEW) tm_test_start();
    G32(MENU_CUR) = 0;
    G32(PAUSE_FLAGS) &= ~1u;
    g.root = R_NONE;
    if (pause) tm_menu_pause_action(i == 0 ? TM_PAUSE_RESUME : TM_PAUSE_QUIT);
    else tm_menu_main_action(i == M_NEW ? TM_MAIN_NEW : TM_MAIN_QUIT);
}

/* ------------------------------------------------------------ Bedienung */

/* Unsichtbares Rechteck in die Zeichenliste, Tiefe wie die alten Menues
 * (Fach 20). Halbdurchsichtig (0x62), damit das Spiel es in der Reihenfolge
 * der Tiefe zeichnet; dx7.c erkennt es an der Lage. */
#define MARK_XY (-32000)
static void mark(void) {
    uint32_t p = G32(PRIM_NEXT), ot = 0x00795840u + (G32(OT_INDEX) * 0x400u + 20u) * 0x10u;
    memset(GP(void*, p), 0, 0x18);
    G8(p + 0xF) = 0x62;
    G16(p + 0x10) = G16(p + 0x12) = (uint16_t)(int16_t)MARK_XY;
    G16(p + 0x14) = G16(p + 0x16) = 1;
    G32(p) = G32(ot);
    G32(ot) = p;
    G32(PRIM_NEXT) = p + 0x18;
    g_mark = 1;
}

/* Schwarze Flaeche ganz hinten (Fach 0x3FF) wie im Abspann, FUN_00525090. Das
 * Spiel loescht den Tiefenpuffer nie, das erledigt immer der Hintergrund.
 * Dieses Fach zaehlt als 3D-Ebene, also echte Pixel. */
static void backdrop(void) {
    uint32_t p = G32(PRIM_NEXT), ot = 0x00799830u + G32(OT_INDEX) * 0x4000u;
    memset(GP(void*, p), 0, 0x18);
    G8(p + 0xF) = 0x60;
    G8(p + 7) = 8;
    int w = 0, h = 0;
    rgl_target_size(&w, &h);
    G16(p + 0x14) = (uint16_t)w;
    G16(p + 0x16) = (uint16_t)h;
    G32(p) = G32(ot);
    G32(ot) = p;
    G32(PRIM_NEXT) = p + 0x18;
}

typedef struct { int up, down, left, right, ok, back, del, tab, click, rclick, held, moved, over; float x; } in_t;

static in_t input(void) {
    in_t in;
    memset(&in, 0, sizeof in);
    uint32_t pad = G32(PAD), mouse = G32(MOUSE_BITS), fl = G32(INPUT_FLAGS);
    int visible = (fl & 2) != 0;
    if ((pad & 0xF0F0u) && !(mouse & 0xF0F0u)) {        /* Tastatur/Controller: Zeiger weg, wie im Original */
        G32(INPUT_FLAGS) = fl & ~2u;
        visible = 0;
    }
    in.click = visible && (mouse & pad & 0x80u) != 0;
    in.ok = !in.click && (pad & 0xC0u) != 0;
    if ((pad & 0x5000u) != 0x5000u) {
        in.up = (pad & 0x1000u) != 0;
        in.down = (pad & 0x4000u) != 0;
    }
    in.left = (pad & 0x8000u) != 0;
    in.right = (pad & 0x2000u) != 0;
    in.back = (pad & 0x910u) != 0;
    in.del = (pad & 0x20u) != 0;
    int tk = tm_di_key(DIK_TAB);
    in.tab = (tk && !g.tab_key) || (pad & 2u) ? 1 : (pad & 1u) ? -1 : 0;
    if (in.tab == 1 && (tm_di_key(DIK_LSHIFT) || tm_di_key(DIK_RSHIFT))) in.tab = -1;
    g.tab_key = tk;
    int rb = (fl & 4u) != 0;
    in.rclick = visible && rb && !g.rbtn;
    g.rbtn = rb;
    in.held = visible && (fl & 8u) != 0;
    int mx = (int16_t)G16(MOUSE_X), my = (int16_t)G16(MOUSE_Y);
    in.moved = visible && (mx != g.mx || my != g.my);
    g.mx = mx, g.my = my;
    /* 640x480-Raum, mittig -> 1080er Einheiten */
    in.x = ((float)mx + 0.5f - 320.0f) * 2.25f + ud_width() * 0.5f;
    in.over = visible ? hit_at(in.x, ((float)my + 0.5f) * 2.25f) : -1;
    return in;
}

static void select_row(int i) {
    if (i == g.sel) return;
    g.sel = i;
    g.sel_since = g.now;
    g.msg = NULL;
    SND_MOVE();
}

static void move(const in_t* in, int n) {
    if (in->up) select_row((g.sel + n - 1) % n);
    else if (in->down) select_row((g.sel + 1) % n);
}

static void start_step(int d) {             /* INFERNAL_MENU: Startpunkt */
    const char* s = g.root == R_MAIN ? tm_menu_start(d) : NULL;
    snprintf(g_start, sizeof g_start, "%s", s ? s : "");
    if (d && s) SND_MOVE();
}

static void root_input(const in_t* in) {
    move(in, M_N);
    if (g_start[0] && (in->left || in->right)) start_step(in->left ? -1 : 1);
    if (g_start[0] && in->click && (in->over == H_DEC || in->over == H_INC)) start_step(in->over == H_DEC ? -1 : 1);
    if (in->over >= 0 && in->over < M_N && (in->moved || in->click)) select_row(in->over);
    if (in->ok || (in->click && in->over == g.sel)) root_action(g.sel);
    else if (g.root == R_PAUSE && ((G32(PAD) & 0x910u) == 0x10u || in->rclick)) root_action(0);   /* B am Controller */
}

static void tab_to(int t) {
    g.tab = (t + TAB_N) % TAB_N;
    go(P_SET, 0);
    SND_MOVE();
}

static void settings_input(const in_t* in) {
    row_t r[ROW_MAX];
    int n = rows(r), o = in->over;
    if (g.cap) { capture(); return; }
    if (in->back || in->rclick) { SND_BACK(); settings_close(); return; }
    if (in->tab) { tab_to(g.tab + in->tab); return; }
    if (in->click && o >= H_TAB && o < H_TAB + TAB_N) { if (o - H_TAB != g.tab) tab_to(o - H_TAB); return; }
    int row = o >= H_COL1 ? o - H_COL1 : o >= H_COL0 ? o - H_COL0 : o >= H_SLIDE ? o - H_SLIDE : o >= H_INC ? o - H_INC
            : o >= H_DEC ? o - H_DEC : o >= 0 && o < H_TAB ? o : -1;
    if (g.drag) {                           /* Regler mit gedrueckter Maustaste ziehen */
        if (in->held && g.sel < n && r[g.sel].kind == K_SLIDER) {
            int v = (hit_pos(H_SLIDE + g.sel, in->x) * r[g.sel].max + 500) / 1000;
            if (v != r[g.sel].value) row_set(r[g.sel].id, v);
        } else {
            g.drag = 0;
        }
        return;
    }
    int back = n + (g.tab == TAB_VIEW);     /* unten: auf der Seite Anzeige erst Speichern, dann Zurueck */
    if (g.sel >= n && back > n && (in->left || in->right)) select_row(in->left ? n : back);
    move(in, back + 1);
    if (row >= 0 && row <= back && (in->moved || in->click)) {
        select_row(row);
        if (o >= H_COL0) g.col = o >= H_COL1;
    }
    if (g.sel >= n) {
        if (!in->ok && !(in->click && o == g.sel)) return;
        if (g.sel < back) { display_save(); return; }
        SND_BACK();
        settings_close();
        return;
    }
    const row_t* s = &r[g.sel];
    if (s->kind == K_KEY) {
        if (in->left || in->right) { if (g.col != in->right) SND_MOVE(); g.col = in->right; g.msg = NULL; }
        if (in->ok || (in->click && row == g.sel && o >= H_COL0)) {
            g.cap = 1;
            g.cap_pad = pad_shown();
            g.msg = NULL;
            SND_OK();
        }
    } else if (s->kind == K_ACTION) {
        if (in->ok || (in->click && row == g.sel)) {
            if (pad_shown()) tm_pad_defaults(); else bind_defaults();
            g.msg = NULL;
            SND_OK();
        }
    } else {
        if (in->left) row_step(s, -1);
        else if (in->right) row_step(s, 1);
        else if (s->kind == K_CHOICE && (in->ok || (in->click && row == g.sel))) row_step(s, o == H_DEC + g.sel && in->click ? -1 : 1);
        else if (in->click && o == H_SLIDE + g.sel) {
            g.drag = 1;
            int v = (hit_pos(o, in->x) * s->max + 500) / 1000;
            if (v != s->value) row_set(r[g.sel].id, v);
            SND_MOVE();
        }
    }
}

static void slots_input(const in_t* in) {
    int o = in->over;
    if (g.ask) {
        int k = o == H_YES ? 0 : o == H_NO ? 1 : -1;
        if (in->left || in->right || (k >= 0 && in->moved && k != g.ask_sel)) {
            g.ask_sel = k >= 0 && in->moved ? k : in->right;
            SND_MOVE();
        }
        if (in->back || in->rclick) { g.ask = 0; SND_BACK(); }
        else if (in->ok || (in->click && k >= 0)) {
            if ((in->click ? k : g.ask_sel) == 0) slot_action(g.ask - 1);
            else { g.ask = 0; SND_BACK(); }
        }
        return;
    }
    if (in->back || in->rclick) { SND_BACK(); slots_close(); return; }
    move(in, SLOTS + 1);
    if (o >= 0 && o <= SLOTS && (in->moved || in->click)) select_row(o);
    if (g.sel == SLOTS) {
        if (in->ok || (in->click && o == SLOTS)) { SND_BACK(); slots_close(); }
        return;
    }
    act_fix();
    if (in->left || in->right)
        for (int k = 1; k < A_N; k++) {
            int a = (g.act + (in->right ? k : A_N - k)) % A_N;
            if (can(a, g.sel)) { g.act = a; SND_MOVE(); break; }
        }
    if (in->click && o >= H_ACT && o < H_ACT + A_N) slot_start(o - H_ACT);
    else if (in->ok) slot_start(g.act);
    else if (in->del) slot_start(A_DEL);
}

static void run_input(void) {
    in_t in = input();
    if (g.hold) {                           /* nach dem Oeffnen und der Tastenaufnahme */
        if (!any_down()) g.hold = 0;
        G32(PAD) = 0;
        return;
    }
    if (g.page == P_SET) settings_input(&in);
    else if (g.page == P_SLOTS) slots_input(&in);
    else {
        root_input(&in);
        /* Esc im Pausemenue wertet das Spiel selbst aus */
        G32(PAD) &= g.root == R_PAUSE ? 0x800u : 0u;
        if (g.page == P_SLOTS) thumb_read();
        return;
    }
    G32(PAD) = 0;
    if (g.page == P_SLOTS && g.root) thumb_read();
}

/* Zeit bis zum Abspann, nicht waehrend Einstellungen und Laden; 1 = Abspann beginnt */
static int title_idle(void) {
    uint32_t dt = G32(TICK);
    G32(TITLE_ANIM) += (dt << 5) >> 12;
    if (g.page != P_ROOT || g.now - g.sel_since < 200) G32(TITLE_IDLE) = 0x7260;
    if (!G32(TITLE_IDLE)) return 0;
    G32(TITLE_IDLE) -= (dt << 4) >> 12;
    if ((int32_t)G32(TITLE_IDLE) >= 1) return 0;
    tm_stadt_leave();
    G32(GAME_MODE) |= 0x40000u;
    call0(0x00450E90u);
    return 1;
}

int tm_ui_frame(void) {
    if (!g_on) return 0;
    uint32_t cur = G32(MENU_CUR), table = G32(MENU_TABLE), mode = G32(GAME_MODE);
    g.now = GetTickCount();
    int root = cur && table == tm_menu_main_table() ? R_MAIN : cur && table == tm_menu_pause_table() ? R_PAUSE : R_NONE;
    if (tm_stadt_on()) {                    /* die Stadt laeuft als Spiel, ohne Menuetabelle */
        if (mode != 0x800u) tm_stadt_off();
        else root = R_MAIN;
    }
    if (!root && g.root == R_SAVE && mode == 0x800u && (G32(PAUSE_FLAGS) & 1)) root = R_SAVE;
    if (!root && g.root == R_DEAD && mode == 0x200u) root = R_DEAD;
    if (root != g.root) {                   /* neu geoeffnet oder vom Spiel geschlossen */
        g.root = root;
        g.root_sel = 0;
        g.hold = 1;                         /* die ausloesende Taste ist noch gedrueckt */
        g_hits = 0;
        go(P_ROOT, 0);
        start_step(0);
    }
    if (!root) return 0;
    if (call0(0x00423DB0u)) G32(PAD) = 0;   /* waehrend einer Blende keine Eingabe */
    run_input();
    if (tm_stadt_on()) {
        if (!tm_stadt_wanted()) tm_stadt_leave();       /* umgestellt: ab jetzt zeichnet tm_ui_title */
        else if (!title_idle()) mark();
    } else if (g.root && g.root != R_MAIN) {
        if (g.root == R_DEAD) backdrop();
        mark();
    }
    return 1;
}

int tm_ui_title(void) {
    uint32_t mode = G32(GAME_MODE);
    if (!g_on || (mode & 0x40000u)) return 0;       /* Abspann zeichnet das Spiel */
    /* Anfang von FUN_00525090 */
    call1(0x0040C130u, 0x1A0);
    call0(0x0040C2B0u);
    uint32_t v[3] = { G32(0x00563C74u), G32(0x00563C78u), G32(0x00563C7Cu) };
    tm_menu_call(0x0051B230u, 3, v);
    backdrop();
    if (tm_stadt_wanted() && g.root == R_MAIN && g.page == P_ROOT) {    /* dieses Bild bleibt schwarz */
        tm_stadt_enter();
        return 1;
    }
    g_mark_title = 1;
    mark();
    title_idle();
    return 1;
}

int tm_ui_saveload(void) {
    if (!g_on) return 0;
    if (G32(SHOT_FRAMES)) return 1;         /* Vorschaubild wird noch aufgenommen */
    if (g.root == R_DEAD) return 1;
    uint32_t p = G32(PLAYER);
    g.now = GetTickCount();
    if (p && (int16_t)G16(p + 0x10C) > 0) {
        /* F11: Spiel anhalten, Seite ueber dem Spielbild */
        G32(GAME_MODE) = 0x800;
        G32(PAUSE_FLAGS) = 1;
        g.root = R_SAVE;
    } else {
        G32(GAME_MODE) = 0x200;
        g.root = R_DEAD;
    }
    G32(MODE_SEEN) = 0xFFFFFFFFu;
    g.hold = 1;
    g_hits = 0;
    slots_open();
    thumb_read();
    return 1;
}

/* ------------------------------------------------------------ Bild */
#define C_TEXT   0xFFE9DCC0u
#define C_DIM    0xFFB5A588u
#define C_GOLD   0xFFFFD98Au
#define C_BRASS  0xFFB98A45u
#define C_NIGHT  0x00120C14u
#define C_MAGIC  0x00A46BFFu
#define C_EMPTY  0xFF8D8069u
#define C_OFF    0xFF75694Fu
#define ALPHA(c, a) (((c) & 0xFFFFFFu) | (uint32_t)((a) * 255.0f + 0.5f) << 24)

static float ease(DWORD since, float ms) {
    float t = (float)(g.now - since) / ms;
    return t >= 1.0f ? 1.0f : 1.0f - (1.0f - t) * (1.0f - t);
}

static void gear(float cx, float cy, float size, float a) {
    float ang = (float)(g.now % 14000u) / 14000.0f * 6.2831853f;
    float puls = 0.775f + 0.225f * cosf((float)(g.now % 2600u) / 2600.0f * 6.2831853f);
    ud_image_rot(UT_GEAR, cx, cy, size * 1.04f, size * 1.04f, ang, ALPHA(0xFFFFFF, a));
    ud_image(UT_CORE, cx - size * 0.185f, cy - size * 0.185f, size * 0.37f, size * 0.37f, ALPHA(0xFFFFFF, a * puls));
}

/* Marke vor dem gewaehlten Eintrag; ohne Bild des Dolchs das Zahnrad */
static void marker(float right, float y, float a) {
    float turn = (float)(g.now % 4800u) / 4800.0f * 6.2831853f;
    if (!ud_dagger(right - 52.0f, y + 42.0f, 86, turn, ALPHA(0xFFFFFF, a))) gear(right - 52.0f, y + 44.0f, 60, a);
}

static void draw_list(void) {
    float right = ud_width() - 78.0f, y = 1080.0f - 262.0f - 88.0f * M_N;
    if (g_start[0]) {                       /* Startpunkt ueber "Neues Spiel" */
        float w = 380, x = right - w, sy = y - 50;
        for (int k = 0; k < 2; k++) ud_glow(g_start, x + w * 0.5f, sy, 44, 34, 0xFF000000u, UD_CENTER);
        ud_text(g_start, x + w * 0.5f, sy, 44, 34, C_TEXT, UD_CENTER, w - 50);
        ud_image_rot(UT_ARROW, x + 7.5f, sy + 22, 15, 22, 3.14159265f, C_GOLD);
        ud_image(UT_ARROW, x + w - 15, sy + 11, 15, 22, C_GOLD);
        hit(H_DEC, x - 16, sy, 60, 44);
        hit(H_INC, x + w - 44, sy, 60, 44);
    }
    for (int i = 0; i < M_N; i++, y += 88.0f) {
        const char* s = root_text(i);
        int an = i == g.sel;
        float w = ud_text_width(s, 64), e = an ? ease(g.sel_since, 180.0f) : 0.0f;
        ud_glow(s, right, y, 88, 64, ALPHA(0x000000, 0.8f), UD_RIGHT);
        if (an) {
            ud_glow(s, right, y, 88, 64, ALPHA(C_MAGIC, 0.95f * e), UD_RIGHT);
            ud_glow(s, right, y, 88, 64, ALPHA(C_MAGIC, 0.6f * e), UD_RIGHT);
            float x = right - w - 156.0f, m = (right - x) * 0.45f;
            ud_grad(x + (1.0f - e) * m, y + 82, m * e, 2, ALPHA(C_BRASS, 0), C_BRASS);
            ud_grad(x + m, y + 82, right - x - m, 2, ALPHA(C_BRASS, e), ALPHA(C_GOLD, e));
        }
        ud_text(s, right, y + 2, 88, 64, ALPHA(0x000000, 0.9f), UD_RIGHT, 0);
        ud_text(s, right, y, 88, 64, an ? C_GOLD : C_TEXT, UD_RIGHT, 0);
        if (an) marker(right - w, y, e);
        hit(H_ROW + i, right - w - 96.0f, y, w + 96.0f, 88);
    }
}

/* Tafel; Rueckgabe: linke Kante. Inhalt von +50 bis +720. */
static float panel(const char* title) {
    float x = ud_width() - 72.0f - 770.0f;
    ud_nine(UT_SOFT, x - 60, 64 + 14 - 60, 770 + 120, 760 + 120, 120, ALPHA(0x000000, 0.6f));
    ud_rect(x, 64, 770, 760, ALPHA(C_NIGHT, 0.88f));
    ud_frame(x, 64, 770, 760, 2, C_BRASS);
    ud_frame(x + 9, 73, 752, 742, 1, ALPHA(C_BRASS, 0.45f));
    ud_text(title, x + 50, 100, 60, 56, C_GOLD, UD_LEFT, 670);
    return x;
}

static void row_back(float x, float y, float w, float h) {
    ud_grad(x, y, w, h, 0x6B965FFFu, 0x0F965FFFu);
    ud_rect(x, y, 4, h, C_GOLD);
}

/* Knopf in der Fusszeile, rechte Kante r; Rueckgabe: linke Kante */
static float foot_button(const char* s, float r, int an, int id) {
    float w = ud_text_width(s, 36);
    if (an) {
        ud_glow(s, r, 749, 43, 36, ALPHA(C_MAGIC, 0.95f), UD_RIGHT);
        ud_glow(s, r, 749, 43, 36, ALPHA(C_MAGIC, 0.5f), UD_RIGHT);
    }
    ud_text(s, r, 749, 43, 36, an ? C_GOLD : C_TEXT, UD_RIGHT, 0);
    hit(id, r - w - 14, 745, w + 28, 51);
    return r - w;
}

static float back_button(float x, int an, int id) {
    return foot_button(T("Zur\xFC" "ck", "Back"), x + 706, an, id);
}

static void draw_settings(void) {
    static const char* const tabs[TAB_N][2] = {
        { "Anzeige", "Display" }, { "Ton", "Sound" }, { "Steuerung", "Controls" }, { "Spiel", "Game" },
    };
    row_t r[ROW_MAX];
    int n = rows(r), keys = g.tab == TAB_KEYS;
    float x = panel(T("Einstellungen", "Settings")), tx = x + 50;
    for (int t = 0; t < TAB_N; t++) {
        const char* s = T(tabs[t][0], tabs[t][1]);
        float w = ud_text(s, tx, 174, 52, 36, t == g.tab ? C_TEXT : C_DIM, UD_LEFT, 0);
        if (t == g.tab) ud_rect(tx, 225, w, 3, C_GOLD);
        hit(H_TAB + t, tx - 20, 170, w + 40, 58);
        tx += w + 44;
    }
    ud_rect(x + 50, 226, 670, 1, ALPHA(C_BRASS, 0.6f));
    float y = 247, h = keys ? 42.0f : n > 7 ? 52.0f : n > 6 ? 57.0f : 64.0f, fs = keys ? 29.0f : 36.0f;
    for (int i = 0; i < n; i++, y += h) {
        int an = i == g.sel;
        uint32_t c = an ? C_GOLD : C_TEXT;
        if (an) row_back(x + 32, y, 706, h);
        hit(H_ROW + i, x + 32, y, 706, h);
        float vx = x + (keys ? 294 : 390), vw = keys ? 426.0f : 330.0f, my = y + h * 0.5f;
        ud_text(r[i].label, x + 54, y, h, fs, c, UD_LEFT, r[i].kind == K_ACTION ? 640.0f : vx - x - 66);
        if (r[i].kind == K_CHOICE) {
            uint32_t ac = an ? C_GOLD : C_BRASS;
            ud_image_rot(UT_ARROW, vx + 7.5f, my, 15, 22, 3.14159265f, ac);
            ud_image(UT_ARROW, vx + vw - 15, my - 11, 15, 22, ac);
            ud_text(r[i].text, vx + vw * 0.5f, y, h, fs, c, UD_CENTER, vw - 48);
            hit(H_DEC + i, vx - 16, y, 47, h);
            hit(H_INC + i, vx + vw - 31, y, 47, h);
        } else if (r[i].kind == K_SLIDER) {
            char num[8];
            float w = vw - 66, f = r[i].max ? (float)r[i].value / (float)r[i].max : 0;
            ud_rect(vx, my - 2, w, 4, 0xFF5D4A36u);
            ud_rect(vx, my - 2, w * f, 4, C_BRASS);
            gear(vx + w * f, my, 38, 1);
            snprintf(num, sizeof num, "%d", r[i].value);
            ud_text(r[i].text ? r[i].text : num, vx + vw, y, h, fs, c, UD_RIGHT, r[i].text ? 50.0f : 0.0f);
            hit(H_SLIDE + i, vx, y, w, h);
        } else if (r[i].kind == K_KEY) {
            uint32_t e = key_entry(i);
            int pad = pad_shown();
            for (int k = 0; k < 2 && e; k++) {
                char b[40];
                float cx = vx + 213.0f * (float)k;
                int sel = an && k == g.col;
                ud_rect(cx, y, 1, h, ALPHA(C_BRASS, 0.35f));
                if (sel) ud_frame(cx + 3, y + 3, 207, h - 6, 2, ALPHA(C_GOLD, g.cap && g.now % 700u > 350u ? 0.3f : 0.9f));
                if (pad) {                  /* mehr als zwei Knoepfe (INI) stehen im zweiten Platz */
                    if (sel && g.cap) ud_text(T("Knopf ...", "Button ..."), cx + 106.5f, y, h, fs, c, UD_CENTER, 194);
                    else if (!pad_buttons(pad_row_bits(i), k, k ? 4 : 1, cx + 106.5f, y + 1, h - 2))
                        ud_text("-", cx + 106.5f, y, h, fs, c, UD_CENTER, 0);
                    continue;
                }
                const char* s = sel && g.cap ? T("Taste ...", "Key ...") : bind_text(e, k, b);
                ud_text(s, cx + 106.5f, y, h, fs, c, UD_CENTER, 194);
                hit((k ? H_COL1 : H_COL0) + i, cx, y, 213, h);
            }
        }
    }
    const char* foot;
    if (g.tab == TAB_VIEW) {
        const char* what = g_disp.retro ? T("Retro: 640 x 480 in 4:3, ohne Verbesserungen", "Retro: 640 x 480 in 4:3, no enhancements")
                                        : T("Modern: Breitbild und alle Verbesserungen", "Modern: widescreen and all enhancements");
        ud_text(what, x + 54, n > 7 ? 670.0f : 655.0f, 43, 27, C_DIM, UD_LEFT, 660);
        float l = back_button(x, g.sel == n + 1, H_ROW + n + 1);
        l = foot_button(T("Speichern", "Save"), l - 44, g.sel == n, H_ROW + n);
        if (g.msg) ud_text(g.msg, x + 50, 749, 43, 33, C_GOLD, UD_LEFT, l - x - 74);
        else if (display_changed()) ud_text(T("Noch nicht gespeichert", "Not saved yet"), x + 50, 753, 43, 27, C_DIM, UD_LEFT, l - x - 74);
        return;
    }
    if (g.tab == TAB_KEYS && g.msg) foot = g.msg;
    else if (g.tab == TAB_KEYS && pad_shown())
        foot = g.cap ? T("Neuen Knopf dr\xFC" "cken, Steuerkreuz bricht ab", "Press the new button, D-pad cancels")
                     : T("Platz ausw\xE4hlen, dann den neuen Knopf dr\xFC" "cken", "Select a slot, then press the new button");
    else if (g.tab == TAB_KEYS) foot = g.cap ? T("Neue Taste dr\xFC" "cken, Esc bricht ab", "Press the new key, Esc cancels")
                                             : T("Eingabe dr\xFC" "cken, dann die neue Taste", "Press Enter, then the new key");
    else if (g.tab == TAB_GAME && g.sel < n && r[g.sel].id == GA_VIDEO)
        foot = T("Gilt ab dem n\xE4" "chsten Start", "Applies from the next start");
    else if (g.tab == TAB_GAME && g.sel < n && r[g.sel].id == GA_TOWN)      /* die Stadt laedt erst dort */
        foot = T("Zu sehen im Hauptmen\xFC", "Shown in the main menu");
    else foot = T("Wirkt sofort", "Takes effect immediately");
    ud_text(foot, x + 50, 753, 43, 27, g.tab == TAB_KEYS && g.msg ? C_GOLD : C_DIM, UD_LEFT, 510);
    back_button(x, g.sel == n, H_ROW + n);
}

/* Ortsnamen stehen im Spiel in Grossbuchstaben; die Menueschrift hat
 * Kapitaelchen: nur der erste Buchstabe jedes Wortes bleibt gross. */
static const char* place(char* out, size_t cap, const char* fmt, int a, int b) {
    char* id = (char*)g_buf + 0x180;     /* Gastspeicher */
    snprintf(id, 32, fmt, a, b);
    const char* s = GP(const char*, call1(0x00418210u, GVA(id)));
    size_t n = 0;
    int start = 1;
    for (; s && *s && n + 1 < cap; s++) {
        uint8_t c = (uint8_t)*s;
        int letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c >= 0xC0;
        if (letter && !start && ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7))) c += 0x20;
        start = !letter && c != '\'';
        out[n++] = (char)c;
    }
    out[n] = 0;
    return out;
}

static struct { char world[48], stage[64]; } g_place[SLOTS];

/* Namen beim Oeffnen und nach Aenderungen holen, nicht beim Zeichnen. */
static void places(void) {
    for (int i = 0; i < SLOTS; i++) {
        g_place[i].world[0] = g_place[i].stage[0] = 0;
        if (!g.slot[i].used) continue;
        place(g_place[i].world, sizeof g_place[i].world, "WORLDNAME_%d", g.slot[i].level, 0);
        place(g_place[i].stage, sizeof g_place[i].stage, "STAGENAME%d_%d", g.slot[i].level, g.slot[i].stage);
    }
}

static void value_line(float x, float y, const char* l, const char* v) {
    ud_text(l, x, y, 42, 30, C_DIM, UD_LEFT, 0);
    ud_text(v, x + 296, y, 42, 30, C_TEXT, UD_RIGHT, 0);
}

static void draw_slots(void) {
    int saving = can_save();
    float x = panel(saving ? T("Speichern und Laden", "Save and Load") : T("Spiel laden", "Load Game"));
    float y = 178;
    for (int i = 0; i < SLOTS; i++, y += 54) {
        const slot_t* s = &g.slot[i];
        int an = i == g.sel;
        char num[4];
        if (an) row_back(x + 32, y, 370, 54);
        hit(H_ROW + i, x + 32, y, 370, 54);
        snprintf(num, sizeof num, "%d", i + 1);
        if (i != QUICK) ud_text(num, x + 54, y, 54, 28, C_BRASS, UD_LEFT, 0);
        const char* name = i == QUICK ? T("Schnellspeichern", "Quick save") : s->used ? g_place[i].world : T("Frei", "Empty");
        ud_text(name, x + 100, y, 54, 33, an ? C_GOLD : s->used ? C_TEXT : C_EMPTY, UD_LEFT, 290);
    }
    int show = g.sel < SLOTS ? g.sel : -1;
    float rx = x + 424;
    if (show >= 0 && g.slot[show].used) {
        const slot_t* s = &g.slot[show];
        char v[32];
        ud_rect(rx, 178, 300, 225, 0xFF000000u);
        if (g.thumb_slot == show) {
            if (g.thumb_new) { ud_thumb_set(g_thumb); g.thumb_new = 0; }
            ud_thumb(rx, 178, 300, 225);
        }
        ud_frame(rx, 178, 300, 225, 2, C_BRASS);
        ud_text(g_place[show].world, rx, 417, 46, 40, C_GOLD, UD_LEFT, 300);
        ud_text(g_place[show].stage, rx, 463, 36, 29, C_TEXT, UD_LEFT, 300);
        /* Zeit wie FUN_0044f320: Stunden und Minuten */
        snprintf(v, sizeof v, "%u:%02u", s->time / 0xD2F000u, s->time % 0xD2F000u / 0x38400u);
        value_line(rx, 515, T("Zeit", "Time"), v);
        snprintf(v, sizeof v, "%d/%d", s->hp, s->hp_max);
        value_line(rx, 557, T("Leben", "Health"), v);
        snprintf(v, sizeof v, "%d/%d", s->mana, s->mana_max);
        value_line(rx, 599, T("Mana", "Mana"), v);
    } else if (show >= 0) {
        ud_frame(rx, 178, 300, 225, 2, 0xFF5D4A36u);
        ud_text(T("Kein Spielstand", "No saved game"), rx + 150, 178, 225, 33, C_EMPTY, UD_CENTER, 280);
    }
    if (g.ask) {
        const char* q = g.ask - 1 == A_LOAD ? T("Laden? Ungespeichertes geht verloren.", "Load? Unsaved progress is lost.")
                      : g.ask - 1 == A_SAVE ? T("Spielstand \xFC" "berschreiben?", "Overwrite saved game?")
                                            : T("Spielstand l\xF6schen?", "Delete saved game?");
        const char* yn[2] = { T("Ja", "Yes"), T("Nein", "No") };
        ud_text(q, x + 50, 749, 43, 33, C_TEXT, UD_LEFT, 592 - ud_text_width(yn[0], 36) - ud_text_width(yn[1], 36));
        float bx = x + 706;
        for (int k = 1; k >= 0; k--) {
            int an = g.ask_sel == k;
            float w = ud_text(yn[k], bx, 749, 43, 36, an ? C_GOLD : C_TEXT, UD_RIGHT, 0);
            if (an) ud_rect(bx - w, 792, w, 2, C_GOLD);
            hit(k ? H_NO : H_YES, bx - w - 16, 745, w + 32, 51);
            bx -= w + 40;
        }
        return;
    }
    if (g.msg) {
        ud_text(g.msg, x + 50, 749, 43, 33, C_GOLD, UD_LEFT, 500);
    } else if (g.sel < SLOTS) {
        const char* names[A_N] = { T("Laden", "Load"), T("Speichern", "Save"), T("L\xF6schen", "Delete") };
        float ax = x + 50;
        for (int a = 0; a < A_N; a++) {
            if (a == A_SAVE && !saving) continue;
            int ok = can(a, g.sel), an = ok && a == g.act;
            float w = ud_text(names[a], ax, 749, 43, 36, !ok ? C_OFF : an ? C_GOLD : C_TEXT, UD_LEFT, 0);
            if (an) ud_rect(ax, 792, w, 2, C_GOLD);
            if (ok) hit(H_ACT + a, ax - 14, 745, w + 28, 51);
            ax += w + 34;
        }
    }
    back_button(x, g.sel == SLOTS, H_ROW + SLOTS);
}

/* Tastenhinweise unten links; im Spiel rechts neben den Trankroehren. Beim
 * Controller die Knoepfe, die input() als dasselbe wertet. */
static void draw_hints(void) {
    const char* h[3][2] = { { NULL } };
    static const uint32_t bits[2][3] = { { 0xC0, 0x10, 0x02 }, { 0x10 } };
    const uint32_t* b = bits[g.page == P_ROOT];
    int n = 0, pad = pad_shown();
    if (!tm_keys_shown()) return;
    if (g.page == P_ROOT) {
        if (g.root != R_PAUSE) return;
        h[n][0] = "Esc", h[n++][1] = T("Weiterspielen", "Resume");
    } else {
        h[n][0] = T("Eingabe", "Enter"), h[n++][1] = T("Ausw\xE4hlen", "Select");
        h[n][0] = "Esc", h[n++][1] = T("Zur\xFC" "ck", "Back");
        if (g.page == P_SET) h[n][0] = T("Tab", "Tab"), h[n++][1] = T("N\xE4" "chste Seite", "Next page");
    }
    float x = g.root == R_PAUSE || g.root == R_SAVE ? 264.0f : 44.0f, end = ud_width() - 72 - 640, y = 1008;
    for (int i = 0; i < n; i++) {
        int k = pad ? tm_pad_button(b[i], 0) : -1;
        if (pad && k < 0 && b[i] == 0x10) k = tm_pad_button(TM_PAD_MENU, 0);    /* geht auch zurueck */
        float kw = k >= 0 ? ud_button_width(k, 44) : ud_text_width(h[i][0], 23) + 24, tw = ud_text_width(h[i][1], 27);
        if (x + kw + 10 + tw > end) break;
        if (k >= 0) {
            ud_button(tm_keys_style() == TM_KEYS_PS, k, x, y - 3, 44);
        } else {
            ud_nine(UT_KEY, x, y + 2, kw, 34, 10, 0xFFFFFFFFu);
            ud_text(h[i][0], x + kw * 0.5f, y + 2, 32, 23, C_GOLD, UD_CENTER, 0);
        }
        x += kw + 10;
        ud_glow(h[i][1], x, y, 38, 27, 0xFF000000u, UD_LEFT);
        ud_glow(h[i][1], x, y, 38, 27, 0xFF000000u, UD_LEFT);
        ud_text(h[i][1], x, y, 38, 27, 0xFFE6DABDu, UD_LEFT, 0);
        x += tw + 30;
    }
}

/* Akku und Temperaturen (tm_plat_device), alle 2 s gelesen; NULL = keine.
 * TM_GERAET=Prozent,laedt,Akku,CPU,GPU: feste Werte zum Testen. */
static const tm_device* device(void) {
    static tm_device d;
    static DWORD read_at;
    static int have;
    if (!read_at || g.now - read_at >= 2000) {
        const char* v = getenv("TM_GERAET");
        read_at = g.now | 1;
        have = v ? sscanf(v, "%d,%d,%d,%d,%d", &d.percent, &d.charging, &d.battery, &d.cpu, &d.gpu) == 5 : tm_plat_device(&d);
    }
    return have ? &d : NULL;
}

static int g_dev_drawn;                     /* steht in diesem Bild schon im Pausemenue */

/* Pausemenue am Handy, oben links */
static void draw_device(void) {
    tm_grafik_set v;
    tm_grafik_get(&v);
    const tm_device* p_d = v.show_dev != TM_DEV_OFF ? device() : NULL;
    if (!p_d) return;
    const tm_device d = *p_d;
    g_dev_drawn = 1;
    char s[48];
    float x = 72, y = 132;                 /* unter Muenzen und Aufnahme-Symbol des Spiels */
    int p = d.percent < 0 ? 0 : d.percent > 100 ? 100 : d.percent, low = p <= 15 && !d.charging;
    uint32_t c = low ? 0xFFE0604Cu : 0xFFE6DABDu;
    ud_rect(x - 2, y + 7, 74, 38, 0x99000000u);
    ud_frame(x, y + 9, 64, 34, 3, c);
    ud_rect(x + 64, y + 18, 5, 16, c);
    ud_rect(x + 6, y + 15, 52.0f * p / 100, 22, low ? c : d.charging ? 0xFF8FBF6Au : C_GOLD);
    snprintf(s, sizeof s, d.charging ? T("%d %%, l\xE4" "dt", "%d %%, charging") : "%d %%", p);
    ud_glow(s, x + 88, y, 54, 40, 0xFF000000u, UD_LEFT);
    ud_glow(s, x + 88, y, 54, 40, 0xFF000000u, UD_LEFT);
    ud_text(s, x + 88, y, 54, 40, c, UD_LEFT, 0);
    y += 60;
    const char* name[3] = { T("Akku", "Battery"), "CPU", "GPU" };
    const int t[3] = { d.battery, d.cpu, d.gpu };
    for (int i = 0; i < 3; i++) {
        if (t[i] == TM_NO_TEMP) continue;
        snprintf(s, sizeof s, "%d \xB0" "C", t[i]);
        float w = ud_text_width(name[i], 36) + 12;
        for (int k = 0; k < 2; k++) {
            ud_glow(name[i], x, y, 48, 36, 0xFF000000u, UD_LEFT);
            ud_glow(s, x + w, y, 48, 36, 0xFF000000u, UD_LEFT);
        }
        ud_text(name[i], x, y, 48, 36, C_GOLD, UD_LEFT, 0);
        x += w + ud_text(s, x + w, y, 48, 36, 0xFFE6DABDu, UD_LEFT, 0) + 36;
    }
}

/* Eine Zeile oben in der Mitte: "120 FPS  5,3 ms  27 %  Akku 29 C ...". Breite
 * mit lauter Nullen gerechnet, damit sie beim Zaehlen nicht wackelt. */
void tm_ui_overlay(int w, int h) {
    int drawn = g_dev_drawn;
    g_dev_drawn = 0;
    if (!g_on || w <= 0 || h <= 0) return;
    tm_grafik_set v;
    tm_grafik_get(&v);
    g.now = GetTickCount();
    const tm_device* d = v.show_dev == TM_DEV_ALWAYS && !drawn ? device() : NULL;
    if (!v.show_fps && !d) return;
    char s[6][32];
    int n = 0;
    if (v.show_fps) {
        float fps, ms;
        tm_dx7_rate(&fps, &ms);
        snprintf(s[n++], sizeof s[0], "%.0f FPS", fps);
        snprintf(s[n], sizeof s[0], "%.1f ms", ms);
        char* dot = strchr(s[n++], '.');
        if (dot && tm_lang_current() != TM_LANG_ENG) *dot = ',';
    }
    if (d) {
        const char* name[3] = { T("Akku", "Battery"), "CPU", "GPU" };
        const int t[3] = { d->battery, d->cpu, d->gpu };
        snprintf(s[n++], sizeof s[0], "%s %d %%", name[0], d->percent);
        for (int i = 0; i < 3; i++)
            if (t[i] != TM_NO_TEMP) {
                if (i) snprintf(s[n++], sizeof s[0], "%s %d \xB0" "C", name[i], t[i]);
                else snprintf(s[n++], sizeof s[0], "%d \xB0" "C", t[i]);
            }
    }
    ud_begin_window(w, h);
    float width[6], fs = tm_plat_mobile() ? 36.0f : 28.0f, gap = fs * 0.93f, sum = gap * (float)(n - 1);
    for (int i = 0; i < n; i++) {
        char z[32];
        strcpy(z, s[i]);
        for (char* c = z; *c; c++) if (*c >= '0' && *c <= '9') *c = '0';
        sum += width[i] = ud_text_width(z, fs);
    }
    float x = (ud_width() - sum) * 0.5f;
    ud_rect(x - 18, 8, sum + 36, fs * 1.5f, 0x8C000000u);
    for (int i = 0; i < n; i++) {
        int low = d && i == n - 1 - (d->battery != TM_NO_TEMP) - (d->cpu != TM_NO_TEMP) - (d->gpu != TM_NO_TEMP) && d->percent <= 15 && !d->charging;
        ud_text(s[i], x, 8, fs * 1.43f, fs, low ? 0xFFE0604Cu : i == 0 && v.show_fps ? C_GOLD : 0xFFE6DABDu, UD_LEFT, 0);
        x += width[i] + gap;
    }
    ud_end();
}

/* Version des Installers klein rechts unter dem Logo (nur Hauptmenue).
 * TM_VERSION setzt cmake/Version.cmake im Projekt fuer Spieler; der eigene
 * Build kommt aus keinem Installer und zeigt nichts. */
static void draw_version(void) {
#ifdef TM_VERSION
    if (g.root != R_MAIN) return;
    float x = ud_width() - 76, y = 1006, fs = tm_plat_mobile() ? 30.0f : 25.0f;
    for (int i = 0; i < 2; i++) ud_glow("v" TM_VERSION, x, y, 38, fs, 0xFF000000u, UD_RIGHT);
    ud_text("v" TM_VERSION, x, y, 38, fs, C_DIM, UD_RIGHT, 0);
#endif
}

int tm_ui_active(void) { return g_on && g.root != R_NONE; }
int tm_ui_marked(void) { return g_mark; }
int tm_ui_is_mark(float x, float y) { return x < -30000.0f && y < -30000.0f; }

void tm_ui_draw(float z) {
    int title = g_mark_title;
    g_mark = g_mark_title = 0;
    g.now = GetTickCount();
    ud_begin(z);
    if (title || g.root == R_DEAD) ud_cover(UT_BG);
    else ud_rect(0, 0, ud_width(), 1080, tm_stadt_on() ? 0x20000000u : 0x61000000u);
    ud_image(UT_SHADE, ud_width() - 1920, 0, 1920, 1080, 0xFFFFFFFFu);
    /* 620 breit, 72 vom rechten, 58 vom unteren Rand; Bild mit 50 Rand */
    ud_image(UT_LOGO, ud_width() - 72 - 620 - 50, 1080 - 58 - 147.5f - 50, 720, 247.5f, 0xFFFFFFFFu);
    draw_version();
    g_hits = 0;
    if (g.root) {
        ud_alpha(ease(g.page_since, 160.0f));
        if (g.page == P_ROOT) draw_list();
        else if (g.page == P_SET) draw_settings();
        else draw_slots();
        draw_hints();
        if (g.root == R_PAUSE) draw_device();
    }
    ud_end();
}

/* ------------------------------------------------------------ Start */

void tm_ui_init(const char* game_dir) {
    char dir[1024], v[16];
    if (getenv("TM_MENU_AUS")) return;
    GetPrivateProfileStringA("Anzeige", "Menues", "Neu", v, sizeof v, tm_settings_path());
    if (!_stricmp(v, "Original")) {
        fprintf(stderr, "[menue] Menues=Original\n");
        return;
    }
    snprintf(dir, sizeof dir, "%s\\menue", game_dir);
    if (!ud_init(dir)) {
        fprintf(stderr, "[menue] %s unvollstaendig, alte Menues (scripts/make_menu.py)\n", dir);
        return;
    }
    GetPrivateProfileStringA("Anzeige", "MenueDolch", "Hell", v, sizeof v, tm_settings_path());
    tm_dolch_init(game_dir, !_stricmp(v, "Original"));
    g_buf = hc_alloc(0x200 + sizeof g_thumb);
    g_on = 1;
    fprintf(stderr, "[menue] neue Menues aktiv\n");
}

int tm_ui_enabled(void) { return g_on; }
