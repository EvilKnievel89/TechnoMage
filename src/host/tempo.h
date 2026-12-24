#ifndef TM_TEMPO_H
#define TM_TEMPO_H
#include <stdint.h>

/* Gleiches Spieltempo bei jeder Bildrate (tempo.c, NOTES "Spieltempo").
 * Lift-Patches in FUN_00428360 (Zeitschritt je Bild): */
void tm_tempo_measure(uint32_t now_lo, uint32_t now_hi);    /* 0x4283E9, vor dem Merken der neuen Zeit */
uint32_t tm_tempo_step(uint32_t orig);                      /* 0x428408, Schritt dieses Bilds */
uint32_t tm_tempo_min(uint32_t step);                       /* 0x428439, 0x4284F4: Untergrenze statt 0x200 */
void tm_tempo_set(uint32_t mean);                           /* 0x4284ED, 0x4284AF: Mittel, mit dem das Spiel rechnet */

/* Lift-Patch vor jedem "Schritt * K >> n" (scripts/step_sites.txt):
 * liefert den Wert, dessen ">> n" den Anteil dieses Bilds ergibt. */
uint32_t tm_tempo_part(uint32_t product, int shift);
uint32_t tm_tempo_part_div(uint32_t product, int shift);    /* zur Null gerundet (cdq) */

/* Was das Spiel in diesem Bild an so einer Stelle (">> 12") herausbekommt. */
int32_t tm_tempo_taken(int32_t product);

#endif
