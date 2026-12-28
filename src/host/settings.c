/*
 * Einstellungen in einer Text-Datei TechnoMage.ini (NOTES "TechnoMage.ini in
 * Textform"). Das Spiel las und schrieb TechnoMage.ini binaer (FUN_004262f0
 * beim Start, FUN_00427c20 beim Beenden; Felder siehe NOTES). Die Lift-
 * Patches an den beiden fopen-Aufrufen rufen tm_ini_load/tm_ini_save, die
 * dieselben Speicherstellen aus der Text-Datei fuellen bzw. dorthin schreiben
 * und 0 liefern, so dass das Spiel selbst nichts liest oder schreibt.
 *
 * In derselben Datei stehen unsere Einstellungen (vorher tm_recomp.ini). Der
 * Ort ist der Datenordner des Systems (tm_plat_data_dir; dort liegen auch die
 * Spielstaende), mit EINSTELLUNGEN=SPIELORDNER in TECHMAGE.CFG der
 * Spielordner (Debug). Beim ersten Start wird aus der binaeren TechnoMage.ini
 * und der tm_recomp.ini des Spielordners eine Text-Datei; die alten Dateien
 * bleiben unveraendert.
 *
 * Nicht mehr in der Datei: Farbtiefe (immer 32, wie in der Datei des Nutzers),
 * Grafik-/3D-Geraet (DirectDraw-Standard, IID_IDirect3DHALDevice wie in der
 * Datei des Nutzers), Miles-Provider (leer: das Spiel setzt den Standard ein),
 * EAX-Feld des Spiels (0; [Ton] EAX steuert den Hall in audio.c).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ddraw.h>
#include <d3d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "settings.h"
#include "lang.h"
#include "guest.h"
#include "port.h"
#include "plat.h"
#include "dik_names.h"

#define INI_NAME      "TechnoMage.ini"
#define VOL_SFX       0x00563C74u   /* Lautstaerken 0..127 */
#define VOL_MUS       0x00563C78u
#define VOL_SPC       0x00563C7Cu
#define GAMMA         0x00558E4Cu   /* float */
#define DD_GUID       0x0059C8C8u
#define D3D_GUID      0x0059CA08u
#define COLOR_BITS    0x0055B7B4u
#define EAX_MODE      0x0059CAFCu
#define GORE          0x0055B7ACu   /* Bluteffekte 0..2; FUN_004262f0 setzt 1, GORE= in TECHMAGE.CFG den Wert daraus */
#define MOVIES        0x00564B14u   /* 0: FUN_00454b00 spielt keine Filme (MOVIES= in TECHMAGE.CFG) */
#define KEY_TABLE     0x0055E8F8u   /* Eintraege 0x50 Byte: Name +0, Bits +8 (short), Codes +0x2A/+0x2B, +0x4C/+0x4D */
#define KEY_FLAGS     0x0055B7B8u   /* Bit 30: Mausrad dreht Kamera */
#define FORCE_FB      0x0055B828u   /* Force Feedback (Byte) */

static char g_path[1024];

const char* tm_settings_path(void) { return g_path; }

/* ------------------------------------------------------------ Steuerung */
static const struct { const char* kfg; const char* key; } k_actions[] = {
    { "KFG_ACTION", "Aktion" }, { "KFG_JUMP", "Springen" }, { "KFG_SPELL", "Zauberspruch" },
    { "KFG_TOOL", "Tool" }, { "KFG_CAML", "KameraLinks" }, { "KFG_CAMR", "KameraRechts" },
    { "KFG_INVENTORY", "Rucksack" }, { "KFG_MAP", "Karte" }, { "KFG_QUESTLOG", "Questlog" },
    { "KFG_LEFT", "Links" }, { "KFG_RIGHT", "Rechts" }, { "KFG_UP", "Oben" }, { "KFG_DOWN", "Unten" },
    { "KFG_MOUSEWALK", "MausLaufen" },
};
#define N_ACTIONS ((int)(sizeof k_actions / sizeof k_actions[0]))

/* Maustasten als Bits wie im Spiel (abgeglichen mit dem Steuerungsmenue). */
static const struct { const char* name; uint8_t bit; } k_mouse[] = {
    { "Links", 0x08 }, { "Rechts", 0x04 }, { "Mitte", 0x10 },
};

/* Tabelleneintrag der Aktion (nur belegbare, Bits != 0), sonst 0. */
static uint32_t action_entry(const char* kfg) {
    for (uint32_t e = KEY_TABLE; G32(e); e += 0x50) {
        if (!G16(e + 8)) continue;
        if (!strcmp(GP(const char*, G32(e)), kfg)) return e;
    }
    return 0;
}

