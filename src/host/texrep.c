/*
 * HD-Ersatz fuer Texturseiten (Phase 6, Schrift Weg 2, NOTES "Schrift /
 * Textdarstellung").
 *
 * Das Spiel legt jede 256x256-Seite als eigene Textur an. Die Tabelle dazu
 * steht ab 0xF093C0, je Seite 13 DWORDs (FUN_00429040, FUN_0052f3d0,
 * FUN_0052f670): [0] 8-Bit-Daten, [2] 16-Bit-Daten (ARGB1555 wie in der TPL),
 * [3] 32-Bit-Daten, [7]/[9]/[12] die DirectDraw-Surfaces dazu. Die Liste endet
 * am ersten Eintrag ohne Daten (wie die Schleife in FUN_0052f3d0).
 *
 * Kommt eine Surface zum ersten Mal in SetTexture vorbei, sucht texrep ihren
 * Eintrag, bildet FNV-1a 64 ueber die 131072 Byte der 16-Bit-Daten und laedt,
 * falls vorhanden, <Spielordner>\hd\<hash>.tga (32 Bit BGRA, erzeugt von
 * scripts/make_hd_fonts.py). Texturkoordinaten sind in Direct3D normiert,
 * eine groessere Textur mit gleichem Bild passt also ohne weitere Aenderung.
 * Das Ergebnis (auch "kein Ersatz") wird je Surface gemerkt; legt das Spiel
 * neue Texturen an (Levelwechsel), wird alles verworfen. Ebenso, wenn sich
 * hd\neu.txt aendert: so zeigt scripts/hdtex.py neue Bilder im laufenden Spiel.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "texrep.h"
#include "guest.h"
#include "plat.h"

#define TEX_TABLE   0x00F093C0u
#define TEX_STRIDE  13                /* DWORDs je Eintrag */
#define TEX_MAX     129               /* FUN_00429040 leert 0x68D DWORDs */
#define PAGE_BYTES  (256 * 256 * 2)
#define CACHE       512

int tm_texrep_off;
int tm_texrep_on = 1;
static int g_ready;
static char g_dir[MAX_PATH];
static unsigned g_hits;

static struct { tm_surf* key; tm_surf* hd; } g_cache[CACHE];
static unsigned g_used;

static char g_signal[32];             /* Inhalt von hd\neu.txt */

static void read_signal(char* out, size_t n) {
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s\\neu.txt", g_dir);
    FILE* f = tm_plat_fopen(path, "rb");
    size_t k = f ? fread(out, 1, n - 1, f) : 0;
    if (f) fclose(f);
    out[k] = 0;
}

static void scan(void) {
    char pat[MAX_PATH];
    WIN32_FIND_DATAA fd;
    unsigned n = 0;
    snprintf(pat, sizeof pat, "%s\\*.tga", g_dir);
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do n++; while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    g_ready = n > 0;
    fprintf(stderr, "[hd] %u HD-Texturen in %s%s\n", n, g_dir, g_ready ? "" : " (Ersatz aus)");
}

void tm_texrep_init(const char* game_dir) {
    if (tm_texrep_off) return;
    snprintf(g_dir, sizeof g_dir, "%s\\hd", game_dir);
    read_signal(g_signal, sizeof g_signal);
    scan();
}

/* Einmal je Sekunde: hat hdtex.py den Ordner geaendert? */
static void check_signal(void) {
    static DWORD last;
    char now[sizeof g_signal];
    DWORD t = GetTickCount();
    if (!g_dir[0] || t - last < 1000) return;
    last = t;
    read_signal(now, sizeof now);
    if (!now[0] || !strcmp(now, g_signal)) return;
    strcpy(g_signal, now);
    tm_texrep_invalidate();
    scan();
}

int tm_texrep_enabled(void) { return g_ready; }

void tm_texrep_invalidate(void) {
    for (unsigned i = 0; i < CACHE; i++) {
        if (g_cache[i].hd) tm_dx7_release(g_cache[i].hd);
        g_cache[i].key = g_cache[i].hd = NULL;
    }
    g_used = 0;
}

static uint64_t fnv1a64(const BYTE* p, size_t n) {
    uint64_t h = 0xCBF29CE484222325ull;
    while (n--) h = (h ^ *p++) * 0x100000001B3ull;
    return h;
}

