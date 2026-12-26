#ifndef TM_RGL_H
#define TM_RGL_H
/*
 * Renderer-Kern auf OpenGL 3.3 core (Schritt 3 Grafik). Plattformneutral:
 * Kontext und Funktionszeiger kommen von aussen (glwin.c unter Windows).
 * Bildkoordinaten wie Direct3D 7: Ursprung oben links, Pixelmitten auf
 * ganzen Zahlen.
 */
#include <stdint.h>

typedef void* (*rgl_getproc_t)(const char* name);

/* Primitivtypen (rgl_draw) */
enum { RGL_POINTS, RGL_LINES, RGL_LINE_STRIP, RGL_TRIANGLES, RGL_TRIANGLE_STRIP, RGL_TRIANGLE_FAN };

/* Textur-Operationen und -Argumente (eigene Codes, dx7.c bildet die
 * Werte von D3DTOP_... und D3DTA_... darauf ab) */
enum { RGL_OP_DISABLE, RGL_OP_ARG1, RGL_OP_ARG2, RGL_OP_MODULATE, RGL_OP_MODULATE2X, RGL_OP_MODULATE4X,
       RGL_OP_ADD, RGL_OP_ADDSIGNED, RGL_OP_SUBTRACT };
enum { RGL_ARG_DIFFUSE = 0, RGL_ARG_TEXTURE = 2, RGL_ARG_TFACTOR = 3, RGL_ARG_COMPLEMENT = 16, RGL_ARG_ALPHAREP = 32 };
/* Vergleich (Alpha-Test, Tiefe) */
enum { RGL_CMP_ALWAYS, RGL_CMP_NEVER, RGL_CMP_LESS, RGL_CMP_EQUAL, RGL_CMP_LEQUAL, RGL_CMP_GREATER,
       RGL_CMP_NOTEQUAL, RGL_CMP_GEQUAL };
/* Blendfaktoren */
enum { RGL_BF_ZERO, RGL_BF_ONE, RGL_BF_SRCCOLOR, RGL_BF_INVSRCCOLOR, RGL_BF_SRCALPHA, RGL_BF_INVSRCALPHA,
       RGL_BF_DESTALPHA, RGL_BF_INVDESTALPHA, RGL_BF_DESTCOLOR, RGL_BF_INVDESTCOLOR, RGL_BF_SRCALPHASAT };

typedef struct {
    unsigned tex;               /* 0 = keine Textur */
    int linear_mag, linear_min;
    int cop, carg1, carg2, aop, aarg1, aarg2;
    uint32_t tfactor;           /* ARGB */
    int zenable, zwrite, zfunc;
    int blend, src, dst;
    int atest, afunc, aref;     /* aref 0..255 */
} rgl_state;

/* Eckpunkt wie FVF XYZRHW|DIFFUSE|TEX1 (28 Byte) */
typedef struct { float x, y, z, rhw; uint32_t color; float u, v; } rgl_vertex;

int  rgl_init(rgl_getproc_t gp);              /* Kontext muss aktiv sein; 0 = Fehler */
int  rgl_ready(void);
int  rgl_target(int w, int h);                /* Zielbild (Back Buffer) anlegen/aendern */
void rgl_target_size(int* w, int* h);
/* w > 0: rgl_draw zeichnet ab jetzt direkt ins Fenster (nach rgl_present, y von
 * unten), rgl_target_size meldet dessen Groesse; 0 = zurueck zum Zielbild. */
void rgl_window(int w, int h);
unsigned rgl_tex_new(void);
void rgl_tex_free(unsigned t);
void rgl_tex_upload(unsigned t, int w, int h, const uint32_t* bgra);   /* 0xAARRGGBB je Punkt */
void rgl_draw(int prim, const rgl_vertex* v, int n, const rgl_state* s);
/* wie rgl_draw; clamp: je Eckpunkt u0,v0,u1,v1 (0..1), auf diesen Bereich wird
 * die Texturkoordinate begrenzt (gilt je Dreieck, Wert der letzten Ecke). */
void rgl_draw_clamp(int prim, const rgl_vertex* v, int n, const rgl_state* s, const float* clamp);
/* Rechteck im Zielbild (Pixel, oben links, exklusiv rechts/unten) */
void rgl_clear(int x0, int y0, int x1, int y1, int color, int depth, uint32_t argb, float z);
void rgl_blit(const uint32_t* bgra, int sw, int sh, const int src[4], const int dst[4], int linear);
void rgl_read(uint32_t* out, int pitch_px);    /* ganzes Zielbild, oben zuerst */
void rgl_read_window(unsigned char* rgb, int w, int h);  /* Fensterbild RGB, unten zuerst */
/* Zielbild ins Fenster (seitenrichtig, mittig), Gamma-Tabelle 3x256 oder NULL.
 * vp erhaelt x, y, w, h des Bildes im Fenster. */
void rgl_present(int win_w, int win_h, const uint8_t* gamma, int pixels, int vp[4]);   /* pixels: Bildpunkte scharf vergroessern */
#endif
