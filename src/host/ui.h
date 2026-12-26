#ifndef TM_UI_H
#define TM_UI_H
/*
 * Neue Menues (Entwurf vom 24.12.2026, NOTES "Neue Menues"): Hauptmenue,
 * Pausemenue, Einstellungen, Tastenbelegung, Speichern/Laden. Bedienung,
 * Texte und Zeichnen liegen im Host, die Wirkung haben die Funktionen des
 * Spiels.
 */
#include <stdint.h>

/* Bilder und Schrift aus <Spielordner>\menue\ suchen. Fehlt etwas davon, oder
 * steht [Anzeige] Menues=Original in der INI, bleiben die alten Menues. */
void tm_ui_init(const char* game_dir);
int  tm_ui_enabled(void);

/* Lift-Patches in der Hauptschleife FUN_0044fc50; 1 = erledigt, die Funktion
 * des Spiels entfaellt: */
int tm_ui_frame(void);    /* 0x45015D statt FUN_00453d90 (Menuesystem) */
int tm_ui_title(void);    /* 0x4502D7 statt FUN_00525090 (Titelbild) */
int tm_ui_saveload(void); /* 0x4502C9, 0x4504D6 statt FUN_0044d520 */
int tm_ui_active(void);   /* 0x41C79A: neues Menue offen, kein "Pause" im Bild */

/* Zeichnen (dx7.c): Die Menues haengen als Marke in der Zeichenliste des
 * Spiels, damit Mauszeiger und Blenden davor liegen. tm_ui_marked: in diesem
 * Bild steht eine Marke aus; tm_ui_is_mark: Eckpunkt gehoert dazu. */
int  tm_ui_marked(void);
int  tm_ui_is_mark(float x, float y);
void tm_ui_draw(float z);

/* Bildrate und (Android) Akku ueber dem fertigen Bild, Fenster w x h (dx7.c) */
void tm_ui_overlay(int w, int h);

#endif
