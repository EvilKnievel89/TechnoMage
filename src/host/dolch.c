/*
 * Drehender Dolch als Menuemarkierung (dolch.h).
 *
 * Das Bild LOGO zeigt den Dolch nur von vorn. Die Dicke kommt aus dem Abstand
 * zum Rand: Klingen laufen als Grat zu, Griff und Parierstange sind rund. Eine
 * Vorder- und eine Rueckseite tragen dasselbe Bild und treffen sich am Rand.
 * Gezeichnet wird hier in Software mit 3 x 3 Proben je Bildpunkt: Der Dolch ist
 * im Menue nur rund 90 Punkte hoch, und von der Seite gesehen wuerde eine
 * verkleinerte Textur ohne Verkleinerungsstufen flimmern.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dolch.h"
#include "plat.h"

#define PAGE   256
#define EDGE   4                         /* leerer Rand um das Bild */
#define STEP   3                         /* Maschenweite des Koerpers in Bildpunkten */
#define SMAX   (PAGE + 2 * EDGE)
#define GMAX   (SMAX / STEP + 2)
#define SS     3

enum { CR, CG, CB, CGLOW, CSHINE, CDIST, CN };   /* Farbe, Glut, Glanz, Abstand zum Rand (innen > 0) */
typedef float texel_t[CN];
typedef struct { float x, y, z, u, v, nx, ny, nz; } point_t;
typedef struct { float x, y, z, u, v, diff, spec, rim; } corner_t;

static char g_file[1100];
static int g_state;                      /* 0 noch nicht geladen, 1 da, -1 fehlt */
static float g_steel = 0.55f;            /* Aufhellung des Stahls */
static int g_tw, g_th, g_gw, g_gh;
static texel_t* g_tex;
static point_t* g_grid;                  /* [2 Seiten][g_gh][g_gw] */
static uint8_t* g_used;                  /* Masche beruehrt den Dolch */

static float lo(float a, float b) { return a < b ? a : b; }
static float hi(float a, float b) { return a > b ? a : b; }
static float clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }

/* ------------------------------------------------------------ Laden */

/* Bild LOGO aus der TPL (Aufbau wie in scripts/hdtex.py): n Seiten zu 8 Bit,
 * n Seiten ARGB1555, danach die Namen und je 12 Byte Ort und Groesse. */
static uint16_t* load_logo(int* w, int* h) {
    static const char name[] = "LOGO";
    uint8_t* d = NULL;
    uint16_t* px = NULL;
    FILE* f = tm_plat_fopen(g_file, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size > 0x800 && size < 0x4000000 && (d = malloc((size_t)size)) != NULL && fread(d, 1, (size_t)size, f) == (size_t)size) {
        int32_t n, count, bytes;
        memcpy(&n, d, 4);
        int64_t at = 0x800 + (int64_t)n * PAGE * PAGE * 3;
        if (n > 0 && n < 256 && at + 8 <= size) {
            memcpy(&count, d + at, 4);
            memcpy(&bytes, d + at + 4, 4);
            int64_t e = at + 8, rec = e + bytes;
            if (count > 0 && count < 65536 && bytes > 0 && rec + 12 * (int64_t)count <= size)
                for (int i = 0; i < count && e < rec && d[e] && e + d[e] <= rec; e += d[e], i++) {
                    if (d[e] < sizeof name || memcmp(d + e + 1, name, sizeof name - 1) || (d[e] > sizeof name && d[e + sizeof name])) continue;
                    const uint8_t* r = d + rec + 12 * i;
                    int page = r[4] + r[5], u = r[7], v = r[8];
                    *w = r[9] ? r[9] : PAGE;
                    *h = r[10] ? r[10] : PAGE;
                    if (page >= n || u + *w > PAGE || v + *h > PAGE) break;
                    const uint8_t* s = d + 0x800 + (size_t)n * PAGE * PAGE + (size_t)page * PAGE * PAGE * 2;
                    if ((px = malloc((size_t)*w * *h * 2)) != NULL)
                        for (int y = 0; y < *h; y++) memcpy(px + y * *w, s + ((size_t)(v + y) * PAGE + u) * 2, (size_t)*w * 2);
                    break;
                }
        }
    }
    free(d);
    fclose(f);
    return px;
}

