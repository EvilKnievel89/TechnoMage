#ifndef TM_LIN_H
#define TM_LIN_H
/* Gemeinsames der Linux-Dateien (src/host/lin). */
#include <stdint.h>
#include <SDL.h>
#include "hcom.h"

/* glwin_sdl.c: das SDL-Fenster des Spiels */
SDL_Window* tm_sdl_window(void);
uint32_t tm_sdl_hwnd(void);             /* Fenster des Spiels (win32hle) */
int  tm_sdl_focused(void);
extern int tm_sdl_cursor;               /* nach einem Wechsel Fenster/Vollbild: 1 zeigen, 0 nicht; -1 = wie das Spiel */
void tm_sdl_pump(void);
extern void (*tm_sdl_input)(const SDL_Event* e);   /* Tastatur/Maus an das Spiel (Schritt 3c) */

/* input_lin.c: Tastatur und Maus an das Spiel */
void tm_input_lin_init(void);

/* crash_lin.c: Absturzbericht (Signale), Ausweichstapel je Thread */
void tm_crash_lin_init(void);
void tm_crash_lin_thread(void);

/* shims_lin.c */
int tm_shims_lin_init(const char* game_dir, tm_shim_t** out);

#endif
