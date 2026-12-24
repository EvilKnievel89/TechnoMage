#ifndef TM_PERF_H
#define TM_PERF_H
#include <stdint.h>

/* Zeitmessung fuer --messen (Umsetzung in dx7.c, Ausgabe tm_messung.log):
 * Teilschritte innerhalb eines Bildes, die bei einem Haenger mit Anzahl und
 * Dauer gemeldet werden. */
enum {
    PERF_TEX,           /* Textur umwandeln + hochladen (dx7.c) */
    PERF_HD,            /* HD-Textur suchen/laden (texrep) */
    PERF_READBACK,      /* Zielbild zuruecklesen (Lock) */
    PERF_FOPEN,         /* CreateFileA des Spiels */
    PERF_FREAD,         /* ReadFile des Spiels */
    PERF_SOUND_LOAD,    /* WAV laden/dekodieren (audio.c) */
    PERF_SOUND_START,   /* Ton an OpenAL uebergeben (audio.c) */
    PERF_N
};

extern int tm_dx7_perf;                 /* --messen */
int64_t tm_perf_begin(void);            /* 0, wenn die Messung aus ist */
void tm_perf_end(int cat, int64_t t0);
void tm_perf_bytes(int cat, uint32_t n); /* Datenmenge zum Teilschritt */

#endif