/* halbe Dicke an jedem Bildpunkt; Masse gelten fuer das Bild mit 243 Zeilen */
static void heights(float* ht, float* tmp) {
    float cx = (float)g_tw * 0.5f;
    for (int y = 0; y < g_th; y++)
        for (int x = 0; x < g_tw; x++) {
            float d = hi(0.0f, g_tex[y * g_tw + x][CDIST]), blade = clamp01(((float)y - 95.0f) / 30.0f), m = lo(d, 12.0f);
            float t = sqrtf(m * (24.0f - m)) * 0.72f * (1 - blade) + d * 0.55f * blade;
            float r = hypotf((float)x - cx, ((float)y - 88.0f) * 0.9f);        /* Knauf der Parierstange */
            if (y < 104 && r < 22.0f) t += 3.0f * (1.0f - r / 22.0f) * clamp01(d / 3.0f);
            ht[y * g_tw + x] = t;
        }
    for (int k = 0; k < 2; k++) {
        memcpy(tmp, ht, (size_t)g_tw * g_th * sizeof *ht);
        for (int y = 1; y < g_th - 1; y++)
            for (int x = 1; x < g_tw - 1; x++) {
                const float* t = tmp + y * g_tw + x;
                ht[y * g_tw + x] = g_tex[y * g_tw + x][CDIST] <= 0 ? 0 : (t[0] * 4 + t[-1] + t[1] + t[-g_tw] + t[g_tw]) / 8;
            }
    }
}

static float height_at(const float* ht, float u, float v) {
    u = hi(0.0f, lo((float)g_tw - 1.001f, u - 0.5f));
    v = hi(0.0f, lo((float)g_th - 1.001f, v - 0.5f));
    int x = (int)u, y = (int)v;
    const float* t = ht + y * g_tw + x;
    u -= (float)x, v -= (float)y;
    return (t[0] * (1 - u) + t[1] * u) * (1 - v) + (t[g_tw] * (1 - u) + t[g_tw + 1] * u) * v;
}

