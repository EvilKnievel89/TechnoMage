/*
 * Tastatur und Maus unter Linux (Schritt 3c): SDL-Ereignisse werden zu den
 * Fensternachrichten, die Windows dem Spiel schicken wuerde, und gehen in die
 * Warteschlange des Spielfensters (win32hle). Von dort holt das Spiel sie mit
 * PeekMessageA; shims_lin.c reicht jede abgeholte Nachricht wie unter Windows
 * an dinput.c weiter (tm_di_message).
 *
 * Tasten: Tabelle SDL-Scancode -> DIK-Code -> VK, alle Werte als Namen aus den
 * Headern (SDL_scancode.h; dinput.h und winuser.h von Wine). Der DIK-Code ist
 * der PC-Scancode, erweiterte Tasten mit 0x80 (so rechnet dinput.c dik_of
 * zurueck): lParam bekommt Scancode (Bits 16-23) und Erweitert-Bit 24, mit den
 * Ausnahmen Pause/NumLock wie in dinput.c. Buchstaben und Ziffern bekommen
 * den VK nach der Tastaturbelegung (SDL-Keycode), sonst den der Tabelle.
 * Auch MapVirtualKeyA und GetKeyNameTextA fuer dinput.c stehen hier.
 */
#define WIN32_LEAN_AND_MEAN
#define DIRECTINPUT_VERSION 0x0700
#include <windows.h>
#include <dinput.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <SDL.h>
#include "win32hle.h"
#include "lin.h"
#include "tasten.h"
#include "keynames_de.h"

#ifndef DIK_OEM_102
#define DIK_OEM_102 0x56    /* fehlt bei Wine; Windows SDK 10.0.26100.0 um/dinput.h: "<> or \| on RT 102-key keyboard" */
#endif

typedef struct { SDL_Scancode sc; unsigned dik; unsigned vk; } keymap_t;

