#ifndef TM_TASTEN_H
#define TM_TASTEN_H
/*
 * Tastenanzeige nach Geraet (NOTES "Tastenanzeige nach Geraet"): Dialoge und
 * neue Menues zeigen die Tasten des zuletzt benutzten Geraets.
 */
#include <windows.h>
#include <stdint.h>

enum { TM_KEYS_KBD, TM_KEYS_XBOX, TM_KEYS_PS };

void tm_keys_init(const char* game_dir);
int  tm_keys_style(void);                /* TM_KEYS_*, gilt sofort */

int  tm_keys_shown(void);                /* 0 = weder Controller noch Tastatur benutzt: keine Tastenhinweise */

/* Eingaben, die das Geraet bestimmen */
void tm_keys_kbd(void);                  /* Taste oder Mausrad (dinput.c) */
void tm_keys_message(const MSG* m);      /* Maus: Tasten und deutliche Bewegung */
void tm_keys_touch(int on);              /* Handy: getippt (1) bzw. Taste einer Tastatur oder Maus (0) */
void tm_keys_pad(int style);             /* Controller benutzt (gamepad.c); TM_KEYS_KBD = keiner mehr da */

void tm_keys_frame(void);                /* jedes Bild: Tastenbilder der Dialoge tauschen */
void tm_keys_dialog(uint32_t end);       /* Lift-Patch 0x419679: Taste statt Pfeil am Dialogfenster */
void tm_keys_reload(const char* lang);   /* Sprache gewechselt: KEY_<lang>.TPL im laufenden Spiel laden */
void tm_keys_file_arg0(void);            /* CreateFileA: KEY_*.TPL mit Controller-Bildern statt der des Spiels */

#endif
