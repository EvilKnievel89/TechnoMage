/*
 * Dienste des Betriebssystems fuer den gemeinsamen Host-Code, Linux (plat.h).
 */
#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <SDL.h>
#include "plat.h"
#include "guest.h"
#include "win32hle.h"
#include "lin.h"

int tm_plat_focused(void) { return tm_sdl_window() ? tm_sdl_focused() : 1; }

/* Nur die VKs, die der Host-Code abfragt (dx7.c, audio.c); Werte aus winuser.h. */
int tm_plat_key_down(int vk) {
    SDL_Scancode sc;
    switch (vk) {
    case 0x91: sc = SDL_SCANCODE_SCROLLLOCK; break;   /* VK_SCROLL */
    case 0x6A: sc = SDL_SCANCODE_KP_MULTIPLY; break;  /* VK_MULTIPLY */
    case 0x6B: sc = SDL_SCANCODE_KP_PLUS; break;      /* VK_ADD */
    case 0x6D: sc = SDL_SCANCODE_KP_MINUS; break;     /* VK_SUBTRACT */
    case 0x6F: sc = SDL_SCANCODE_KP_DIVIDE; break;    /* VK_DIVIDE */
    default: return 0;
    }
    const Uint8* k = SDL_GetKeyboardState(NULL);
    return k && k[sc];
}

int tm_plat_desktop(unsigned* w, unsigned* h, unsigned* hz) {
    SDL_DisplayMode m;
    if (SDL_GetDesktopDisplayMode(0, &m) != 0) return 0;
    *w = (unsigned)m.w;
    *h = (unsigned)m.h;
    if (hz) *hz = (unsigned)m.refresh_rate;
    return 1;
}

int tm_plat_rates(int* hz, int max) {
#ifdef __ANDROID__
    int k = tm_android_rates(hz, max);
    if (k > 0) return k;
#endif
    SDL_DisplayMode cur, m;
    int n = 0, d = tm_sdl_window() ? SDL_GetWindowDisplayIndex(tm_sdl_window()) : 0;
    if (d < 0 || SDL_GetDesktopDisplayMode(d, &cur) != 0) return 0;
    for (int i = 0; i < SDL_GetNumDisplayModes(d); i++) {
        int dup = 0;
        if (SDL_GetDisplayMode(d, i, &m) != 0 || m.w != cur.w || m.h != cur.h || m.refresh_rate <= 1) continue;
        for (int k = 0; k < n; k++) dup |= hz[k] == m.refresh_rate;
        if (!dup && n < max) hz[n++] = m.refresh_rate;
    }
    return n;
}

/* Reservierte, nicht belegte Seiten des Gastblocks sind PROT_NONE: lesen
 * waere ein Absturz. process_vm_readv auf den eigenen Prozess meldet EFAULT. */
int tm_plat_guest_readable(uint32_t va, uint32_t n) {
    char buf[64];
    if (!n) n = 1;
    if (n > sizeof buf) n = sizeof buf;
    struct iovec local = { buf, n }, remote = { GP(void*, va), n };
    return va && process_vm_readv(getpid(), &local, 1, &remote, 1, 0) == (ssize_t)n;
}

void tm_plat_post(uint32_t hwnd, uint32_t msg, uint32_t wparam, uint32_t lparam) {
    hle_post_message(hwnd, msg, wparam, lparam);
}

/* Texte des Host-Codes sind Latin-1 (wie unter Windows), SDL will UTF-8. */
void tm_plat_warn(const char* text) {
    char u[1024];
    size_t o = 0;
    for (const unsigned char* p = (const unsigned char*)text; *p && o + 3 < sizeof u; p++) {
        if (*p < 0x80) u[o++] = (char)*p;
        else u[o++] = (char)(0xC0 | *p >> 6), u[o++] = (char)(0x80 | (*p & 0x3F));
    }
    u[o] = 0;
    fprintf(stderr, "[warnung] %s\n", u);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "TechnoMage", u, tm_sdl_window());
}

int tm_plat_have_lib(const char* windows_dll) { (void)windows_dll; return 1; }

