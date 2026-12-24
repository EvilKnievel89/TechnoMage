#ifndef TM_PERSP_H
#define TM_PERSP_H
#include <stdint.h>

/* Perspektivisch korrekte Texturen (persp.c): rhw je Eckpunkt aus der Tiefe,
 * die die Listeneintraege des Spiels mitfuehren. */
extern int tm_persp_on;                 /* [Anzeige] Perspektive, nur eigener Renderer */
extern int tm_persp_arg;                /* --perspektive 0|1, -1 = aus TechnoMage.ini */

/* Lift-Patch um den Aufruf der Umwandlungsfunktion in FUN_00530e60
 * (0x531D0E, 0x531CC3): Eintrag vorher, Auswertung nachher. */
void tm_persp_begin(uint32_t entry);
void tm_persp_end(void);

/* Zeichnet v aus dem Eckpunktpuffer des Spiels: je Eckpunkt 1 = sicher Welt,
 * auch wenn er so nah wie die 2D-Ebene liegt. Sonst NULL. */
const uint8_t* tm_persp_world(const void* v, unsigned n);

/* Nach DrawPrimitive aus dem Eckpunktpuffer des Spiels: rhw dort wieder 1,0. */
void tm_persp_drawn(const void* v, unsigned n);

#endif