static const keymap_t k_keys[] = {
    { SDL_SCANCODE_ESCAPE, DIK_ESCAPE, VK_ESCAPE },
    { SDL_SCANCODE_1, DIK_1, '1' }, { SDL_SCANCODE_2, DIK_2, '2' }, { SDL_SCANCODE_3, DIK_3, '3' },
    { SDL_SCANCODE_4, DIK_4, '4' }, { SDL_SCANCODE_5, DIK_5, '5' }, { SDL_SCANCODE_6, DIK_6, '6' },
    { SDL_SCANCODE_7, DIK_7, '7' }, { SDL_SCANCODE_8, DIK_8, '8' }, { SDL_SCANCODE_9, DIK_9, '9' },
    { SDL_SCANCODE_0, DIK_0, '0' },
    { SDL_SCANCODE_MINUS, DIK_MINUS, VK_OEM_MINUS }, { SDL_SCANCODE_EQUALS, DIK_EQUALS, VK_OEM_PLUS },
    { SDL_SCANCODE_BACKSPACE, DIK_BACK, VK_BACK }, { SDL_SCANCODE_TAB, DIK_TAB, VK_TAB },
    { SDL_SCANCODE_Q, DIK_Q, 'Q' }, { SDL_SCANCODE_W, DIK_W, 'W' }, { SDL_SCANCODE_E, DIK_E, 'E' },
    { SDL_SCANCODE_R, DIK_R, 'R' }, { SDL_SCANCODE_T, DIK_T, 'T' }, { SDL_SCANCODE_Y, DIK_Y, 'Y' },
    { SDL_SCANCODE_U, DIK_U, 'U' }, { SDL_SCANCODE_I, DIK_I, 'I' }, { SDL_SCANCODE_O, DIK_O, 'O' },
    { SDL_SCANCODE_P, DIK_P, 'P' },
    { SDL_SCANCODE_LEFTBRACKET, DIK_LBRACKET, VK_OEM_4 }, { SDL_SCANCODE_RIGHTBRACKET, DIK_RBRACKET, VK_OEM_6 },
    { SDL_SCANCODE_RETURN, DIK_RETURN, VK_RETURN }, { SDL_SCANCODE_LCTRL, DIK_LCONTROL, VK_CONTROL },
    { SDL_SCANCODE_A, DIK_A, 'A' }, { SDL_SCANCODE_S, DIK_S, 'S' }, { SDL_SCANCODE_D, DIK_D, 'D' },
    { SDL_SCANCODE_F, DIK_F, 'F' }, { SDL_SCANCODE_G, DIK_G, 'G' }, { SDL_SCANCODE_H, DIK_H, 'H' },
    { SDL_SCANCODE_J, DIK_J, 'J' }, { SDL_SCANCODE_K, DIK_K, 'K' }, { SDL_SCANCODE_L, DIK_L, 'L' },
    { SDL_SCANCODE_SEMICOLON, DIK_SEMICOLON, VK_OEM_1 }, { SDL_SCANCODE_APOSTROPHE, DIK_APOSTROPHE, VK_OEM_7 },
    { SDL_SCANCODE_GRAVE, DIK_GRAVE, VK_OEM_3 }, { SDL_SCANCODE_LSHIFT, DIK_LSHIFT, VK_SHIFT },
    { SDL_SCANCODE_BACKSLASH, DIK_BACKSLASH, VK_OEM_5 },
    { SDL_SCANCODE_Z, DIK_Z, 'Z' }, { SDL_SCANCODE_X, DIK_X, 'X' }, { SDL_SCANCODE_C, DIK_C, 'C' },
    { SDL_SCANCODE_V, DIK_V, 'V' }, { SDL_SCANCODE_B, DIK_B, 'B' }, { SDL_SCANCODE_N, DIK_N, 'N' },
    { SDL_SCANCODE_M, DIK_M, 'M' },
    { SDL_SCANCODE_COMMA, DIK_COMMA, VK_OEM_COMMA }, { SDL_SCANCODE_PERIOD, DIK_PERIOD, VK_OEM_PERIOD },
    { SDL_SCANCODE_SLASH, DIK_SLASH, VK_OEM_2 }, { SDL_SCANCODE_RSHIFT, DIK_RSHIFT, VK_SHIFT },
    { SDL_SCANCODE_KP_MULTIPLY, DIK_MULTIPLY, VK_MULTIPLY }, { SDL_SCANCODE_LALT, DIK_LMENU, VK_MENU },
    { SDL_SCANCODE_SPACE, DIK_SPACE, VK_SPACE }, { SDL_SCANCODE_CAPSLOCK, DIK_CAPITAL, VK_CAPITAL },
    { SDL_SCANCODE_F1, DIK_F1, VK_F1 }, { SDL_SCANCODE_F2, DIK_F2, VK_F2 }, { SDL_SCANCODE_F3, DIK_F3, VK_F3 },
    { SDL_SCANCODE_F4, DIK_F4, VK_F4 }, { SDL_SCANCODE_F5, DIK_F5, VK_F5 }, { SDL_SCANCODE_F6, DIK_F6, VK_F6 },
    { SDL_SCANCODE_F7, DIK_F7, VK_F7 }, { SDL_SCANCODE_F8, DIK_F8, VK_F8 }, { SDL_SCANCODE_F9, DIK_F9, VK_F9 },
    { SDL_SCANCODE_F10, DIK_F10, VK_F10 }, { SDL_SCANCODE_F11, DIK_F11, VK_F11 }, { SDL_SCANCODE_F12, DIK_F12, VK_F12 },
    { SDL_SCANCODE_NUMLOCKCLEAR, DIK_NUMLOCK, VK_NUMLOCK }, { SDL_SCANCODE_SCROLLLOCK, DIK_SCROLL, VK_SCROLL },
    { SDL_SCANCODE_KP_7, DIK_NUMPAD7, VK_NUMPAD7 }, { SDL_SCANCODE_KP_8, DIK_NUMPAD8, VK_NUMPAD8 },
    { SDL_SCANCODE_KP_9, DIK_NUMPAD9, VK_NUMPAD9 }, { SDL_SCANCODE_KP_MINUS, DIK_SUBTRACT, VK_SUBTRACT },
    { SDL_SCANCODE_KP_4, DIK_NUMPAD4, VK_NUMPAD4 }, { SDL_SCANCODE_KP_5, DIK_NUMPAD5, VK_NUMPAD5 },
    { SDL_SCANCODE_KP_6, DIK_NUMPAD6, VK_NUMPAD6 }, { SDL_SCANCODE_KP_PLUS, DIK_ADD, VK_ADD },
    { SDL_SCANCODE_KP_1, DIK_NUMPAD1, VK_NUMPAD1 }, { SDL_SCANCODE_KP_2, DIK_NUMPAD2, VK_NUMPAD2 },
    { SDL_SCANCODE_KP_3, DIK_NUMPAD3, VK_NUMPAD3 }, { SDL_SCANCODE_KP_0, DIK_NUMPAD0, VK_NUMPAD0 },
    { SDL_SCANCODE_KP_PERIOD, DIK_DECIMAL, VK_DECIMAL }, { SDL_SCANCODE_NONUSBACKSLASH, DIK_OEM_102, VK_OEM_102 },
    { SDL_SCANCODE_KP_ENTER, DIK_NUMPADENTER, VK_RETURN }, { SDL_SCANCODE_RCTRL, DIK_RCONTROL, VK_CONTROL },
    { SDL_SCANCODE_KP_DIVIDE, DIK_DIVIDE, VK_DIVIDE }, { SDL_SCANCODE_PRINTSCREEN, DIK_SYSRQ, VK_SNAPSHOT },
    { SDL_SCANCODE_RALT, DIK_RMENU, VK_MENU }, { SDL_SCANCODE_PAUSE, DIK_PAUSE, VK_PAUSE },
    { SDL_SCANCODE_HOME, DIK_HOME, VK_HOME }, { SDL_SCANCODE_UP, DIK_UP, VK_UP },
    { SDL_SCANCODE_PAGEUP, DIK_PRIOR, VK_PRIOR }, { SDL_SCANCODE_LEFT, DIK_LEFT, VK_LEFT },
    { SDL_SCANCODE_RIGHT, DIK_RIGHT, VK_RIGHT }, { SDL_SCANCODE_END, DIK_END, VK_END },
    { SDL_SCANCODE_DOWN, DIK_DOWN, VK_DOWN }, { SDL_SCANCODE_PAGEDOWN, DIK_NEXT, VK_NEXT },
    { SDL_SCANCODE_INSERT, DIK_INSERT, VK_INSERT }, { SDL_SCANCODE_DELETE, DIK_DELETE, VK_DELETE },
    { SDL_SCANCODE_LGUI, DIK_LWIN, VK_LWIN }, { SDL_SCANCODE_RGUI, DIK_RWIN, VK_RWIN },
    { SDL_SCANCODE_APPLICATION, DIK_APPS, VK_APPS },
    { SDL_SCANCODE_AC_BACK, DIK_ESCAPE, VK_ESCAPE },     /* Android: Zurueck */
};
#define N_KEYS ((int)(sizeof k_keys / sizeof k_keys[0]))

