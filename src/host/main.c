/*
 * TechnoMage recomp host (native32).
 *
 * Mappt die entpackte Original-EXE an ihrer festen Basis 0x00400000, bindet
 * ihre Importe an das echte Windows (native32_bind) und startet den gelifteten
 * Entry Point. Laeuft im Spielordner (Arbeitsverzeichnis = Spieldaten).
 *
 *   tm_recomp.exe [--image PFAD] [--timing]
 *                 [--aufloesung BxH] [--fenster | --vollbild]
 *                 [--keine-hd] [--hw-watch ADDR] [--trace-native] [--trace-callbacks]
 *                 [recomp_trace-Optionen]
 *
 * Standard fuer --image: TechnoMage_entpackt.exe im Arbeitsverzeichnis.
 * DirectDraw/Direct3D liefert der eigene OpenGL-Renderer (dx7.c).
 * Fenster/Vollbild und Aufloesung kommen aus der TechnoMage.ini (settings.c)
 * (display.c); ohne Angaben Vollbild in Desktop-Aufloesung. Zum Testen
 * ueberschreiben --aufloesung BxH (z. B. 1280x720,
 * 2560x1440; alter Name --res) die Aufloesung und --fenster / --vollbild den
 * Modus, ohne die Datei zu aendern.
 * HD-Texturseiten aus <Spielordner>\hd (texrep.c) werden genutzt, sofern
 * vorhanden; --keine-hd schaltet das ab.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "native32.h"
#include "recomp_trace.h"
#include "vergleich.h"
#include "crash_report.h"
#include "shims.h"
#include "hcom.h"
#include "display.h"
#include "steady.h"
#include "d3dhook.h"
#include "texrep.h"
#include "persp.h"
#include "grafik.h"
#include "savedir.h"
#include "gamepad.h"
#include "tasten.h"
#include "menu.h"
#include "perf.h"
#include "settings.h"
#include "lang.h"
#include "plat.h"

#define GUEST_BASE  0x00400000u
#define GUEST_ENTRY 0x0053E35Fu   /* AddressOfEntryPoint, Phase 1 */

/* Stack-Reserve des Threads, auf dem gelifteter Code laeuft: geliftete
 * Funktionen haben deutlich groessere Frames als die originalen. */
#define GUEST_THREAD_STACK (64u << 20)

/* Keine manuellen Overrides (noch). */
/* Eigene COM-Methoden und Exporte (hcom.h): synthetische Adressen -> Shims.
 * native32 fragt das bei jedem indirekten Aufruf zuerst. */
recomp_func_t recomp_lookup_manual(uint32_t va) { return hc_lookup(va); }

static LONG WINAPI on_unhandled(EXCEPTION_POINTERS* ep) {
    HMODULE mod = NULL;
    char name[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)ep->ExceptionRecord->ExceptionAddress, &mod))
        GetModuleFileNameA(mod, name, sizeof name);
    fprintf(stderr, "\n=== tm_recomp: unbehandelte Ausnahme 0x%08lX bei %p (%s+0x%lX), Zugriff auf %p ===\n",
            ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress, name,
            (unsigned long)((uintptr_t)ep->ExceptionRecord->ExceptionAddress - (uintptr_t)mod),
            ep->ExceptionRecord->NumberParameters >= 2 ? (void*)ep->ExceptionRecord->ExceptionInformation[1] : NULL);
    recomp_trace_flush();
    recomp_report_state("unbehandelte Ausnahme");
    native32_dump_icalls(16);
    fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}

/* --hw-watch ADDR: Hardware-Watchpoint (DR0) auf Schreibzugriffe an einer
 * Guest-Adresse (4 Byte). Jeder Treffer meldet Host-EIP (mit der PDB per
 * dbghelp auf die Zeile im generierten Code abbildbar) und den neuen Wert. */
static uint32_t g_watch;
static LONG g_watch_hits;

