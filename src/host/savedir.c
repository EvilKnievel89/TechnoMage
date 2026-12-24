/*
 * Spielstaende im Windows-Ordner "Gespeicherte Spiele" (Phase 6, NOTES
 * "Spielstand-Pfad").
 *
 * Das Spiel baut seine Pfade aus "Saves\TMN_%02d.TSG" (0x55B8A4) und legt
 * vorher "Saves" an (0x55BAD8), relativ zum Arbeitsverzeichnis. Die Puffer
 * dafuer sind nur 64 Byte gross, deshalb bleibt der Pfad im Spiel wie er ist.
 * Stattdessen biegen diese Shims Pfade, die mit "Saves\" beginnen (oder genau
 * "Saves" sind), auf <FOLDERID_SavedGames>\TechnoMage um. Die CRT des Spiels
 * benutzt dafuer CreateFileA (fopen, 0x5456A1), CreateDirectoryA (_mkdir,
 * 0x53DA42), DeleteFileA (remove, 0x53DC08) und FindFirstFileA (_stat,
 * 0x53DFBA). Alle anderen Pfade gehen unveraendert an Windows.
 *
 * Fest (Entscheidung des Nutzers 30.10.2026, NOTES "TechnoMage.ini in
 * Textform"); dort liegt auch die TechnoMage.ini (settings.c).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>     /* FOLDERID_SavedGames aus knownfolders.h in dieser Datei definieren */
#include <knownfolders.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include "native32.h"
#include "savedir.h"

static int   g_on;
static WCHAR g_dir[MAX_PATH];

void tm_savedir_init(const char* game_dir) {
    (void)game_dir;
    g_on = 0;
    if (getenv("TM_DATEN")) {               /* Testhilfe (shot.h): anderer Datenordner */
        g_on = MultiByteToWideChar(CP_ACP, 0, getenv("TM_DATEN"), -1, g_dir, MAX_PATH) > 0;
        fprintf(stderr, "[saves] Spielstaende in %ls (TM_DATEN)\n", g_dir);
        return;
    }
    PWSTR base = NULL;
    if (FAILED(SHGetKnownFolderPath(&FOLDERID_SavedGames, KF_FLAG_CREATE, NULL, &base))) {
        fprintf(stderr, "[saves] Ordner \"Gespeicherte Spiele\" nicht gefunden: Spielstaende im Spielordner\n");
        CoTaskMemFree(base);
        return;
    }
    _snwprintf(g_dir, MAX_PATH - 1, L"%s\\TechnoMage", base);
    g_dir[MAX_PATH - 1] = 0;
    CoTaskMemFree(base);
    if (!CreateDirectoryW(g_dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        fprintf(stderr, "[saves] %ls nicht anlegbar (%lu): Spielstaende im Spielordner\n", g_dir, GetLastError());
        return;
    }
    g_on = 1;
    fprintf(stderr, "[saves] Spielstaende in %ls\n", g_dir);
}

/* "Saves" oder "Saves\..." -> g_dir + Rest, als Unicode-Pfad. 0 = nicht umleiten. */
static int map(const char* p, WCHAR* out, size_t n) {
    if (!g_on || !p || _strnicmp(p, "Saves", 5) || (p[5] && p[5] != '\\' && p[5] != '/'))
        return 0;
    size_t k = wcslen(g_dir);
    if (k + 1 >= n) return 0;
    wcscpy(out, g_dir);
    if (!MultiByteToWideChar(CP_ACP, 0, p + 5, -1, out + k, (int)(n - k)))
        return 0;
    return 1;
}

#define ARGS ((uint32_t*)(uintptr_t)(g_esp + 4))

/* HANDLE WINAPI CreateFileA(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE) */
void tm_save_CreateFileA(void) {
    uint32_t* a = ARGS;
    const char* name = (const char*)(uintptr_t)a[0];
    WCHAR w[2 * MAX_PATH];
    HANDLE h;
    if (map(name, w, 2 * MAX_PATH))
        h = CreateFileW(w, a[1], a[2], (LPSECURITY_ATTRIBUTES)(uintptr_t)a[3], a[4], a[5], (HANDLE)(uintptr_t)a[6]);
    else
        h = CreateFileA(name, a[1], a[2], (LPSECURITY_ATTRIBUTES)(uintptr_t)a[3], a[4], a[5], (HANDLE)(uintptr_t)a[6]);
    g_eax = (uint32_t)(uintptr_t)h;
    g_esp += 4 + 7 * 4;
}

/* BOOL WINAPI CreateDirectoryA(LPCSTR, LPSECURITY_ATTRIBUTES) */
void tm_save_CreateDirectoryA(void) {
    uint32_t* a = ARGS;
    const char* name = (const char*)(uintptr_t)a[0];
    WCHAR w[2 * MAX_PATH];
    BOOL r;
    if (map(name, w, 2 * MAX_PATH))
        r = CreateDirectoryW(w, (LPSECURITY_ATTRIBUTES)(uintptr_t)a[1]);
    else
        r = CreateDirectoryA(name, (LPSECURITY_ATTRIBUTES)(uintptr_t)a[1]);
    g_eax = (uint32_t)r;
    g_esp += 4 + 2 * 4;
}

/* BOOL WINAPI DeleteFileA(LPCSTR) */
void tm_save_DeleteFileA(void) {
    uint32_t* a = ARGS;
    const char* name = (const char*)(uintptr_t)a[0];
    WCHAR w[2 * MAX_PATH];
    g_eax = (uint32_t)(map(name, w, 2 * MAX_PATH) ? DeleteFileW(w) : DeleteFileA(name));
    g_esp += 4 + 1 * 4;
}

/* HANDLE WINAPI FindFirstFileA(LPCSTR, LPWIN32_FIND_DATAA) */
void tm_save_FindFirstFileA(void) {
    uint32_t* a = ARGS;
    const char* name = (const char*)(uintptr_t)a[0];
    WIN32_FIND_DATAA* fd = (WIN32_FIND_DATAA*)(uintptr_t)a[1];
    WCHAR w[2 * MAX_PATH];
    HANDLE h;
    if (map(name, w, 2 * MAX_PATH)) {
        WIN32_FIND_DATAW fw;
        h = FindFirstFileW(w, &fw);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD err = GetLastError();
            memcpy(fd, &fw, offsetof(WIN32_FIND_DATAA, cFileName));   /* Attribute, Zeiten, Groesse */
            WideCharToMultiByte(CP_ACP, 0, fw.cFileName, -1, fd->cFileName, sizeof fd->cFileName, NULL, NULL);
            WideCharToMultiByte(CP_ACP, 0, fw.cAlternateFileName, -1, fd->cAlternateFileName,
                                sizeof fd->cAlternateFileName, NULL, NULL);
            SetLastError(err);
        }
    } else {
        h = FindFirstFileA(name, fd);
    }
    g_eax = (uint32_t)(uintptr_t)h;
    g_esp += 4 + 2 * 4;
}