static const keymap_t* by_sdl(SDL_Scancode sc) {
    for (int i = 0; i < N_KEYS; i++)
        if (k_keys[i].sc == sc) return &k_keys[i];
    return NULL;
}

/* Scancode und Erweitert-Bit im lParam, wie dinput.c dik_of sie zurueckrechnet
 * (Pause ohne, NumLock mit Erweitert-Bit, beide Scancode 0x45). */
static uint32_t key_lparam(unsigned dik) {
    unsigned sc = dik & 0x7F, ext = (dik & 0x80) != 0;
    if (dik == DIK_PAUSE) ext = 0;
    else if (dik == DIK_NUMLOCK) ext = 1;
    return sc << 16 | ext << 24;
}

/* Buchstaben und Ziffern nach der Belegung (deutsch: Y/Z getauscht). */
static unsigned vk_of(const keymap_t* k) {
    if ((k->vk >= 'A' && k->vk <= 'Z') || (k->vk >= '0' && k->vk <= '9')) {
        SDL_Keycode c = SDL_GetKeyFromScancode(k->sc);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) return (unsigned)toupper((int)c);
    }
    return k->vk;
}

static void key_event(const SDL_KeyboardEvent* e) {
    uint32_t hwnd = tm_sdl_hwnd();
    const keymap_t* k = by_sdl(e->keysym.scancode);
    static int log = -1;
    if (log < 0) log = getenv("TM_SDL_LOG") != NULL;
    if (log) fprintf(stderr, "[sdl] Taste %s (Scancode %d) %s%s\n", SDL_GetScancodeName(e->keysym.scancode),
                     (int)e->keysym.scancode, e->type == SDL_KEYDOWN ? "unten" : "oben", e->repeat ? " (Wiederholung)" : "");
    if (!hwnd || !k) return;
    int down = e->type == SDL_KEYDOWN;
    if (down && k->sc != SDL_SCANCODE_AC_BACK) tm_keys_touch(0);
    unsigned vk = vk_of(k);
    hle_input_key_state(vk, down);
    if (k->sc == SDL_SCANCODE_LSHIFT || k->sc == SDL_SCANCODE_RSHIFT) hle_input_key_state(k->sc == SDL_SCANCODE_LSHIFT ? VK_LSHIFT : VK_RSHIFT, down);
    if (k->sc == SDL_SCANCODE_LCTRL || k->sc == SDL_SCANCODE_RCTRL) hle_input_key_state(k->sc == SDL_SCANCODE_LCTRL ? VK_LCONTROL : VK_RCONTROL, down);
    if (k->sc == SDL_SCANCODE_LALT || k->sc == SDL_SCANCODE_RALT) hle_input_key_state(k->sc == SDL_SCANCODE_LALT ? VK_LMENU : VK_RMENU, down);
    int alt = (SDL_GetModState() & KMOD_ALT) != 0;
    /* lParam wie bei Windows: Wiederholung 1, Scancode, Erweitert, Alt (29),
     * vorher gedrueckt (30: Wiederholung oder Loslassen), Uebergang (31). */
    uint32_t l = 1u | key_lparam(k->dik) | (alt ? 1u << 29 : 0) | (e->repeat || !down ? 1u << 30 : 0) | (down ? 0 : 1u << 31);
    uint32_t msg = alt || vk == VK_MENU || vk == VK_F10 ? (down ? WM_SYSKEYDOWN : WM_SYSKEYUP) : (down ? WM_KEYDOWN : WM_KEYUP);
    hle_post_message(hwnd, msg, vk, l);
}