static int build(void) {
    int w = 0, h = 0;
    uint16_t* px = load_logo(&w, &h);
    if (!px) return 0;
    g_tw = w + 2 * EDGE;
    g_th = h + 2 * EDGE;
    g_gw = (g_tw - 1) / STEP + 1;
    g_gh = (g_th - 1) / STEP + 1;
    size_t n = (size_t)g_tw * g_th;
    uint8_t* in = calloc(n, 1);
    float *ht = malloc(n * sizeof *ht), *tmp = malloc(n * sizeof *tmp);
    g_tex = malloc(n * sizeof *g_tex);
    g_grid = malloc((size_t)g_gw * g_gh * 2 * sizeof *g_grid);
    g_used = calloc((size_t)g_gw * g_gh, 1);
    int ok = in && ht && tmp && g_tex && g_grid && g_used;
    if (ok) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) in[(y + EDGE) * g_tw + x + EDGE] = px[y * w + x] >> 15;
        for (int y = 0; y < g_th; y++)
            for (int x = 0; x < g_tw; x++) {
                /* naechster Punkt der anderen Seite, Ring fuer Ring */
                int me = in[y * g_tw + x], bx = x, by = y, best = 1 << 30, reach = me ? 64 : 8;
                for (int r = 1; r <= reach && r * r < best; r++)
                    for (int j = -r; j <= r; j++)
                        for (int i = -r; i <= r; i += (j == -r || j == r) ? 1 : 2 * r) {
                            int qx = x + i, qy = y + j, d = i * i + j * j;
                            if (d < best && qx >= 0 && qy >= 0 && qx < g_tw && qy < g_th && in[qy * g_tw + qx] != me) best = d, bx = qx, by = qy;
                        }
                float dist = best == 1 << 30 ? (float)reach : sqrtf((float)best);
                texel_t* t = &g_tex[y * g_tw + x];
                (*t)[CDIST] = me ? dist - 0.5f : 0.5f - dist;
                if (me) bx = x, by = y;       /* aussen: Farbe von zwei Punkten weiter innen */
                else if (best != 1 << 30) {
                    int qx = bx + (int)((float)(bx - x) * 2 / dist), qy = by + (int)((float)(by - y) * 2 / dist);
                    if (qx >= 0 && qy >= 0 && qx < g_tw && qy < g_th && in[qy * g_tw + qx]) bx = qx, by = qy;
                }
                float c[3] = { 0, 0, 0 };
                if (in[by * g_tw + bx]) {
                    uint16_t p = px[(by - EDGE) * w + bx - EDGE];
                    for (int k = 0; k < 3; k++) c[k] = (float)(p >> (10 - 5 * k) & 31) / 31.0f;
                }
                static const float steel[3] = { 0.30f, 0.34f, 0.42f };
                float glow = clamp01((c[0] - c[2] * 1.25f) * 2.6f);
                (*t)[CGLOW] = glow;
                (*t)[CSHINE] = 0.10f + 0.35f * (0.3f * c[0] + 0.6f * c[1] + 0.1f * c[2]) + 0.12f * g_steel;
                for (int k = 0; k < 3; k++) (*t)[CR + k] = c[k] * (1 + 1.1f * g_steel * (1 - glow)) + 0.2f * g_steel * (1 - glow) * steel[k];
            }
        heights(ht, tmp);
        for (int side = 0; side < 2; side++)
            for (int j = 0; j < g_gh; j++)
                for (int i = 0; i < g_gw; i++) {
                    float x = (float)(i * STEP), y = (float)(j * STEP), s = side ? -1.0f : 1.0f;
                    float hx = height_at(ht, x + 1, y) - height_at(ht, x - 1, y), hy = height_at(ht, x, y + 1) - height_at(ht, x, y - 1);
                    float l = sqrtf(hx * hx + hy * hy + 4.0f);
                    point_t p = { x - (float)g_tw * 0.5f, y - (float)g_th * 0.5f, s * height_at(ht, x, y), x, y, -hx / l, -hy / l, s * 2.0f / l };
                    g_grid[(side * g_gh + j) * g_gw + i] = p;
                }
        for (int j = 0; j + 1 < g_gh; j++)
            for (int i = 0; i + 1 < g_gw; i++)
                for (int y = j * STEP; y <= (j + 1) * STEP && y < g_th; y++)
                    for (int x = i * STEP; x <= (i + 1) * STEP && x < g_tw; x++)
                        if (g_tex[y * g_tw + x][CDIST] > -1.5f) g_used[j * g_gw + i] = 1;
    }
    free(px);
    free(in);
    free(ht);
    free(tmp);
    return ok;
}

void tm_dolch_init(const char* game_dir, int original) {
    snprintf(g_file, sizeof g_file, "%s\\Gfx\\Hi\\TM_SM.TPL", game_dir);
    g_steel = original ? 0.0f : 0.55f;
}

/* ------------------------------------------------------------ Zeichnen */

static int g_w, g_h;                     /* Bild in Punkten */
static float *g_z, *g_col;               /* je Probe: Tiefe, Farbe (3) */
static uint32_t* g_out;
static uint8_t *g_sh, *g_tmp;

static int buffers(int w, int h) {
    if (w == g_w && h == g_h) return 1;
    size_t n = (size_t)w * h;
    free(g_z), free(g_col), free(g_out), free(g_sh), free(g_tmp);
    g_z = malloc(n * SS * SS * sizeof *g_z);
    g_col = malloc(n * SS * SS * 3 * sizeof *g_col);
    g_out = malloc(n * sizeof *g_out);
    g_sh = malloc(n);
    g_tmp = malloc(n);
    int ok = g_z && g_col && g_out && g_sh && g_tmp;
    g_w = ok ? w : 0;
    g_h = ok ? h : 0;
    return ok;
}

