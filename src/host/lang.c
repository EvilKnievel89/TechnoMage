/*
 * Sprache von Texten und Sprachausgabe (lang.h, NOTES "Sprache umstellen?").
 *
 * Belegt (Analyse 04.11.2026): FUN_0040f4a0 liest LANGUAGE aus TECHMAGE.CFG nach
 * 0x59DE18; die Tabelle 0x56217C (GER, ENG, FRA, ITA, SPA, NL) liefert den
 * Ordner fuer TXT\%s\GLOBALS.DLG (0x44C6C0) und TXT\%s\%s.DLG (0x44C9AE). Die
 * Sprachausgabe oeffnet FUN_0051b970 als SPC\%s.PCK (0x58055C) ohne Sprache.
 *
 * Belegt (25.12.2026): Der Dialog-, Questlog- und Startmenueschrift in den TPL
 * der SCREENFUN-CD fehlen alle Buchstaben mit Akzent; die TPL der
 * internationalen CDs haben sie. Fuer Italienisch liegen diese in Gfx\Hi\Int
 * (fuer alle weiteren Sprachen gleich), LSM.TPL in Gfx\Hi\Ita.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "lang.h"
#include "guest.h"
#include "port.h"
#include "hcom.h"
#include "plat.h"
#include "settings.h"

#define LANG_VAR    0x0059DE18u   /* Sprache des Spiels (Index) */
#define LANG_DIRS   0x0056217Cu   /* char*[6]: GER, ENG, FRA, ITA, SPA, NL */

static char g_game[1024];
static int g_setting;               /* aus der TechnoMage.ini, geprueft */

/* Auswahl im Menue. Eine weitere Sprache braucht hier eine Zeile, eigene
 * Menuetexte (sonst englisch) und ihre Dateien (konverter/katalog/sprachen.json). */
static const struct {
    int id;                         /* Index in LANG_DIRS */
    const char* ini;                /* Wert in der TechnoMage.ini */
    const char* name;               /* in der eigenen Sprache */
    const char* need[2];            /* ohne diese Dateien nicht waehlbar */
} k_lang[] = {
    { TM_LANG_GER, "Deutsch", "Deutsch", { NULL, NULL } },
    { TM_LANG_ENG, "Englisch", "English", { "Txt\\Eng\\globals.dlg", NULL } },
    { TM_LANG_ITA, "Italienisch", "Italiano", { "Txt\\Ita\\globals.dlg", "Gfx\\Hi\\Int\\TM_SM.TPL" } },
};
#define N_LANG ((int)(sizeof k_lang / sizeof k_lang[0]))
static int g_list[N_LANG], g_list_n;    /* vorhandene Sprachen, Index in k_lang */
static char* g_buf;                 /* 512 Byte im Gastspeicher */

static int game_file_exists(const char* rel) {
    char p[1100];
    snprintf(p, sizeof p, "%s\\%s", g_game, rel);
    FILE* f = tm_plat_fopen(p, "rb");
    if (f) fclose(f);
    return f != NULL;
}

void tm_lang_init(const char* game_dir) {
    snprintf(g_game, sizeof g_game, "%s", game_dir);
    g_list_n = 0;
    for (int i = 0; i < N_LANG; i++) {
        int ok = 1;
        for (int k = 0; k < 2; k++)
            if (k_lang[i].need[k] && !game_file_exists(k_lang[i].need[k])) ok = 0;
        if (ok) g_list[g_list_n++] = i;
    }
    char v[32];
    GetPrivateProfileStringA("Spiel", "Sprache", "", v, sizeof v, tm_settings_path());
    int want = tm_lang_parse(v);
    g_setting = tm_lang_available(want) ? want : TM_LANG_GER;
    if (want > 0 && want != g_setting)
        fprintf(stderr, "[sprache] %s eingestellt, aber die Dateien dazu fehlen: Deutsch\n", v);
    fprintf(stderr, "[sprache] %s, vorhanden:", tm_lang_ini(g_setting));
    for (int i = 0; i < g_list_n; i++) fprintf(stderr, " %s", k_lang[g_list[i]].ini);
    fprintf(stderr, "\n");
    g_buf = hc_alloc(512);
}

void tm_lang_apply(void) { G32(LANG_VAR) = (uint32_t)g_setting; }

int tm_lang_current(void) { return (int)G32(LANG_VAR); }
int tm_lang_setting(void) { return g_setting; }

int tm_lang_available(int lang) {
    for (int i = 0; i < g_list_n; i++)
        if (k_lang[g_list[i]].id == lang) return 1;
    return 0;
}

int tm_lang_count(void) { return g_list_n; }
int tm_lang_at(int pos) { return pos >= 0 && pos < g_list_n ? k_lang[g_list[pos]].id : TM_LANG_GER; }

int tm_lang_pos(int lang) {
    for (int i = 0; i < g_list_n; i++)
        if (k_lang[g_list[i]].id == lang) return i;
    return 0;
}

