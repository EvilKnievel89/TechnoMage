#ifndef TM_BODEN_H
#define TM_BODEN_H
#include <stdint.h>
#include "rgl.h"

/* Neuer Boden (boden.c, PLAN-Renderer.md Phase 3): die ganze Karte aus den
 * Kacheln und Modellen des Spiels, auf der Grafikkarte statt als Kachelfenster
 * des Originals. In allen Leveln und hinter dem Hauptmenue. */
extern int tm_boden_on;                         /* [Anzeige] NeuerBoden; F10, im Hauptmenue auch F8 */
extern int tm_boden_rim;                        /* [Anzeige] Kartenrand: Boden ueber das Ende der Karte hinaus */
void tm_boden_init(int on);
void tm_boden_key(int play);                    /* play: gilt auch im Spiel (F10) */

/* Lift-Patch vor der ersten Kachelzeile (vergleich.c tm_welt_rows): waehlt die
 * sichtbaren Flaechen. Rueckgabe: Zeilen, die das Original noch zeichnet. */
uint32_t tm_boden_rows(uint32_t rows);
int  tm_boden_far(void);                        /* dieses Bild zeigt alle Figuren (Menueflug) */
int  tm_boden_play(void);                       /* dasselbe im Spiel (fern.c) */
void tm_boden_done(void);                       /* nach der letzten Kachelzeile */

/* Um das Zeichnen der Tiefenliste; before vor jedem Zeichenbefehl des Spiels
 * (dx7.c): zeichnet den Boden, sobald der Hintergrund fertig ist. */
void tm_boden_begin(void);
void tm_boden_before(const rgl_state* s);
void tm_boden_end(void);                        /* zeichnet, was noch fehlt; auch vor dem Menue */
void tm_boden_report(void);                     /* Pruefhilfe: was seit dem letzten Mal neu gebaut wurde, ins Log */
void tm_boden_check(const char* name, const void* was, uint32_t upper);  /* Pruefhilfe: umgebautes gegen neues Netz */
void tm_boden_forget(void);                     /* Bild fertig: Die Auswahl gilt nur fuer eine Liste */
#endif
