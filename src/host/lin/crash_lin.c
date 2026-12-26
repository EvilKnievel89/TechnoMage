/*
 * Absturzbericht unter Linux (Schritt 3e), Gegenstueck zu on_unhandled in
 * main.c (Windows, VEH): bei SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT Signal,
 * Fehleradresse (im Gastblock als Gastadresse), laufende Spielfunktion,
 * letzter Import, Register, die letzten indirekten Aufrufe und die Aufruf-
 * kette des Hosts. Ausgabe nach stderr und nach <Datenordner>/tm_absturz.log
 * (beim Start per Doppelklick ist keine Konsole zu sehen). Danach wie ohne
 * Bericht: Standardbehandlung des Signals.
 *
 * Mit RECOMP_LOCAL_REGS stehen die Register einer gerade laufenden
 * Spielfunktion in Locals; die globalen sind der Stand beim letzten Aufruf.
 */
#define _GNU_SOURCE
#ifndef __ANDROID__
#include <execinfo.h>
#endif
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "win32hle.h"
#include "plat.h"
#include "lin.h"

static const char* sig_name(int s) {
    switch (s) {
    case SIGSEGV: return "SIGSEGV (Speicherzugriff)";
    case SIGBUS:  return "SIGBUS";
    case SIGFPE:  return "SIGFPE (Rechenfehler)";
    case SIGILL:  return "SIGILL (ungueltiger Befehl)";
    case SIGABRT: return "SIGABRT (Abbruch)";
    default:      return "Signal";
    }
}

static void report(FILE* f, int sig, const siginfo_t* si) {
    uintptr_t a = (uintptr_t)si->si_addr, base = (uintptr_t)ADDR(0);
    fprintf(f, "\n=== tm_recomp: Absturz, %s, Adresse %p", sig_name(sig), si->si_addr);
    if (a >= base && a - base < 0x100000000ull) fprintf(f, " (Gastadresse 0x%08X)", (unsigned)(a - base));
    fprintf(f, " ===\n");
    fprintf(f, "Spielfunktion 0x%08X, letzter Import %s\n", g_cur_func, g_cur_import ? g_cur_import : "-");
    fprintf(f, "eax %08X ecx %08X edx %08X ebx %08X esp %08X ebp %08X esi %08X edi %08X\n",
            g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi);
    fprintf(f, "Letzte indirekte Aufrufe (Ziel <- aus):");
    for (uint32_t i = 0; i < 8 && i < g_icall_trace_idx; i++) {
        uint32_t k = (g_icall_trace_idx - 1 - i) & (ICALL_TRACE_SIZE - 1);
        fprintf(f, " %08X<-%08X", g_icall_trace[k], g_icall_from[k]);
    }
    fprintf(f, "\nAufrufkette (Host):\n");
    fflush(f);
#ifdef __ANDROID__
    tm_android_backtrace(f);
#else
    void* bt[40];
    int n = backtrace(bt, 40);
    backtrace_symbols_fd(bt, n, fileno(f));
#endif
}

static void on_crash(int sig, siginfo_t* si, void* uc) {
    (void)uc;
    static volatile sig_atomic_t busy;
    if (!busy) {
        busy = 1;
        report(stderr, sig, si);
        char p[1100];
        snprintf(p, sizeof p, "%s/tm_absturz.log", tm_plat_data_dir());
        FILE* f = fopen(p, "w");
        if (f) {
            report(f, sig, si);
            fclose(f);
            fprintf(stderr, "Bericht auch in %s\n", p);
        }
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

/* Ausweichstapel fuer den aufrufenden Thread (gilt je Thread), damit der
 * Bericht auch bei uebergelaufenem Stapel laeuft. */
void tm_crash_lin_thread(void) {
    stack_t ss = { .ss_sp = malloc(64 * 1024), .ss_size = 64 * 1024, .ss_flags = 0 };
    if (ss.ss_sp) sigaltstack(&ss, NULL);
}

void tm_crash_lin_init(void) {
    tm_crash_lin_thread();
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_crash;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    int sigs[] = { SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT };
    for (unsigned i = 0; i < sizeof sigs / sizeof sigs[0]; i++) sigaction(sigs[i], &sa, NULL);
    tm_plat_data_dir();                     /* Pfad jetzt bestimmen, nicht im Signal */
}
