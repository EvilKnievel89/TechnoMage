/*
 * hcom.h unter native32 (Windows, 32 Bit, flach): Gastspeicher ist der
 * Host-Speicher. Synthetische Shim-Adressen liegen in einem eigenen, nur
 * reservierten 64-KB-Bereich (nie ausfuehrbar, kollidiert weder mit dem
 * Spiel noch mit der Shim-Seite von native32). native32 fragt bei jedem
 * indirekten Aufruf zuerst recomp_lookup_manual (main.c -> hc_lookup).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "native32.h"
#include "hcom.h"

#define HC_MAX   4096u                  /* 64 KB / 16 Byte je Adresse */
static uint32_t g_base;
static hc_fn g_fn[HC_MAX];
static uint32_t g_n;

uint32_t hc_shim_va(hc_fn f) {
    for (uint32_t i = 0; i < g_n; i++)
        if (g_fn[i] == f) return g_base + 16u * i;
    if (!g_base) {
        g_base = (uint32_t)(uintptr_t)VirtualAlloc(NULL, 16u * HC_MAX, MEM_RESERVE, PAGE_NOACCESS);
        if (!g_base) { fprintf(stderr, "[hcom] Adressbereich nicht reservierbar\n"); exit(3); }
    }
    if (g_n == HC_MAX) { fprintf(stderr, "[hcom] zu viele Shims\n"); exit(3); }
    g_fn[g_n] = f;
    return g_base + 16u * g_n++;
}

hc_fn hc_lookup(uint32_t va) {
    uint32_t off = va - g_base;
    if (!g_base || off >= 16u * g_n || (off & 15u)) return NULL;
    return g_fn[off >> 4];
}

uint32_t hc_vtable(const hc_fn* methods, int n) {
    uint32_t* vt = hc_alloc(4u * (uint32_t)n);
    for (int i = 0; i < n; i++) vt[i] = methods[i] ? hc_shim_va(methods[i]) : 0;
    return GVA(vt);
}

void* hc_alloc(uint32_t n) { return calloc(1, n ? n : 1); }
void  hc_free(void* p) { free(p); }

/* Flach liegt jeder Host-Text schon im Gastspeicher. */
uint32_t hc_str(const char* s) { return GVA(s); }

uint32_t hc_call_guest(uint32_t va, int n, const uint32_t* args) {
    native32_call_guest(va, n, args);
    return g_eax;
}
