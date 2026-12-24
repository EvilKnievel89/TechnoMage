#ifndef TM_SHOT_H
#define TM_SHOT_H
/* Testhilfen fuer Selbsttests ohne Bildschirmfoto des Desktops (shot.c):
 *   TM_SHOT=5,12,20   Spielbild nach so vielen Sekunden seit dem ersten Bild
 *                     als tm_shot_<s>.ppm (Fenster) und tm_shot_<s>_ziel.ppm
 *                     (Zielbild des Renderers) nach TM_SHOT_DIR (Vorgabe: .)
 *   TM_TASTEN=30:2C:0.5,40:2D:1
 *                     Taste (DIK-Code hex) ab Sekunde s so lange gedrueckt
 *                     halten (dinput.c), unabhaengig vom Fokus.
 *   TM_RATEN=60,120,144  Bildraten fuer das Menue statt der des Bildschirms (grafik.c)
 *   TM_DATEN=ORDNER   Einstellungen und Spielstaende dorthin statt nach
 *                     "Gespeicherte Spiele" (plat_win.c; Linux: XDG_DATA_HOME) */
#include "rgl.h"
/* vor dem Tauschen der Puffer aufrufen; Groesse des Fensters in Pixeln */
void tm_shot_frame(int w, int h);
/* Millisekunden seit dem ersten Bild (0 davor) */
unsigned tm_test_ms(void);
#endif
