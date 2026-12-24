#pragma once
/*
 * Zeichnen im Stil der neuen Menues (src/host/ui.c, ui_draw.c), hier mit GDI+,
 * damit das Installationsprogramm auch ohne OpenGL laeuft. Masse wie dort in
 * Einheiten von 1920 x 1080, Farben 0xAARRGGBB.
 */
#include <windows.h>
#include <objidl.h>
#include <algorithm>
using std::max;
using std::min;
#include <gdiplus.h>
#include <string>

enum { LINKS, MITTE, RECHTS };

#define C_TEXT   0xFFE9DCC0u
#define C_DIM    0xFFB5A588u
#define C_GOLD   0xFFFFD98Au
#define C_BRASS  0xFFB98A45u
#define C_NIGHT  0x00120C14u
#define C_MAGIC  0x00A46BFFu
#define C_OFF    0xFF75694Fu
#define ALPHA(c, a) (((c) & 0xFFFFFFu) | (uint32_t)((a) * 255.0f + 0.5f) << 24)

bool  z_start(HINSTANCE inst);                  // GDI+, Bilder und Schrift aus den Ressourcen
void  z_ende();
void  z_groesse(int w, int h);                  // Fenstergroesse in Pixeln
void  z_beginn();                               // Hintergrund
void  z_zeigen(HDC dc);
float z_masstab();                              // Pixel je Einheit

void  z_rechteck(float x, float y, float w, float h, uint32_t c);
void  z_verlauf(float x, float y, float w, float h, uint32_t links, uint32_t rechts);
void  z_rahmen(float x, float y, float w, float h, float t, uint32_t c);
void  z_schatten(float x, float y, float w, float h, float rand, float a);
void  z_linie(float x0, float y0, float x1, float y1, float dicke, uint32_t c);
void  z_zahnrad(float cx, float cy, float groesse, DWORD jetzt, float a);

// Menueschrift, senkrecht mittig in der Zeile h. Rueckgabe: Breite
float z_breite(const std::wstring& s, float em);
float z_text(const std::wstring& s, float x, float y, float h, float em, uint32_t c, int wo = LINKS);
void  z_schein(const std::wstring& s, float x, float y, float h, float em, uint32_t c, int wo = LINKS);
// Lesetext (Pfade, Erklaerungen), mit Umbruch; Rueckgabe: Hoehe
float z_absatz(const std::wstring& s, float x, float y, float w, float h, float em, uint32_t c);
// Pfad in einer Zeile, in der Mitte gekuerzt
void  z_pfad(const std::wstring& s, float x, float y, float w, float h, float em, uint32_t c);

// Schriftzug unten rechts: erst in der Menueschrift, dann aus der Datei des Spiels
void  z_logo_laden(const std::wstring& datei);
void  z_schriftzug(DWORD jetzt);
