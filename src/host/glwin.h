#ifndef TM_GLWIN_H
#define TM_GLWIN_H
/* Fenster mit OpenGL-3.3-Kontext fuer den Renderer: Windows glwin.c (WGL auf
 * dem Spielfenster), Linux lin/glwin_sdl.c (SDL-Fenster). hwnd ist das
 * Fenster des Spiels, wie es das Spiel kennt (32 Bit). */
#include <stdint.h>
#include "rgl.h"
int  tm_glwin_ours(uint32_t hwnd);           /* Fenster dieses Prozesses */
void tm_glwin_fullscreen(uint32_t hwnd);     /* randlos ueber den ganzen Monitor */
void tm_glwin_window(uint32_t hwnd);         /* Fenster mit Rahmen, innen tm_display_output gross, mittig */
void tm_glwin_cursor(int show);              /* Mauszeiger des Systems ueber dem Fenster */
int  tm_glwin_create(uint32_t hwnd);         /* 1 = Kontext aktiv */
rgl_getproc_t tm_glwin_getproc(void);
void tm_glwin_vsync(int on);
void tm_glwin_swap(void);
void tm_glwin_client(int* w, int* h);
#endif
