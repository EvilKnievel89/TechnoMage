/*
 * Bildaufnahme im Spiel fuer Selbsttests (shot.h), Windows und Linux. Vorher
 * nur in lin/glwin_sdl.c; nimmt nur das eigene Bild auf, kein Bildschirmfoto
 * des Desktops.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "shot.h"
#include "guest.h"

static DWORD g_t0;

unsigned tm_test_ms(void) {
    int ms = g_t0 ? (int)(GetTickCount() - g_t0) : 0;       /* anfangs -1: g_t0 ist aufgerundet */
    return ms > 0 ? (unsigned)ms : 0u;
}

static void write_ppm(const char* name, int w, int h, const unsigned char* rgb) {
    FILE* f = fopen(name, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    fwrite(rgb, 1, (size_t)w * h * 3, f);
    fclose(f);
}

void tm_shot_frame(int w, int h) {
    static const char* list;
    if (!g_t0) g_t0 = GetTickCount() | 1u;
    if (!list && !(list = getenv("TM_SHOT"))) list = "";
    if (!*list) return;
    double s = strtod(list, NULL);
    if (tm_test_ms() < (unsigned)(s * 1000.0)) return;
    const char* c = strchr(list, ',');
    list = c ? c + 1 : "";
    unsigned char* px = w > 0 && h > 0 ? malloc((size_t)w * h * 3 * 2) : NULL;
    if (!px) return;
    rgl_read_window(px, w, h);
    unsigned char* flip = px + (size_t)w * h * 3;          /* OpenGL: unten zuerst */
    for (int y = 0; y < h; y++) memcpy(flip + (size_t)y * w * 3, px + (size_t)(h - 1 - y) * w * 3, (size_t)w * 3);
    char name[1024];
    const char* dir = getenv("TM_SHOT_DIR");
    snprintf(name, sizeof name, "%s/tm_shot_%g.ppm", dir ? dir : ".", s);
    write_ppm(name, w, h, flip);
    fprintf(stderr, "[gl] Bild %s (%dx%d)\n", name, w, h);
    /* Mausposition, wie das Spiel sie bei WM_MOUSEMOVE ablegt (0x59CB14/16, NOTES "Maus") */
    fprintf(stderr, "[gl] Maus im Spiel %d,%d\n", (int)(int16_t)G16(0x0059CB14u), (int)(int16_t)G16(0x0059CB16u));
    free(px);
    /* dazu das Zielbild des Renderers (vor der Ausgabe ins Fenster) */
    int tw, th;
    rgl_target_size(&tw, &th);
    uint32_t* t = tw > 0 && th > 0 ? malloc((size_t)tw * th * 4) : NULL;
    unsigned char* rgb = t ? malloc((size_t)tw * th * 3) : NULL;
    if (t && rgb) {
        rgl_read(t, tw);
        for (size_t i = 0; i < (size_t)tw * th; i++) {
            rgb[i * 3] = (unsigned char)(t[i] >> 16);
            rgb[i * 3 + 1] = (unsigned char)(t[i] >> 8);
            rgb[i * 3 + 2] = (unsigned char)t[i];
        }
        snprintf(name, sizeof name, "%s/tm_shot_%g_ziel.ppm", dir ? dir : ".", s);
        write_ppm(name, tw, th, rgb);
    }
    free(t);
    free(rgb);
}