static void triangle(const corner_t* a, const corner_t* b, const corner_t* c) {
    float ar = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
    if (ar < 1e-5f) return;              /* Rueckseite */
    int w = g_w * SS, h = g_h * SS;
    int x0 = (int)hi(0, lo(a->x, lo(b->x, c->x))), x1 = (int)lo((float)(w - 1), hi(a->x, hi(b->x, c->x)));
    int y0 = (int)hi(0, lo(a->y, lo(b->y, c->y))), y1 = (int)lo((float)(h - 1), hi(a->y, hi(b->y, c->y)));
    float inv = 1.0f / ar;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float px = (float)x + 0.5f - a->x, py = (float)y + 0.5f - a->y;
            float k1 = (px * (c->y - a->y) - (c->x - a->x) * py) * inv, k2 = ((b->x - a->x) * py - px * (b->y - a->y)) * inv, k0 = 1 - k1 - k2;
            if (k0 < -1e-4f || k1 < -1e-4f || k2 < -1e-4f) continue;
#define MIX(f) (k0 * a->f + k1 * b->f + k2 * c->f)
            float z = MIX(z);
            size_t at = (size_t)y * w + x;
            if (z <= g_z[at]) continue;
            /* Bildpunkt (u, v) aus seinen vier Nachbarn; zuerst nur der Umriss */
            float u = hi(0.0f, lo((float)g_tw - 1.001f, MIX(u) - 0.5f)), v = hi(0.0f, lo((float)g_th - 1.001f, MIX(v) - 0.5f));
            int tx = (int)u, ty = (int)v;
            const float *t0 = g_tex[ty * g_tw + tx], *t1 = t0 + g_tw * CN;
            u -= (float)tx, v -= (float)ty;
            float w3 = u * v, w1 = u - w3, w2 = v - w3, w0 = 1 - u - w2;
#define TEX(c) (w0 * t0[c] + w1 * t0[CN + (c)] + w2 * t1[c] + w3 * t1[CN + (c)])
            if (TEX(CDIST) < 0.1f) continue;
            g_z[at] = z;
            float glow = TEX(CGLOW), diff = MIX(diff), shine = MIX(spec) * TEX(CSHINE);
            float light = (1 - glow) * (0.62f + 0.75f * diff) + glow * (0.88f + 0.26f * diff);
            float rim = MIX(rim) * (1 - glow) * (0.125f + 0.25f * g_steel);
            float* o = g_col + at * 3;
            o[0] = clamp01(TEX(CR) * light + shine * 0.93f + rim * 0.30f);
            o[1] = clamp01(TEX(CG) * light + shine * 0.93f + rim * 0.34f);
            o[2] = clamp01(TEX(CB) * light + shine + rim * 0.42f);
#undef TEX
#undef MIX
        }
}

/* gleitendes Mittel ueber 2 r + 1 Punkte, Zeilen (dx = 1) oder Spalten */
static void blur(const uint8_t* in, uint8_t* out, int n, int lines, int dx, int dy, int r) {
    for (int l = 0; l < lines; l++) {
        const uint8_t* s = in + l * dy;
        int sum = 0;
        for (int i = 0; i < r && i < n; i++) sum += s[i * dx];
        for (int i = 0; i < n; i++) {
            if (i + r < n) sum += s[(i + r) * dx];
            if (i - r - 1 >= 0) sum -= s[(i - r - 1) * dx];
            out[l * dy + i * dx] = (uint8_t)(sum / (2 * r + 1));
        }
    }
}

