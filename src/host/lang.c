/*
 * Sprache von Texten und Sprachausgabe (lang.h, NOTES "Sprache umstellen?").
 *
 * Belegt (Analyse 04.11.2026): FUN_0040f4a0 liest LANGUAGE aus TECHMAGE.CFG nach
 * 0x59DE18; die Tabelle 0x56217C (GER, ENG, FRA, ITA, SPA, NL) liefert den
 * Ordner fuer TXT\%s\GLOBALS.DLG (0x44C6C0) und TXT\%s\%s.DLG (0x44C9AE). Die
 * Sprachausgabe oeffnet FUN_0051b970 als SPC\%s.PCK (0x58055C) ohne Sprache.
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
static int g_have_eng;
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
    g_have_eng = game_file_exists("Txt\\Eng\\globals.dlg");
    char v[32];
    GetPrivateProfileStringA("Spiel", "Sprache", "", v, sizeof v, tm_settings_path());
    int want = (!_stricmp(v, "Englisch") || !_stricmp(v, "English") || !_stricmp(v, "Eng")) ? TM_LANG_ENG
                                                                                            : TM_LANG_GER;
    g_setting = want == TM_LANG_ENG && g_have_eng ? TM_LANG_ENG : TM_LANG_GER;
    if (want == TM_LANG_ENG && !g_have_eng)
        fprintf(stderr, "[sprache] Englisch eingestellt, aber Txt\\Eng\\globals.dlg fehlt: Deutsch\n");
    fprintf(stderr, "[sprache] %s (Englisch %svorhanden, Sprachausgabe %s)\n",
            g_setting == TM_LANG_ENG ? "Englisch" : "Deutsch", g_have_eng ? "" : "nicht ",
            g_setting == TM_LANG_ENG ? (game_file_exists("Spc\\Eng\\canyon.PCK") ? "Spc\\Eng" : "Spc (deutsch)")
                                     : "Spc");
    g_buf = hc_alloc(512);
}

void tm_lang_apply(void) { G32(LANG_VAR) = (uint32_t)g_setting; }

int tm_lang_current(void) { return (int)G32(LANG_VAR); }
int tm_lang_setting(void) { return g_setting; }
int tm_lang_available(int lang) { return lang == TM_LANG_GER || (lang == TM_LANG_ENG && g_have_eng); }

const char* tm_lang_text(const char* de, const char* en) {
    return tm_lang_current() == TM_LANG_ENG ? en : de;
}

/* "SPC\<Datei>" (ohne weiteren Unterordner) -> "SPC\<Sprache>\<Datei>", wenn
 * die Datei dort liegt. Deutsch (0) bleibt, wie es ist. */
void tm_lang_arg0(void) {
    uint32_t lang = G32(LANG_VAR);
    const char* p = GP(const char*, G32(g_esp + 4));
    if (getenv("TM_LANG_LOG")) fprintf(stderr, "[sprache] CreateFileA %s (Sprache %u)\n", p ? p : "-", lang);
    if (!lang || lang > 5 || !g_buf) return;
    if (!p || _strnicmp(p, "SPC", 3) || (p[3] != '\\' && p[3] != '/')) return;
    const char* name = p + 4;
    if (strchr(name, '\\') || strchr(name, '/')) return;
    const char* dir = GP(const char*, G32(LANG_DIRS + 4 * lang));
    if (!dir) return;
    char rel[512];
    snprintf(rel, sizeof rel, "SPC\\%s\\%s", dir, name);
    if (!game_file_exists(rel)) return;
    snprintf(g_buf, 512, "%s", rel);
    G32(g_esp + 4) = GVA(g_buf);
    static int logged;
    if (logged++ < 8) fprintf(stderr, "[sprache] %s -> %s\n", p, g_buf);
}
