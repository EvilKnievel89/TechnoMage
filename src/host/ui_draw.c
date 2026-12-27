/*
 * Zeichenhilfen der neuen Menues (ui_draw.h): Rechtecke, Bilder und Text ueber
 * rgl_draw. Bilder und Schrift erzeugt scripts/make_menu.py.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dolch.h"
#include "plat.h"
#include "port.h"
#include "rgl.h"
#include "ui_draw.h"

typedef struct { int16_t x, y, w, h, ox, oy; float adv; } glyph_t;
typedef struct {
    int px, asc, desc, w, h;
    glyph_t g[256];
    int8_t kern[96][96];                 /* 1/8 Pixel */
    uint8_t* alpha;
    unsigned tex;
} font_t;

#define FONT_MAX 24
static font_t* g_font;                   /* [0] = weichgezeichnet */
static int g_fonts;
static char g_dir[1024];

static const char* const k_files[UT_N] = {
    "hintergrund", "logo", "schatten", "rad", "kern", "pfeil", "weich", "taste", "knoepfe",
};
static struct { unsigned id; int w, h, tried; } g_tex[UT_N];
static unsigned g_thumb;

static int g_W, g_H;
static float g_s;                        /* Pixel je Einheit */
static float g_z, g_a = 1.0f;

/* ------------------------------------------------------------ Stapel */
#define VMAX 6144
static rgl_vertex g_v[VMAX];
static int g_n;
static unsigned g_cur;

static int g_window;                     /* ud_begin_window */

static void flush(void) {
    if (!g_n) return;
    if (g_window)                        /* im Fenster zaehlt y von unten */
        for (int i = 0; i < g_n; i++) g_v[i].y = (float)g_H - 1.0f - g_v[i].y;
    rgl_state s;
    memset(&s, 0, sizeof s);
    s.tex = g_cur;
    s.linear_mag = s.linear_min = 1;
    s.cop = s.aop = g_cur ? RGL_OP_MODULATE : RGL_OP_ARG2;
    s.carg1 = s.aarg1 = RGL_ARG_TEXTURE;
    s.carg2 = s.aarg2 = RGL_ARG_DIFFUSE;
    s.zenable = !g_window;               /* Mauszeiger u. a. liegen schon davor */
    s.zfunc = RGL_CMP_LEQUAL;
    s.blend = 1;
    s.src = RGL_BF_SRCALPHA;
    s.dst = RGL_BF_INVSRCALPHA;
    rgl_draw(RGL_TRIANGLES, g_v, g_n, &s);
    g_n = 0;
}

static uint32_t fade(uint32_t c) {
    uint32_t a = (uint32_t)((float)(c >> 24) * g_a + 0.5f);
    return (c & 0xFFFFFFu) | (a > 255 ? 255 : a) << 24;
}

/* Viereck in Pixeln, Ecken im Uhrzeigersinn ab links oben. */
static void quad(unsigned tex, const float p[4][2], const float t[4][2], const uint32_t c[4]) {
    static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    if (tex != g_cur || g_n + 6 > VMAX) { flush(); g_cur = tex; }
    for (int i = 0; i < 6; i++) {
        int k = idx[i];
        rgl_vertex* v = &g_v[g_n++];
        v->x = p[k][0] - 0.5f;           /* Direct3D: Pixelmitten auf ganzen Zahlen */
        v->y = p[k][1] - 0.5f;
        v->z = g_z;
        v->rhw = 1.0f;
        v->color = fade(c[k]);
        v->u = t[k][0];
        v->v = t[k][1];
    }
}

