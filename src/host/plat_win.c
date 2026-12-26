/*
 * Dienste des Betriebssystems fuer den gemeinsamen Host-Code, Windows
 * (plat.h). Die Rumpfe stammen aus dx7.c, audio.c, gamepad.c, dinput.c,
 * display.c, menu.c und gamefix.c, wo sie vorher je einzeln standen.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <knownfolders.h>   /* FOLDERID_SavedGames (definiert in savedir.c) */
#include <shlobj.h>
#include <string.h>
#include "plat.h"
#include "guest.h"
#include "audio.h"

int tm_plat_focused(void) {
    DWORD pid = 0;
    HWND fg = GetForegroundWindow();
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

int tm_plat_key_down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

/* EnumDisplaySettings liefert echte Pixel, auch ohne DPI-Bewusstsein des
 * Prozesses (GetSystemMetrics waere bei Skalierung > 100 % virtualisiert). */
int tm_plat_desktop(unsigned* w, unsigned* h, unsigned* hz) {
    DEVMODEA dm;
    memset(&dm, 0, sizeof dm);
    dm.dmSize = sizeof dm;
    if (!EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &dm)) return 0;
    *w = dm.dmPelsWidth;
    *h = dm.dmPelsHeight;
    if (hz) *hz = dm.dmDisplayFrequency;
    return 1;
}

int tm_plat_rates(int* hz, int max) {
    DEVMODEA cur, dm;
    int n = 0;
    memset(&cur, 0, sizeof cur);
    cur.dmSize = sizeof cur;
    if (!EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &cur)) return 0;
    memset(&dm, 0, sizeof dm);
    dm.dmSize = sizeof dm;
    for (DWORD i = 0; EnumDisplaySettingsA(NULL, i, &dm); i++) {
        int f = (int)dm.dmDisplayFrequency, dup = 0;
        if (dm.dmPelsWidth != cur.dmPelsWidth || dm.dmPelsHeight != cur.dmPelsHeight || f <= 1) continue;   /* 0, 1 = Vorgabe des Geraets */
        for (int k = 0; k < n; k++) dup |= hz[k] == f;
        if (!dup && n < max) hz[n++] = f;
    }
    return n;
}

int tm_plat_guest_readable(uint32_t va, uint32_t n) {
    MEMORY_BASIC_INFORMATION mi;
    (void)n;                            /* wie bisher: nur die Seite am Anfang */
    return VirtualQuery(GP(void*, va), &mi, sizeof mi) && mi.State == MEM_COMMIT;
}

void tm_plat_post(uint32_t hwnd, uint32_t msg, uint32_t wparam, uint32_t lparam) {
    PostMessageA(GH(HWND, hwnd), msg, wparam, (LPARAM)lparam);
}

void tm_plat_warn(const char* text) { MessageBoxA(NULL, text, "TechnoMage", MB_OK | MB_ICONWARNING); }

int tm_plat_have_lib(const char* windows_dll) { return LoadLibraryA(windows_dll) != NULL; }

void tm_plat_wait(int64_t ticks, int64_t freq) {
    static HANDLE timer;
    if (!timer) timer = CreateWaitableTimerExW(NULL, NULL, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, winbase.h */, TIMER_ALL_ACCESS);
    if (timer) {
        LARGE_INTEGER due;
        due.QuadPart = -(ticks * 10000000 / freq);
        if (SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(timer, 1000);
    } else {
        Sleep((DWORD)(ticks * 1000 / freq));
    }
}

FILE* tm_plat_fopen(const char* path, const char* mode) { return fopen(path, mode); }

void tm_plat_exit(int code) {
    tm_audio_close();                  /* OpenAL vor ExitProcess schliessen (audio.c) */
    fflush(NULL);
    ExitProcess((UINT)code);
}

const char* tm_plat_data_dir(void) {
    static char dir[MAX_PATH];
    if (dir[0]) return dir;
    if (getenv("TM_DATEN")) {                /* Testhilfe: anderer Datenordner */
        snprintf(dir, sizeof dir, "%s", getenv("TM_DATEN"));
        return dir;
    }
    PWSTR base = NULL;
    WCHAR w[MAX_PATH];
    if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_SavedGames, KF_FLAG_CREATE, NULL, &base))) {
        _snwprintf(w, MAX_PATH - 1, L"%s\\TechnoMage", base);
        w[MAX_PATH - 1] = 0;
        CreateDirectoryW(w, NULL);
        if (!WideCharToMultiByte(CP_ACP, 0, w, -1, dir, sizeof dir, NULL, NULL)) dir[0] = 0;
    }
    CoTaskMemFree(base);
    if (!dir[0]) {
        fprintf(stderr, "[plat] Ordner \"Gespeicherte Spiele\" nicht verfuegbar, nehme den Arbeitsordner\n");
        snprintf(dir, sizeof dir, ".");
    }
    return dir;
}

char tm_plat_sep(void) { return '\\'; }

void tm_plat_game_file(const char* game_dir, const char* name, char* out, size_t n) {
    snprintf(out, n, "%s\\%s", game_dir, name);
}

int tm_plat_mobile(void) { return 0; }
void tm_plat_brightness(int tenths) { (void)tenths; }
void tm_plat_want_rate(int fps) { (void)fps; }
int tm_plat_device(tm_device* d) { (void)d; return 0; }

const char* tm_plat_language(void) {
    static char v[9];
    if (!GetLocaleInfoA(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), LOCALE_SISO639LANGNAME, v, sizeof v)) v[0] = 0;
    return v;
}
