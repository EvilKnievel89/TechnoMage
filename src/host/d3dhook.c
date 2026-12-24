/*
 * Hilfen fuer den eigenen Renderer (dx7.c), urspruenglich Haken in die
 * dgVoodoo-Objekte (bis 30.10.2026, NOTES "Altlasten entfernen"):
 *   - tm_d3dhook_scale: 2D-Zeichenbefehle aus dem 640x480-Raum skalieren;
 *   - tm_save_thumb: Vorschaubild fuer Spielstaende (Lift-Patch 0x429469).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ddraw.h>
#ifdef _WIN32
#include <initguid.h>     /* nur die GUIDs aus d3d.h hier definieren (ddraw.h: shims.c; Linux: lin/guids_lin.c) */
#endif
#include <d3d.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "d3dhook.h"
#include "display.h"
#include "dx7.h"
#include "guest.h"

/* Groesse eines Eckpunkts laut FVF (nur die Teile, die das Spiel nutzt). */
static unsigned fvf_stride(DWORD fvf) {
    unsigned n = 0;
    if ((fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW) n += 16;
    else if ((fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZ) n += 12;
    if (fvf & D3DFVF_NORMAL) n += 12;
    if (fvf & D3DFVF_DIFFUSE) n += 4;
    if (fvf & D3DFVF_SPECULAR) n += 4;
    n += 8 * ((fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT);
    return n;
}

/* ---- 2D skalieren (Phase 5, Schritt 4, Variante a) ----
 * Mit eigener Aufloesung legt das Spiel 2D in 640x480 an (Lift-Patches
 * tm_ref_width/height). 2D-Zeichenbefehle erkennt man an z < 0.17 (NOTES,
 * Analyse Schritt 4 und Spielstand-Bildschirm: 2D bis 0.106). Welt dicht vor
 * der Kamera (Baumstamm) liegt auch davor; persp.c kennzeichnet sie (world,
 * NOTES "Flackernder Baumstamm"). 2D-Befehle werden gleichmaessig mit
 * s = H/480 vergroessert und mittig gesetzt. Vollbild-Flaechen (z >= 0.98) innerhalb von 640x512 werden
 * auf das ganze Bild gestreckt. Die Eckpunkte des Spiels bleiben unveraendert;
 * gezeichnet wird eine Kopie.
 * Texturkoordinaten: Das Spiel legt 2D-Kacheln mit u/v knapp neben die
 * Texelkanten (z. B. 0,1 .. 96,2 fuer 96 Punkte, Buch im Speichern/Laden-
 * Bildschirm). In 640x480 trifft kein Bildpunkt den Rand; vergroessert liest
 * der letzte Punkt einer Kachel oft schon Texel 96 der Nachbarkachel der
 * Seite: helle/dunkle Linien an den Kachelgrenzen (NOTES "Kachelkanten 2D").
 * Ohne Filter (Punkt) werden u/v, die hoechstens 1/4 Texel neben einer Kante
 * liegen, deshalb auf die Kante gesetzt. */
#define Z_2D   0.17f
#define Z_BACK 0.98f
#define RAND_MIN 64.0f               /* kleinere Flaechen nicht an den Bildrand ziehen (scale_2d) */
static BYTE* g_vbuf;
static size_t g_vcap;

static BYTE* vcopy(const void* src, size_t bytes) {
    if (bytes > g_vcap) {
        free(g_vbuf);
        g_vcap = bytes * 2;
        g_vbuf = malloc(g_vcap);
    }
    memcpy(g_vbuf, src, bytes);
    return g_vbuf;
}

/* Das Spiel buendelt nach Textur: ein Aufruf kann 2D-Dreiecke (Mauszeiger)
 * und Welt-Dreiecke gemischt enthalten. Bei Dreieckslisten wird deshalb je
 * Dreieck entschieden, sonst je Aufruf. */
static void snap_texel(float* t, int size) {
    float x = *t * (float)size, r = floorf(x + 0.5f);
    if (fabsf(x - r) <= 0.25f) *t = r / (float)size;
}

static const void* scale_2d(D3DPRIMITIVETYPE type, DWORD fvf, const void* v, DWORD n, int textured, int tw, int th,
                            const uint8_t* world) {
    unsigned stride = fvf_stride(fvf);
    /* u/v hinter Position (4 float), Farbe und Glanzfarbe */
    unsigned uv = 4 + !!(fvf & D3DFVF_DIFFUSE) + !!(fvf & D3DFVF_SPECULAR);
    int snap = textured && tw > 0 && th > 0 && (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
    if (!tm_display_scaled() || (fvf & D3DFVF_POSITION_MASK) != D3DFVF_XYZRHW || !n || !stride)
        return v;
    const BYTE* src = v;
    float z0 = 1e9f, z1 = -1e9f, x1 = -1e9f, y1 = -1e9f;
    for (DWORD i = 0; i < n; i++) {
        const float* p = (const float*)(src + i * stride);
        if (p[2] < z0) z0 = p[2];
        if (p[2] > z1) z1 = p[2];
        if (p[0] > x1) x1 = p[0];
        if (p[1] > y1) y1 = p[1];
    }
    float W = (float)G32(0x0055B7BCu);
    float H = (float)G32(0x0055B7C0u);
    float s = H / 480.0f, ox = (W - 640.0f * s) * 0.5f;
    if (z0 >= Z_BACK && x1 <= 641.0f && y1 <= 513.0f) {
        BYTE* d = vcopy(src, (size_t)n * stride);
        for (DWORD i = 0; i < n; i++) {
            float* p = (float*)(d + i * stride);
            p[0] *= W / 640.0f;
            p[1] *= H / 480.0f;
        }
        return d;
    }
    if (z0 >= Z_2D)
        return v;                           /* nur Welt */
    BYTE* d = vcopy(src, (size_t)n * stride);
    int mixed = z1 >= Z_2D || (world && memchr(world, 1, n));
    unsigned group = (type == D3DPT_TRIANGLELIST && n % 3 == 0 && mixed) ? 3 : n;
    for (DWORD i = 0; i < n; i += group) {
        float zmax = -1e9f;
        for (DWORD k = 0; k < group; k++) {
            const float* p = (const float*)(d + (i + k) * stride);
            if (p[2] > zmax) zmax = p[2];
        }
        if (zmax >= Z_2D || (world && world[i])) continue;
        /* Ungetexturte Rechtecke bis genau an den Rand des 640x480-Raums
         * (Iris-Blende, Abdunkeln, Blitz aus FUN_00423dd0) reichen bis an den
         * Bildrand, sonst bliebe ausserhalb des 4:3-Bereichs ein Streifen.
         * Nur achsenparallele Rechtecke (hoechstens 2 verschiedene x und y):
         * der Schatten des Menue-Pfeils (sub_00531ED0, untexturiert) wird vom
         * Spiel bei x = 0 abgeschnitten und wurde sonst bis an den
         * Fensterrand gezogen (Meldung des Nutzers 28.10.2026).
         * Und nur Flaechen, die in einer Richtung gross sind: Der Zeiger faehrt
         * jetzt ueber x = 0 und 640 hinaus (tm_mouse_left/_width), einzelne
         * Dreiecke seines Schattens (hoechstens rund 50 Punkte) liegen dabei
         * achsenparallel genau auf der Linie und wurden zu schwarzen Streifen.
         * Die Iris-Balken sind immer lang: schmal nur bei voller Hoehe. */
        unsigned rgroup = (type == D3DPT_TRIANGLELIST && group % 3 == 0) ? 3 : group;  /* je Dreieck */
        for (DWORD j = 0; j < group; j += rgroup) {
            int rect = !textured;
            float xa = 0, xb = 0, ya = 0, yb = 0;
            for (DWORD k = 0; k < rgroup && rect; k++) {
                const float* p = (const float*)(d + (i + j + k) * stride);
                if (k == 0) { xa = xb = p[0]; ya = yb = p[1]; continue; }
                if (p[0] != xa && p[0] != xb) { if (xa == xb) xb = p[0]; else rect = 0; }
                if (p[1] != ya && p[1] != yb) { if (ya == yb) yb = p[1]; else rect = 0; }
            }
            if (fabsf(xb - xa) <= RAND_MIN && fabsf(yb - ya) <= RAND_MIN) rect = 0;
            for (DWORD k = 0; k < rgroup; k++) {
                float* p = (float*)(d + (i + j + k) * stride);
                if (rect && p[0] == 0.0f) p[0] = 0.0f;
                else if (rect && p[0] == 640.0f) p[0] = W;
                else p[0] = ox + p[0] * s;
                p[1] = p[1] * s;
                if (snap) {
                    snap_texel(&p[uv], tw);
                    snap_texel(&p[uv + 1], th);
                }
            }
        }
    }
    return d;
}

const void* tm_d3dhook_scale(int type, uint32_t fvf, const void* v, uint32_t n, int textured, int tw, int th,
                             const uint8_t* world) {
    return scale_2d((D3DPRIMITIVETYPE)type, fvf, v, n, textured, tw, th, world);
}

/* Vorschaubild fuer Spielstaende, ersetzt FUN_00537390(dest, 4, 4) in
 * FUN_00429460. Das Original liest von der Primary jeden 4. Punkt der ganzen
 * Bildbreite/-hoehe; bei 640x480 sind das die 160x120 Byte, fuer die der
 * Puffer 0x971180 gedacht ist. Bei hoeherer Aufloesung schrieb es weit
 * darueber hinaus (u. a. HUD-Zeiger 0x97F728, Absturz nach F9).
 * Hier: immer 160x120 Punkte aus dem mittleren 4:3-Bereich, als RGB332
 * (Bits 5-7 Rot, 2-4 Gruen, 0-1 Blau) wie im Original. Das Original nimmt
 * die Farbmasken aus der DDSURFACEDESC2 seines eigenen Lock (0x8053D8,
 * Pixelformat ab 0x805420); hier kommen sie aus dem eigenen Lock.
 * Quelle ist der Back Buffer (0x805544) statt der Primary (unter dgVoodoo
 * lieferte die Primary im Fenster nur Nullen). Das Spiel loescht den Back
 * Buffer nie, er enthaelt das zuletzt gezeichnete Bild. */
static BYTE chan(uint32_t c, DWORD mask, unsigned top) {
    if (!mask) return 0;
    unsigned sh = 0;
    while (!((mask >> sh) & 1)) sh++;
    return (BYTE)(((c & mask) >> sh) * top / (mask >> sh));
}

void tm_save_thumb(uint32_t dest) {
    tm_surf* bb = tm_dx7_surf(G32(0x00805544u));
    memset(GP(void*, dest), 0, 160 * 120);
    if (!bb) return;
    LONG pitch;
    BYTE* mem = tm_dx7_lock(bb, 1, &pitch);
    if (!mem) return;
    DDPIXELFORMAT pfv;
    unsigned bw, bh;
    tm_dx7_pixel_format(bb, &pfv);
    tm_dx7_size(bb, &bw, &bh);
    const DDPIXELFORMAT* pf = &pfv;
    unsigned bpp = pf->dwRGBBitCount / 8;
    float W = (float)G32(0x0055B7BCu);
    float H = (float)G32(0x0055B7C0u);
    float s = H / 480.0f, ox = (W - 640.0f * s) * 0.5f;
    BYTE* out = GP(BYTE*, dest);
    for (int ty = 0; ty < 120; ty++) {
        LONG y = (LONG)(ty * 4 * s);
        for (int tx = 0; tx < 160; tx++, out++) {
            LONG x = (LONG)(ox + tx * 4 * s);
            if (x < 0 || y < 0 || (DWORD)x >= bw || (DWORD)y >= bh) continue;
            const BYTE* p = mem + y * pitch + x * bpp;
            uint32_t c = bpp == 2 ? *(const uint16_t*)p
                       : bpp == 3 ? (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]
                       : *(const uint32_t*)p;
            *out = (BYTE)(chan(c, pf->dwRBitMask, 7) << 5 | chan(c, pf->dwGBitMask, 7) << 2 | chan(c, pf->dwBBitMask, 3));
        }
    }
    tm_dx7_unlock(bb);
}
