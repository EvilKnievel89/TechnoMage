/*
 * Tastenanzeige nach Geraet (tasten.h, NOTES "Tastenanzeige nach Geraet").
 *
 * In den Dialogtexten stehen Platzhalter (0x55AA78: "\xA7%&=*<>_|~"), die das
 * Spiel als Bild zeichnet (FUN_0041a2a0, jedes Bild neu). Die zehn Bilder
 * stehen als Zeiger in 0x14DFA60; FUN_00445b80 traegt sie beim Laden eines
 * Levels nach der Tastenbelegung ein: Platzhalter i -> Zeile 0x55EEFC[i] der
 * Belegungstabelle -> Bild "BT_<Taste>". Hier werden die Zeiger auf die Bilder
 * des Controllers umgestellt und wieder zurueck, auch waehrend ein Dialog
 * offen ist.
 *
 * Die Bilder stehen in einer Kopie der KEY_*.TPL des Spiels in menue\
 * (scripts/make_knoepfe.py). Fehlt sie, bleibt es in den Dialogen bei den
 * Tasten.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tasten.h"
#include "gamepad.h"
#include "guest.h"
#include "hcom.h"
#include "plat.h"
#include "port.h"
#include "settings.h"

#define SHOWN        0x014DFA60u         /* 10 Zeiger auf Bilder */
#define SHOWN_N      10
#define SHOWN_ROW    0x0055EEFCu         /* je Platzhalter die Zeile der Belegung, 0xFF = keine */
#define KEY_TABLE    0x0055E8F8u         /* Eintraege 0x50 Byte, Aktions-Bits +8 (settings.c) */
/* Zweite Bildtabelle aus KEY_*.TPL (FUN_00405320; die erste ist leer) */
#define KFG_COUNT    0x00591424u         /* Anzahl der Bilder */
#define KFG_NAMES    0x014FC554u         /* Zeiger: Laenge, Text, 0 je Bild */
#define KFG_PICS     0x014F8154u         /* Zeiger: 12 Byte je Bild */
#define KFG_TEX      0x00E69388u         /* erste Textur der Tastenbilder minus 12 (0x41A69F) */
#define KFG_MAX      0x1130u             /* Groesse des Speichers dafuer */

#define MOUSE_MOVE   12                  /* Pixel, die als Benutzen der Maus gelten */

static int g_style;
static int g_forced = -1;                /* [Gamepad] Knopfbilder=Xbox|PlayStation */
static int g_mx, g_my, g_mouse;          /* letzte Mauslage, -: noch keine */
static char g_menu[1024];                /* Ordner menue */
static char* g_path;                     /* Gastspeicher fuer den Dateinamen */

static uint32_t g_have;                  /* Anzahl, fuer die g_pic gilt */
static uint32_t g_pic[2][TM_PAD_BUTTONS];
static uint32_t g_kbd[SHOWN_N];          /* Zeiger des Spiels */

void tm_keys_init(const char* game_dir) {
    char v[32];
    snprintf(g_menu, sizeof g_menu, "%s\\menue", game_dir);
    GetPrivateProfileStringA("Gamepad", "Knopfbilder", "Auto", v, sizeof v, tm_settings_path());
    if (!_stricmp(v, "Xbox")) g_forced = TM_KEYS_XBOX;
    else if (!_stricmp(v, "PlayStation")) g_forced = TM_KEYS_PS;
    else if (_stricmp(v, "Auto")) fprintf(stderr, "[tasten] Knopfbilder=%s unbekannt, Auto\n", v);
    g_path = hc_alloc(sizeof g_menu + 32);
}

int tm_keys_style(void) { return g_style; }

static void set_style(int s) {
    static const char* const names[] = { "Tastatur", "Xbox", "PlayStation" };
    if (s == g_style) return;
    g_style = s;
    g_mouse = 0;
    fprintf(stderr, "[tasten] Anzeige: %s\n", names[s]);
}

void tm_keys_kbd(void) { set_style(TM_KEYS_KBD); }

void tm_keys_pad(int style) {
    set_style(style != TM_KEYS_KBD && g_forced >= 0 ? g_forced : style);
}

/* WM_MOUSEMOVE kommt auch ohne Bewegung (Fenster geaendert) und bei einem Stoss
 * an den Tisch: erst ab MOUSE_MOVE Pixeln Abstand von der Lage beim Wechsel zum
 * Controller zaehlt die Maus als benutzt. */
void tm_keys_message(const MSG* m) {
    switch (m->message) {
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_MOUSEWHEEL:
        tm_keys_kbd();
        break;
    case WM_MOUSEMOVE: {
        int x = (short)LOWORD(m->lParam), y = (short)HIWORD(m->lParam);
        if (g_style == TM_KEYS_KBD) break;
        if (!g_mouse) {
            g_mouse = 1, g_mx = x, g_my = y;
        } else if (abs(x - g_mx) + abs(y - g_my) >= MOUSE_MOVE) {
            tm_keys_kbd();
        }
        break;
    }
    }
}

/* ------------------------------------------------------------ Dialoge */

