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

/* Anteile am Bild: Zeile ANTEILE je Sekunde, Mittel je Bild. Sie enthalten
 * einander: TILES und LIST liegen im Spiel, STEADY und GL in LIST. */
enum {
    PART_TILES,         /* Kachelzeichner in FUN_004482e0 samt Projektion */
    PART_LIST,          /* Tiefenliste umwandeln und zeichnen (FUN_00530e60) */
    PART_STEADY,        /* ruhige Eckpunkte: Punkte verschmelzen */
    PART_GL,            /* rgl_draw_clamp, also der Treiber */
    PART_UI,            /* neue Menues, Anzeigen */
    PART_PRESENT,       /* Bildausgabe ohne Puffertausch */
    PART_GPU,           /* TM_GPU=1: danach auf die Grafikkarte warten */
    PART_SWAP,          /* Puffertausch */
    PART_N
};
void tm_perf_part(int part, int64_t t0);

extern int tm_dx7_perf;                 /* --messen */
int64_t tm_perf_begin(void);            /* 0, wenn die Messung aus ist */
void tm_perf_end(int cat, int64_t t0);
void tm_perf_bytes(int cat, uint32_t n); /* Datenmenge zum Teilschritt */

#endif