static void binding_text(uint8_t dev, uint8_t code, char* out, size_t n) {
    if (dev == 0) { snprintf(out, n, "Keine"); return; }
    if (dev == 1) {
        for (size_t i = 0; i < sizeof k_dik_names / sizeof k_dik_names[0]; i++)
            if (k_dik_names[i].code == code) { snprintf(out, n, "Taste:%s", k_dik_names[i].name); return; }
        snprintf(out, n, "Taste:0x%02X", code);
        return;
    }
    if (dev == 2) {
        for (size_t i = 0; i < sizeof k_mouse / sizeof k_mouse[0]; i++)
            if (k_mouse[i].bit == code) { snprintf(out, n, "Maus:%s", k_mouse[i].name); return; }
        snprintf(out, n, "Maus:0x%02X", code);
        return;
    }
    if (dev == 3) { snprintf(out, n, "Joy:%u", code + 1u); return; }
    snprintf(out, n, "Roh:%u:%u", dev, code);
}

static const char* skip_ws(const char* s) {
    while (*s == ' ' || *s == '\t') s++;
    return s;
}

/* Eine Belegung lesen ("Taste:LCONTROL", "Maus:Links", "Joy:4", "Keine"). */
static int binding_parse(const char* s, uint8_t* dev, uint8_t* code) {
    char t[64];
    size_t k = 0;
    s = skip_ws(s);
    while (*s && *s != ',' && k < sizeof t - 1) t[k++] = *s++;
    while (k && (t[k - 1] == ' ' || t[k - 1] == '\t')) k--;
    t[k] = 0;
    const char* v = strchr(t, ':');
    if (!_stricmp(t, "Keine")) { *dev = 0, *code = 0; return 1; }
    if (!v) return 0;
    v++;
    if (!_strnicmp(t, "Taste:", 6)) {
        for (size_t i = 0; i < sizeof k_dik_names / sizeof k_dik_names[0]; i++)
            if (!_stricmp(k_dik_names[i].name, v)) { *dev = 1, *code = k_dik_names[i].code; return 1; }
        if (!_strnicmp(v, "0x", 2)) { *dev = 1, *code = (uint8_t)strtoul(v, NULL, 16); return 1; }
        return 0;
    }
    if (!_strnicmp(t, "Maus:", 5)) {
        for (size_t i = 0; i < sizeof k_mouse / sizeof k_mouse[0]; i++)
            if (!_stricmp(k_mouse[i].name, v)) { *dev = 2, *code = k_mouse[i].bit; return 1; }
        if (!_strnicmp(v, "0x", 2)) { *dev = 2, *code = (uint8_t)strtoul(v, NULL, 16); return 1; }
        return 0;
    }
    if (!_strnicmp(t, "Joy:", 4)) {
        unsigned j = (unsigned)strtoul(v, NULL, 10);
        if (j < 1 || j > 256) return 0;
        *dev = 3, *code = (uint8_t)(j - 1);
        return 1;
    }
    if (!_strnicmp(t, "Roh:", 4)) {
        unsigned d = 0, c = 0;
        if (sscanf(v, "%u:%u", &d, &c) != 2) return 0;
        *dev = (uint8_t)d, *code = (uint8_t)c;
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------ Bluteffekte
 * Leser im Spiel (NOTES "GORE"): 1 selten 3 Spritzer, 2 oft 8, sonst keine. */
static const char* const k_gore[3] = { "Keine", "Original", "Mehr" };
static int g_gore = 1;

static int gore_valid(long v) { return v == 1 || v == 2 ? (int)v : 0; }

int tm_gore(void) { return gore_valid((int32_t)G32(GORE)); }
void tm_gore_set(int v) { G32(GORE) = (uint32_t)(g_gore = gore_valid(v)); }

/* Nach dem Einlesen von TECHMAGE.CFG: Es gilt die TechnoMage.ini. */
void tm_gore_after_cfg(void) { tm_gore_set(g_gore); }

/* ------------------------------------------------------------ Startvideos
 * SFLOGO und LOGO beim Programmstart (Lift-Patches 0x44FD61, 0x44FD6C). Der
 * Intro-Film gehoert zu "Neues Spiel" und bleibt wie die Zwischenfilme. */
static int g_startvideos = 1;

int tm_startvideos(void) { return g_startvideos; }
void tm_startvideos_set(int v) { g_startvideos = v != 0; }

void tm_startvideos_mark(int begin) {
    static uint32_t movies;
    if (begin) {
        movies = G32(MOVIES);
        if (!g_startvideos) {
            G32(MOVIES) = 0;
            fprintf(stderr, "[einstellungen] Startvideos uebersprungen\n");
        }
    } else {
        G32(MOVIES) = movies;
    }
}

/* ------------------------------------------------------------ Werte <-> Datei */
static void put_int(const char* sec, const char* key, long v, const char* path) {
    char b[32];
    snprintf(b, sizeof b, "%ld", v);
    WritePrivateProfileStringA(sec, key, b, path);
}

static int get_int(const char* sec, const char* key, long* v, const char* path) {
    char b[32];
    GetPrivateProfileStringA(sec, key, "", b, sizeof b, path);
    if (!b[0]) return 0;
    *v = strtol(b, NULL, 10);
    return 1;
}

/* Spielwerte aus dem Gastspeicher in die Datei (beim Beenden, beim Uebernehmen). */
static void save_game_values(const char* path) {
    put_int("Lautstaerke", "Sounds", (int32_t)G32(VOL_SFX), path);
    put_int("Lautstaerke", "Musik", (int32_t)G32(VOL_MUS), path);
    put_int("Lautstaerke", "Sprache", (int32_t)G32(VOL_SPC), path);
    float g;
    uint32_t gb = G32(GAMMA);
    memcpy(&g, &gb, 4);
    char b[64], c1[32], c2[32];
    snprintf(b, sizeof b, "%.2f", (double)g);
    WritePrivateProfileStringA("Anzeige", "Gamma", b, path);
    for (int i = 0; i < N_ACTIONS; i++) {
        uint32_t e = action_entry(k_actions[i].kfg);
        if (!e) continue;
        binding_text(G8(e + 0x2A), G8(e + 0x2B), c1, sizeof c1);
        binding_text(G8(e + 0x4C), G8(e + 0x4D), c2, sizeof c2);
        snprintf(b, sizeof b, "%s, %s", c1, c2);
        WritePrivateProfileStringA("Steuerung", k_actions[i].key, b, path);
    }
    put_int("Steuerung", "MausradDrehtKamera", (G32(KEY_FLAGS) >> 30) & 1, path);
    put_int("Steuerung", "ForceFeedback", G8(FORCE_FB) ? 1 : 0, path);
    WritePrivateProfileStringA("Spiel", "Blut", k_gore[tm_gore()], path);
    put_int("Spiel", "Startvideos", g_startvideos, path);
}

/* Spielwerte aus der Datei in den Gastspeicher; fehlende Eintraege lassen die
 * Vorgaben der EXE stehen. */
static void load_game_values(const char* path) {
    long v;
    if (get_int("Lautstaerke", "Sounds", &v, path)) G32(VOL_SFX) = (uint32_t)(v < 0 ? 0 : v > 127 ? 127 : v);
    if (get_int("Lautstaerke", "Musik", &v, path)) G32(VOL_MUS) = (uint32_t)(v < 0 ? 0 : v > 127 ? 127 : v);
    if (get_int("Lautstaerke", "Sprache", &v, path)) G32(VOL_SPC) = (uint32_t)(v < 0 ? 0 : v > 127 ? 127 : v);
    char b[96];
    GetPrivateProfileStringA("Anzeige", "Gamma", "", b, sizeof b, path);
    if (b[0] && !tm_plat_mobile()) {        /* Handy: der Regler stellt den Bildschirm */
        float g = (float)strtod(b, NULL);
        if (g > 0.0f) { uint32_t gb; memcpy(&gb, &g, 4); G32(GAMMA) = gb; }
    }
    for (int i = 0; i < N_ACTIONS; i++) {
        uint32_t e = action_entry(k_actions[i].kfg);
        GetPrivateProfileStringA("Steuerung", k_actions[i].key, "", b, sizeof b, path);
        if (!e || !b[0]) continue;
        uint8_t d1, c1, d2 = 0, c2 = 0;
        const char* comma = strchr(b, ',');
        if (!binding_parse(b, &d1, &c1) || (comma && !binding_parse(comma + 1, &d2, &c2))) {
            fprintf(stderr, "[einstellungen] [Steuerung] %s=%s nicht lesbar, Vorgabe bleibt\n", k_actions[i].key, b);
            continue;
        }
        G8(e + 0x2A) = d1, G8(e + 0x2B) = c1, G8(e + 0x4C) = d2, G8(e + 0x4D) = c2;
    }
    if (get_int("Steuerung", "MausradDrehtKamera", &v, path))
        G32(KEY_FLAGS) = (G32(KEY_FLAGS) & ~0x40000000u) | (v ? 0x40000000u : 0);
    if (get_int("Steuerung", "ForceFeedback", &v, path)) G32(FORCE_FB) = v ? 1 : 0;
    int gore = g_gore;
    GetPrivateProfileStringA("Spiel", "Blut", "", b, sizeof b, path);
    for (int i = 0; i < 3; i++)
        if (!_stricmp(b, k_gore[i]) || (b[0] == '0' + i && !b[1])) gore = i;
    tm_gore_set(gore);
    if (get_int("Spiel", "Startvideos", &v, path)) tm_startvideos_set(v != 0);
}

/* ------------------------------------------------------------ Lift-Patches */
uint32_t tm_ini_load(void) {
    load_game_values(g_path);
    /* fest, was TM_Setup frueher eintrug (Werte wie in der Datei des Nutzers) */
    G32(COLOR_BITS) = 32;
    memset(GP(void*, DD_GUID), 0, 16);
    memcpy(GP(void*, D3D_GUID), &IID_IDirect3DHALDevice, 16);
    G32(EAX_MODE) = 0;
    tm_lang_apply();                     /* [Spiel] Sprache; LANGUAGE in TECHMAGE.CFG kommt danach */
    fprintf(stderr, "[einstellungen] Spielwerte aus %s\n", g_path);
    return 0;
}

uint32_t tm_ini_save(void) {
    save_game_values(g_path);
    fprintf(stderr, "[einstellungen] Spielwerte nach %s geschrieben\n", g_path);
    return 0;
}

void tm_close_window(void) {
    fprintf(stderr, "[einstellungen] Fenster geschlossen\n");
    tm_ini_save();
    tm_plat_exit(0);
}

/* ------------------------------------------------------------ Uebernehmen */
/* Neue Datei mit allen Schluesseln: Spielwerte aus dem Gastspeicher (aus der
 * alten Datei uebernommen oder Vorgaben der EXE), unsere mit Vorgaben;
 * danach ersetzt import_recomp_ini die Werte an Ort und Stelle. */
static void write_template(FILE* f) {
    char c1[32], c2[32];
    float g;
    uint32_t gb = G32(GAMMA);
    memcpy(&g, &gb, 4);
    fputs("; TechnoMage - Einstellungen des Spiels und von tm_recomp.\n"
          "; Gelesen beim Start; [Lautstaerke], [Steuerung], Gamma, Blut und Startvideos schreibt das Spiel beim\n"
          "; Beenden, [Anzeige] und [Ton] auch das Einstellungsmenue.\n"
          "\n"
          "[Anzeige]\n"
          "; Fenster oder Vollbild (leer: Vollbild in Desktop-Aufloesung)\n"
          "Modus=Vollbild\n"
          "; Aufloesung, z. B. 640x480, 1280x960, 1920x1080 (leer: Desktop)\n"
          "Breite=\n"
          "Hoehe=\n"
          "; Grafik: Modern = Breitbild und alle Verbesserungen, Retro = wie das Original (640x480 in 4:3, grobe Bildpunkte, keine Verbesserungen)\n"
          "Grafik=Modern\n"
          "; Bildrate begrenzen, 0 = keine Begrenzung (ueber 240 laeuft das Spiel zu schnell)\n"
          "FPS=60\n"
          "; Kanten glaetten: 1 an, 0 aus (auf dem Handy kostet das Bilder je Sekunde, dort Vorgabe aus)\n", f);
    fprintf(f, "Kantenglaettung=%d\n", !tm_plat_mobile());
    fputs("; Bildrate und Rechenzeit je Bild oben in der Mitte anzeigen: 1 an, 0 aus\n"
          "FPSAnzeige=0\n"
          "; Nur Android: Akku und Temperaturen anzeigen: Aus, Pause (nur im Pausemenue) oder Immer\n"
          "AkkuAnzeige=Pause\n"
          "; Nur Android: Helligkeit des Bildschirms, solange das Spiel vorne ist: 1..10 = 10..100 %, 0 = wie das Handy (Gamma bleibt dort bei 1)\n"
          "Bildschirmhelligkeit=0\n"
          "; Vertikale Synchronisation: 1 an, 0 aus\n"
          "VSync=0\n"
          "; Sichtweite, Perspektive, RuhigeEcken, Kachelkanten und HUD gelten nur bei Grafik=Modern.\n"
          "; Sichtweite in Kacheln (Original 24, hoechstens 32, nur gerade Werte). Gegner wachen unabhaengig davon wie im Original auf. Leer: 32 bei Breitbild (breiter als 4:3), sonst Original\n"
          "Sichtweite=\n"
          "; Texturen perspektivisch korrekt (weniger \"Jiggeln\"): 1 an, 0 aus wie im Original\n"
          "Perspektive=1\n"
          "; Ruhige Eckpunkte: Ecken der Welt springen bei Bewegung nicht mehr von Bildpunkt zu Bildpunkt: 1 an, 0 aus wie im Original\n"
          "RuhigeEcken=1\n"
          "; Kachelkanten ohne Streifen der Nachbarkachel (Boden, Waende): 1 an, 0 aus wie im Original\n"
          "Kachelkanten=1\n"
          "; Texturfilter: 1 geglaettet wie im Original, 0 blockig (ohne Glaettung)\n"
          "Texturfilter=1\n"
          "; HUD (Traenke, Waffenfelder, Kompass, Radar) bei Breitbild: Rand = an den Bildraendern, Mitte = im 4:3-Bereich wie Menues\n"
          "HUD=Rand\n"
          "; Menues: Neu (Hauptmenue, Pause, Einstellungen, Speichern/Laden im neuen Aussehen) oder Original\n"
          "Menues=Neu\n"
          "; MenueHintergrund: Stadt (Kamerafahrt durch Dreamertown hinter dem Hauptmenue) oder Bild (Vorgabe auf dem Handy)\n", f);
    fprintf(f, "MenueHintergrund=%s\n", tm_plat_mobile() ? "Bild" : "Stadt");
    fputs("; MenueDolch: drehender Dolch vor dem gewaehlten Eintrag, Hell (aufgehellter Stahl) oder Original (dunkel wie im alten Hauptmenue)\n"
          "MenueDolch=Hell\n", f);
    fputs("; Helligkeit (Gamma) aus den Optionen des Spiels\n", f);
    fprintf(f, "Gamma=%.2f\n", (double)g);
    fprintf(f, "\n[Lautstaerke]\n"
               "; 0..127 (Regler im Menue 0..10 mal 12,7)\n"
               "Sounds=%d\nMusik=%d\nSprache=%d\n",
            (int)(int32_t)G32(VOL_SFX), (int)(int32_t)G32(VOL_MUS), (int)(int32_t)G32(VOL_SPC));
    fputs("\n[Ton]\n"
          "; HRTF (raeumlicher Klang fuer Kopfhoerer): auto, an, aus\n"
          "HRTF=auto\n"
          "; EAX (Hall der Gegend): an, aus\n"
          "EAX=an\n"
          "\n[Spiel]\n"
          "; Sprache von Texten und Sprachausgabe: Deutsch, Englisch, Franzoesisch, Italienisch oder Spanisch,\n"
          "; soweit die Dateien dazu im Spielordner liegen (etwa Txt\\Eng und Spc\\Eng). Wirkt beim Start, im Menue sofort.\n"
          "; Leer: Sprache von Windows (Linux: LANG), wenn vorhanden, sonst Englisch, sonst Deutsch\n"
          "Sprache=\n"
          "; Bluteffekte bei Treffern: Keine, Original oder Mehr (ersetzt GORE in TECHMAGE.CFG)\n", f);
    fprintf(f, "Blut=%s\n", k_gore[tm_gore()]);
    fputs("; Logo-Videos beim Programmstart: 1 an, 0 ueberspringen\n"
          "Startvideos=1\n", f);
    fputs("\n[Steuerung]\n"
          "; je Aktion: erste Belegung, zweite Belegung\n"
          "; Taste:<DIK-Name aus dinput.h, z. B. LCONTROL, SPACE, A, LEFT, NUMPAD4> | Maus:Links/Rechts/Mitte | Joy:<1..32> | Keine\n", f);
    for (int i = 0; i < N_ACTIONS; i++) {
        uint32_t e = action_entry(k_actions[i].kfg);
        if (!e) continue;
        binding_text(G8(e + 0x2A), G8(e + 0x2B), c1, sizeof c1);
        binding_text(G8(e + 0x4C), G8(e + 0x4D), c2, sizeof c2);
        fprintf(f, "%s=%s, %s\n", k_actions[i].key, c1, c2);
    }
    fprintf(f, "; 1 an, 0 aus\nMausradDrehtKamera=%u\nForceFeedback=%u\n", (G32(KEY_FLAGS) >> 30) & 1u,
            G8(FORCE_FB) ? 1u : 0u);
    fputs("\n[Gamepad]\n"
          "; Knopf=Aktion. Aktionen: Aktion, Springen, Zauberspruch, Tool, KameraLinks, KameraRechts,\n"
          "; Questlog, Karte, Rucksack, Menue, Keine. Linker Stick/Steuerkreuz laufen, rechter Stick dreht die Kamera.\n"
          "; PS5: A=Kreuz, B=Kreis, X=Quadrat, Y=Dreieck, LB/RB=L1/R1, LT/RT=L2/R2, Back=Create, Start=Options\n"
          "A=Springen\nB=Zauberspruch\nX=Aktion\nY=Tool\nLB=KameraLinks\nRB=KameraRechts\nLT=Karte\nRT=Questlog\n"
          "Back=Rucksack\nStart=Menue\nL3=Keine\nR3=Keine\nGuide=Keine\nTouchpad=Keine\n"
          "; Knoepfe in Dialogen und Menues, wenn der Controller benutzt wird: Auto, Xbox, PlayStation\n"
          "Knopfbilder=Auto\n"
          "; Kurze Vibration, wenn die Spielfigur getroffen wird (nicht im Original): 1 an, 0 aus\n"
          "TrefferVibration=1\n", f);
}

/* Erste 4 Byte der Datei; 1 = gelesen. "M.K." = binaere TechnoMage.ini. */
static int file_head(const char* path, char head[4]) {
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(head, 1, 4, f);
    fclose(f);
    return n == 4;
}

/* Binaere Spielwerte (neues Format, Felder wie FUN_004262f0) in den
 * Gastspeicher, damit save_game_values sie als Text schreibt. */
static int import_binary(FILE* f) {
    uint8_t d[378];
    if (fread(d, 1, sizeof d, f) != sizeof d || memcmp(d, "M.K.", 4)) return 0;
    G32(VOL_SFX) = *(uint32_t*)(d + 4);
    G32(VOL_MUS) = *(uint32_t*)(d + 8);
    G32(VOL_SPC) = *(uint32_t*)(d + 12);
    G32(GAMMA) = *(uint32_t*)(d + 16);
    const uint8_t* k = d + 4 + 4 * 4 + 16 + 16 + 4 + 0x104 + 4;      /* Steuerung, 0x3A Byte */
    for (uint32_t e = KEY_TABLE; G32(e); e += 0x50) {
        if (!G16(e + 8)) continue;
        G8(e + 0x2A) = k[0], G8(e + 0x2B) = k[1], G8(e + 0x4C) = k[2], G8(e + 0x4D) = k[3];
        k += 4;
    }
    G32(KEY_FLAGS) = (G32(KEY_FLAGS) & ~0x40000000u) | ((uint32_t)(k[0] & 1) << 30);
    G32(FORCE_FB) = (uint32_t)(int32_t)(int8_t)k[1];
    return 1;
}

/* tm_recomp.ini (schon im Speicher) Zeile fuer Zeile in die neue Datei;
 * [Spielstaende] entfaellt, [Ton] Hall wird EAX (an bleibt an, sonst aus). */
static int import_recomp_ini(char* text, const char* path) {
    char sec[64] = "";
    int n = 0;
    for (char* line = text; line && *line; ) {
        char* next = strchr(line, '\n');
        if (next) *next++ = 0;
        char* s = (char*)skip_ws(line);
        char* e = s + strlen(s);
        while (e > s && (e[-1] == '\r' || e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
        line = next;
        if (*s == ';' || !*s) continue;
        if (*s == '[') {
            char* c = strchr(s, ']');
            if (c) { *c = 0; snprintf(sec, sizeof sec, "%s", s + 1); }
            continue;
        }
        char* eq = strchr(s, '=');
        if (!eq || !sec[0] || !_stricmp(sec, "Spielstaende")) continue;
        *eq = 0;
        char* v = (char*)skip_ws(eq + 1);
        for (char* t = eq; t > s && (t[-1] == ' ' || t[-1] == '\t'); ) *--t = 0;
        if (!_stricmp(sec, "Ton") && !_stricmp(s, "Hall"))
            WritePrivateProfileStringA("Ton", "EAX", !_stricmp(v, "an") ? "an" : "aus", path);
        else
            WritePrivateProfileStringA(sec, s, v, path);
        n++;
    }
    return n;
}

/* Erst beide alten Dateien lesen (die binaere kann im Debug-Modus die
 * Zieldatei selbst sein), dann die neue schreiben. */
static void migrate(const char* game_dir) {
    char src[1024];
    static char old_ini[32768];
    int from_bin = 0, from_ini = 0, have_ini = 0;
    FILE* f;
    snprintf(src, sizeof src, "%s\\%s", game_dir, INI_NAME);
    if ((f = tm_plat_fopen(src, "rb"))) {
        from_bin = import_binary(f);
        fclose(f);
    }
    if (!from_bin && (f = fopen(g_path, "rb"))) {           /* binaere Datei schon am Zielort */
        from_bin = import_binary(f);
        fclose(f);
    }
    snprintf(src, sizeof src, "%s\\%s", game_dir, "tm_recomp.ini");
    if ((f = tm_plat_fopen(src, "rb"))) {
        size_t n = fread(old_ini, 1, sizeof old_ini - 1, f);
        old_ini[n] = 0;
        have_ini = 1;
        fclose(f);
    }
    if (!(f = fopen(g_path, "wb"))) {
        fprintf(stderr, "[einstellungen] %s nicht schreibbar\n", g_path);
        return;
    }
    write_template(f);
    fclose(f);
    if (have_ini) from_ini = import_recomp_ini(old_ini, g_path);
    fprintf(stderr, "[einstellungen] %s neu angelegt (%d Werte aus tm_recomp.ini, Spielwerte %s)\n", g_path, from_ini,
            from_bin ? "aus der binaeren TechnoMage.ini" : "Vorgaben");
}

/* ------------------------------------------------------------ Ergaenzen */
/* Neue Schluessel (z. B. Kachelkanten, Texturfilter) stehen nur in der
 * Vorlage; eine vorhandene Datei bekam sie bisher nie. Hier wird die Vorlage
 * in eine Hilfsdatei geschrieben und jeder fehlende Schluessel samt den
 * Kommentarzeilen davor am Ende seines Abschnitts eingefuegt (fehlt der
 * Abschnitt, am Dateiende). Vorhandene Werte und Zeilen bleiben unberuehrt. */
static char* read_all(const char* path, size_t* len) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* b = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    if (b) { b[n] = 0; *len = (size_t)n; }
    return b;
}

/* Zeile [s, e) ohne Leerraum am Rand */
static void trim(const char** s, const char** e) {
    while (*s < *e && (**s == ' ' || **s == '\t')) (*s)++;
    while (*e > *s && ((*e)[-1] == ' ' || (*e)[-1] == '\t' || (*e)[-1] == '\r')) (*e)--;
}

/* Abschnitt sec in text: Ende der letzten nicht leeren Zeile (Einfuegeort)
 * und ob key darin steht. Rueckgabe: 0 = Abschnitt fehlt. */
static int find_key(const char* text, const char* sec, const char* key, size_t* insert_at, int* has_key) {
    int in = 0, found = 0;
    *has_key = 0;
    for (const char* l = text; *l; ) {
        const char* nl = strchr(l, '\n');
        const char* end = nl ? nl : l + strlen(l);
        const char* s = l, *e = end;
        trim(&s, &e);
        if (s < e && *s == '[') {
            const char* c = memchr(s, ']', (size_t)(e - s));
            in = c && (size_t)(c - s - 1) == strlen(sec) && !_strnicmp(s + 1, sec, strlen(sec));
            if (in) { found = 1; *insert_at = (size_t)(end - text) + (nl ? 1 : 0); }
        } else if (in && s < e) {
            *insert_at = (size_t)(end - text) + (nl ? 1 : 0);
            const char* eq = memchr(s, '=', (size_t)(e - s));
            if (*s != ';' && eq) {
                const char* ke = eq;
                while (ke > s && (ke[-1] == ' ' || ke[-1] == '\t')) ke--;
                if ((size_t)(ke - s) == strlen(key) && !_strnicmp(s, key, strlen(key))) *has_key = 1;
            }
        }
        if (!nl) break;
        l = nl + 1;
    }
    return found;
}

static void complete_file(void) {
    char tpl_path[1100];
    snprintf(tpl_path, sizeof tpl_path, "%s.vorlage", g_path);
    FILE* f = fopen(tpl_path, "wb");
    if (!f) return;
    write_template(f);
    fclose(f);
    size_t tlen = 0, len = 0;
    char* tpl = read_all(tpl_path, &tlen);
    remove(tpl_path);
    char* text = read_all(g_path, &len);
    if (!tpl || !text) { free(tpl); free(text); return; }
    const char* eol = strstr(text, "\r\n") ? "\r\n" : "\n";
    char sec[64] = "", added[512] = "";
    const char* block = NULL;               /* Kommentarzeilen vor dem Schluessel */
    int changed = 0;
    for (const char* l = tpl; *l; ) {
        const char* nl = strchr(l, '\n');
        const char* end = nl ? nl : l + strlen(l);
        const char* s = l, *e = end;
        trim(&s, &e);
        if (s < e && *s == '[') {
            const char* c = memchr(s, ']', (size_t)(e - s));
            snprintf(sec, sizeof sec, "%.*s", c ? (int)(c - s - 1) : 0, s + 1);
            block = NULL;
        } else if (s < e && *s == ';') {
            if (!block) block = l;
        } else if (s < e && sec[0] && memchr(s, '=', (size_t)(e - s))) {
            const char* eq = memchr(s, '=', (size_t)(e - s));
            char key[64];
            snprintf(key, sizeof key, "%.*s", (int)(eq - s), s);
            size_t at = 0;
            int has = 0, found = find_key(text, sec, key, &at, &has);
            if (!has) {
                /* einzufuegen: Kommentare + Zeile, Zeilenende wie in der Datei */
                const char* from = block ? block : l;
                char ins[1024];
                size_t k = 0;
                if (!found) k += (size_t)snprintf(ins + k, sizeof ins - k, "%s[%s]%s", eol, sec, eol);
                for (const char* p = from; p < end && k + 3 < sizeof ins; p++) {
                    if (*p == '\r') continue;
                    if (*p == '\n') { memcpy(ins + k, eol, strlen(eol)); k += strlen(eol); }
                    else ins[k++] = *p;
                }
                k += (size_t)snprintf(ins + k, sizeof ins - k, "%s", eol);
                if (!found) at = len;
                if (at && text[at - 1] != '\n' && k + strlen(eol) < sizeof ins) {   /* letzte Zeile abschliessen */
                    memmove(ins + strlen(eol), ins, k);
                    memcpy(ins, eol, strlen(eol));
                    k += strlen(eol);
                }
                char* nt = malloc(len + k + 1);
                if (nt) {
                    memcpy(nt, text, at);
                    memcpy(nt + at, ins, k);
                    memcpy(nt + at + k, text + at, len - at + 1);
                    free(text);
                    text = nt;
                    len += k;
                    changed = 1;
                    size_t al = strlen(added);
                    snprintf(added + al, sizeof added - al, "%s%s/%s", al ? ", " : "", sec, key);
                }
            }
            block = NULL;
        } else {
            block = NULL;
        }
        if (!nl) break;
        l = nl + 1;
    }
    if (changed && (f = fopen(g_path, "wb"))) {
        fwrite(text, 1, len, f);
        fclose(f);
        fprintf(stderr, "[einstellungen] ergaenzt: %s\n", added);
    }
    free(tpl);
    free(text);
}

/* Wert zu key aus der TECHMAGE.CFG des Spielordners (Trennzeichen wie im
 * Spiel: Leerzeichen, Tabulator, ; und =); der letzte Eintrag gilt, Zeilen mit
 * ; am Anfang nicht. */
static int cfg_value(const char* game_dir, const char* key, char* out, size_t n) {
    char p[1024], line[256];
    snprintf(p, sizeof p, "%s\\TECHMAGE.CFG", game_dir);
    FILE* f = tm_plat_fopen(p, "rb");
    int found = 0;
    while (f && fgets(line, sizeof line, f)) {
        if (*skip_ws(line) == ';') continue;
        for (const char* k = strtok(line, " \t\r\n;="); k; k = strtok(NULL, " \t\r\n;=")) {
            if (_stricmp(k, key)) continue;
            const char* v = strtok(NULL, " \t\r\n;=");
            if (v) { snprintf(out, n, "%s", v); found = 1; }
        }
    }
    if (f) fclose(f);
    return found;
}

void tm_settings_init(const char* game_dir) {
    char cfg[64];
    /* EINSTELLUNGEN=SPIELORDNER (Debug): Einstellungen im Spielordner */
    int forced = cfg_value(game_dir, "EINSTELLUNGEN", cfg, sizeof cfg) && !_stricmp(cfg, "SPIELORDNER");
    /* GORE= gilt nur noch, solange "Blut" in der TechnoMage.ini fehlt: Die
     * Vorlage uebernimmt den Wert. */
    if (cfg_value(game_dir, "GORE", cfg, sizeof cfg)) tm_gore_set(atoi(cfg));
    if (forced) tm_plat_game_file(game_dir, INI_NAME, g_path, sizeof g_path);
    else snprintf(g_path, sizeof g_path, "%s%c%s", tm_plat_data_dir(), tm_plat_sep(), INI_NAME);
    char head[4];
    int h = file_head(g_path, head);
    if (h != 1 || !memcmp(head, "M.K.", 4)) migrate(game_dir);
    else {
        /* Dateien von vor "Grafik": VSync stand dort als Vorgabe auf 1, die neue
         * Vorgabe ist 0 (Wunsch des Nutzers). Einmal umstellen. */
        char v[16];
        GetPrivateProfileStringA("Anzeige", "Grafik", "", v, sizeof v, g_path);
        complete_file();
        if (!v[0] && GetPrivateProfileIntA("Anzeige", "VSync", 0, g_path)) {
            WritePrivateProfileStringA("Anzeige", "VSync", "0", g_path);
            fprintf(stderr, "[einstellungen] VSync aus (neue Vorgabe)\n");
        }
    }
    fprintf(stderr, "[einstellungen] %s%s\n", g_path, forced ? " (EINSTELLUNGEN=SPIELORDNER)" : "");
}