static void box(unsigned tex, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
                uint32_t left, uint32_t right) {
    const float p[4][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    const float t[4][2] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
    const uint32_t c[4] = { left, right, right, left };
    quad(tex, p, t, c);
}

/* ------------------------------------------------------------ Dateien */

static FILE* open_file(const char* name) {
    char path[1100];
    snprintf(path, sizeof path, "%s\\%s", g_dir, name);
    return tm_plat_fopen(path, "rb");
}

/* TGA unkomprimiert, 24 oder 32 Bit, oben links beginnend (make_menu.py). */
static uint32_t* load_tga(const char* base, int* w, int* h) {
    char name[64];
    uint8_t hdr[18];
    uint32_t* px = NULL;
    snprintf(name, sizeof name, "%s.tga", base);
    FILE* f = open_file(name);
    if (!f) return NULL;
    if (fread(hdr, 1, 18, f) == 18 && hdr[2] == 2 && (hdr[16] == 32 || hdr[16] == 24) && (hdr[17] & 0x20)) {
        *w = hdr[12] | hdr[13] << 8;
        *h = hdr[14] | hdr[15] << 8;
        size_t n = (size_t)*w * *h, bpp = hdr[16] / 8u;
        uint8_t* raw = n && *w <= 4096 && *h <= 4096 ? malloc(n * bpp) : NULL;
        fseek(f, 18 + hdr[0], SEEK_SET);
        if (raw && fread(raw, bpp, n, f) == n && (px = malloc(n * 4)) != NULL)
            for (size_t i = 0; i < n; i++) {
                const uint8_t* p = raw + i * bpp;
                px[i] = (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 |
                        (bpp == 4 ? (uint32_t)p[3] : 255u) << 24;
            }
        free(raw);
    }
    fclose(f);
    return px;
}

/* Halbieren (Mittel aus 2x2, nach Deckkraft gewichtet), solange das Bild
 * mehr als doppelt so gross ist wie gebraucht: die Texturen haben keine
 * Verkleinerungsstufen und wuerden sonst flimmern. */
static void halve(uint32_t* px, int* w, int* h) {
    int nw = *w / 2, nh = *h / 2;
    for (int y = 0; y < nh; y++)
        for (int x = 0; x < nw; x++) {
            const uint32_t q[4] = { px[2 * y * *w + 2 * x], px[2 * y * *w + 2 * x + 1],
                                    px[(2 * y + 1) * *w + 2 * x], px[(2 * y + 1) * *w + 2 * x + 1] };
            uint32_t a = 0, c[3] = { 0, 0, 0 };
            for (int k = 0; k < 4; k++) {
                uint32_t ak = q[k] >> 24;
                a += ak;
                for (int j = 0; j < 3; j++) c[j] += ((q[k] >> (8 * j)) & 255u) * ak;
            }
            uint32_t o = ((a + 2) / 4) << 24;
            for (int j = 0; j < 3 && a; j++) o |= ((c[j] + a / 2) / a) << (8 * j);
            px[y * nw + x] = o;
        }
    *w = nw;
    *h = nh;
}

static unsigned texture(int t, float want_px) {
    if (!g_tex[t].tried) {
        g_tex[t].tried = 1;
        int w = 0, h = 0;
        uint32_t* px = load_tga(k_files[t], &w, &h);
        if (px) {
            while (want_px > 1.0f && (float)w >= 2.0f * want_px && w > 32) halve(px, &w, &h);
            g_tex[t].id = rgl_tex_new();
            rgl_tex_upload(g_tex[t].id, w, h, px);
            g_tex[t].w = w;
            g_tex[t].h = h;
            free(px);
        } else {
            fprintf(stderr, "[menue] %s.tga nicht lesbar\n", k_files[t]);
        }
    }
    return g_tex[t].id;
}

static int load_font(void) {
    FILE* f = open_file("schrift.bin");
    char magic[4];
    uint32_t n = 0;
    int ok = 0;
    if (!f) return 0;
    if (fread(magic, 1, 4, f) == 4 && !memcmp(magic, "TMF1", 4) && fread(&n, 4, 1, f) == 1 && n >= 2 && n <= FONT_MAX &&
        (g_font = calloc(n, sizeof *g_font)) != NULL) {
        ok = 1;
        for (uint32_t i = 0; i < n && ok; i++) {
            font_t* o = &g_font[i];
            int32_t hd[5];
            ok = fread(hd, 4, 5, f) == 5 && hd[0] > 0 && hd[3] > 0 && hd[3] <= 4096 && hd[4] > 0 && hd[4] <= 4096;
            if (!ok) break;
            o->px = hd[0], o->asc = hd[1], o->desc = hd[2], o->w = hd[3], o->h = hd[4];
            size_t px = (size_t)o->w * o->h;
            ok = fread(o->g, sizeof(glyph_t), 256, f) == 256 && fread(o->kern, 1, sizeof o->kern, f) == sizeof o->kern &&
                 (o->alpha = malloc(px)) != NULL && fread(o->alpha, 1, px, f) == px;
        }
        g_fonts = ok ? (int)n : 0;
    }
    fclose(f);
    return ok;
}

int ud_init(const char* dir) {
    snprintf(g_dir, sizeof g_dir, "%s", dir);
    for (int i = 0; i < UT_PADS; i++) {   /* knoepfe.tga darf fehlen: dann Tastatur-Hinweise */
        char name[64];
        snprintf(name, sizeof name, "%s.tga", k_files[i]);
        FILE* f = open_file(name);
        if (!f) return 0;
        fclose(f);
    }
    return load_font();
}

/* ------------------------------------------------------------ Bild */

static void size(void) {
    rgl_target_size(&g_W, &g_H);
    g_s = (float)g_H / 1080.0f;
}

void ud_begin(float z) {
    size();
    g_z = z;
    g_a = 1.0f;
    g_n = 0;
    g_cur = 0;
}

void ud_begin_window(int w, int h) {
    rgl_window(w, h);
    ud_begin(0.0f);
    g_window = 1;
}

void ud_end(void) {
    flush();
    if (!g_window) return;
    g_window = 0;
    rgl_window(0, 0);
    size();                              /* ud_width gilt wieder fuers Bild: danach rechnen die Menues die Maus um */
}

float ud_width(void) {
    if (!g_H) rgl_target_size(&g_W, &g_H);
    return g_H ? (float)g_W * 1080.0f / (float)g_H : 1920.0f;
}

void ud_alpha(float a) { g_a = a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a; }

/* Kanten auf ganze Pixel, mindestens 1 Pixel breit */
static void snap(float x, float w, float* a, float* b) {
    *a = floorf(x * g_s + 0.5f);
    *b = floorf((x + w) * g_s + 0.5f);
    if (*b < *a + 1.0f) *b = *a + 1.0f;
}

void ud_grad(float x, float y, float w, float h, uint32_t left, uint32_t right) {
    float x0, x1, y0, y1;
    snap(x, w, &x0, &x1);
    snap(y, h, &y0, &y1);
    box(0, x0, y0, x1, y1, 0, 0, 0, 0, left, right);
}

void ud_rect(float x, float y, float w, float h, uint32_t c) { ud_grad(x, y, w, h, c, c); }

void ud_frame(float x, float y, float w, float h, float t, uint32_t c) {
    ud_rect(x, y, w, t, c);
    ud_rect(x, y + h - t, w, t, c);
    ud_rect(x, y + t, t, h - 2 * t, c);
    ud_rect(x + w - t, y + t, t, h - 2 * t, c);
}

void ud_image(int t, float x, float y, float w, float h, uint32_t c) {
    unsigned id = texture(t, w * g_s);
    if (!id) return;
    float iu = 0.5f / (float)g_tex[t].w, iv = 0.5f / (float)g_tex[t].h;
    box(id, x * g_s, y * g_s, (x + w) * g_s, (y + h) * g_s, iu, iv, 1.0f - iu, 1.0f - iv, c, c);
}

void ud_image_rot(int t, float cx, float cy, float w, float h, float angle, uint32_t c) {
    unsigned id = texture(t, w * g_s);
    if (!id) return;
    float iu = 0.5f / (float)g_tex[t].w, iv = 0.5f / (float)g_tex[t].h;
    float co = cosf(angle), si = sinf(angle);
    const float d[4][2] = { { -.5f, -.5f }, { .5f, -.5f }, { .5f, .5f }, { -.5f, .5f } };
    float p[4][2];
    for (int k = 0; k < 4; k++) {
        float dx = d[k][0] * w, dy = d[k][1] * h;
        p[k][0] = (cx + dx * co - dy * si) * g_s;
        p[k][1] = (cy + dx * si + dy * co) * g_s;
    }
    const float uv[4][2] = { { iu, iv }, { 1 - iu, iv }, { 1 - iu, 1 - iv }, { iu, 1 - iv } };
    const uint32_t cc[4] = { c, c, c, c };
    quad(id, p, uv, cc);
}

int ud_dagger(float cx, float cy, float h, float turn, uint32_t c) {
    static unsigned tex;
    int w, hh;
    const uint32_t* px = tm_dolch_render(h * g_s, turn, &w, &hh);
    if (!px) return 0;
    if (!tex) tex = rgl_tex_new();
    if (g_cur == tex) flush();
    rgl_tex_upload(tex, w, hh, px);
    float x = floorf(cx * g_s - (float)w * 0.5f + 0.5f), y = floorf(cy * g_s - (float)hh * 0.5f + 0.5f);
    box(tex, x, y, x + (float)w, y + (float)hh, 0, 0, 1, 1, c, c);
    return 1;
}

/* Neun Felder: Ecken (Viertel des Bilds) behalten ihre Groesse edge. */
void ud_nine(int t, float x, float y, float w, float h, float edge, uint32_t c) {
    unsigned id = texture(t, 0);
    if (!id) return;
    const float px[4] = { x, x + edge, x + w - edge, x + w }, py[4] = { y, y + edge, y + h - edge, y + h };
    const float q = t == UT_SOFT ? 0.5f : 0.25f;
    const float uv[4] = { 0.004f, q, 1.0f - q, 0.996f };
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            box(id, px[i] * g_s, py[j] * g_s, px[i + 1] * g_s, py[j + 1] * g_s, uv[i], uv[j], uv[i + 1], uv[j + 1], c, c);
}

/* Bildtafel (scripts/make_knoepfe.py): 7 x 4 Zellen zu 29 x 21, Knoepfe links
 * oben in der Zelle, runde nur 21 breit. */
#define PAD_WIDE 0x23F0u                 /* LB RB LT RT Back Start Touchpad */

float ud_button_width(int k, float h) {
    if (!texture(UT_PADS, 7.0f * 29.0f / 21.0f * h * g_s)) return 0;
    return h * (PAD_WIDE >> k & 1u ? 29.0f / 21.0f : 1.0f);
}

void ud_button(int ps, int k, float x, float y, float h) {
    float w = ud_button_width(k, h);
    if (w <= 0) return;
    float u = (float)(k % 7) / 7.0f, v = (float)((ps ? 2 : 0) + k / 7) / 4.0f;
    box(g_tex[UT_PADS].id, x * g_s, y * g_s, (x + w) * g_s, (y + h) * g_s, u, v, u + w / h * 21.0f / 29.0f / 7.0f, v + 0.25f,
        0xFFFFFFFFu, 0xFFFFFFFFu);
}

void ud_cover(int t) {
    unsigned id = texture(t, (float)g_W);
    if (!id) return;
    float k = (float)g_W / (float)g_tex[t].w, k2 = (float)g_H / (float)g_tex[t].h;
    if (k2 > k) k = k2;
    float w = (float)g_tex[t].w * k, h = (float)g_tex[t].h * k;
    float u = ((w - (float)g_W) * 0.5f + 0.5f) / w, v = ((h - (float)g_H) * 0.5f + 0.5f) / h;
    box(id, 0, 0, (float)g_W, (float)g_H, u, v, 1.0f - u, 1.0f - v, 0xFFFFFFFFu, 0xFFFFFFFFu);
}

void ud_thumb_set(const uint8_t* p) {
    static uint32_t px[160 * 120];
    for (int i = 0; i < 160 * 120; i++) {
        uint32_t r = p[i] >> 5, g = (p[i] >> 2) & 7u, b = p[i] & 3u;
        px[i] = 0xFF000000u | (r * 255u / 7u) << 16 | (g * 255u / 7u) << 8 | b * 85u;
    }
    if (!g_thumb) g_thumb = rgl_tex_new();
    if (g_cur == g_thumb) flush();
    rgl_tex_upload(g_thumb, 160, 120, px);
}

void ud_thumb(float x, float y, float w, float h) {
    if (g_thumb)
        box(g_thumb, x * g_s, y * g_s, (x + w) * g_s, (y + h) * g_s, .5f / 160, .5f / 120, 1 - .5f / 160, 1 - .5f / 120,
            0xFFFFFFFFu, 0xFFFFFFFFu);
}

/* ------------------------------------------------------------ Text */

static unsigned font_tex(font_t* f) {
    if (!f->tex) {
        size_t n = (size_t)f->w * f->h;
        uint32_t* px = malloc(n * 4);
        if (!px) return 0;
        for (size_t i = 0; i < n; i++) px[i] = 0xFFFFFFu | (uint32_t)f->alpha[i] << 24;
        f->tex = rgl_tex_new();
        rgl_tex_upload(f->tex, f->w, f->h, px);
        free(px);
    }
    return f->tex;
}

/* Kleinste Groesse, die nicht vergroessert werden muss */
static font_t* pick(float px) {
    for (int i = 1; i < g_fonts; i++)
        if ((float)g_font[i].px >= px * 0.97f) return &g_font[i];
    return &g_font[g_fonts - 1];
}

static float kerning(const font_t* f, int a, int b) {
    return a >= 32 && a < 128 && b >= 32 && b < 128 ? (float)f->kern[a - 32][b - 32] / 8.0f : 0.0f;
}

static float width_px(const font_t* f, const char* s) {
    float w = 0;
    for (const uint8_t* p = (const uint8_t*)s; *p; p++) w += f->g[*p].adv + (p[1] ? kerning(f, p[0], p[1]) : 0.0f);
    return w;
}

float ud_text_width(const char* s, float size) {
    const font_t* f = &g_font[g_fonts - 1];
    return width_px(f, s) * size / (float)f->px;
}

static void run(font_t* f, const char* s, float x, float y, float line, float size, uint32_t c, int align) {
    float px = size * g_s, k = px / (float)f->px;
    /* Vorschub immer aus der groessten Fassung, damit Text und Schein deckungsgleich bleiben */
    const font_t* m = &g_font[g_fonts - 1];
    float mk = px / (float)m->px;
    float cx = x * g_s;
    if (align != UD_LEFT) cx -= width_px(m, s) * mk * (align == UD_CENTER ? 0.5f : 1.0f);
    float a = (float)m->asc * mk, d = (float)m->desc * mk;
    float base = floorf(y * g_s + (line * g_s - (a + d)) * 0.5f + a + 0.5f);
    unsigned tex = font_tex(f);
    int exact = k > 0.99f && k < 1.01f;
    if (exact) k = 1.0f;
    for (const uint8_t* p = (const uint8_t*)s; *p; p++) {
        const glyph_t* g = &f->g[*p];
        if (g->w) {
            float gx = (exact ? floorf(cx + 0.5f) : cx) + (float)g->ox * k, gy = base + (float)g->oy * k;
            box(tex, gx, gy, gx + (float)g->w * k, gy + (float)g->h * k, (float)g->x / (float)f->w, (float)g->y / (float)f->h,
                (float)(g->x + g->w) / (float)f->w, (float)(g->y + g->h) / (float)f->h, c, c);
        }
        cx += (m->g[*p].adv + (p[1] ? kerning(m, p[0], p[1]) : 0.0f)) * mk;
    }
}

float ud_text(const char* s, float x, float y, float line, float size, uint32_t c, int align, float max) {
    float w = ud_text_width(s, size);
    if (max > 0 && w > max) { size *= max / w; w = max; }
    run(pick(size * g_s), s, x, y, line, size, c, align);
    return w;
}

void ud_glow(const char* s, float x, float y, float line, float size, uint32_t c, int align) {
    run(&g_font[0], s, x, y, line, size, c, align);
}