/* ------------------------------------------------------------ Maus */
static int g_cursor_shown = 1;

static void client_xy(int wx, int wy, int* x, int* y) {
    int ww, wh, dw, dh;
    SDL_GetWindowSize(tm_sdl_window(), &ww, &wh);
    SDL_GL_GetDrawableSize(tm_sdl_window(), &dw, &dh);
    *x = ww > 0 ? wx * dw / ww : wx;
    *y = wh > 0 ? wy * dh / wh : wy;
}

static uint32_t mk_state(void) {
    Uint32 b = SDL_GetMouseState(NULL, NULL);
    SDL_Keymod m = SDL_GetModState();
    return (b & SDL_BUTTON_LMASK ? MK_LBUTTON : 0) | (b & SDL_BUTTON_RMASK ? MK_RBUTTON : 0) |
           (b & SDL_BUTTON_MMASK ? MK_MBUTTON : 0) | (m & KMOD_SHIFT ? MK_SHIFT : 0) | (m & KMOD_CTRL ? MK_CONTROL : 0);
}

static void mouse_post(uint32_t msg, int wx, int wy, uint32_t wparam) {
    uint32_t hwnd = tm_sdl_hwnd();
    if (!hwnd) return;
    int x, y, l, t, r, b;
    client_xy(wx, wy, &x, &y);
    if (hle_window_screen_rect(hwnd, &l, &t, &r, &b)) hle_input_cursor(l + x, t + y);
    hle_post_message(hwnd, msg, wparam, (uint32_t)(y & 0xFFFF) << 16 | (uint32_t)(x & 0xFFFF));
}

