#ifndef TM_LIN_H
#define TM_LIN_H
/* Gemeinsames der Linux-Dateien (src/host/lin). */
#include <stdint.h>
#include <stdio.h>
#include <SDL.h>
#include "hcom.h"

/* glwin_sdl.c: das SDL-Fenster des Spiels */
SDL_Window* tm_sdl_window(void);
uint32_t tm_sdl_hwnd(void);             /* Fenster des Spiels (win32hle) */
int  tm_sdl_focused(void);
extern int tm_sdl_cursor;               /* nach einem Wechsel Fenster/Vollbild: 1 zeigen, 0 nicht; -1 = wie das Spiel */
void tm_sdl_pump(void);
extern void (*tm_sdl_tick)(void);       /* bei jedem Abholen, nach den Ereignissen */
extern void (*tm_sdl_input)(const SDL_Event* e);   /* Tastatur/Maus an das Spiel (Schritt 3c) */

/* input_lin.c: Tastatur und Maus an das Spiel */
void tm_input_lin_init(void);

/* crash_lin.c: Absturzbericht (Signale), Ausweichstapel je Thread */
void tm_crash_lin_init(void);
void tm_crash_lin_thread(void);

/* android_lin.c, nur Android */
const char* tm_android_path(const char* name);     /* im App-Ordner; gilt fuer vier Aufrufe */
void tm_android_init(void);
void tm_android_backtrace(FILE* f);
int  tm_apkfs_init(const char* apk);                 /* apkfs.c: Spieldaten in der APK */
const char* tm_android_game(void);                   /* Spielordner: in der APK oder im App-Ordner */
void tm_android_brightness(int tenths);              /* plat.h: tm_plat_brightness */
int  tm_android_rates(int* hz, int max);             /* plat.h: tm_plat_rates */
void tm_android_want_rate(int fps);                  /* plat.h: tm_plat_want_rate */
struct tm_device_s;
int tm_android_device(struct tm_device_s* d);         /* plat.h: tm_plat_device */

/* shims_lin.c */
int tm_shims_lin_init(const char* game_dir, tm_shim_t** out);

#endif
