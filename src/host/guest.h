#ifndef TM_GUEST_H
#define TM_GUEST_H
/*
 * Gastadressen im Host-Code (Linux-Port 64 Bit, NOTES "Linux 64 Bit").
 *
 * Das Spiel rechnet mit 32-Bit-Adressen. Unter Windows (native32, flach,
 * RECOMP_FLAT_MEMORY) sind das Host-Adressen, alle Makros hier tun nichts.
 * Im 64-Bit-Host (win32hle, RECOMP_MEM_BASE) liegt der Gastspeicher als ein
 * 4-GB-Block bei ADDR(0). ADDR und MEM8..MEM32 kommen aus recomp_types.h.
 *
 *   G8/G16/G32(va)  Wert an einer Gastadresse (lesen und schreiben)
 *   GP(T, va)       Gastadresse -> Zeiger vom Typ T (0 bleibt NULL)
 *   GVA(p)          Zeiger in den Gastspeicher -> Gastadresse (NULL -> 0)
 *   GH(T, v)        Handle (HWND, HMODULE, HANDLE) aus einem 32-Bit-Wert
 *   H32(h)          Handle -> 32-Bit-Wert
 *   HOST32(p)       Host-Objekt oder -Funktion, die das Spiel als 32-Bit-Wert
 *                   behaelt (COM-Objekte, Rueckrufe, Texte des Hosts)
 *   HOSTP(T, v)     und zurueck
 * HOST32/HOSTP sind nur flach richtig. Im 64-Bit-Host muessen diese Objekte
 * im Gastspeicher liegen bzw. ueber Shim-Adressen laufen (Schritt 2 der
 * Portierung); die Makros markieren die Stellen dafuer.
 */
#include <stdint.h>
#include "recomp_types.h"

#define G8(va)      MEM8(va)
#define G16(va)     MEM16(va)
#define G32(va)     MEM32(va)
#define GP(T, va)   ((T)(uintptr_t)((uint32_t)(va) ? ADDR(va) : 0))
#define GVA(p)      ((uint32_t)((p) ? (uintptr_t)(p) - ADDR(0) : 0))
#define GH(T, v)    ((T)(uintptr_t)(uint32_t)(v))
#define H32(h)      ((uint32_t)(uintptr_t)(h))
#define HOST32(p)   ((uint32_t)(uintptr_t)(p))
#define HOSTP(T, v) ((T)(uintptr_t)(uint32_t)(v))

#endif