static LONG WINAPI on_watch(EXCEPTION_POINTERS* ep) {
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !(ep->ContextRecord->Dr6 & 1))
        return EXCEPTION_CONTINUE_SEARCH;
    /* TM_WATCH_VAL=hex: nur Schreibzugriffe mit diesem neuen Wert melden, dann
     * mit Zustand (aktuelle geliftete Funktion, letzte indirekte Aufrufe). */
    static int has_val = -1;
    static uint32_t val;
    if (has_val < 0) {
        const char* v = getenv("TM_WATCH_VAL");
        has_val = v != NULL;
        if (v) val = strtoul(v, NULL, 16);
    }
    if (has_val) {
        if (*(volatile uint32_t*)(uintptr_t)g_watch == val && InterlockedIncrement(&g_watch_hits) <= 3) {
            fprintf(stderr, "[watch] 0x%08X = 0x%08X, Host-EIP %p\n", g_watch, val, ep->ExceptionRecord->ExceptionAddress);
            recomp_report_state("watch: Wert getroffen");
            fflush(stderr);
        }
        ep->ContextRecord->Dr6 = 0;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    LONG n = InterlockedIncrement(&g_watch_hits);
    if (n <= 64) {
        fprintf(stderr, "[watch] #%ld 0x%08X = 0x%08X, Host-EIP %p\n", n, g_watch,
                *(volatile uint32_t*)(uintptr_t)g_watch, ep->ExceptionRecord->ExceptionAddress);
        if (*(volatile uint32_t*)(uintptr_t)g_watch == 0) recomp_report_state("watch: Wert 0");
        fflush(stderr);
    }
    ep->ContextRecord->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}

static void watch_thread(HANDLE t) {
    CONTEXT c = { 0 };
    c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
    c.Dr0 = g_watch;
    c.Dr7 = 1u | (1u << 16) | (3u << 18);  /* L0, RW0 = 01 (Schreiben), LEN0 = 11 (4 Byte) */
    AddVectoredExceptionHandler(1, on_watch);
    if (!SetThreadContext(t, &c))
        fprintf(stderr, "[watch] SetThreadContext fehlgeschlagen (%lu)\n", GetLastError());
    else
        fprintf(stderr, "[watch] Schreibzugriffe auf 0x%08X werden gemeldet\n", g_watch);
}

#ifdef TM_SPIELCODE_DLL
int tm_spielcode_load(void);            /* spielcode.c der Konverter-Fassung */
#endif

static DWORD WINAPI guest_thread(LPVOID unused) {
    (void)unused;
    native32_call_guest(GUEST_ENTRY, 0, NULL);
    return 0;
}

/* Das Programm hat kein Konsolenfenster. Ist die Ausgabe nicht umgeleitet
 * (2> datei), geht sie nach TechnoMage.log im Datenordner, bei jedem Start
 * neu. Der zweite Prozess (native32_hold_image) erbt die Datei. */
#define LOG_ENV "TM_PROTOKOLL"

static void log_init(void) {
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    if (h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN) return;
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s\\TechnoMage.log", tm_plat_data_dir());
    SetEnvironmentVariableA(LOG_ENV, "1");
    if (!freopen(path, "w", stderr)) return;
    h = (HANDLE)_get_osfhandle(_fileno(stderr));
    SetStdHandle(STD_ERROR_HANDLE, h);
    SetStdHandle(STD_OUTPUT_HANDLE, h);
}

