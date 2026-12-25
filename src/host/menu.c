/*
 * Einstellungsmenue im Hauptmenue (Wunsch des Nutzers, 29.10.2026; NOTES
 * "Menues: Einstellungen im Hauptmenue").
 *
 * Das Spiel hat ein allgemeines Menuesystem (Dekompilate analysis/
 * decomp_menu*.c): FUN_00453b60(cb1, cb2) setzt zwei Rueckrufe, FUN_00453b90
 * (Tabelle, Schrift, x, y, b, h, ...) zeigt eine Tabelle an. Eintraege zu 16 Byte:
 *   +0 Text-ID (ueber FUN_00418210 in die Sprache), +4 Typ (0 Aktion, 1 an/aus,
 *   2 Wert), +6 Flags (0x8000 nicht waehlbar, 0x4000 Enter = Aktion, 0x1000 Wert
 *   laeuft rundum, 0x400 Menue nach Aktion schliessen), +8 Wert, +10 min, +12 max.
 * cb1(Index, Wert) liefert den Text, der rechts neben dem Eintrag steht (oder 0),
 * cb2(Index) fuehrt eine Aktion aus. Das Hauptmenue (Tabelle 0x580680,
 * Rueckrufe 0x524530/0x5245B0: 0 Neues Spiel, 1 Laden, 2 Beenden) zeigt das
 * Spiel an zwei Stellen an (0x524422, 0x525645).
 *
 * Hier (Lift-Patches in run_lift.py):
 *   - tm_menu_main_args: vor dem Anzeigen des Hauptmenues Tabelle und Rueckrufe
 *     gegen eigene tauschen; "Einstellungen" steht an Platz 2;
 *   - tm_menu_main_after: die Liste um die zusaetzliche Zeile nach oben ruecken,
 *     damit sie unten endet wie das Original;
 *   - tm_menu_text: eigene Text-IDs "TMR_..." (die Textsuche des Spiels findet
 *     sie nicht und liefert sonst 0).
 * Tabellen und Texte liegen im Gastspeicher, die Rueckrufe sind Shims (hcom.h,
 * cdecl: der Aufrufer raeumt die Argumente ab); Original-Rueckrufe und
 * Menuefunktionen des Spiels laufen ueber hc_call_guest.
 *
 * Einstellungen: Modus (Fenster/Vollbild), Aufloesung, Ton (Lautsprecher/
 * Kopfhoerer = HRTF aus/an). Gespeichert wird beim Verlassen in TechnoMage.ini;
 * Modus und Aufloesung wirken nach einem Neustart (Hinweiszeile), der Ton sofort.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "display.h"
#include "audio.h"
#include "menu.h"
#include "guest.h"
#include "port.h"
#include "hcom.h"
#include "plat.h"
#include "settings.h"
#include "lang.h"
#include "d3dhook.h"
#include "ui.h"
#include "grafik.h"

#define MENU_SHOW        0x00453B90u   /* FUN_00453b90 */
#define MENU_CALLBACKS   0x00453B60u   /* FUN_00453b60 */
#define MENU_CB1         0x0059E284u
#define MENU_CB2         0x0059E288u
#define MENU_TEXTS       0x0059E1F4u   /* Texte je Eintrag (char*) */
#define MENU_VALUES      0x0059E1B4u   /* Werte-Texte je Eintrag (char*) */
#define MENU_Y           0x0059E1A8u   /* obere Kante der Liste */
#define MENU_FONT        0x0059E2A0u   /* Schrift; +0x13 Zeilenhoehe */
#define MAIN_TABLE       0x00580680u
#define FONT_STARTMENU   0x005812D0u   /* "STARTMENU" */
#define VIEW_W           0x00F5B320u
#define VIEW_H           0x00F5B324u

typedef struct {
    uint32_t text;
    int16_t type;
    uint16_t flags;
    int16_t value, min, max, pad;
} Entry;

enum { MAIN_N = 4, MAIN_SETTINGS = 2 };
enum { S_MODE, S_RES, S_SOUND, S_LANG, S_SFX, S_MUS, S_SPC, S_HINT, S_BACK, S_N };