/* 16-Bit-Daten der Seite, zu der die Surface gehoert, oder NULL. */
static const BYTE* page_of(tm_surf* s) {
    const uint32_t* e = GP(const uint32_t*, TEX_TABLE);
    for (int i = 0; i < TEX_MAX; i++, e += TEX_STRIDE) {
        if (!e[0] && !e[2] && !e[3]) break;
        uint32_t p = tm_dx7_surf_va(s);
        if (e[7] == p || e[9] == p || e[12] == p)
            return e[2] ? GP(const BYTE*, e[2]) : NULL;
    }
    return NULL;
}

/* TGA (unkomprimiert, 32 Bit) laden und als Textur anlegen. */
static tm_surf* load_hd(const char* path) {
    FILE* f = tm_plat_fopen(path, "rb");
    if (!f) return NULL;
    BYTE hdr[18];
    tm_surf* s = NULL;
    BYTE* px = NULL;
    if (fread(hdr, 1, 18, f) != 18 || hdr[2] != 2 || hdr[16] != 32) goto out;
    unsigned w = hdr[12] | hdr[13] << 8, h = hdr[14] | hdr[15] << 8, top = hdr[17] & 0x20;
    if (!w || !h || w > 4096 || h > 4096) goto out;
    fseek(f, 18 + hdr[0], SEEK_SET);
    px = malloc((size_t)w * h * 4);
    if (!px || fread(px, 4, (size_t)w * h, f) != (size_t)w * h) goto out;

    DDPIXELFORMAT pf;
    memset(&pf, 0, sizeof pf);
    pf.dwSize = sizeof pf;
    pf.dwFlags = DDPF_RGB | DDPF_ALPHAPIXELS;
    pf.dwRGBBitCount = 32;
    pf.dwRBitMask = 0x00FF0000;
    pf.dwGBitMask = 0x0000FF00;
    pf.dwBBitMask = 0x000000FF;
    pf.dwRGBAlphaBitMask = 0xFF000000;
    s = tm_dx7_new_surface(w, h, &pf, 1);
    LONG pitch;
    BYTE* mem = s ? tm_dx7_lock(s, 0, &pitch) : NULL;
    if (!mem) {
        fprintf(stderr, "[hd] Textur %ux%u nicht anlegbar\n", w, h);
        if (s) tm_dx7_release(s);
        s = NULL;
        goto out;
    }
    for (unsigned y = 0; y < h; y++)
        memcpy(mem + (size_t)y * pitch, px + (size_t)(top ? y : h - 1 - y) * w * 4, (size_t)w * 4);
    tm_dx7_unlock(s);
out:
    free(px);
    fclose(f);
    return s;
}

static tm_surf* lookup(tm_surf* s) {
    const BYTE* page = page_of(s);
    if (!page) return NULL;
    char path[MAX_PATH];
    uint64_t key = fnv1a64(page, PAGE_BYTES);
    snprintf(path, sizeof path, "%s\\%016llx.tga", g_dir, (unsigned long long)key);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return NULL;
    tm_surf* hd = load_hd(path);
    if (hd && g_hits++ < 32)
        fprintf(stderr, "[hd] Textur %p (Seite %016llx) ersetzt\n", (void*)s, (unsigned long long)key);
    return hd;
}

tm_surf* tm_texrep_get(tm_surf* s) {
    if (!tm_texrep_on || !s) return s;
    check_signal();
    if (!g_ready) return s;
    unsigned i = (unsigned)(((uintptr_t)s >> 4) * 2654435761u) % CACHE;
    for (unsigned k = 0; k < CACHE; k++, i = (i + 1) % CACHE) {
        if (g_cache[i].key == s) return g_cache[i].hd ? g_cache[i].hd : s;
        if (!g_cache[i].key) break;
    }
    if (g_used >= CACHE * 3 / 4) tm_texrep_invalidate();   /* sollte nicht vorkommen */
    tm_surf* hd = lookup(s);
    i = (unsigned)(((uintptr_t)s >> 4) * 2654435761u) % CACHE;
    while (g_cache[i].key) i = (i + 1) % CACHE;
    g_cache[i].key = s;
    g_cache[i].hd = hd;
    g_used++;
    return hd ? hd : s;
}