static void button_event(const SDL_MouseButtonEvent* e) {
    int down = e->type == SDL_MOUSEBUTTONDOWN;
    uint32_t msg;
    switch (e->button) {
    case SDL_BUTTON_LEFT:   msg = down ? WM_LBUTTONDOWN : WM_LBUTTONUP; hle_input_key_state(VK_LBUTTON, down); break;
    case SDL_BUTTON_RIGHT:  msg = down ? WM_RBUTTONDOWN : WM_RBUTTONUP; hle_input_key_state(VK_RBUTTON, down); break;
    case SDL_BUTTON_MIDDLE: msg = down ? WM_MBUTTONDOWN : WM_MBUTTONUP; hle_input_key_state(VK_MBUTTON, down); break;
    default: return;
    }
    mouse_post(msg, e->x, e->y, mk_state());
}

/* Tippen auf den Bildschirm (Android): SDL macht daraus linke Maustaste, aber
 * Bewegung, Druecken und Loslassen kommen oft im selben Bild; das Spiel fragt
 * den Zustand je Bild ab und sieht dann keinen Klick. Daher erst den Zeiger
 * setzen, spaeter druecken und lange genug halten. */
#define TAP_DELAY 40u                   /* ms: mindestens zwei Bilder bei 60 Hz */
#define TAP_HOLD  60u
static struct { int state, x, y, up_x, up_y; uint32_t down, up; } g_tap;   /* state 1: Druecken steht aus, 2: gedrueckt, 3: Loslassen steht aus */

static void tap_tick(void) {
    uint32_t now = SDL_GetTicks();
    if (g_tap.down && (int32_t)(now - g_tap.down) >= 0) {
        hle_input_key_state(VK_LBUTTON, 1);
        mouse_post(WM_LBUTTONDOWN, g_tap.x, g_tap.y, MK_LBUTTON);
        g_tap.down = 0;
        if (g_tap.state == 1) g_tap.state = 2;
        g_tap.up = now + TAP_HOLD;
        return;
    }
    if (g_tap.state == 3 && !g_tap.down && (int32_t)(now - g_tap.up) >= 0) {
        hle_input_key_state(VK_LBUTTON, 0);
        mouse_post(WM_LBUTTONUP, g_tap.up_x, g_tap.up_y, 0);
        g_tap.state = 0;
    }
}

static void tap_event(const SDL_MouseButtonEvent* e) {
    if (e->button != SDL_BUTTON_LEFT) return;
    if (e->type == SDL_MOUSEBUTTONDOWN) {
        if (g_tap.state >= 2) {                 /* voriges Tippen noch nicht zu Ende: jetzt beenden */
            hle_input_key_state(VK_LBUTTON, 0);
            mouse_post(WM_LBUTTONUP, g_tap.x, g_tap.y, 0);
        }
        mouse_post(WM_MOUSEMOVE, e->x, e->y, 0);
        g_tap.state = 1;
        g_tap.x = e->x;
        g_tap.y = e->y;
        g_tap.down = (SDL_GetTicks() + TAP_DELAY) | 1u;
    } else if (g_tap.state) {
        g_tap.state = 3;
        g_tap.up_x = e->x;
        g_tap.up_y = e->y;
    }
}

/* WM_MOUSEWHEEL: Drehung in HIWORD(wParam), WHEEL_DELTA (120) je Raste. */
static void wheel_event(const SDL_MouseWheelEvent* e) {
    int y = e->direction == SDL_MOUSEWHEEL_FLIPPED ? -e->y : e->y;
    if (!y) return;
    int mx, my;
    SDL_GetMouseState(&mx, &my);
    uint32_t delta = (uint32_t)(uint16_t)(int16_t)(y * WHEEL_DELTA);
    mouse_post(WM_MOUSEWHEEL, mx, my, delta << 16 | mk_state());
}

