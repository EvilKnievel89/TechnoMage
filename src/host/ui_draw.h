#ifndef TM_UI_DRAW_H
#define TM_UI_DRAW_H
/*
 * Zeichenhilfen der neuen Menues (ui.c). Masse in Einheiten: Das Bild ist
 * immer 1080 hoch und ud_width() breit (1920 bei 16:9, 1440 bei 4:3).
 * Farben 0xAARRGGBB.
 */
#include <stdint.h>

enum { UT_BG, UT_LOGO, UT_SHADE, UT_GEAR, UT_CORE, UT_ARROW, UT_SOFT, UT_KEY, UT_PADS, UT_N };
enum { UD_LEFT, UD_CENTER, UD_RIGHT };

/* Dateien vorhanden und lesbar? Laedt die Schrift, Bilder erst beim Zeichnen. */
int  ud_init(const char* dir);

void  ud_begin(float z);                 /* Zustand fuer ein Bild; z = Tiefe der Marke */
void  ud_begin_window(int w, int h);    /* wie ud_begin, aber direkt ins Fenster (rgl_window) */
void  ud_end(void);
float ud_width(void);
void  ud_alpha(float a);                 /* Deckkraft fuer alles Folgende */

void  ud_rect(float x, float y, float w, float h, uint32_t c);
void  ud_grad(float x, float y, float w, float h, uint32_t left, uint32_t right);
void  ud_frame(float x, float y, float w, float h, float t, uint32_t c);
void  ud_image(int tex, float x, float y, float w, float h, uint32_t c);
void  ud_image_rot(int tex, float cx, float cy, float w, float h, float angle, uint32_t c);
/* drehender Dolch (dolch.h), h hoch; Rueckgabe 0: Bild fehlt */
int   ud_dagger(float cx, float cy, float h, float turn, uint32_t c);
void  ud_nine(int tex, float x, float y, float w, float h, float edge, uint32_t c);
void  ud_cover(int tex);                 /* ganzes Bild fuellend, mittig */

/* Knopf eines Controllers (gamepad.h, Reihenfolge der Bildtafel knoepfe.tga),
 * h = Hoehe samt Rand; Rueckgabe: Breite, 0 = Bildtafel fehlt. */
float ud_button_width(int k, float h);
void  ud_button(int playstation, int k, float x, float y, float h);

/* Vorschaubild eines Spielstands, 160 x 120, 1 Byte je Punkt (RGB 332) */
void  ud_thumb_set(const uint8_t* rgb332);
void  ud_thumb(float x, float y, float w, float h);

/* Text (CP1252). y = Oberkante der Zeile, line = Zeilenhoehe; max > 0: auf
 * diese Breite verkleinern. */
float ud_text_width(const char* s, float size);
float ud_text(const char* s, float x, float y, float line, float size, uint32_t c, int align, float max);
/* weicher Schein unter dem Text (auch dunkel als Schatten) */
void  ud_glow(const char* s, float x, float y, float line, float size, uint32_t c, int align);

#endif
