#ifndef TM_VIEW_H
#define TM_VIEW_H
#include <stdint.h>

/* Sichtweite (view.c, NOTES "Sichtweite"). display.c liest [Anzeige]
 * Sichtweite und legt das Fenster hier ab (Kacheln, gerade, 0 = Original). */
#define TM_VIEW_MAX 32
extern int tm_view_tiles_max;

/* Lift-Patch im Level-Setter FUN_004476A0 (0x4476B2): ersetzt sein Argument. */
uint32_t tm_view_tiles(uint32_t half);
void tm_view_apply(void);           /* tm_view_tiles_max hat sich geaendert (display.c) */

/* Lift-Patches in FUN_004482e0: Lage der Kachel zur Kamera und ihre Drehung,
 * bevor ihre Ecken projiziert werden (0x448B48); Ende (0x44A83C). */
void tm_view_tile(int32_t x, int32_t z, uint32_t turn);
void tm_view_tile_end(void);

/* Lift-Patch nach dem Anlegen des Polygonspeichers (0x44FD07): groesserer
 * Ersatz, liefert dessen Gastadresse. */
#define TM_VIEW_POOL (4u * 0x25800u)
uint32_t tm_view_pool(uint32_t orig);
uint32_t tm_view_pool_left(void);   /* Byte bis zum Ende */
int tm_view_wide(void);             /* Kachelfenster groesser als vom Level gewuenscht */

/* steady.c, vor und nach der Projektion: holt uebergelaufene Punkte zurueck
 * (Rueckgabe: Bit je geaendertem Punkt) und projiziert einen davon neu. */
unsigned tm_view_unwrap(int32_t p[][3], int n);
int tm_view_project(int i, const int32_t p[3]);      /* 1 = liegt weiter aussen als eingetragen */
void tm_view_single(void);
int tm_view_near(int i);        /* so nah, dass die Stelle nicht in 16 Bit passen koennte */

/* Lift-Patch um die Lichtsammlung FUN_0044b520 (0x44846A). */
void tm_view_lights(int on, uint32_t esp);
int tm_view_light_window(int32_t* x, int32_t* z, int32_t* size);    /* welches Fenster sie nahm */

/* Lift-Patch in der Figurenschleife FUN_00457e10 (0x457EA9): Umkreis, in dem
 * eine Figur lebt und gezeichnet wird. */
uint32_t tm_view_reach(uint32_t reach);

/* Menueflug mit neuem Boden: die ganze Karte als Fenster, nur waehrend
 * FUN_00457e10 (Thunk 0x401FF0). Dort und im Spiel mit fern.c: Beginn der Ausblendung von Figuren (0x511D4D)
 * und Modellen (0x511ECF); ferne Funken entfernen (0x51BF8C); Figur, deren Punkte gleich projiziert werden (steady.c,
 * 0 = keine mehr). */
void tm_view_all(int on);
uint32_t tm_view_fade(uint32_t from);
uint32_t tm_view_fade_model(uint32_t from);
int tm_view_spark(uint32_t spark);
void tm_view_object(uint32_t object);

#endif
