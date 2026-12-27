#ifndef TM_VERGLEICH_H
#define TM_VERGLEICH_H
#include <stdint.h>

/* Pruefwerkzeug fuer den Umbau der Weltdarstellung (vergleich.c, NOTES "Neuer
 * Renderer, Phase 2"). Ohne die Umgebungsvariablen tut es nichts.
 *   TM_VERGLEICH=5,10     nach so vielen Sekunden dasselbe Bild mehrmals zeichnen:
 *                         A wie eingestellt, B mit umgeschaltetem Punkt, A noch
 *                         einmal; Bilder vgl_<s>_a|b|a2.ppm nach TM_SHOT_DIR
 *   TM_VERGLEICH_WAS=tiefe|sammeln|kanten|perspektive|boden|gleich  was B umschaltet (Vorgabe tiefe)
 *   TM_SPEICHER=5,10      was der Kachelzeichner in FUN_004482e0 im Speicher des
 *                         Spiels aendert, ins Log
 *   TM_SPEICHER_ZURUECK=1 danach alles ausser der Zeichenliste zuruecksetzen, als
 *                         waere er nicht gelaufen (in jedem Bild)
 *   TM_START=1/12         "Neues Spiel" beginnt in Welt/Abschnitt, ohne Film
 *   TM_ORT=x,z[,Grad];... der Held steht je 2 s an diesen Stellen (Kacheln)
 *   TM_ORT_BILD=1         dazu je Stelle ein Vergleich vgl_ort_<Nummer>_a|b|a2, danach Ende
 *   TM_SPEICHER_FERN=1    prueft jeden Durchgang von fern.c: Was aendert er im Spielspeicher?
 *   TM_RUNDE=1/1,2/4,...  nach dem Start durch diese Abschnitte, je fuenf Vergleiche
 *                         (vgl_<Welt>_<Abschnitt>_a..e, e nach allen Kartenaenderungen)
 *   TM_RUNDE_ORTE=1       stattdessen neun Orte je Karte (vgl_..._1..9)
 *   TM_RUNDE_UMBAU=1      ohne Bilder: jede Kartenaenderung und die andere Kartenebene,
 *                         umgebautes gegen neu gebautes Netz (tm_boden_check)
 *   TM_RUNDE_HALT=1       im letzten Abschnitt bleiben, zum Messen; 2: Licht je Bild anders */
void tm_test_init(void);            /* vor dem Start des Spiels */
void tm_test_awake(void);   /* nach PeekMessageA: das Spiel gilt als im Vordergrund (nur Rundreise) */
void tm_test_start(void);           /* ui.c, vor "Neues Spiel" */
void tm_test_tour(void);            /* ebenso */
void tm_test_place(void);           /* stadt.c, je Bild vor der Kamera des Spiels */

/* Um das Zeichnen der Tiefenliste (steady.c tm_steady_frame): davor merken,
 * danach wiederholen, solange die Punkte des Bildes noch da sind. */
void tm_vergleich_before(void);
void tm_vergleich_after(void);
/* 1, waehrend ein Vergleichsbild entsteht: ohne die neuen Menues (bewegt) */
int  tm_vergleich_on(void);

/* Lift-Patches in FUN_004482e0: vor der ersten Kachelzeile (0x448764, rows =
 * Zahl der Zeilen) und nach der letzten (0x44A057). */
uint32_t tm_welt_rows(uint32_t rows);
void     tm_speicher_fern(int after, const char* what);
void     tm_welt_done(void);
#endif