void tm_plat_exit(int code) { hle_exit(code); }

void tm_plat_wait(int64_t ticks, int64_t freq) {
    if (ticks <= 0 || freq <= 0) return;
    int64_t ns = (int64_t)((double)ticks * 1e9 / (double)freq);
    if (ns > 1000000000) {                  /* Bildratenbegrenzung wartet nie so lange */
        static int n;
        if (n++ < 5) fprintf(stderr, "[plat] Wartezeit %lld Takte bei %lld/s begrenzt\n", (long long)ticks, (long long)freq);
        ns = 1000000000;
    }
    struct timespec t = { (time_t)(ns / 1000000000), (long)(ns % 1000000000) };
    while (nanosleep(&t, &t) != 0 && errno == EINTR) {}
}

FILE* tm_plat_fopen(const char* path, const char* mode) {
    char p[1024];
    if (path[0] == '/') return fopen(path, mode);     /* schon ein Pfad des Hosts */
    int write = strpbrk(mode, "wa+") != NULL;
    if (write) hle_host_path_for_write(path, p, sizeof p, strpbrk(mode, "a+") != NULL);
    else hle_host_path(path, p, sizeof p);
    return fopen(p, mode);
}

const char* tm_plat_data_dir(void) {
    static char dir[1024];
    if (dir[0]) return dir;
#ifdef __ANDROID__
    snprintf(dir, sizeof dir, "%s", tm_android_path("Daten"));
    return dir;
#endif
    const char* xdg = getenv("XDG_DATA_HOME");
    if (xdg && xdg[0] == '/') snprintf(dir, sizeof dir, "%s/TechnoMage", xdg);
    else snprintf(dir, sizeof dir, "%s/.local/share/TechnoMage", getenv("HOME") ? getenv("HOME") : ".");
    char p[1024];
    snprintf(p, sizeof p, "%s", dir);
    for (char* c = p + 1; *c; c++)
        if (*c == '/') { *c = 0; mkdir(p, 0755); *c = '/'; }
    mkdir(p, 0755);
    return dir;
}

char tm_plat_sep(void) { return '/'; }

/* Am Ort des Spielordners, am Overlay (Datenordner) vorbei. */
void tm_plat_game_file(const char* game_dir, const char* name, char* out, size_t n) {
    char g[1024];
    snprintf(g, sizeof g, "%s\\%s", game_dir, name);
    hle_host_path_base(g, out, n);
}

/* Wie gettext: LC_ALL vor LC_MESSAGES vor LANG, etwa "fr_FR.UTF-8"; "C" und "POSIX" nennen keine Sprache. */
int tm_plat_mobile(void) {
#ifdef __ANDROID__
    return 1;
#else
    return getenv("TM_HANDY") != NULL;
#endif
}

void tm_plat_brightness(int tenths) {
#ifdef __ANDROID__
    tm_android_brightness(tenths);
#else
    fprintf(stderr, "[anzeige] Bildschirmhelligkeit %d (nur Handy)\n", tenths);
#endif
}

void tm_plat_want_rate(int fps) {
#ifdef __ANDROID__
    tm_android_want_rate(fps);
#else
    (void)fps;
#endif
}

int tm_plat_device(tm_device* d) {
#ifdef __ANDROID__
    return tm_android_device(d);
#else
    (void)d;
    return 0;
#endif
}

const char* tm_plat_language(void) {
    static const char* const k[] = { "LC_ALL", "LC_MESSAGES", "LANG" };
    static char v[3];
#ifdef __ANDROID__
    SDL_Locale* l = SDL_GetPreferredLocales();
    if (l && l->language && strlen(l->language) == 2) memcpy(v, l->language, 3);
    SDL_free(l);
    return v;
#endif
    for (int i = 0; i < 3; i++) {
        const char* e = getenv(k[i]);
        if (!e || !*e) continue;
        if (e[0] >= 'a' && e[0] <= 'z' && e[1] >= 'a' && e[1] <= 'z' && (!e[2] || strchr("_.@", e[2])))
            v[0] = e[0], v[1] = e[1];
        break;
    }
    return v;
}