static Entry* g_main;                   /* MAIN_N + 1 Eintraege, Gastspeicher */
static Entry* g_set;                    /* S_N + 1 */
static uint32_t g_orig_cb1, g_orig_cb2;
static char g_ini[MAX_PATH];

/* Laufende und gewaehlte Werte */
static int g_run_lang;
static int g_res_n;
static struct { int w, h; char text[24]; } g_res[16];

/* Eigene Texte je nach laufender Sprache (lang.c). Die Schrift STARTMENU hat
 * weder Bindestrich noch Klammern noch Schraegstrich. */
#define T_SETTINGS tm_lang_text("Einstellungen", "Settings")
#define T_MODE     tm_lang_text("Modus", "Mode")
#define T_RES      tm_lang_text("Aufl\xF6sung", "Resolution")
#define T_SOUND    tm_lang_text("Ton", "Sound")
#define T_LANG     tm_lang_text("Sprache", "Language")
#define T_HINT     tm_lang_text("Wirkt nach Neustart", "Takes effect after restart")
#define T_BACK     tm_lang_text("Zur\xFC" "ck", "Back")
/* "Vollbild" rendert in der gewaehlten Aufloesung und skaliert auf den Monitor,
 * ohne den Bildschirmmodus zu wechseln (Beobachtung des Nutzers). */
#define T_MODES(i)  ((i) ? tm_lang_text("Vollbildfenster", "Fullscreen window") : tm_lang_text("Fenster", "Window"))
#define T_SOUNDS(i) ((i) ? tm_lang_text("Kopfh\xF6rer", "Headphones") : tm_lang_text("Lautsprecher", "Speakers"))

/* hc_call_guest legt die Argumente auf den Guest-Stack, raeumt sie aber
 * nicht ab (stdcall-Rueckrufe tun das selbst). Die Menuefunktionen des Spiels
 * sind cdecl: ohne Zuruecksetzen bliebe esp danach um n*4 verschoben, und der
 * Aufrufer im Spiel liefe mit falschem Stack weiter (beobachtet: Spiel beendete
 * sich nach dem ersten Anzeigen des Menues). */
uint32_t tm_menu_call(uint32_t va, int n, const uint32_t* args) {
    uint32_t sp = g_esp;
    uint32_t r = hc_call_guest(va, n, args);
    g_esp = sp;
    return r;
}

#define call_guest tm_menu_call

static int view_w(void) { return (int)tm_ref_width(G32(VIEW_W)); }
static int view_h(void) { return (int)tm_ref_height(G32(VIEW_H)); }

/* ------------------------------------------------------------ Texte */

uint32_t tm_menu_text(uint32_t id) {
    const char* s = GP(const char*, id);
    if (!s || strncmp(s, "TMR_", 4)) return 0;
    s += 4;
    if (!strcmp(s, "EINSTELLUNGEN")) return hc_str(T_SETTINGS);
    if (!strcmp(s, "MODUS")) return hc_str(T_MODE);
    if (!strcmp(s, "AUFLOESUNG")) return hc_str(T_RES);
    if (!strcmp(s, "TON")) return hc_str(T_SOUND);
    if (!strcmp(s, "HINWEIS")) return hc_str("");
    if (!strcmp(s, "ZURUECK")) return hc_str(T_BACK);
    if (!strcmp(s, "SPRACHE")) return hc_str(T_LANG);
    if (!strcmp(s, "SPEICHERN")) return hc_str(tm_lang_text("Speichern und Laden", "Save and Load"));
    if (!strcmp(s, "BEENDEN")) return hc_str(tm_lang_text("Spiel beenden", "Quit Game"));
    return 0;
}

/* ------------------------------------------------------------ Hauptmenue */

/* Rueckrufe (cdecl): nur die Ruecksprungadresse abraeumen. */
#define CB_RET(v) HC_RET(v, 0)

