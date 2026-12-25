/*
 * hcom.h unter win32hle (Linux, 64 Bit, Gastspeicher als 4-GB-Block).
 * Shim-Adressen vergibt win32hle (win32hle_register, Namen "tm#<n>"; dort
 * gilt fuer alle Shims zusammen MAX_SHIMS 2048). Speicher fuer das Spiel aus
 * dem Gast-Heap von win32hle, Aufrufe ins Spiel ueber hle_call_guest.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hcom.h"

#define HC_MAX 1024u
static hc_fn g_fn[HC_MAX];
static uint32_t g_va[HC_MAX];
static uint32_t g_n;

uint32_t hc_shim_va(hc_fn f) {
    for (uint32_t i = 0; i < g_n; i++)
        if (g_fn[i] == f) return g_va[i];
    if (g_n == HC_MAX) { fprintf(stderr, "[hcom] zu viele Shims\n"); exit(3); }
    static char names[HC_MAX][12];
    snprintf(names[g_n], sizeof names[g_n], "tm#%u", g_n);
    win32hle_shim one[2] = { { names[g_n], f }, { NULL, NULL } };
    win32hle_register(one);
    g_fn[g_n] = f;
    g_va[g_n] = hle_resolve(names[g_n]);
    return g_va[g_n++];
}

/* Unter win32hle loest der Laufzeit-Code die Adressen selbst auf. */
hc_fn hc_lookup(uint32_t va) { (void)va; return NULL; }

uint32_t hc_vtable(const hc_fn* methods, int n) {
    uint32_t* vt = hc_alloc(4u * (uint32_t)n);
    for (int i = 0; i < n; i++) vt[i] = methods[i] ? hc_shim_va(methods[i]) : 0;
    return GVA(vt);
}

void* hc_alloc(uint32_t n) { return hle_alloc(n ? n : 1); }
void  hc_free(void* p) { if (p) hle_free(p); }

/* Texte des Hosts: eine Kopie im Gastspeicher je Text. Derselbe Puffer mit
 * neuem Inhalt bekommt eine neue Kopie (die alte bleibt, das Spiel koennte
 * sie noch halten). */
#define STR_MAX 256
static struct { const char* host; uint32_t va; } g_str[STR_MAX];
static int g_nstr;

uint32_t hc_str(const char* s) {
    if (!s) return 0;
    for (int i = 0; i < g_nstr; i++)
        if (g_str[i].host == s) {
            if (!strcmp(GP(const char*, g_str[i].va), s)) return g_str[i].va;
            g_str[i].va = hle_guest_strdup(s);
            return g_str[i].va;
        }
    uint32_t va = hle_guest_strdup(s);
    if (g_nstr < STR_MAX) {
        g_str[g_nstr].host = s;
        g_str[g_nstr].va = va;
        g_nstr++;
    }
    return va;
}

uint32_t hc_call_guest(uint32_t va, int n, const uint32_t* args) { return hle_call_guest(va, n, args); }
