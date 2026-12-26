#ifndef TM_DOLCH_H
#define TM_DOLCH_H
/*
 * Drehender Dolch vor dem gewaehlten Menueeintrag (NOTES "Dolch als
 * Menuemarkierung"). Die Form entsteht beim ersten Zeichnen aus dem Bild LOGO
 * des Originalmenues (Gfx\Hi\TM_SM.TPL des Spielers).
 */
#include <stdint.h>

/* original: 1 = Stahl so dunkel wie im Bild, 0 = aufgehellt */
void tm_dolch_init(const char* game_dir, int original);

/* Bild 0xAARRGGBB, *w x *h Punkte, Dolch mittig und height Punkte hoch, mit
 * weichem Schatten; turn = Drehung in Bogenmass. NULL: Bild fehlt. Gilt bis
 * zum naechsten Aufruf. */
const uint32_t* tm_dolch_render(float height, float turn, int* w, int* h);

#endif