/* Den Mauszeiger des Systems zeigen, wie das Spiel es will (ShowCursor). */
static void cursor_sync(void) {
    int want = tm_sdl_cursor >= 0 ? tm_sdl_cursor : hle_cursor_shown();
    if (want != g_cursor_shown) {
        SDL_ShowCursor(want ? SDL_ENABLE : SDL_DISABLE);
        g_cursor_shown = want;
    }
}

static void on_event(const SDL_Event* e) {
    switch (e->type) {
    case SDL_KEYDOWN: case SDL_KEYUP: key_event(&e->key); break;
    case SDL_MOUSEMOTION: mouse_post(WM_MOUSEMOVE, e->motion.x, e->motion.y, mk_state()); break;
    case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP:
        tm_keys_touch(e->button.which == SDL_TOUCH_MOUSEID);
        if (e->button.which == SDL_TOUCH_MOUSEID) tap_event(&e->button);
        else button_event(&e->button);
        break;
    case SDL_MOUSEWHEEL: wheel_event(&e->wheel); break;
    default: break;
    }
    cursor_sync();
}

void tm_input_lin_init(void) { tm_sdl_input = on_event; tm_sdl_tick = tap_tick; }

/* ------------------------------------------------------------ fuer dinput.c */
UINT WINAPI MapVirtualKeyA(UINT code, UINT type) {
    if (type != MAPVK_VK_TO_VSC) return 0;
    for (int i = 0; i < N_KEYS; i++)
        if (k_keys[i].vk == code) return k_keys[i].dik & 0x7F;
    return 0;
}

/* Name der Taste wie unter Windows: Zeichentasten (Buchstaben, Ziffern,
 * Umlaute) nach der Belegung von Linux (SDL-Keycode), Sondertasten mit den
 * deutschen Windows-Namen (keynames_de.h, aus GetKeyNameTextA erzeugt), sonst
 * der Name von SDL. Ausgabe Latin-1 wie unter Windows. */
INT WINAPI GetKeyNameTextA(LONG lparam, LPSTR buf, INT size) {
    if (!buf || size <= 0) return 0;
    unsigned sc = (unsigned)(lparam >> 16) & 0xFF, ext = (unsigned)(lparam >> 24) & 1;
    unsigned dik = sc == 0x45 ? (ext ? DIK_NUMLOCK : DIK_PAUSE) : sc | (ext ? 0x80u : 0u);
    const char* n = NULL;
    char ch[2] = { 0, 0 };
    const keymap_t* k = NULL;
    for (int i = 0; i < N_KEYS; i++)
        if (k_keys[i].dik == dik) k = &k_keys[i];
    SDL_Keycode c = k ? SDL_GetKeyFromScancode(k->sc) : SDLK_UNKNOWN;
    if (c > 0x20 && c < 0x100 && c != 0x7F) {
        ch[0] = (char)(c < 0x80 ? toupper((int)c) : (int)c);
        n = ch;
    }
    for (size_t i = 0; !n && i < sizeof k_keynames_de / sizeof k_keynames_de[0]; i++)
        if (k_keynames_de[i].dik == dik) n = k_keynames_de[i].name;
    if (!n && k) {
        /* SDL-Name ist UTF-8 */
        const char* u = SDL_GetKeyName(c);
        if (!u || !*u) u = SDL_GetScancodeName(k->sc);
        int o = 0;
        for (const unsigned char* p = (const unsigned char*)u; *p && o < size - 1; p++) {
            if (*p < 0x80) buf[o++] = (char)*p;
            else if ((*p & 0xE0) == 0xC0 && p[1]) {
                unsigned v = ((*p & 0x1Fu) << 6) | (p[1] & 0x3Fu);
                buf[o++] = (char)(v < 0x100 ? v : '?');
                p++;
            }
        }
        buf[o] = 0;
        return o;
    }
    if (!n) {
        buf[0] = 0;
        return 0;
    }
    snprintf(buf, (size_t)size, "%s", n);
    return (INT)strlen(buf);
}
