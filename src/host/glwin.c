/*
 * OpenGL-Kontext auf dem Spielfenster (Windows, WGL), Schritt 3 Grafik.
 * Erst ein Hilfskontext fuer wglCreateContextAttribsARB, dann ein
 * 3.3-core-Kontext. Konstanten aus Khronos wglext.h. Funktionen aus
 * OpenGL 1.1 liefert nur opengl32.dll (wglGetProcAddress gibt dort NULL).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <GL/glcorearb.h>
#include <GL/wglext.h>
#include "glwin.h"
#include "display.h"
#include "guest.h"
#include "shot.h"

static HWND g_hwnd;
static HDC g_dc;
static HGLRC g_rc;
static HMODULE g_gl32;
static PFNWGLSWAPINTERVALEXTPROC p_swap_interval;

static void* getproc(const char* name) {
    void* p = (void*)wglGetProcAddress(name);
    /* Fehlerwerte laut OpenGL-Wiki "Load OpenGL Functions": 0, 1, 2, 3, -1 */
    if (p == NULL || p == (void*)1 || p == (void*)2 || p == (void*)3 || p == (void*)-1)
        p = g_gl32 ? (void*)GetProcAddress(g_gl32, name) : NULL;
    return p;
}

rgl_getproc_t tm_glwin_getproc(void) { return getproc; }

int tm_glwin_ours(uint32_t h) {
    HWND hwnd = GH(HWND, h);
    DWORD pid = 0;
    if (!hwnd || !IsWindow(hwnd)) return 0;
    GetWindowThreadProcessId(hwnd, &pid);
    return pid == GetCurrentProcessId();
}

void tm_glwin_fullscreen(uint32_t h) {
    HWND hwnd = GH(HWND, h);
    HMONITOR m = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi;
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoA(m, &mi)) return;
    SetWindowLongA(hwnd, GWL_STYLE, (LONG)(WS_POPUP | WS_VISIBLE));
    SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                 mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

/* Stil wie das Fenster des Spiels (0x90C00000, FUN_0052e0f0). Der Rahmen haengt
 * von der Skalierung des Monitors ab, deshalb nach dem Setzen nachmessen. */
void tm_glwin_window(uint32_t h) {
    HWND hwnd = GH(HWND, h);
    RECT c;
    int w, ht;
    tm_display_output(&w, &ht);
    GetClientRect(hwnd, &c);
    DWORD style = WS_POPUP | WS_VISIBLE | WS_CAPTION;
    if (c.right == w && c.bottom == ht && ((DWORD)GetWindowLongA(hwnd, GWL_STYLE) & WS_CAPTION) == WS_CAPTION) return;
    MONITORINFO mi;
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) return;
    SetWindowLongA(hwnd, GWL_STYLE, (LONG)style);
    RECT r = { 0, 0, w, ht };
    AdjustWindowRect(&r, style, FALSE);
    int fw = r.right - r.left, fh = r.bottom - r.top;
    for (int i = 0; i < 2; i++) {
        int x = (mi.rcMonitor.left + mi.rcMonitor.right - fw) / 2, y = (mi.rcMonitor.top + mi.rcMonitor.bottom - fh) / 2;
        if (y < mi.rcMonitor.top) y = mi.rcMonitor.top;     /* Titelleiste erreichbar lassen */
        SetWindowPos(hwnd, HWND_NOTOPMOST, x, y, fw, fh, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        GetClientRect(hwnd, &c);
        if (c.right == w && c.bottom == ht) break;
        fw += w - c.right;
        fh += ht - c.bottom;
    }
}

/* ShowCursor zaehlt; sichtbar ab 0. */
void tm_glwin_cursor(int show) {
    if (show) while (ShowCursor(TRUE) < 0) {}
    else while (ShowCursor(FALSE) >= 0) {}
}

int tm_glwin_create(uint32_t h) {
    HWND hwnd = GH(HWND, h);
    if (g_rc) return g_hwnd == hwnd;
    g_gl32 = LoadLibraryA("opengl32.dll");
    g_hwnd = hwnd;
    g_dc = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR pfd;
    memset(&pfd, 0, sizeof pfd);
    pfd.nSize = sizeof pfd;
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cAlphaBits = 8;
    pfd.iLayerType = PFD_MAIN_PLANE;
    int fmt = ChoosePixelFormat(g_dc, &pfd);
    if (!fmt || !SetPixelFormat(g_dc, fmt, &pfd)) {
        fprintf(stderr, "[gl] Pixelformat fuer das Spielfenster nicht setzbar (%lu)\n", GetLastError());
        return 0;
    }
    HGLRC tmp = wglCreateContext(g_dc);
    if (!tmp || !wglMakeCurrent(g_dc, tmp)) {
        fprintf(stderr, "[gl] wglCreateContext fehlgeschlagen (%lu)\n", GetLastError());
        return 0;
    }
    PFNWGLCREATECONTEXTATTRIBSARBPROC create = (PFNWGLCREATECONTEXTATTRIBSARBPROC)getproc("wglCreateContextAttribsARB");
    const int attr[] = { WGL_CONTEXT_MAJOR_VERSION_ARB, 3, WGL_CONTEXT_MINOR_VERSION_ARB, 3,
                         WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB, 0 };
    g_rc = create ? create(g_dc, NULL, attr) : NULL;
    wglMakeCurrent(NULL, NULL);
    wglDeleteContext(tmp);
    if (!g_rc || !wglMakeCurrent(g_dc, g_rc)) {
        fprintf(stderr, "[gl] Kein OpenGL-3.3-core-Kontext (%lu)\n", GetLastError());
        g_rc = NULL;
        return 0;
    }
    p_swap_interval = (PFNWGLSWAPINTERVALEXTPROC)getproc("wglSwapIntervalEXT");
    return 1;
}

void tm_glwin_vsync(int on) {
    if (p_swap_interval) p_swap_interval(on ? 1 : 0);
}

void tm_glwin_swap(void) {
    if (!g_dc) return;
    int w, h;
    tm_glwin_client(&w, &h);
    tm_shot_frame(w, h);
    SwapBuffers(g_dc);
}

void tm_glwin_client(int* w, int* h) {
    RECT r = { 0, 0, 0, 0 };
    if (g_hwnd) GetClientRect(g_hwnd, &r);
    *w = r.right - r.left;
    *h = r.bottom - r.top;
}