static void main_cb1(void) {                    /* (idx, value) -> Text oder 0 */
    int idx = (int)HC_ARG(0), value = (int)HC_ARG(1);
    if (idx == MAIN_SETTINGS || idx >= MAIN_N) CB_RET(0);
    uint32_t a[2] = { (uint32_t)(idx > MAIN_SETTINGS ? idx - 1 : idx), (uint32_t)value };
    CB_RET(call_guest(g_orig_cb1, 2, a));
}

static void show_settings(void);

static void main_cb2(void) {                    /* (idx) */
    int idx = (int)HC_ARG(0);
    if (idx == MAIN_SETTINGS) {
        show_settings();
        CB_RET(0);
    }
    uint32_t a[1] = { (uint32_t)(idx > MAIN_SETTINGS ? idx - 1 : idx) };
    call_guest(g_orig_cb2, 1, a);
    CB_RET(0);
}

/* Lift-Patch vor dem Aufruf von FUN_00453b90 (0x524422/0x525645): die
 * Argumente liegen ab esp, die Rueckrufe hat FUN_00453b60 gerade gesetzt. */
void tm_menu_main_args(uint32_t esp) {
    uint32_t* arg = GP(uint32_t*, esp);
    if (arg[0] != MAIN_TABLE || getenv("TM_MENU_AUS")) return;
    const Entry* orig = GP(const Entry*, MAIN_TABLE);   /* Eintrag 0 je nach INFERNAL_MENU */
    g_main[0] = orig[0];
    g_main[1] = orig[1];
    g_main[MAIN_SETTINGS] = orig[1];
    g_main[MAIN_SETTINGS].text = hc_str("TMR_EINSTELLUNGEN");
    g_main[3] = orig[2];
    g_main[3].text = hc_str("TMR_BEENDEN");      /* statt OPT_QUIT_GAME "Zurueck zu Windows" (Wunsch des Nutzers) */
    memset(&g_main[MAIN_N], 0, sizeof g_main[MAIN_N]);
    arg[0] = GVA(g_main);
    if (G32(MENU_CB1) != hc_shim_va(main_cb1)) {
        g_orig_cb1 = G32(MENU_CB1);
        g_orig_cb2 = G32(MENU_CB2);
    }
    G32(MENU_CB1) = hc_shim_va(main_cb1);
    G32(MENU_CB2) = hc_shim_va(main_cb2);
}

/* Liste um (Eintraege - 3) Zeilen nach oben: unten bleibt sie, wo das
 * Original mit 3 Eintraegen endet. */
static void lift_list(int entries) {
    uint32_t font = G32(MENU_FONT);
    if (font && entries > 3)
        G32(MENU_Y) -= (uint32_t)((entries - 3) * G8(font + 0x13));
}

void tm_menu_main_after(void) {
    if (G32(MENU_CB1) == hc_shim_va(main_cb1)) lift_list(MAIN_N);
}

static void show_menu(Entry* table, int entries, hc_fn cb1, hc_fn cb2) {
    uint32_t cb[2] = { hc_shim_va(cb1), hc_shim_va(cb2) };
    call_guest(MENU_CALLBACKS, 2, cb);
    int w = view_w(), h = view_h();
    /* wie das Hauptmenue in FUN_005241f0 */
    uint32_t a[10] = { GVA(table), FONT_STARTMENU, (uint32_t)(w * 100 / 1000),
                       (uint32_t)(h * 0x307 / 1000), (uint32_t)(w * 800 / 1000), 0, 500, 0, 0, 0 };
    call_guest(MENU_SHOW, 10, a);
    lift_list(entries);
}

/* ------------------------------------------------------------ Einstellungen */

static int changed_restart(void) {
    return tm_lang_at(g_set[S_LANG].value) != g_run_lang;        /* die Anzeige wechselt sofort */
}

static void update_hint(void) {
    G32(MENU_TEXTS + 4 * S_HINT) = hc_str(changed_restart() ? T_HINT : "");
}

