#ifndef TM_LANG_H
#define TM_LANG_H
/*
 * Sprache von Texten und Sprachausgabe (Wunsch des Nutzers, 04.11.2026; NOTES
 * "Sprache umstellen?").
 *
 * Das Spiel kennt LANGUAGE in TECHMAGE.CFG (0x59DE18: 0 GER, 1 ENG, ...) und
 * liest damit TXT\<Sprache>\*.DLG. Die Sprachausgabe SPC\<Level>.PCK hat keinen
 * Sprachordner; hier wird sie auf SPC\<Sprache>\<Level>.PCK umgeleitet, wenn es
 * die Datei dort gibt (Deutsch bleibt in SPC\). Einstellung: [Spiel] Sprache
 * in der TechnoMage.ini (Deutsch | Englisch), wirkt nach einem Neustart.
 */
#include <stdint.h>

enum { TM_LANG_GER = 0, TM_LANG_ENG = 1 };

/* Spielordner merken, Einstellung lesen und pruefen (Englisch nur mit
 * Txt\Eng\globals.dlg). Nach tm_settings_init aufrufen. */
void tm_lang_init(const char* game_dir);

/* Eingestellte Sprache in den Gastspeicher (Lift-Patch tm_ini_load, vor dem
 * Lesen von TECHMAGE.CFG: LANGUAGE dort gilt weiter vorrangig). */
void tm_lang_apply(void);

/* Laufende Sprache des Spiels (0x59DE18). */
int tm_lang_current(void);

/* Eingestellte Sprache (TechnoMage.ini) bzw. ob eine Sprache vorhanden ist. */
int tm_lang_setting(void);
int tm_lang_available(int lang);

/* Shim CreateFileA: Pfad im ersten Argument auf dem Gaststapel ggf. auf den
 * Sprachordner umbiegen (Zeiger auf einen Puffer im Gastspeicher). */
void tm_lang_arg0(void);

/* Text je nach laufender Sprache (eigene Menuetexte). */
const char* tm_lang_text(const char* de, const char* en);

#endif
