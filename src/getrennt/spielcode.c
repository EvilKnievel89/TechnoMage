/* Laedt spielcode.dll aus dem Ordner des Programms (siehe spielcode.h). */
#include <windows.h>
#include <stdio.h>
#include "spielcode.h"

const recomp_dispatch_entry_t* tm_spielcode_table;
uint32_t tm_spielcode_count;

/* Vom Header als "selectany" angelegt; hier benutzt, damit der Linker sie
 * behaelt und host.def sie exportieren kann. */
void* const tm_spielcode_keep[] = { &g_flag_k, &g_flag_a, &g_flag_b, &g_flag_cf,
                                    &recomp_yield_hook, &g_backedges, g_st_i64 };

typedef const recomp_dispatch_entry_t* (*table_fn)(uint32_t version, uint32_t* count);

static int fail(const char* text) {
    char msg[400];
    snprintf(msg, sizeof msg, "%s\n\nBitte das Spiel mit dem Konverter neu erstellen.", text);
    fprintf(stderr, "[spielcode] %s\n", text);
    MessageBoxA(NULL, msg, "TechnoMage", MB_OK | MB_ICONERROR);
    return 0;
}

int tm_spielcode_load(void) {
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH);
    char* end = n && n < MAX_PATH ? strrchr(path, '\\') : NULL;
    if (!end || end - path + 16 > MAX_PATH) return fail("Der Ordner des Programms ist nicht bestimmbar.");
    strcpy(end + 1, "spielcode.dll");
    HMODULE m = LoadLibraryA(path);
    if (!m) {
        char text[120];
        snprintf(text, sizeof text, "spielcode.dll fehlt oder passt nicht (Fehler %lu).", GetLastError());
        return fail(text);
    }
    table_fn get = (table_fn)(void*)GetProcAddress(m, "tm_spielcode");
    if (get) tm_spielcode_table = get(TM_SPIELCODE_VERSION, &tm_spielcode_count);
    if (!tm_spielcode_table || !tm_spielcode_count)
        return fail("spielcode.dll gehoert zu einer anderen Version des Programms.");
    fprintf(stderr, "[spielcode] %u Funktionen\n", tm_spielcode_count);
    return 1;
}
