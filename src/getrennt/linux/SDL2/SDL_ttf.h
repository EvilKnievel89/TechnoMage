/*
 * Ersatz fuer SDL2_ttf: win32hle bindet es fuer Text ueber GDI ein. TechnoMage
 * zeichnet seine Texte selbst und importiert keine GDI-Textfunktion. Ohne die
 * echte Bibliothek braucht das Spiel weder SDL2_ttf noch FreeType und HarfBuzz.
 * Verhalten: Es gibt keine Schriften.
 */
#ifndef TM_KEINE_SDL_TTF_H
#define TM_KEINE_SDL_TTF_H
#include <SDL2/SDL.h>

typedef struct TTF_Font TTF_Font;
enum { TTF_HINTING_NORMAL = 0, TTF_HINTING_MONO = 2, TTF_STYLE_ITALIC = 2, TTF_STYLE_UNDERLINE = 4 };

static inline int TTF_Init(void) { return -1; }
static inline int TTF_WasInit(void) { return 0; }
static inline const char* TTF_GetError(void) { return "ohne SDL2_ttf gebaut"; }
static inline TTF_Font* TTF_OpenFont(const char* p, int n) { (void)p, (void)n; return NULL; }
static inline TTF_Font* TTF_OpenFontRW(SDL_RWops* r, int zu, int n) { (void)n; if (zu && r) SDL_RWclose(r); return NULL; }
static inline void TTF_CloseFont(TTF_Font* f) { (void)f; }
static inline const char* TTF_FontFaceFamilyName(const TTF_Font* f) { (void)f; return NULL; }
static inline int TTF_FontHeight(const TTF_Font* f) { (void)f; return 0; }
static inline int TTF_FontAscent(const TTF_Font* f) { (void)f; return 0; }
static inline int TTF_FontDescent(const TTF_Font* f) { (void)f; return 0; }
static inline void TTF_SetFontHinting(TTF_Font* f, int h) { (void)f, (void)h; }
static inline void TTF_SetFontKerning(TTF_Font* f, int k) { (void)f, (void)k; }
static inline void TTF_SetFontStyle(TTF_Font* f, int s) { (void)f, (void)s; }
static inline int TTF_SizeText(TTF_Font* f, const char* s, int* w, int* h) {
    (void)f, (void)s;
    if (w) *w = 0;
    if (h) *h = 0;
    return -1;
}
static inline int TTF_SizeUTF8(TTF_Font* f, const char* s, int* w, int* h) { return TTF_SizeText(f, s, w, h); }
static inline int TTF_GlyphMetrics(TTF_Font* f, Uint16 c, int* a, int* b, int* d, int* e, int* v) {
    (void)f, (void)c, (void)a, (void)b, (void)d, (void)e, (void)v;
    return -1;
}
static inline SDL_Surface* TTF_RenderText_Solid(TTF_Font* f, const char* s, SDL_Color c) { (void)f, (void)s, (void)c; return NULL; }
static inline SDL_Surface* TTF_RenderText_Blended(TTF_Font* f, const char* s, SDL_Color c) { (void)f, (void)s, (void)c; return NULL; }
static inline SDL_Surface* TTF_RenderUTF8_Blended(TTF_Font* f, const char* s, SDL_Color c) { (void)f, (void)s, (void)c; return NULL; }
#endif
