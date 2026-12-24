#ifndef TM_DISPLAY_H
#define TM_DISPLAY_H
#include <stdint.h>

/* Anzeige-Einstellungen aus der TechnoMage.ini (settings.c, Abschnitt [Anzeige]):
 *   Modus  = Fenster | Vollbild
 *   Breite = 640, Hoehe = 480 (auch z. B. 1920 / 1080)
 * res_w/res_h != 0 (Option --aufloesung) ueberschreiben Breite/Hoehe aus der
 * Datei, window den Modus: 1 = Fenster (--fenster), 0 = Vollbild (--vollbild),
 * -1 = aus der Datei.
 * Ohne Modus (weder Datei noch Option): Vollbild. Ohne Groesse: im Vollbild
 * die Desktop-Aufloesung, im Fenster 640x480. TECHMAGE.CFG WINDOWED, falls
 * vorhanden, liest das Spiel danach und gewinnt beim Modus.
 * Schreibt die Werte in den Guest-Speicher; vor dem Start des Guests aufrufen. */
void tm_display_init(const char* game_dir, unsigned res_w, unsigned res_h, int window);

/* Brennweite der Projektion (Lift-Patch in run_lift.py, HOST_PATCHES):
 * 440 gehoert zu 480 Zeilen; skaliert mit der eingestellten Hoehe, damit der
 * vertikale Bildwinkel bleibt und breitere Bilder seitlich mehr zeigen. */
uint32_t tm_focal(uint32_t f);

/* Bezugsbreite (Lift-Patches, HOST_PATCHES): Stellen, an denen das Spiel mit
 * der Viewport-Breite rechnet oder sie mit 640 vergleicht (Sprite-Groesse
 * Groesse*320/Breite, Kamera-Zoom 0x1A0 nur bei Breite 640). Mit eigener
 * Aufloesung gilt dort 640, sonst die echte Breite. */
uint32_t tm_ref_width(uint32_t w);
uint32_t tm_ref_height(uint32_t h);

/* WM_MOUSEMOVE-lParam (Client-Pixel) in den 640x480-Raum des 2D-Layouts
 * (Lift-Patch bei 0x42747B); ohne eigene Aufloesung unveraendert. */
uint32_t tm_mouse_lparam(uint32_t lp);

/* Grenzen der Mausposition (Lift-Patches 0x42748E/0x427497): Das Original haelt
 * sie in 0..Breite-1, bei Breitbild reichen sie bis an den echten Bildrand.
 * tm_mouse_left: negatives x am linken Rand halten; tm_mouse_width: rechte
 * Grenze + 1. Bei 4:3 wie im Original. */
uint32_t tm_mouse_left(uint32_t x);
uint32_t tm_mouse_width(uint32_t w);

/* Bildpixel -> 640x480-Raum (Bildschirmposition des Spielers beim Vergleich
 * mit der Maus, Lift-Patches 0x42810C/0x42811B/0x517A7E/0x517A82). */
uint32_t tm_log_x(uint32_t x);
uint32_t tm_log_y(uint32_t y);

/* Logischer Projektionsmodus fuer den Mauszeiger (Lift-Patch beim Aufruf von
 * FUN_00517a00): tm_focal unskaliert, Bildmitte ueber tm_center_x/y im
 * 640x480-Raum. */
int tm_logical_active(void);        /* 1 = logischer Modus gerade an (steady.c) */
void tm_logical_proj(int on);       /* 2 = HUD rechts (Kompass, Radar): Bildmitte um tm_hud_dx nach rechts */
uint32_t tm_center_x(uint32_t c);
uint32_t tm_center_y(uint32_t c);

/* Iris-Blende (Lift-Patch 0x424310): Breite der Seitenbalken = Mitte - Radius
 * im 640x480-Raum. Original: <= 0 heisst keine Balken. Bei Breitbild bleiben
 * negative Breiten erhalten, bis die Iris auch die Raender ausserhalb des
 * 4:3-Bereichs abdeckt. */
uint32_t tm_iris_gap(uint32_t g);

/* HUD an den Bildraendern ([Anzeige] HUD = Rand | Mitte, Vorgabe Rand):
 * tm_hud_dx = Abstand vom 4:3-Bereich zum Bildrand im 640x480-Raum (0 bei
 * Mitte, 4:3 oder ohne eigene Aufloesung). Lift-Patches (run_lift.py):
 * tm_hud_left beim Lesen der Trankroehren-Positionen in FUN_0041baa0,
 * tm_hud_slot_x beim Ablegen der Feldpositionen in FUN_00433510 (Waffenfeld),
 * tm_hud_arg_x(Adresse) fuer das x-Argument des Aufnahme-Symbols. */
int tm_hud_dx(void);
uint32_t tm_hud_left(uint32_t x);
uint32_t tm_hud_slot_x(uint32_t x);
void tm_hud_arg_x(uint32_t addr);

extern int tm_view_arg;             /* --sichtweite N (view.c) ueberschreibt die Datei, -1 = keine Option */

/* 1 = eigene Aufloesung aktiv (2D wird im Host skaliert, d3dhook.c). */
int tm_display_scaled(void);

/* Modus (1 = Fenster) und Bildgroesse, mit der das Spiel rechnet. */
int tm_display_windowed(void);
void tm_display_size(int* w, int* h);
/* Gewaehlte Aufloesung = Groesse des Fensters; weicht nur bei Retro ab. */
void tm_display_output(int* w, int* h);

/* Im laufenden Spiel umschalten (grafik.c), nur zwischen zwei Bildern. move:
 * auch das Fenster aendern. */
void tm_display_change(int window, int w, int h, int move);

/* Eigener Renderer (dx7.c): wo das Bild (Zielbild W x H) im Fenster liegt.
 * tm_mouse_lparam rechnet Fensterpixel damit erst in Bildpixel um. */
void tm_display_view(int x, int y, int w, int h, int W, int H);

#endif
