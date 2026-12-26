#ifndef TM_PLAT_H
#define TM_PLAT_H
/*
 * Dienste des Betriebssystems fuer den gemeinsamen Host-Code (Linux-Port,
 * NOTES "Schritt 3"). Windows: plat_win.c, Linux: lin/plat_lin.c.
 * Einfache Win32-Funktionen (INI, Zeit, Dateien, Umgebung, Threads) benutzt
 * der gemeinsame Code direkt; unter Linux beantwortet sie lin/win_lin.c.
 * Hier steht nur, was dort keine eindeutige Entsprechung hat.
 */
#include <stdint.h>
#include <stdio.h>

/* Ein Fenster des Spiels ist vorne (Eingaben gehoeren dem Spiel). */
int tm_plat_focused(void);

/* Taste mit diesem Windows-VK gerade gedrueckt (wie GetAsyncKeyState & 0x8000). */
int tm_plat_key_down(int vk);

/* Aktuelle Aufloesung und Bildrate des Bildschirms (echte Pixel); hz 0 = unbekannt.
 * 0, wenn nicht ermittelbar (dann bleiben die Werte unveraendert). */
int tm_plat_desktop(unsigned* w, unsigned* h, unsigned* hz);

/* Bildraten (Hz), die der Bildschirm in seiner jetzigen Aufloesung kann, ohne
 * Reihenfolge; Rueckgabe: Anzahl. */
int tm_plat_rates(int* hz, int max);

/* Gastspeicher [va, va+n) ist lesbar (belegt und zugaenglich). */
int tm_plat_guest_readable(uint32_t va, uint32_t n);

/* Nachricht in die Warteschlange des Spielfensters (PostMessageA). */
void tm_plat_post(uint32_t hwnd, uint32_t msg, uint32_t wparam, uint32_t lparam);

/* Hinweisfenster (Warnung), kehrt nach dem Schliessen zurueck. */
void tm_plat_warn(const char* text);

/* Eine Bibliothek ist vorhanden (Windows: DLL neben der EXE, sonst laedt das
 * verzoegerte Binden sie beim ersten Aufruf; Linux: fest gebunden, immer 1). */
int tm_plat_have_lib(const char* windows_dll);

/* Bis zum Zeitpunkt now + ticks (QueryPerformanceCounter-Einheiten) warten,
 * moeglichst genau. */
void tm_plat_wait(int64_t ticks, int64_t freq);

/* Datei im Spielordner oeffnen; der Pfad wie unter Windows (Linux: ohne
 * Gross-/Kleinschreibung, Schreiben in den Ordner fuer Spielstaende). */
FILE* tm_plat_fopen(const char* path, const char* mode);

/* Handy: Einstellungen ohne Fenster, Tastenhinweise nur bei Controller oder
 * Tastatur. Linux: Testhilfe TM_HANDY=1. */
int tm_plat_mobile(void);

/* Handy: Bildschirmhelligkeit fuer dieses Programm, 1..10 = 10..100 %, 0 = die des Handys. */
void tm_plat_brightness(int tenths);

/* Handy: der Bildschirm soll mindestens fps Bilder zeigen (0 = so viele wie moeglich).
 * Er laeuft sonst im Spiel oft nur mit 60 Hz. PC: nichts. */
void tm_plat_want_rate(int fps);

/* Akku und Temperaturen des Geraets (nur Android, sonst 0). Temperaturen in
 * Grad Celsius, TM_NO_TEMP = nicht lesbar; cpu und gpu: heissester Fuehler. */
#define TM_NO_TEMP (-1000)
typedef struct tm_device_s { int percent, charging, battery, cpu, gpu; } tm_device;
int tm_plat_device(tm_device* d);

/* Anzeigesprache des Systems als Kuerzel (ISO 639, "de", "en", ...); "" = unbekannt. */
const char* tm_plat_language(void);

/* Programm sofort beenden (Ausgaben vorher geschrieben). */
void tm_plat_exit(int code);

/* Datenordner fuer Spielstaende und Einstellungen (angelegt): Windows
 * "Gespeicherte Spiele\TechnoMage", Linux $XDG_DATA_HOME/TechnoMage
 * (Vorgabe ~/.local/share/TechnoMage). Pfad des Hosts. */
const char* tm_plat_data_dir(void);
char tm_plat_sep(void);                  /* Trennzeichen fuer Pfade des Hosts */

/* Pfad des Hosts fuer eine Datei direkt im Spielordner (Linux: am Ort des
 * Spielordners, nicht im Datenordner). */
void tm_plat_game_file(const char* game_dir, const char* name, char* out, size_t n);

#endif
