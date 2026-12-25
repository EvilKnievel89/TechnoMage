#ifndef TM_LANG_H
#define TM_LANG_H
/*
 * Sprache von Texten und Sprachausgabe (Wunsch des Nutzers, 04.11.2026; NOTES
 * "Sprache umstellen?").
 *
 * Das Spiel kennt LANGUAGE in TECHMAGE.CFG (0x59DE18: 0 GER, 1 ENG, ...) und
 * liest damit TXT\<Sprache>\*.DLG. Die Sprachausgabe SPC\<Level>.PCK hat keinen
 * Sprachordner; hier wird sie auf SPC\<Sprache>\<Level>.PCK umgeleitet, wenn es
 * die Datei dort gibt (Deutsch bleibt in SPC\). Franzoesisch, Italienisch und Spanisch brauchen ausserdem
 * Bilddateien mit Akzenten in der Schrift (lang.c). Einstellung: [Spiel] Sprache
 * in der TechnoMage.ini (Deutsch | Englisch | Franzoesisch |
 * Italienisch | Spanisch; leer: nach der Systemsprache). Im Menue wirkt sie
 * sofort (tm_lang_switch).
 */
#include <stdint.h>

enum { TM_LANG_GER = 0, TM_LANG_ENG = 1, TM_LANG_FRA = 2, TM_LANG_ITA = 3, TM_LANG_SPA = 4 };     /* Indizes des Spiels */

/* Spielordner merken, Einstellung lesen und pruefen (andere Sprachen
 * nur mit ihren Dateien). Nach tm_settings_init aufrufen. */
void tm_lang_init(const char* game_dir);

/* Eingestellte Sprache in den Gastspeicher (Lift-Patch tm_ini_load, vor dem
 * Lesen von TECHMAGE.CFG: LANGUAGE dort gilt weiter vorrangig). */
void tm_lang_apply(void);

/* Im laufenden Spiel umschalten: Texte, Tastenbilder, Sprachausgabe ab dem
 * naechsten Satz. 0 = nicht moeglich, dann bleibt alles, wie es ist. */
int tm_lang_switch(int lang);

/* Laufende Sprache des Spiels (0x59DE18). */
int tm_lang_current(void);

/* Eingestellte Sprache (TechnoMage.ini) bzw. ob eine Sprache vorhanden ist. */
int tm_lang_setting(void);
int tm_lang_available(int lang);

/* Vorhandene Sprachen der Reihe nach (Auswahl im Menue). */
int tm_lang_count(void);
int tm_lang_at(int pos);
int tm_lang_pos(int lang);

/* Name in der TechnoMage.ini, Name in der eigenen Sprache, INI-Wert -> Sprache (-1: unbekannt). */
const char* tm_lang_ini(int lang);
const char* tm_lang_name(int lang);
int tm_lang_parse(const char* v);

/* Shim CreateFileA: Pfad im ersten Argument auf dem Gaststapel ggf. auf den
 * Sprachordner umbiegen (Zeiger auf einen Puffer im Gastspeicher). */
void tm_lang_arg0(void);

/* Text je nach laufender Sprache (eigene Menuetexte). */
const char* tm_lang_text(const char* de, const char* en);

#endif
