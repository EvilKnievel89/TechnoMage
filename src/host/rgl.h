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

typedef struct rgl_state_s {
    unsigned tex;               /* 0 = keine Textur */
    int linear_mag, linear_min;
    int cop, carg1, carg2, aop, aarg1, aarg2;
    uint32_t tfactor;           /* ARGB */
    int zenable, zwrite, zfunc;
    int far_away;               /* rgl_depth: ganz hinten statt nach z */
    int world;                  /* 1 = gehoert zur 3D-Welt: rgl_smooth und rgl_many gelten; sonst alles wie immer */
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
/* Tiefe der naechsten Zeichenbefehle: on = 0 wie Direct3D 7 (z unveraendert).
 * on = 1: z = Abstand / per + near wird zu 1 - RGL_NEAR / Abstand, davor
 * gerade weiter bis 0. Die Reihenfolge bleibt dieselbe, aber 1/Abstand ist im Bild
 * linear: Verschieden geteilte Flaechen einer Ebene bleiben in einer Ebene, und
 * dahinter ist beliebig viel Platz. */
void rgl_depth(int on, float per, float near_);
/* Ruhiges Bild (PLAN-Renderer.md Phase 8), nur fuer Zeichenbefehle mit world.
 * smooth: Kanten mit 4 Abtastpunkten je Bildpunkt, cover: auch die Raender in Texturen (Laub, Zaeune).
 *   OpenGL ES nur mit smooth = 2 (kostet dort Bilder); fehlt dem Treiber die Erweiterung, die es dort
 *   schnell macht, wird stattdessen das fertige Bild geglaettet (FXAA).
 * way: Testhilfe fuer OpenGL ES, 0 = selbst waehlen, 1 = Zielbild kopieren wie am PC, 2 = FXAA.
 * many: vier Proben aus der Textur, wo mehrere Texel auf einen Bildpunkt fallen, nicht auf OpenGL ES.
 * Alle jederzeit aenderbar. */
extern int rgl_smooth, rgl_cover, rgl_many, rgl_way;
int rgl_calm(void);                             /* 1 = eins davon wirkt: Befehle nach world trennen lohnt sich */
extern int rgl_queue;                          /* 1 = Zeichenbefehle sammeln, 0 = sofort (Vergleich) */
/* Festes Netz auf der Grafikkarte (boden.c). Eckpunkte in Welteinheiten. */
typedef struct { float pos[3], back; uint32_t color; float u, v, clamp[4]; } rgl_mesh_vertex;   /* back: so viel weiter hinten (nur Tiefe) */
/* p = Ecke - eye; Lage zur Kamera = m * p + t (m zeilenweise, z = Abstand);
 * Bildpunkt = Lage * scale / Abstand + cx, cy. depth: Abstand fuer die Tiefe
 * (wie bei rgl_depth), 4. Wert ohne p. clamp = 0: Texturbereich nicht beachten. */
typedef struct { float eye[3], m[9], t[3], depth[4], scale, cx, cy; int clamp; } rgl_mesh_view;
typedef struct { rgl_state s; int first, n, moving; } rgl_mesh_part;   /* Bereich der Liste; moving: Ecken aus rgl_mesh_frame */
void rgl_mesh_upload(const rgl_mesh_vertex* v, int n);
void rgl_mesh_colors(const uint32_t* c, int n);  /* Farben dazu, eigener Puffer; danach auch allein aenderbar */
/* Einmal je Bild: Liste der Eckpunktnummern und die Ecken, die sich bewegen */
void rgl_mesh_frame(const uint32_t* index, int n, const rgl_mesh_vertex* moving, int m);
void rgl_mesh_draw(const rgl_mesh_view* v, const rgl_mesh_part* part, int parts);  /* je Teil mit eigenem Zustand */
void rgl_flush(void);                          /* gesammelte Zeichenbefehle ausfuehren */
void rgl_finish(void);                         /* warten, bis die Grafikkarte fertig ist */
/* Rechteck im Zielbild (Pixel, oben links, exklusiv rechts/unten) */
void rgl_clear(int x0, int y0, int x1, int y1, int color, int depth, uint32_t argb, float z);
void rgl_blit(const uint32_t* bgra, int sw, int sh, const int src[4], const int dst[4], int linear);
void rgl_read(uint32_t* out, int pitch_px);    /* ganzes Zielbild, oben zuerst */
void rgl_read_window(unsigned char* rgb, int w, int h);  /* Fensterbild RGB, unten zuerst */
/* Zielbild ins Fenster (seitenrichtig, mittig), Gamma-Tabelle 3x256 oder NULL.
 * vp erhaelt x, y, w, h des Bildes im Fenster. */
void rgl_present(int win_w, int win_h, const uint8_t* gamma, int pixels, int vp[4]);   /* pixels: Bildpunkte scharf vergroessern */
#endif
