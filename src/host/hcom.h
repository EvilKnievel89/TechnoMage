#ifndef TM_HCOM_H
#define TM_HCOM_H
/*
 * COM-Objekte und Rueckrufe fuer das Spiel, gleich unter native32 (Windows,
 * 32 Bit, flach) und win32hle (Linux, 64 Bit, Gastspeicher als Block)
 * (NOTES "Linux-Port 64 Bit, Schritt 2").
 *
 * Methoden sind Shims im Modell des gelifteten Codes: Beim Eintritt zeigt
 * g_esp auf [Ruecksprung][Arg0][Arg1]..., Arg0 ist bei COM-Methoden `this`.
 * Ein Shim liest seine Argumente mit HC_ARG, endet mit HC_RET (stdcall: der
 * Shim raeumt Ruecksprung und Argumente ab). Das Spiel ruft sie ueber
 * synthetische Gastadressen (hc_shim_va), die in vtables im Gastspeicher
 * stehen (hc_vtable). Ein Objekt beginnt mit der Gastadresse seiner vtable
 * (32 Bit), danach folgen beliebige Host-Daten; es liegt ganz im
 * Gastspeicher (hc_alloc).
 */
#include <stdint.h>
#include "guest.h"

typedef void (*hc_fn)(void);

/* Tabelle benannter Shims (Importe, die der Host beantwortet), Eintraege
 * { "Name", Funktion }: unter Windows die von native32, unter Linux die von
 * win32hle. */
#ifdef _WIN32
#include "native32.h"
typedef native32_shim_t tm_shim_t;
#else
#include "win32hle.h"
typedef win32hle_shim tm_shim_t;
#endif

#define HC_ARG(i)     MEM32(g_esp + 4u + 4u * (uint32_t)(i))
#define HC_RET(v, n)  do { g_eax = (uint32_t)(v); g_esp += 4u + 4u * (uint32_t)(n); return; } while (0)

/* Synthetische Gastadresse fuer einen Shim (dieselbe Funktion -> dieselbe Adresse). */
uint32_t hc_shim_va(hc_fn f);
/* vtable mit n Methoden im Gastspeicher, Rueckgabe ihre Gastadresse. */
uint32_t hc_vtable(const hc_fn* methods, int n);
/* Genullter Block im Gastspeicher (Objekte, Puffer, Texte fuer das Spiel). */
void* hc_alloc(uint32_t n);
void  hc_free(void* p);
/* Text des Hosts, den das Spiel behaelt: Kopie im Gastspeicher (einmal je Text). */
uint32_t hc_str(const char* s);
/* Spielfunktion aufrufen (stdcall, n Argumente), Rueckgabe eax. Auch aus einem Shim. */
uint32_t hc_call_guest(uint32_t va, int n, const uint32_t* args);
/* fuer recomp_lookup_manual des Hosts: Shim zu einer synthetischen Adresse */
hc_fn hc_lookup(uint32_t va);

#endif
