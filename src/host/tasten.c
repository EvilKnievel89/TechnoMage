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
#include "menu.h"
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

static int g_touch = -1;                 /* -1 = noch nichts benutzt */
void tm_keys_touch(int on) { g_touch = on; }
int  tm_keys_shown(void) { return g_style != TM_KEYS_KBD || g_touch == 0 || (g_touch < 0 && !tm_plat_mobile()); }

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
    if (!pic || !tm_keys_shown()) return;    /* Touch: Pfeil des Spiels */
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

/*
 * Tastenbilder einer anderen Sprache laden, wie FUN_0044c6c0 beim Start
 * (0x44C70C bis 0x44C778). Danach die Textur der Seite neu anlegen
 * (FUN_0052f670 gibt die alte selbst frei; so macht es auch FUN_00429490) und
 * die Bilder der Platzhalter neu suchen lassen (FUN_00445b80).
 */
#define LO_RES       0x0059CB04u
#define FN_OPEN      0x0044D190u         /* (Pfad, 0) -> FILE* */
#define FN_SEEK      0x0053DA68u
#define FN_TELL      0x0053D1EDu
#define FN_PAGES     0x00428850u         /* (FILE*) Seiten und Palette */
#define FN_NAMES     0x00405320u         /* (FILE*, Rest) Namen und Bilder; schliesst die Datei */
#define FN_TEXTURE   0x0052F670u         /* (Eintrag der Texturtabelle) */
#define FN_SHOWN     0x00445B80u         /* (0x14DFA60) */
#define KEY_PAGE     0x00EE93C0u
#define TEX_TABLE    0x00F093C0u         /* je Seite 13 DWORDs (texrep.c) */
#define TEX_MAX      129

static uint32_t call(uint32_t fn, int n, uint32_t a, uint32_t b, uint32_t c) {
    uint32_t v[3] = { a, b, c };
    return tm_menu_call(fn, n, v);
}

void tm_keys_reload(const char* lang) {
    if (G32(LO_RES) || !g_path) return;
    snprintf(g_path, sizeof g_menu + 32, "GFX\\HI\\KEY_%.16s.TPL", lang);
    uint32_t f = call(FN_OPEN, 2, GVA(g_path), 0, 0);
    if (!f) {
        fprintf(stderr, "[tasten] KEY_%s.TPL nicht lesbar, Tastenbilder bleiben\n", lang);
        return;
    }
    call(FN_SEEK, 3, f, 0, 2);
    uint32_t size = call(FN_TELL, 1, f, 0, 0);
    call(FN_SEEK, 3, f, 0, 0);
    call(FN_PAGES, 1, f, 0, 0);
    size -= call(FN_TELL, 1, f, 0, 0);
    call(FN_NAMES, 2, f, size, 0);
    g_have = ~0u;
    for (uint32_t i = 0, e = TEX_TABLE; i < TEX_MAX; i++, e += 13u * 4u) {
        if (G32(e) != KEY_PAGE && G32(e + 8) != KEY_PAGE) continue;
        if (G32(e + 28) || G32(e + 36) || G32(e + 48)) call(FN_TEXTURE, 1, e, 0, 0);
        break;
    }
    if (G32(SHOWN)) call(FN_SHOWN, 1, SHOWN, 0, 0);
    fprintf(stderr, "[tasten] KEY_%s.TPL geladen\n", lang);
}
