#ifndef TM_SETTINGS_H
#define TM_SETTINGS_H
/*
 * Einstellungen in einer Text-Datei TechnoMage.ini (NOTES "TechnoMage.ini in
 * Textform"): unsere Abschnitte [Anzeige], [Ton], [Gamepad] und die Werte des
 * Spiels ([Lautstaerke], [Steuerung], [Anzeige] Gamma). Ort: Datenordner des
 * Systems (tm_plat_data_dir), mit EINSTELLUNGEN=SPIELORDNER in TECHMAGE.CFG
 * der Spielordner.
 */
#include <stdint.h>

/* Ort bestimmen, beim ersten Start alte Dateien uebernehmen (binaere
 * TechnoMage.ini, tm_recomp.ini aus dem Spielordner). Nach dem Mappen des
 * Images und vor allen anderen *_init aufrufen. */
void tm_settings_init(const char* game_dir);

/* Pfad der TechnoMage.ini fuer Get/WritePrivateProfile*. */
const char* tm_settings_path(void);

/* Lift-Patches: statt fopen("TechnoMage.ini") in FUN_004262f0 (0x426337)
 * bzw. FUN_00427c20 (0x427C84). Rueckgabe 0: das Spiel liest/schreibt dann
 * nichts selbst. */
uint32_t tm_ini_load(void);
uint32_t tm_ini_save(void);

/* Bluteffekte (GORE des Spiels, [Spiel] Blut): 0 keine, 1 wie im Original, 2 mehr.
 * Wirkt sofort; tm_gore_after_cfg stellt den Wert nach dem Lesen der
 * TECHMAGE.CFG wieder her. */
int tm_gore(void);
void tm_gore_set(int v);
void tm_gore_after_cfg(void);

/* Logo-Videos beim Programmstart ([Spiel] Startvideos): 1 an, 0 ueberspringen.
 * tm_startvideos_mark klammert ihre beiden Aufrufe ein (Lift-Patches). */
int tm_startvideos(void);
void tm_startvideos_set(int v);
void tm_startvideos_mark(int begin);

/* Lift-Patch 0x52F050 (WM_CLOSE an das Spielfenster) und Linux beim Schliessen
 * des SDL-Fensters: Spielwerte schreiben und das Programm beenden. */
void tm_close_window(void);

#endif
