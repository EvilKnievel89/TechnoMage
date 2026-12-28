#ifndef TM_GRAFIK_H
#define TM_GRAFIK_H

/* Anzeige-Einstellungen, die im laufenden Spiel wechseln (grafik.c, NOTES
 * "Anzeige im laufenden Spiel umschalten"):
 *   Retro  - wie das Original: 640x480 in 4:3, grobe Bildpunkte, ohne die
 *            Verbesserungen von tm_recomp
 *   Modern - gewaehlte Aufloesung und alle Verbesserungen; einzelne lassen sich
 *            in TechnoMage.ini abschalten */
enum { TM_DEV_OFF, TM_DEV_PAUSE, TM_DEV_ALWAYS };
typedef struct {
    int full;                   /* 1 = Vollbildfenster, 0 = Fenster */
    int w, h;                   /* Aufloesung; bei Retro nur die Groesse des Fensters */
    int retro, vsync, fps;      /* fps 0 = ohne Grenze */
    int show_fps;               /* Bildrate im Bild anzeigen */
    int show_dev;               /* Akku und Temperaturen (nur Android): TM_DEV_* */
    int smooth;                 /* Kantenglaettung (nur Android; am PC gehoert sie zu Modern) */
    int bright;                 /* Bildschirmhelligkeit in Zehnteln (nur Android), 0 = wie das Handy */
} tm_grafik_set;

/* Liest [Anzeige] Grafik, FPS, VSync und die Verbesserungen. Nach
 * tm_settings_init, vor tm_display_init. */
void tm_grafik_init(void);
int  tm_grafik_retro(void);

void tm_grafik_get(tm_grafik_set* s);            /* was gerade gilt */
void tm_grafik_save(const tm_grafik_set* s);     /* in die Datei; gilt ab dem naechsten Bild */

/* dx7.c, nach jeder Bildausgabe: uebernimmt, was tm_grafik_save hinterlassen hat. */
void tm_grafik_frame(void);

/* Waehlbare Bildraten: was der Bildschirm kann (bis TM_FPS_MAX), dazu 60 und
 * die eingestellte. Aufsteigend, 0 (ohne Grenze) am Ende. */
#define TM_FPS_MAX 240
int tm_grafik_rates(int* hz, int max);

#endif
