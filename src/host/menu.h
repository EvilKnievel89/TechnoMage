#ifndef TM_MENU_H
#define TM_MENU_H
#include <stdint.h>

/* Einstellungsmenue im Hauptmenue (menu.c). Nach tm_display_init aufrufen. */
void tm_menu_init(const char* game_dir);

/* Lift-Patches: vor/nach dem Anzeigen des Hauptmenues (0x524422, 0x525645)
 * und Textsuche FUN_00418210 fuer eigene IDs "TMR_..." (0x4182C9). */
void tm_menu_main_args(uint32_t esp);
void tm_menu_main_after(void);
uint32_t tm_menu_text(uint32_t id);

/* Lift-Patch vor dem Anzeigen des Pausemenues (0x45046A): Filme raus,
 * "Speichern und Laden" (wie F11) hinein. */
void tm_menu_pause_args(uint32_t esp);

/* Fuer die neuen Menues (ui.c) */
typedef struct { int hrtf, lang; } tm_menu_set;                 /* 0/1, TM_LANG_*; Anzeige: grafik.h */
enum { TM_MAIN_NEW = 0, TM_MAIN_QUIT = 2, TM_PAUSE_RESUME = 0, TM_PAUSE_QUIT = 4 };   /* Originalplaetze */
uint32_t tm_menu_call(uint32_t va, int n, const uint32_t* args);   /* cdecl-Funktion des Spiels */
uint32_t tm_menu_main_table(void);
uint32_t tm_menu_pause_table(void);
void tm_menu_main_action(int orig);
/* Startpunkt bei INFERNAL_MENU=1 (22 zur Auswahl): um d weiter, d = 0 nur Text;
 * NULL ohne die Option */
const char* tm_menu_start(int d);
void tm_menu_pause_action(int orig);
void tm_menu_set_load(tm_menu_set* s);
void tm_menu_set_save(const tm_menu_set* s);
int  tm_menu_res_count(void);
const char* tm_menu_res_text(int i);
void tm_menu_res_size(int i, int* w, int* h);
int  tm_menu_res_find(int w, int h);                           /* Index, 0 wenn nicht dabei */
int  tm_menu_volume(int k);                                    /* 0 Geraeusche, 1 Musik, 2 Sprache; 0..10 */
void tm_menu_volume_set(int k, int value);

#endif
