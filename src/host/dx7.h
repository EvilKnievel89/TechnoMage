#ifndef TM_DX7_H
#define TM_DX7_H
/* DirectDraw 7 / Direct3D 7 ueber OpenGL (dx7.c), ersetzt dgVoodoo.
 * Objekte liegen im Gastspeicher, ihre Methoden sind Shims (hcom.h). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ddraw.h>
#include <stdint.h>

HRESULT  tm_dx7_create(uint32_t iid, uint32_t* out);  /* CoCreateInstance(CLSID_DirectDraw): iid/out als Gastadressen-Werte */
uint32_t tm_dx7_export(const char* name);             /* GetProcAddress auf die "ddraw.dll": Shim-Adresse */
int      tm_dx7_set_gamma(const WORD* ramp);          /* SetDeviceGammaRamp, 3x256 */
int      tm_dx7_get_gamma(WORD* ramp);
void     tm_dx7_config(int fps, int vsync);           /* auch im laufenden Spiel */
/* Im laufenden Spiel (display.c), nur zwischen zwei Bildern: Fenster bzw.
 * Vollbild, Groesse von Zielbild und Surfaces der Bildausgabe */
void     tm_dx7_window(int full, int w, int h);
void     tm_dx7_resize(unsigned w, unsigned h);
/* Letzte halbe Sekunde: Bilder je Sekunde und mittlere Rechenzeit je Bild (ms,
 * Spiel und Ausgabe, ohne das Warten der Bildratenbegrenzung) */
void     tm_dx7_rate(float* fps, float* ms);
extern int tm_dx7_pixels;              /* 1 = Bildpunkte beim Vergroessern scharf (Retro) */
extern int tm_dx7_depth;               /* 1 = Tiefe der Welt nach 1/Abstand (rgl_depth), 0 wie Direct3D 7 */
/* vergleich.c: Zustaende des Geraets merken und zuruecksetzen */
void     tm_dx7_state_keep(void);
void     tm_dx7_state_back(void);
/* boden.c: Zustand, mit dem das Spiel Weltflaechen mit der Textur tex (Gastadresse)
 * zeichnet; src, dst: D3DBLEND_*, 0 = deckend */
struct rgl_state_s;
void     tm_dx7_mesh_state(struct rgl_state_s* s, uint32_t tex, uint32_t src, uint32_t dst);
extern int tm_dx7_tile_clamp;          /* [Anzeige] Kachelkanten (Vorgabe 1) */
extern int tm_dx7_tex_filter;          /* [Anzeige] Texturfilter: 1 wie das Spiel, 0 Punkt (Vorgabe 1) */
/* --messen: Bildzeiten nach tm_messung.log (Arbeitsverzeichnis = Spielordner), perf.h */

/* Surfaces fuer den Host-Code (texrep.c, d3dhook.c, Video-Umleitung in shims.c) */
typedef struct surf_s tm_surf;
tm_surf* tm_dx7_surf(uint32_t va);                    /* Surface-Objekt des Spiels (Gastadresse) */
uint32_t tm_dx7_surf_va(const tm_surf* s);
tm_surf* tm_dx7_new_surface(unsigned w, unsigned h, const DDPIXELFORMAT* pf, int texture);
void     tm_dx7_release(tm_surf* s);
void     tm_dx7_pixel_format(const tm_surf* s, DDPIXELFORMAT* pf);
void     tm_dx7_size(const tm_surf* s, unsigned* w, unsigned* h);
BYTE*    tm_dx7_lock(tm_surf* s, int read, LONG* pitch); /* read: Back Buffer zurueckholen */
void     tm_dx7_unlock(tm_surf* s);
HRESULT  tm_dx7_blt(tm_surf* d, const RECT* dr, tm_surf* s, const RECT* sr, DWORD fl, DWORD fill);
void     tm_dx7_flip(tm_surf* prim);
#endif
