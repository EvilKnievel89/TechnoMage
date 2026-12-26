/*
 * Fenster mit OpenGL-3.3-Kontext fuer den Renderer, Linux (glwin.h): ein
 * SDL2-Fenster. Das Fenster des Spiels ist unter win32hle ein Fenster ohne
 * Bildschirm (user32.c); gezeigt wird dieses SDL-Fenster. Es entsteht beim
 * SetCooperativeLevel (wie unter Windows der WGL-Kontext), in der Groesse
 * aus TechnoMage.ini (display.c) bzw. ueber den ganzen Bildschirm.
 *
 * SDL-Ereignisse holt tm_sdl_pump: win32hle ruft ihn, wenn die Warteschlange
 * des Spiels leer ist (hle_set_pump_hook), also bei jedem PeekMessageA.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "glwin.h"
#include "display.h"
#include "win32hle.h"
#include "lin.h"
#include "guest.h"
#include "settings.h"
#include "shot.h"

static SDL_Window* g_win;
static SDL_GLContext g_gl;
static uint32_t g_hwnd;
static int g_full;
static int g_focus = 1;

SDL_Window* tm_sdl_window(void) { return g_win; }
uint32_t tm_sdl_hwnd(void) { return g_hwnd; }
int tm_sdl_focused(void) { return g_focus; }

void (*tm_sdl_input)(const SDL_Event* e);
void (*tm_sdl_tick)(void);

void tm_sdl_pump(void) {
    static unsigned n;
    if (n++ == 0 || (getenv("TM_SDL_LOG") && n % 600 == 0)) fprintf(stderr, "[sdl] Ereignisse abgeholt (%u)\n", n);
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT:
            /* Das Spiel reagiert im Level nicht auf WM_CLOSE (unter Windows
             * getestet). Wie dort (Lift-Patch 0x52F050): Einstellungen
             * schreiben, dann Ende. */
            if (g_hwnd) tm_close_window();
            hle_exit(0);
            break;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) g_focus = 1;
            if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) g_focus = 0;
            break;
        default:
            break;
        }
        if (tm_sdl_input) tm_sdl_input(&e);
    }
    if (tm_sdl_tick) tm_sdl_tick();
}

int tm_glwin_ours(uint32_t h) { return h && hle_is_window(h); }

void tm_glwin_fullscreen(uint32_t h) {
    (void)h;
    g_full = 1;
    if (g_win) SDL_SetWindowFullscreen(g_win, SDL_WINDOW_FULLSCREEN_DESKTOP);
}

void tm_glwin_window(uint32_t h) {
    (void)h;
    g_full = 0;
    if (!g_win) return;
    int w, ht;
    tm_display_output(&w, &ht);
    SDL_SetWindowFullscreen(g_win, 0);
    SDL_SetWindowSize(g_win, w, ht);
    SDL_SetWindowPosition(g_win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
}

int tm_sdl_cursor = -1;
void tm_glwin_cursor(int show) { tm_sdl_cursor = show; }

/* Fenster und Kontext; das Fenster muss schon passend zur Art des Kontexts
 * angelegt werden, darum bei jedem Versuch beides. */
static int open_gl(int es, int w, int ht, Uint32 fl) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, es ? 0 : 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, es ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    g_win = SDL_CreateWindow("TechnoMage", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, ht, fl);
    if (g_win) g_gl = SDL_GL_CreateContext(g_win);
    if (g_gl && SDL_GL_MakeCurrent(g_win, g_gl) == 0) return 1;
    fprintf(stderr, "[gl] Kein Kontext mit OpenGL %s: %s\n", es ? "ES 3.0" : "3.3 core", SDL_GetError());
    if (g_gl) SDL_GL_DeleteContext(g_gl);
    if (g_win) SDL_DestroyWindow(g_win);
    g_gl = NULL;
    g_win = NULL;
    return 0;
}

int tm_glwin_create(uint32_t h) {
    if (g_gl) return g_hwnd == h;
    int w = 640, ht = 480;
    tm_display_output(&w, &ht);
    Uint32 fl = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | (g_full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    /* OpenGL 3.3, sonst OpenGL ES 3.0 (Kleinrechner; Android hat nur das).
     * TM_GLES=1: gleich OpenGL ES (Test). */
#ifdef __ANDROID__
    int es = 1;
#else
    const char* t = getenv("TM_GLES");
    int es = t && *t == '1';
#endif
    if ((es || !open_gl(0, w, ht, fl)) && !open_gl(1, w, ht, fl)) return 0;
    g_hwnd = h;
    hle_set_pump_hook(tm_sdl_pump);
    SDL_ShowWindow(g_win);
    SDL_RaiseWindow(g_win);
    fprintf(stderr, "[sdl] Videotreiber %s, Fenster-Flags 0x%X\n", SDL_GetCurrentVideoDriver(),
            (unsigned)SDL_GetWindowFlags(g_win));
    fprintf(stderr, "[gl] SDL-Fenster %dx%d%s, OpenGL %s\n", w, ht, g_full ? " (Vollbild)" : "",
            (const char*)((const unsigned char* (*)(unsigned))SDL_GL_GetProcAddress("glGetString"))(0x1F02 /* GL_VERSION */));
    return 1;
}

rgl_getproc_t tm_glwin_getproc(void) { return SDL_GL_GetProcAddress; }

void tm_glwin_vsync(int on) {
#ifdef __ANDROID__
    /* Immer an: Ohne VSync ersetzt jedes neue Bild das wartende, und laeuft der Bildschirm mit
     * derselben Rate wie das Spiel, kommt fast keines an (NOTES "Handy ohne VSync"). */
    on = 1;
#endif
    SDL_GL_SetSwapInterval(on ? 1 : 0);
}

void tm_glwin_swap(void) {
    if (!g_win) return;
    int w, h;
    SDL_GL_GetDrawableSize(g_win, &w, &h);
    tm_shot_frame(w, h);
    SDL_GL_SwapWindow(g_win);
}

void tm_glwin_client(int* w, int* h) {
    *w = *h = 0;
    if (g_win) SDL_GL_GetDrawableSize(g_win, w, h);
}
