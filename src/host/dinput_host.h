#ifndef TM_DINPUT_HOST_H
#define TM_DINPUT_HOST_H
#include <windows.h>
#include <stdint.h>

/* Eigenes DirectInput 7 fuer Tastatur und Mausrad (dinput.c). */
int tm_di_is_clsid(const void* clsid);                 /* CLSID_DirectInput? */
HRESULT tm_di_create(uint32_t iid, uint32_t* out);     /* CoCreateInstance: iid = Gastadresse, *out = Objekt (Gast) */
uint32_t tm_di_export(const char* name);               /* Exporte des Schein-Moduls "dinput.dll" (Shim-Adresse) */
int tm_di_key(unsigned dik);                              /* Taste (DIK_*) gedrueckt (ui.c) */
void tm_di_message(const MSG* m);                      /* jede vom Spiel abgeholte Meldung */

#endif