static int find_lang(int lang) {
    for (int i = 0; i < N_LANG; i++)
        if (k_lang[i].id == lang) return i;
    return 0;
}

const char* tm_lang_ini(int lang) { return k_lang[find_lang(lang)].ini; }
const char* tm_lang_name(int lang) { return k_lang[find_lang(lang)].name; }

int tm_lang_parse(const char* v) {
    for (int i = 0; i < N_LANG; i++)
        if (!_stricmp(v, k_lang[i].ini) || !_stricmp(v, k_lang[i].name)) return k_lang[i].id;
    return !_stricmp(v, "Eng") ? TM_LANG_ENG : !_stricmp(v, "Ita") || !_stricmp(v, "Italian") ? TM_LANG_ITA : -1;
}

/* Eigene Texte auf Italienisch, gesucht ueber den deutschen Text (Windows-1252).
 * Begriffe wie im italienischen Spiel (Txt\Ita\globals.dlg, KFG_*, OPT_*).
 * Was hier fehlt, erscheint englisch. */
static const struct { const char* de; const char* it; } k_ita[] = {
    { "Einstellungen", "Impostazioni" },
    { "Anzeige", "Schermo" },
    { "Ton", "Audio" },
    { "Steuerung", "Comandi" },
    { "Spiel", "Gioco" },
    { "Modus", "Modalit\xE0" },
    { "Aufl\xF6sung", "Risoluzione" },
    { "Vollbildfenster", "Finestra a tutto schermo" },
    { "Fenster", "Finestra" },
    { "Grafik", "Grafica" },
    { "Modern", "Moderna" },
    { "Unbegrenzt", "Illimitati" },
    { "Helligkeit", "Luminosit\xE0" },
    { "Ausgabe", "Uscita" },
    { "Kopfh\xF6rer", "Cuffie" },
    { "Lautsprecher", "Altoparlanti" },
    { "Ger\xE4usche", "Effetti" },
    { "Musik", "Musica" },
    { "Sprachausgabe", "Parlato" },
    { "Sprache", "Lingua" },
    { "Kamera per Mausrad", "Rotella: ruota visuale" },
    { "Vibration", "Vibrazione" },
    { "Aus", "No" },
    { "An", "S\xEC" },
    { "Wirkt sofort", "Effetto immediato" },
    { "Wirkt nach Neustart", "Attivo dopo il riavvio" },
    { "Sprache wirkt nach einem Neustart", "La lingua cambia dopo il riavvio" },
    { "Retro: 640 x 480 in 4:3, ohne Verbesserungen", "Retro: 640 x 480 in 4:3, senza miglioramenti" },
    { "Modern: Breitbild und alle Verbesserungen", "Moderna: schermo largo e tutti i miglioramenti" },
    { "Speichern", "Salva" },
    { "Noch nicht gespeichert", "Non ancora salvato" },
    { "Gespeichert", "Salvato" },
    { "Zur\xFC" "ck", "Indietro" },
    { "Aktion", "Azione" },
    { "Springen", "Salta" },
    { "Zauberspruch", "Formula magica" },
    { "Werkzeug", "Strumento" },
    { "Kamera links", "Visuale a sinistra" },
    { "Kamera rechts", "Visuale a destra" },
    { "Rucksack", "Zaino" },
    { "Karte", "Mappa" },
    { "Questlog", "Elenco incarichi" },
    { "Laufen mit Maus", "Correre col mouse" },
    { "Men\xFC", "Menu" },
    { "Vorgaben wiederherstellen", "Ripristina predefiniti" },
    { "Controller: Vorgaben wiederherstellen", "Controller: ripristina predefiniti" },
    { "Neue Taste dr\xFC" "cken, Esc bricht ab", "Premi il nuovo tasto, Esc annulla" },
    { "Eingabe dr\xFC" "cken, dann die neue Taste", "Premi Invio, poi il nuovo tasto" },
    { "Neuen Knopf dr\xFC" "cken, Steuerkreuz bricht ab", "Premi il nuovo pulsante, la croce direzionale annulla" },
    { "Platz ausw\xE4hlen, dann den neuen Knopf dr\xFC" "cken", "Scegli una casella, poi premi il nuovo pulsante" },
    { "Diesen Knopf brauchen die Men\xFCs", "Questo pulsante serve per i menu" },
    { "Knopf %d", "Pulsante %d" },
    { "Knopf ...", "Pulsante ..." },
    { "Taste ...", "Tasto ..." },
    { "Maus links", "Mouse sinistro" },
    { "Maus rechts", "Mouse destro" },
    { "Maus Mitte", "Mouse centrale" },
    { "Strg links", "Ctrl sinistro" },
    { "Strg rechts", "Ctrl destro" },
    { "Umschalt links", "Maiusc sinistro" },
    { "Umschalt rechts", "Maiusc destro" },
    { "Alt links", "Alt sinistro" },
    { "Alt Gr", "Alt Gr" },
    { "Leertaste", "Spazio" },
    { "R\xFC" "cktaste", "Backspace" },
    { "Feststelltaste", "Bloc Maiusc" },
    { "Einfg", "Ins" },
    { "Entf", "Canc" },
    { "Pos 1", "Home" },
    { "Ende", "Fine" },
    { "Bild auf", "Pag su" },
    { "Bild ab", "Pag gi\xF9" },
    { "Pfeil links", "Freccia sinistra" },
    { "Pfeil rechts", "Freccia destra" },
    { "Pfeil auf", "Freccia su" },
    { "Pfeil ab", "Freccia gi\xF9" },
    { "Num Eingabe", "Num Invio" },
    { "Num", "Bloc Num" },
    { "Pause", "Pausa" },
    { "Rollen", "Bloc Scorr" },
    { "Weiterspielen", "Continua" },
    { "Speichern und Laden", "Salva e carica" },
    { "Zum Hauptmen\xFC", "Menu principale" },
    { "Neues Spiel", "Nuova partita" },
    { "Spiel laden", "Carica partita" },
    { "Spiel beenden", "Esci dal gioco" },
    { "Schnellspeichern", "Salvataggio rapido" },
    { "Frei", "Vuoto" },
    { "Zeit", "Tempo" },
    { "Leben", "Salute" },
    { "Mana", "Mana" },
    { "Kein Spielstand", "Nessun salvataggio" },
    { "Laden? Ungespeichertes geht verloren.", "Caricare? I progressi non salvati andranno persi." },
    { "Spielstand \xFC" "berschreiben?", "Sovrascrivere il salvataggio?" },
    { "Spielstand l\xF6schen?", "Eliminare il salvataggio?" },
    { "Laden fehlgeschlagen", "Caricamento non riuscito" },
    { "Speichern fehlgeschlagen", "Salvataggio non riuscito" },
    { "L\xF6schen fehlgeschlagen", "Eliminazione non riuscita" },
    { "Ja", "S\xEC" },
    { "Nein", "No" },
    { "Laden", "Carica" },
    { "L\xF6schen", "Elimina" },
    { "Eingabe", "Invio" },
    { "Ausw\xE4hlen", "Seleziona" },
    { "Tab", "Tab" },
    { "N\xE4" "chste Seite", "Pagina successiva" },
};

