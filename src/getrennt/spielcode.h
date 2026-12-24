/*
 * Trennung von Hauptprogramm und Spielcode.
 *
 * Das Hauptprogramm (tm_recomp.exe) enthaelt nur eigenen Code und wird fertig
 * ausgeliefert. Der aus der TechnoMage.exe uebersetzte Code entsteht erst beim
 * Spieler (konverter/) und liegt in spielcode.dll. Die DLL holt sich Register
 * und Funktionen des Hauptprogramms ueber dessen Exporte (host.def); das
 * Hauptprogramm bekommt von ihr nur die Tabelle Adresse -> Funktion.
 *
 * Diese Datei wird vor native32.c eingebunden (/FI): Dort heisst die Tabelle
 * recomp_dispatch_table und waere sonst Teil des Programms.
 */
#ifndef TM_SPIELCODE_H
#define TM_SPIELCODE_H
#include "recomp_types.h"

/* Bei jeder Aenderung der Schnittstelle hochzaehlen (auch konverter/spielcode.py). */
#define TM_SPIELCODE_VERSION 1u

extern const recomp_dispatch_entry_t* tm_spielcode_table;
extern uint32_t tm_spielcode_count;

#define recomp_dispatch_table tm_spielcode_table
#define recomp_dispatch_count tm_spielcode_count

int tm_spielcode_load(void);

#endif
