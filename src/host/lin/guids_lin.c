/*
 * GUIDs aus ddraw.h, d3d.h und dinput.h, unter Linux an genau einer Stelle
 * definiert: Die Wine-Header definieren sie mit INITGUID ohne selectany, je
 * Datei waeren es doppelte Symbole. Unter Windows definieren d3dhook.c,
 * dinput.c und shims.c sie selbst.
 */
#define WIN32_LEAN_AND_MEAN
#define DIRECTINPUT_VERSION 0x0700
#include <windows.h>
#include <initguid.h>
#include <ddraw.h>
#include <d3d.h>
#include <dinput.h>