/* Lautstaerken wie im Optionen-Bildschirm des Pausemenues (Tabelle 0x564C80,
 * Handler 0x460610): Regler 0..10 in den Eintraegen (+8 = 0x564C90/CB4/CD8),
 * daraus Lautstaerke = Regler * 127 / 10 in 0x563C74/78/7C (Effekte, Musik,
 * Sprache), angewendet mit FUN_0051b230. Das Spiel speichert die Werte selbst
 * (TechnoMage.ini). Im Hauptmenue wendet tm_menu_volumes sie ohnehin in jedem
 * Bild an. */
static const uint32_t g_slider[3] = { 0x00564C90u, 0x00564CB4u, 0x00564CD8u };
static const uint32_t g_volvar[3] = { 0x00563C74u, 0x00563C78u, 0x00563C7Cu };
#define SET_VOLUMES 0x0051B230u

/* Aus der Lautstaerke (0..127, geladen aus den Einstellungen), nicht aus dem
 * Regler: der ist evtl. noch nicht vom Optionen-Bildschirm gesetzt. */
static int get_slider(int k) {
    return ((int)G32(g_volvar[k]) * 10 + 63) / 127;
}

static void set_volume(int k, int value) {
    if (value == get_slider(k) && (int16_t)G16(g_slider[k]) == value) return;
    G16(g_slider[k]) = (uint16_t)(int16_t)value;
    G32(g_volvar[k]) = (uint32_t)(value * 127 / 10);
    uint32_t a[3] = { G32(g_volvar[0]), G32(g_volvar[1]), G32(g_volvar[2]) };
    call_guest(SET_VOLUMES, 3, a);
}

static int set_cb1_(int idx, int value);
static void set_cb1(void) { CB_RET(set_cb1_((int)HC_ARG(0), (int)HC_ARG(1))); }   /* (idx, value) */

static int set_cb1_(int idx, int value) {
    /* Den Wert aus der eigenen Tabelle nehmen, nicht das Argument: Nach der
     * Aktion "Einstellungen" ruft FUN_00453d90 den (dann schon getauschten)
     * cb1 noch einmal mit Index und Wert des alten Hauptmenue-Eintrags auf
     * (Index 2, Wert 0). Das Menuesystem aendert die Tabelle selbst, bevor
     * es cb1 ruft, die Tabelle ist also immer aktuell. */
    if (idx < 0 || idx >= S_N) return 0;
    value = g_set[idx].value;
    switch (idx) {
    case S_MODE:
        update_hint();
        return (int)hc_str(T_MODES(value & 1));
    case S_RES:
        update_hint();
        return value >= 0 && value < g_res_n ? (int)hc_str(g_res[value].text) : 0;
    case S_SOUND:
        tm_audio_set_hrtf(value == 1);
        return (int)hc_str(T_SOUNDS(value & 1));
    case S_LANG:
        update_hint();
        return (int)hc_str(tm_lang_name(tm_lang_at(value)));
    case S_SFX:
    case S_MUS:
    case S_SPC:
        set_volume(idx - S_SFX, value);
        return 0;                           /* 0: das Menue zeigt die Zahl */
    default:
        return 0;
    }
}

void tm_menu_set_save(const tm_menu_set* s) {
    WritePrivateProfileStringA("Ton", "HRTF", s->hrtf ? "an" : "aus", g_ini);
    /* noch keine gewaehlt (INI leer): nur eine andere eintragen, sonst weiter nach der Systemsprache */
    char v[16];
    GetPrivateProfileStringA("Spiel", "Sprache", "", v, sizeof v, g_ini);
    if (v[0] || s->lang != g_run_lang) WritePrivateProfileStringA("Spiel", "Sprache", tm_lang_ini(s->lang), g_ini);
    fprintf(stderr, "[menue] gespeichert: HRTF %s, Sprache %s\n", s->hrtf ? "an" : "aus", tm_lang_ini(s->lang));
}

static void set_cb2(void) {                     /* (idx) */
    if ((int)HC_ARG(0) == S_BACK) {
        tm_menu_set s = { g_set[S_SOUND].value, tm_lang_at(g_set[S_LANG].value) };
        tm_grafik_set d;
        tm_menu_set_save(&s);
        tm_grafik_get(&d);
        d.full = g_set[S_MODE].value;
        tm_menu_res_size(g_set[S_RES].value, &d.w, &d.h);
        tm_grafik_save(&d);
        show_menu(g_main, MAIN_N, main_cb1, main_cb2);
    }
    CB_RET(0);
}