/* Bilder PDX_<Knopf> und PDP_<Knopf> in den geladenen Tastenbildern suchen. */
static void find_pics(uint32_t count) {
    uint32_t names = G32(KFG_NAMES), pics = G32(KFG_PICS);
    int n = 0;
    memset(g_pic, 0, sizeof g_pic);
    g_have = count;
    if (!names || pics - names > KFG_MAX || count > KFG_MAX / 12u) return;
    for (uint32_t i = 0; i < count && names < pics && G8(names); names += G8(names), i++) {
        const char* s = GP(const char*, names + 1);
        if (strncmp(s, "PDX_", 4) && strncmp(s, "PDP_", 4)) continue;
        for (int k = 0; k < TM_PAD_BUTTONS; k++)
            if (!_stricmp(s + 4, tm_pad_button_name(k))) g_pic[s[2] == 'P'][k] = pics + i * 12u, n++;
    }
    fprintf(stderr, "[tasten] %d Controller-Bilder fuer Dialoge\n", n);
}

static int ours(uint32_t p) {
    for (int k = 0; k < TM_PAD_BUTTONS; k++)
        if (p && (p == g_pic[0][k] || p == g_pic[1][k])) return 1;
    return 0;
}

void tm_keys_frame(void) {
    uint32_t count = G32(KFG_COUNT);
    if (count != g_have) find_pics(count);
    for (int i = 0; i < SHOWN_N; i++) {
        uint32_t p = G32(SHOWN + 4u * (uint32_t)i), want;
        if (!p) continue;                /* noch kein Level geladen */
        if (!ours(p)) g_kbd[i] = p;      /* vom Spiel neu eingetragen */
        want = g_kbd[i];
        int row = (int8_t)G8(SHOWN_ROW + (uint32_t)i);
        if (g_style != TM_KEYS_KBD && row >= 0) {
            int k = tm_pad_button(G16(KEY_TABLE + 0x50u * (uint32_t)row + 8u), 0);
            if (k >= 0 && g_pic[g_style == TM_KEYS_PS][k]) want = g_pic[g_style == TM_KEYS_PS][k];
        }
        if (want != p) G32(SHOWN + 4u * (uint32_t)i) = want;
    }
}

/*
 * Zeichen "weiter" unten rechts am Dialogfenster: FUN_00418db0 zeichnet dort
 * ARROWICON_CONTINUE (Text geht weiter) oder ARROWICON_END (letzte Seite) und
 * fragt danach die Aktionstaste ab (Bit 0x80, Platzhalter 0). Die Eintraege
 * liegen direkt vor end: Bild und Schatten (je 0x1C), dann zweimal die Textur
 * (je 0x14). Sie bekommen das Tastenbild; die Tasten sind groesser als der
 * Pfeil und sitzen deshalb auf dem unteren Rahmen, damit sie keinen Text
 * verdecken. Das Wippen des Pfeils bleibt.
 */
#define DLG_RIGHT     4                  /* Abstand zur rechten Kante des Pfeils (Eckverzierung) */
#define DLG_FRAME     7                  /* Mitte des Rahmens unter der Unterkante des Pfeils */
#define DLG_SHADOW    2
#define DLG_BOTTOM    478                /* Fenster ganz unten: im Bild bleiben (640x480) */

void tm_keys_dialog(uint32_t end) {
    uint32_t pic = G32(SHOWN), s = end - 0x60u;
    if (!pic) return;
    int w = G8(pic + 9), h = G8(pic + 10);
    if (!w || !h) return;
    int x = (int16_t)G16(s + 0x10) + G16(s + 0x18) - DLG_RIGHT - w;
    int y = (int16_t)G16(s + 0x12) + G16(s + 0x1A) + DLG_FRAME - h / 2;
    if (y > DLG_BOTTOM - h) y = DLG_BOTTOM - h;
    for (int i = 0; i < 2; i++) {
        uint32_t e = s + 0x1Cu * (uint32_t)i, t = s + 0x38u + 0x14u * (uint32_t)i;
        G16(e + 0x10) = (uint16_t)(x + i * DLG_SHADOW);
        G16(e + 0x12) = (uint16_t)(y + i * DLG_SHADOW);
        G8(e + 0x14) = G8(pic + 7);
        G8(e + 0x15) = G8(pic + 8);
        G16(e + 0x16) = (uint16_t)(G8(pic + 6) << 6);
        G16(e + 0x18) = (uint16_t)w;
        G16(e + 0x1A) = (uint16_t)h;
        G16(t + 0x10) = (uint16_t)((G32(KFG_TEX) + 12u + G8(pic + 4) + G8(pic + 5)) << 9 | 0x80u);
    }
}

/* "GFX\HI\KEY_<Sprache>.TPL" -> "<Spielordner>\menue\KEY_<Sprache>.TPL" */
void tm_keys_file_arg0(void) {
    const char* p = GP(const char*, G32(g_esp + 4));
    if (!p || !g_path || _strnicmp(p, "GFX\\HI\\KEY_", 11)) return;
    char f[sizeof g_menu + 32];
    snprintf(f, sizeof f, "%s\\%.24s", g_menu, p + 7);
    FILE* t = tm_plat_fopen(f, "rb");
    if (!t) {
        fprintf(stderr, "[tasten] %s fehlt: Dialoge nur mit Tastatur-Tasten (scripts/make_knoepfe.py)\n", f);
        return;
    }
    fclose(t);
    /* relativ wie das Original: das Spiel laeuft im Spielordner */
    snprintf(g_path, sizeof g_menu + 32, "menue\\%.24s", p + 7);
    G32(g_esp + 4) = GVA(g_path);
}
