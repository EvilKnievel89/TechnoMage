#ifndef TM_STADT_H
#define TM_STADT_H
/*
 * Kamerafahrt durch Dreamertown hinter dem Hauptmenue (NOTES "Kamerafahrt
 * hinter dem Hauptmenue"). Prototyp.
 */
#include <stdint.h>

void tm_stadt_init(void);         /* nach tm_settings_init */
int  tm_stadt_wanted(void);       /* [Anzeige] MenueHintergrund=Stadt */
void tm_stadt_want(int on);       /* aendern und speichern */
int  tm_stadt_on(void);           /* die Stadt laeuft gerade hinter dem Menue */

/* ui.c: aus dem geladenen Titelbild in die Stadt (1 = geschafft), zurueck ins
 * Titelbild (danach gilt alles wie im Original), nur das Merkmal loeschen
 * (Spielstand laden: der Aufrufer wechselt den Abschnitt selbst). */
int  tm_stadt_enter(void);
void tm_stadt_leave(void);
void tm_stadt_off(void);

/* Lift-Patches */
void     tm_stadt_input(void);            /* 0x428030, vor dem Lesen der Eingabe */
int      tm_stadt_frame(void);            /* 0x4502FC, 1 = FUN_00415b50 entfaellt */
int      tm_stadt_camera(void);           /* 0x450642, 1 = FUN_00410320 (Held, Kamera) entfaellt */
uint32_t tm_stadt_message(uint32_t msg);  /* 0x426CC0: keine F-Tasten (F5 speichert) */

#endif