/* Startwerte: was in der INI steht bzw. gerade laeuft. */
void tm_menu_set_load(tm_menu_set* s) {
    char v[16];
    s->hrtf = tm_audio_hrtf() ? 1 : 0;
    /* Sprache: wie gespeichert (wirkt nach Neustart); andere als Deutsch nur, wenn vorhanden */
    g_run_lang = tm_lang_current();
    GetPrivateProfileStringA("Spiel", "Sprache", "", v, sizeof v, g_ini);
    s->lang = v[0] ? tm_lang_parse(v) : g_run_lang;
    if (!tm_lang_available(s->lang)) s->lang = TM_LANG_GER;
}

static void show_settings(void) {
    static const struct { const char* id; int type; uint16_t flags; } def[S_N] = {
        { "TMR_MODUS", 2, 0x1002 },
        { "TMR_AUFLOESUNG", 2, 0x1002 },
        { "TMR_TON", 2, 0x1002 },
        { "TMR_SPRACHE", 2, 0x1002 },
        { "OPT_SFXVOL", 2, 0x0002 },        /* Texte des Spiels: Lautstaerke Sounds/Musik/Sprache */
        { "OPT_MUSVOL", 2, 0x0002 },
        { "OPT_SPCVOL", 2, 0x0002 },
        { "TMR_HINWEIS", 0, 0x8002 },
        { "TMR_ZURUECK", 0, 0x0002 },
    };
    tm_menu_set s;
    tm_grafik_set d;
    tm_menu_set_load(&s);
    tm_grafik_get(&d);
    int res = tm_menu_res_find(d.w, d.h);
    memset(g_set, 0, (S_N + 1) * sizeof *g_set);
    for (int i = 0; i < S_N; i++) {
        g_set[i].text = hc_str(def[i].id);
        g_set[i].type = (int16_t)def[i].type;
        g_set[i].flags = def[i].flags;
    }
    g_set[S_MODE].value = (int16_t)d.full;
    g_set[S_MODE].max = 1;
    g_set[S_RES].value = (int16_t)res;
    g_set[S_RES].max = (int16_t)(g_res_n - 1);
    g_set[S_SOUND].value = (int16_t)s.hrtf;
    fprintf(stderr, "[menue] Einstellungen: Modus %d, Aufloesung %d/%d, HRTF %d\n", d.full, res, g_res_n, g_set[S_SOUND].value);
    g_set[S_SOUND].max = 1;
    g_set[S_LANG].value = (int16_t)tm_lang_pos(s.lang);
    g_set[S_LANG].max = (int16_t)(tm_lang_count() - 1);
    for (int k = 0; k < 3; k++) {
        g_set[S_SFX + k].value = (int16_t)get_slider(k);
        g_set[S_SFX + k].max = 10;
    }
    g_set[S_BACK].max = 1;
    show_menu(g_set, S_N, set_cb1, set_cb2);
    update_hint();
}

/* ------------------------------------------------------------ Pausemenue
 * (Wunsch des Nutzers, 29.10.2026) FUN_0044fc50 zeigt bei Esc die Tabelle
 * 0x563EE8 mit den Rueckrufen 0x450A60/0x450B80 an (Aufruf 0x45046A):
 *   0 Weiter, 1 Optionen, 2 Eingabegeraete, 3 Filme ("Zeige Logo Animation",
 *   Liste, faellt weg), 4 Beenden, 5 Trennzeile (Text dynamisch), 6 Cheat-Modus,
 *   7 Level waehlen.
 * Neu an Platz 1: "Speichern und Laden" (eigener Text; die Dialogschrift hat keinen
 * Schraegstrich. Die Text-ID INVDESC_IS_LSM des Spiels zog einen Hinweistext
 * "Druecke ..., um dieses Menue zu oeffnen" in die naechste Zeile). Die Aktion macht, was F11 im
 * Fenster-Handler 0x426CC0 tut (0x4273CF): Modus 0xA00 = Spiel + Speichern/
 * Laden, 0x59DE14 = 3 (Vorschaubild in den naechsten Bildern aufnehmen). */
