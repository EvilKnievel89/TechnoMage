#ifndef TM_TEXREP_H
#define TM_TEXREP_H

/* HD-Ersatz fuer Texturseiten (Phase 6, Schrift Weg 2): Seiten, zu denen im
 * Spielordner hd\<hash>.tga liegt, werden beim SetTexture durch eine
 * groessere Textur mit demselben Bildinhalt ersetzt (texrep.c). */
#include "dx7.h"

extern int tm_texrep_off;                 /* --keine-hd */
extern int tm_texrep_on;                  /* 0 bei Retro (grafik.c), jederzeit umschaltbar */
void tm_texrep_init(const char* game_dir);
int  tm_texrep_enabled(void);             /* HD-Dateien gefunden */
void tm_texrep_invalidate(void);          /* Spiel legt Texturen neu an */
tm_surf* tm_texrep_get(tm_surf* s);

#endif
