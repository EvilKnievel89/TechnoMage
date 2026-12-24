#ifndef TM_D3DHOOK_H
#define TM_D3DHOOK_H

/* 2D-Skalierung (Variante a) fuer den eigenen Renderer (dx7.c): Eckpunkte
 * FVF XYZRHW|DIFFUSE|TEX1; liefert v oder eine skalierte Kopie. type ist ein
 * D3DPRIMITIVETYPE, textured = eine Textur ist gesetzt. tw/th: Groesse der
 * Textur des Spiels, wenn ohne Filter (Punkt) gezeichnet wird, sonst 0.
 * world: je Eckpunkt 1 = Welt, nicht skalieren (persp.c), oder NULL. */
#include <stdint.h>
const void* tm_d3dhook_scale(int type, uint32_t fvf, const void* v, uint32_t n, int textured, int tw, int th,
                             const uint8_t* world);

/* Vorschaubild 160x120 (RGB 332) des letzten Bilds an eine Gastadresse. */
void tm_save_thumb(uint32_t dest);

#endif
