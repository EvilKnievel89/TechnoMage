#ifndef TM_GAMEPAD_H
#define TM_GAMEPAD_H
#include <stdint.h>

/* Liest [Gamepad] aus der TechnoMage.ini (settings.c) und startet SDL.
 * 1 = Gamepad ueber SDL aktiv. */
int tm_pad_init(const char* game_dir);
int tm_pad_enabled(void);

/* Knoepfe in der Reihenfolge A B X Y LB RB LT RT Back Start L3 R3 Guide Touchpad
 * (Bildtafel aus scripts/make_knoepfe.py). tm_pad_button: der nth-te Knopf, der
 * laut [Gamepad] eines der Aktions-Bits ausloest, -1 = keiner. */
#define TM_PAD_BUTTONS 14
const char* tm_pad_button_name(int k);
int tm_pad_button(uint32_t bits, int nth);
#define TM_PAD_MENU 0xFFFFFFFFu         /* bits der Aktion "Menue" */

/* Belegung aendern (ui.c, Seite Steuerung), gilt sofort und steht danach in der
 * INI. tm_pad_bind: Knopf k statt des nth-ten fuer die Aktion bits; hatte k
 * schon eine Aktion, bekommt sie den alten Knopf. 0 = abgelehnt, weil sonst
 * kein Knopf mehr zum Auswaehlen oder fuer das Menue uebrig waere. */
int  tm_pad_bind(uint32_t bits, int nth, int k);
void tm_pad_defaults(void);
/* Gerade gedrueckt, ueber alle Controller: Bit k je Knopf, dazu das Steuerkreuz */
#define TM_PAD_DPAD (1u << TM_PAD_BUTTONS)
uint32_t tm_pad_down(void);

/* Lift-Patch 0x53826B (FUN_00537df0): Aktions-Bits von Tastatur und Joystick
 * plus die des Controllers. */
uint32_t tm_pad_bits(uint32_t bits);

/* Lift-Patches 0x411524/0x411606 (FUN_00410320): Winkel aus der
 * 8-Richtungen-Tabelle 0x559884, ersetzt durch den Stick-Winkel. */
uint32_t tm_pad_angle(uint32_t index, uint32_t angle);

/* Lift-Patches 0x410A33/0x410A48 (FUN_00410320): Drehtempo der Kamera, nachdem
 * das Spiel fuer "Kamera links/rechts" added dazugegeben hat. */
uint32_t tm_pad_camera(uint32_t speed, uint32_t added);

/* Lift-Patch 0x518C8B: Kraft x/y (-127..127) an FUN_005387b0 -> Vibration. */
void tm_pad_force(uint32_t x, uint32_t y);

/* Lift-Patch 0x413958 (FUN_00413870 setzt die Schutzzeit): Spielfigur
 * getroffen -> kurzer Stoss ([Gamepad] TrefferVibration, Vorgabe 1). */
void tm_pad_hit(void);

/* Vibration an/aus (ui.c): Force Feedback des Spiels und TrefferVibration. */
int  tm_pad_vibration(void);
void tm_pad_set_vibration(int on);

#endif