const char* tm_lang_text(const char* de, const char* en) {
    int lang = tm_lang_current();
    if (lang == TM_LANG_GER) return de;
    if (lang == TM_LANG_ITA)
        for (size_t i = 0; i < sizeof k_ita / sizeof k_ita[0]; i++)
            if (!strcmp(k_ita[i].de, de)) return k_ita[i].it;
    return en;
}

/* "SPC\<Datei>" (ohne weiteren Unterordner) -> "SPC\<Sprache>\<Datei>", wenn
 * die Datei dort liegt. Deutsch (0) bleibt, wie es ist. Ausser Deutsch und
 * Englisch ebenso "GFX\HI\<Datei>" -> "GFX\HI\<Sprache>\" oder "GFX\HI\INT\"
 * (Schriften mit Akzenten). */
void tm_lang_arg0(void) {
    uint32_t lang = G32(LANG_VAR);
    const char* p = GP(const char*, G32(g_esp + 4));
    if (getenv("TM_LANG_LOG")) fprintf(stderr, "[sprache] CreateFileA %s (Sprache %u)\n", p ? p : "-", lang);
    if (!lang || lang > 5 || !g_buf) return;
    if (!p) return;
    int gfx = lang > TM_LANG_ENG && !_strnicmp(p, "GFX", 3) && (p[3] == '\\' || p[3] == '/') &&
              !_strnicmp(p + 4, "HI", 2) && (p[6] == '\\' || p[6] == '/');
    if (!gfx && (_strnicmp(p, "SPC", 3) || (p[3] != '\\' && p[3] != '/'))) return;
    const char* name = p + (gfx ? 7 : 4);
    if (strchr(name, '\\') || strchr(name, '/')) return;
    const char* dir = GP(const char*, G32(LANG_DIRS + 4 * lang));
    if (!dir) return;
    char rel[512];
    snprintf(rel, sizeof rel, "%s\\%s\\%s", gfx ? "GFX\\HI" : "SPC", dir, name);
    if (!game_file_exists(rel)) {
        if (!gfx) return;
        snprintf(rel, sizeof rel, "GFX\\HI\\INT\\%s", name);
        if (!game_file_exists(rel)) return;
    }
    snprintf(g_buf, 512, "%s", rel);
    G32(g_esp + 4) = GVA(g_buf);
    static int logged;
    if (logged++ < 8) fprintf(stderr, "[sprache] %s -> %s\n", p, g_buf);
}