#define PAUSE_TABLE      0x00563EE8u
#define GAME_MODE        0x00563C84u
#define SHOT_FRAMES      0x0059DE14u
#define CHEATS           0x0059CC24u
#define THUMB_BUF        0x00971180u

enum { PAUSE_N = 8, PAUSE_SAVELOAD = 1 };
static const int g_pause_map[PAUSE_N] = { 0, -1, 1, 2, 4, 5, 6, 7 };   /* neu -> Original */
static Entry* g_pause;                  /* PAUSE_N + 1, Gastspeicher */
static uint32_t g_porig_cb1, g_porig_cb2;

/* Die Original-Rueckrufe lesen Werte teils aus ihrer Tabelle (z. B. Level
 * waehlen, 0x450C48): Werte der Kopie vorher zurueckschreiben. */
static void pause_sync(void) {
    Entry* orig = GP(Entry*, PAUSE_TABLE);
    for (int i = 0; i < PAUSE_N; i++)
        if (g_pause_map[i] >= 0) orig[g_pause_map[i]].value = g_pause[i].value;
}

static void pause_cb1(void) {                   /* (idx, value) */
    int idx = (int)HC_ARG(0), value = (int)HC_ARG(1);
    if (idx < 0 || idx >= PAUSE_N || g_pause_map[idx] < 0) CB_RET(0);
    pause_sync();
    uint32_t a[2] = { (uint32_t)g_pause_map[idx], (uint32_t)value };
    CB_RET(call_guest(g_porig_cb1, 2, a));
}

static void pause_cb2(void) {                   /* (idx) */
    int idx = (int)HC_ARG(0);
    if (idx == PAUSE_SAVELOAD) {
        if (G32(GAME_MODE) == 0x800) {          /* wie F11: nur im laufenden Spiel */
            G32(GAME_MODE) = 0xA00;
            G32(SHOT_FRAMES) = 3;
        }
        CB_RET(0);
    }
    if (idx < 0 || idx >= PAUSE_N) CB_RET(0);
    pause_sync();
    uint32_t a[1] = { (uint32_t)g_pause_map[idx] };
    call_guest(g_porig_cb2, 1, a);
    CB_RET(0);
}

/* Lift-Patch vor dem Anzeigen des Pausemenues (0x45046A). FUN_0044fc50 hat
 * Trennzeile, Cheat-Wert und Filmzahl in der Originaltabelle gerade gesetzt. */
void tm_menu_pause_args(uint32_t esp) {
    uint32_t* arg = GP(uint32_t*, esp);
    if (arg[0] != PAUSE_TABLE || getenv("TM_MENU_AUS")) return;
    /* Vorschaubild fuer einen Spielstand (ui.c), solange noch kein Menue im Bild ist */
    if (tm_ui_enabled()) tm_save_thumb(THUMB_BUF);
    const Entry* orig = GP(const Entry*, PAUSE_TABLE);
    for (int i = 0; i < PAUSE_N; i++) {
        if (g_pause_map[i] >= 0) {
            g_pause[i] = orig[g_pause_map[i]];
        } else {
            g_pause[i] = orig[1];                /* Typ/Flags wie "Optionen": Aktion, Menue schliessen */
            g_pause[i].text = hc_str("TMR_SPEICHERN");
        }
    }
    memset(&g_pause[PAUSE_N], 0, sizeof g_pause[PAUSE_N]);
    arg[0] = GVA(g_pause);
    if (G32(MENU_CB1) != hc_shim_va(pause_cb1)) {
        g_porig_cb1 = G32(MENU_CB1);
        g_porig_cb2 = G32(MENU_CB2);
    }
    G32(MENU_CB1) = hc_shim_va(pause_cb1);
    G32(MENU_CB2) = hc_shim_va(pause_cb2);
}

