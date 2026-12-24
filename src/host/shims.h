#ifndef TM_SHIMS_H
#define TM_SHIMS_H
#include "native32.h"

extern int tm_load_slot;                /* --laden [N] (gamefix.c), 0 = aus */

/* Bereitet die Host-Shims vor und liefert das Array fuer native32_bind.
 * game_dir: Spielordner (ohne abschliessendes \); Einstellungen aus settings.c.
 * timing: 1 = Bink-fps und PeekMessageA/s auf stderr (--timing).
 * Rueckgabe: Anzahl der Shims. */
int tm_shims_init(const char* game_dir, int timing, native32_shim_t** out);

#endif