const uint32_t* tm_dolch_render(float height, float turn, int* w, int* h) {
    static corner_t c[2 * GMAX * GMAX];
    if (!g_state) {
        g_state = build() ? 1 : -1;
        if (g_state < 0) fprintf(stderr, "[menue] Bild LOGO in %s nicht lesbar, Zahnrad statt Dolch\n", g_file);
    }
    if (g_state < 0 || height < 4.0f) return NULL;
    float s = height / (float)(g_th - 2 * EDGE), pad = height * 0.14f;     /* Punkte je Bildpunkt; Platz fuer den Schatten */
    int r = (int)(height * 0.035f + 0.5f);
    if (r < 1) r = 1;
    if (!buffers((int)((float)(g_tw - 2 * EDGE) * s * 1.05f + 2 * pad) | 1, (int)(height + 2 * pad) | 1)) return NULL;
    size_t n = (size_t)g_w * g_h;
    for (size_t i = 0; i < n * SS * SS; i++) g_z[i] = -1e9f;

    float ct = cosf(turn), st = sinf(turn), cl = cosf(0.12f), sl = sinf(0.12f);   /* leicht von oben gesehen */
    int half = g_gw * g_gh;
    for (int i = 0; i < 2 * half; i++) {
        const point_t* p = &g_grid[i];
        float x = p->x * ct + p->z * st, z = p->z * ct - p->x * st, y = p->y * cl + z * sl;
        z = z * cl - p->y * sl;
        float k = 800.0f / (800.0f - z) * s * SS;
        float nx = p->nx * ct + p->nz * st, nz = p->nz * ct - p->nx * st, ny = p->ny * cl + nz * sl;
        nz = nz * cl - p->ny * sl;
        float shine = clamp01(-0.28f * nx - 0.32f * ny + 0.905f * nz), rim = clamp01(1 - fabsf(nz));
        shine *= shine, shine *= shine, shine *= shine;      /* hoch 24 */
        corner_t o = { (float)(g_w * SS) * 0.5f + x * k, (float)(g_h * SS) * 0.5f + y * k, z, p->u, p->v,
                       clamp01(-0.50f * nx - 0.58f * ny + 0.64f * nz), shine * shine * shine, rim * rim };
        c[i] = o;
    }
    for (int j = 0; j + 1 < g_gh; j++)
        for (int i = 0; i + 1 < g_gw; i++) {
            if (!g_used[j * g_gw + i]) continue;
            const corner_t *a = &c[j * g_gw + i], *b = a + half;
            triangle(a, a + 1, a + g_gw + 1);
            triangle(a, a + g_gw + 1, a + g_gw);
            triangle(b, b + g_gw + 1, b + 1);
            triangle(b, b + g_gw, b + g_gw + 1);
        }

    for (int y = 0; y < g_h; y++)
        for (int x = 0; x < g_w; x++) {
            float t[3] = { 0, 0, 0 };
            int k = 0;
            for (int j = 0; j < SS; j++)
                for (int i = 0; i < SS; i++) {
                    size_t at = (size_t)(y * SS + j) * g_w * SS + x * SS + i;
                    if (g_z[at] < -1e8f) continue;
                    k++;
                    for (int e = 0; e < 3; e++) t[e] += g_col[at * 3 + e];
                }
            uint32_t o = (uint32_t)(k * 255 / (SS * SS));
            g_sh[y * g_w + x] = (uint8_t)o;
            o <<= 24;
            for (int e = 0; e < 3 && k; e++) o |= (uint32_t)(t[e] / (float)k * 255.0f + 0.5f) << (16 - 8 * e);
            g_out[y * g_w + x] = o;
        }
    for (int k = 0; k < 2; k++) {
        blur(g_sh, g_tmp, g_w, g_h, 1, g_w, r);
        blur(g_tmp, g_sh, g_h, g_w, g_w, 1, r);
    }
    for (size_t i = 0; i < n; i++) {     /* Dolch ueber schwarzem Schatten */
        uint32_t p = g_out[i], a = p >> 24, b = g_sh[i] * 3u / 4u, o = a + b * (255u - a) / 255u;
        if (a == 255 || !o) continue;
        uint32_t q = o << 24;
        for (int e = 0; e < 24; e += 8) q |= (p >> e & 255u) * a / o << e;
        g_out[i] = q;
    }
    *w = g_w;
    *h = g_h;
    return g_out;
}