/* Meldung, nach der das Programm endet: ohne Umleitung auch als Fenster. */
static void fatal(const char* fmt, ...) {
    char text[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    fprintf(stderr, "[host] %s\n", text);
    fflush(stderr);
    if (GetEnvironmentVariableA(LOG_ENV, NULL, 0)) tm_plat_warn(text);
}

int main(int argc, char** argv) {
    log_init();
    const char* image = "TechnoMage_entpackt.exe";
    int timing = 0;
    unsigned res_w = 0, res_h = 0;
    int window = -1;                       /* -1 = aus TechnoMage.ini */
    for (int i = 1; i < argc; i++) {
        int n = recomp_trace_arg(argc, argv, i);
        if (n) { i += n - 1; continue; }
        if (!strcmp(argv[i], "--image") && i + 1 < argc) image = argv[++i];
        else if (!strcmp(argv[i], "--timing")) timing = 1;
        else if (!strcmp(argv[i], "--keine-hd")) tm_texrep_off = 1;
        else if (!strcmp(argv[i], "--aufloesung") || !strcmp(argv[i], "--res")) {
            if (i + 1 >= argc || sscanf(argv[i + 1], "%u%*[xX]%u", &res_w, &res_h) != 2 || !res_w || !res_h) {
                fatal("%s braucht BxH, z. B. 1280x720 oder 2560x1440", argv[i]);
                return 2;
            }
            i++;
        }
        else if (!strcmp(argv[i], "--sichtweite") && i + 1 < argc) tm_view_arg = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--perspektive") && i + 1 < argc) tm_persp_arg = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--ruhige-ecken") && i + 1 < argc) tm_steady_arg = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--laden")) {
            /* Platz N (1..99), ohne Zahl der Schnellspeicherplatz 10 */
            tm_load_slot = 10;
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') tm_load_slot = atoi(argv[++i]);
            if (tm_load_slot < 1 || tm_load_slot > 99) {
                fatal("--laden braucht einen Platz 1..99");
                return 2;
            }
        }
        else if (!strcmp(argv[i], "--messen")) tm_dx7_perf = 1;
        else if (!strcmp(argv[i], "--hw-watch") && i + 1 < argc) g_watch = strtoul(argv[++i], NULL, 16);
        else if (!strcmp(argv[i], "--fenster")) window = 1;
        else if (!strcmp(argv[i], "--vollbild")) window = 0;
        else if (!strcmp(argv[i], "--trace-native")) native32_trace_native = 1;
        else if (!strcmp(argv[i], "--trace-callbacks")) native32_trace_callbacks = 1;
        else if (!strcmp(argv[i], "--help")) {
            fatal("tm_recomp [--image PFAD] [--timing] [--aufloesung BxH] [--fenster | --vollbild] [--sichtweite N] [--perspektive 0|1] [--ruhige-ecken 0|1] [--laden [N]] [--messen] [--keine-hd] [--hw-watch ADDR] [--trace-native] [--trace-callbacks]");
            recomp_trace_help();
            return 0;
        } else {
            fatal("Unbekannte Option %s", argv[i]);
            return 2;
        }
    }

    /* Haelt 0x00400000..+SizeOfImage frei, bevor Stack/Heaps des Prozesses
     * dort landen: startet den Host einmal neu (siehe native32.h). */
    if (!native32_hold_image(image, GUEST_BASE))
        fprintf(stderr, "[host] Adressbereich konnte nicht vorab reserviert werden, mappe trotzdem\n");

    native32_init();
    SetUnhandledExceptionFilter(on_unhandled);

    uint32_t span = native32_map(image, GUEST_BASE);
    if (!span) {
        fatal("%s fehlt oder l\xE4sst sich nicht laden (Adresse 0x%08X).", image, GUEST_BASE);
        return 3;
    }
    fprintf(stderr, "[host] %s gemappt: 0x%08X-0x%08X\n", image, GUEST_BASE, GUEST_BASE + span);

#ifdef TM_SPIELCODE_DLL
    /* Konverter-Fassung (scripts/publish.py): Der generierte Code liegt in
     * einer eigenen DLL, die erst beim Spieler entsteht. */
    if (!tm_spielcode_load()) return 3;
#endif

    /* Ordner des Images = Spielordner. */
    char game_dir[MAX_PATH], *file_part = NULL;
    if (!GetFullPathNameA(image, MAX_PATH, game_dir, &file_part) || !file_part) {
        fatal("Pfad von %s nicht bestimmbar", image);
        return 3;
    }
    file_part[-1] = 0;                     /* abschliessendes '\' abschneiden */

    /* Fenster/Vollbild und Aufloesung (TechnoMage.ini, Optionen) in den Guest. */
    tm_settings_init(game_dir);          /* TechnoMage.ini im Datenordner, vor allen Lesern */
    tm_grafik_init();                    /* Retro/Modern, FPS, VSync, Verbesserungen */
    tm_display_init(game_dir, res_w, res_h, window);
    tm_texrep_init(game_dir);
    tm_savedir_init(game_dir);
    tm_pad_init(game_dir);
    tm_keys_init(game_dir);
    tm_lang_init(game_dir);              /* Sprache (lang.c), vor dem Menue */
    tm_menu_init(game_dir);
    tm_test_init();
    native32_shim_t* shims;
    int nshims = tm_shims_init(game_dir, timing, &shims);

    int missing = native32_bind(GUEST_BASE, shims, nshims);
    if (missing)
        fprintf(stderr, "[host] %d Importe nicht aufgeloest\n", missing);

    HANDLE t = CreateThread(NULL, GUEST_THREAD_STACK, guest_thread, NULL,
                            STACK_SIZE_PARAM_IS_A_RESERVATION | CREATE_SUSPENDED, NULL);
    if (!t) {
        fatal("CreateThread fehlgeschlagen (%lu)", GetLastError());
        return 4;
    }
    if (g_watch) watch_thread(t);
    ResumeThread(t);
    WaitForSingleObject(t, INFINITE);
    DWORD code = 0;
    GetExitCodeThread(t, &code);
    recomp_trace_flush();
    return (int)code;
}