/* ------------------------------------------------------------ fuer ui.c */

uint32_t tm_menu_main_table(void) { return GVA(g_main); }

/* Mit Cheat-Modus bleibt das alte Pausemenue: nur dort lassen sich die
 * Level waehlen. */
uint32_t tm_menu_pause_table(void) { return G32(CHEATS) ? 0xFFFFFFFFu : GVA(g_pause); }

void tm_menu_main_action(int orig) {
    uint32_t a[1] = { (uint32_t)orig };
    call_guest(g_orig_cb2, 1, a);
}

const char* tm_menu_start(int d) {
    Entry* e = &g_main[0];
    if (e->type != 2 || e->max < 1) return NULL;
    int n = e->max + 1;
    e->value = (int16_t)((e->value + d + n) % n);
    /* 0x524530 merkt sich den Startpunkt (0x7FD558/55C) und liefert den Namen */
    uint32_t a[2] = { 0, (uint32_t)e->value };
    uint32_t s = call_guest(g_orig_cb1, 2, a);
    return s ? GP(const char*, s) : "";
}

void tm_menu_pause_action(int orig) {
    uint32_t a[1] = { (uint32_t)orig };
    call_guest(g_porig_cb2, 1, a);
}

int tm_menu_res_count(void) { return g_res_n; }
const char* tm_menu_res_text(int i) { return i >= 0 && i < g_res_n ? g_res[i].text : ""; }
void tm_menu_res_size(int i, int* w, int* h) {
    if (i < 0 || i >= g_res_n) return;
    *w = g_res[i].w;
    *h = g_res[i].h;
}
int tm_menu_res_find(int w, int h) {
    for (int i = 0; i < g_res_n; i++)
        if (g_res[i].w == w && g_res[i].h == h) return i;
    return 0;
}
int tm_menu_volume(int k) { return get_slider(k); }
void tm_menu_volume_set(int k, int value) { set_volume(k, value); }

/* ------------------------------------------------------------ Start */

static void add_res(int w, int h) {
    for (int i = 0; i < g_res_n; i++)
        if (g_res[i].w == w && g_res[i].h == h) return;
    if (g_res_n >= (int)(sizeof g_res / sizeof g_res[0])) return;
    int i = g_res_n++;
    while (i > 0 && (g_res[i - 1].w > w || (g_res[i - 1].w == w && g_res[i - 1].h > h))) {
        g_res[i] = g_res[i - 1];
        i--;
    }
    g_res[i].w = w;
    g_res[i].h = h;
    sprintf(g_res[i].text, "%d x %d", w, h);
}

void tm_menu_init(const char* game_dir) {
    static const int common[][2] = {
        { 640, 480 }, { 1024, 768 }, { 1280, 720 }, { 1280, 960 }, { 1366, 768 }, { 1600, 900 },
        { 1600, 1200 }, { 1920, 1080 }, { 1920, 1200 }, { 2560, 1440 }, { 2560, 1600 }, { 3840, 2160 },
    };
    g_main = hc_alloc((MAIN_N + 1) * sizeof *g_main);
    g_set = hc_alloc((S_N + 1) * sizeof *g_set);
    g_pause = hc_alloc((PAUSE_N + 1) * sizeof *g_pause);
    _snprintf(g_ini, sizeof g_ini - 1, "%s", tm_settings_path());
    g_ini[sizeof g_ini - 1] = 0;
    int rw, rh;
    tm_display_output(&rw, &rh);
    unsigned udw = 1920, udh = 1080;
    tm_plat_desktop(&udw, &udh, NULL);
    int dw = (int)udw, dh = (int)udh;
    /* Alle Groessen bis 4K, auch ueber der Desktopgroesse: im Vollbildfenster wird
     * auf den Monitor herunterskaliert (Wunsch des Nutzers). */
    for (unsigned i = 0; i < sizeof common / sizeof common[0]; i++) add_res(common[i][0], common[i][1]);
    add_res(dw, dh);
    add_res(rw, rh);
    tm_ui_init(game_dir);
}
