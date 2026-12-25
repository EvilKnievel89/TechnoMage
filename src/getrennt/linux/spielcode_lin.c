/* Laedt spielcode.so aus dem Ordner des Programms (siehe spielcode.h). Die .so
 * findet Register und Funktionen des Hauptprogramms ueber dessen Symboltabelle
 * (-rdynamic); fehlt dort etwas, meldet es dlopen. */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <SDL.h>
#include "spielcode.h"

const recomp_dispatch_entry_t* tm_spielcode_table;
uint32_t tm_spielcode_count;

/* Schwache Definitionen aus dem Header, hier benutzt, damit sie im Programm sind */
void* const tm_spielcode_keep[] = { &g_flag_k, &g_flag_a, &g_flag_b, &g_flag_cf,
                                    &recomp_yield_hook, &g_backedges, g_st_i64 };

typedef const recomp_dispatch_entry_t* (*table_fn)(uint32_t version, uint32_t* count);

static int fail(const char* text) {
    char msg[600];
    snprintf(msg, sizeof msg, "%s\n\nBitte TechnoMage noch einmal installieren.\nPlease install TechnoMage again.", text);
    fprintf(stderr, "[spielcode] %s\n", text);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "TechnoMage", msg, NULL);
    return 0;
}

int tm_spielcode_load(void) {
    char path[1100];
    ssize_t n = readlink("/proc/self/exe", path, sizeof path - 16);
    char* end = n > 0 ? (path[n] = 0, strrchr(path, '/')) : NULL;
    if (!end) return fail("/proc/self/exe");
    strcpy(end + 1, "spielcode.so");
    void* m = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!m) return fail(dlerror());
    table_fn get = (table_fn)dlsym(m, "tm_spielcode");
    if (get) tm_spielcode_table = get(TM_SPIELCODE_VERSION, &tm_spielcode_count);
    if (!tm_spielcode_table || !tm_spielcode_count) return fail("spielcode.so: falsche Version / wrong version");
    fprintf(stderr, "[spielcode] %u Funktionen\n", tm_spielcode_count);
    return 1;
}
