#ifndef TM_STEADY_H
#define TM_STEADY_H
#include <stdint.h>

/* Ruhige Eckpunkte (steady.c, NOTES "Ruhige Eckpunkte"): Die Welt wird an den
 * ungerundeten Stellen der Projektion gezeichnet statt auf ganzen Bildpunkten. */
extern int tm_steady_on;                /* [Anzeige] RuhigeEcken */
extern int tm_steady_arg;               /* --ruhige-ecken 0|1, -1 = aus TechnoMage.ini */

/* on: aus grafik.c; die Option --ruhige-ecken geht vor. */
void tm_steady_init(int on);

/* Lift-Patches in FUN_0053bb70 (n = 1) und FUN_0053bcf0 (n = 3): Punkte vor
 * der Projektion lesen, danach mit dem Ergebnis des Spiels merken. */
void tm_steady_before(int n);
void tm_steady_after(void);

/* Lift-Patches in den Thunks der Figuren (0x401910), ihres Schattens (0x4024C8)
 * und des Umhangs (0x4025EF): was dazwischen entsteht, folgt dem Punkt der Figur. */
enum { TM_STEADY_FIGURE, TM_STEADY_SHADOW, TM_STEADY_CAPE };
void tm_steady_char_begin(int kind, uint32_t object);
void tm_steady_char_end(void);

/* Lift-Patch um das Zeichnen der Tiefenliste (0x4281E7). */
void tm_steady_frame(int begin);

/* persp.c: Eintrag e hat die Eckpunkte v0..v1 (Guest-Adressen, je 28 Byte)
 * geschrieben. Nach der Zuordnung der Tiefen aufrufen (sucht ganze Bildpunkte).
 * world: sicher Welt, auch vor der Grenze zur 2D-Ebene. */
void tm_steady_entry(uint32_t e, uint32_t v0, uint32_t v1, int world);

#endif
