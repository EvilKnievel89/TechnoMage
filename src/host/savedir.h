#ifndef TM_SAVEDIR_H
#define TM_SAVEDIR_H

/* Spielstaende fest im Ordner "Gespeicherte Spiele\TechnoMage" (NOTES
 * "TechnoMage.ini in Textform"). */
void tm_savedir_init(const char* game_dir);

/* Shims (native32): Pfade "Saves\..." in den Spielstand-Ordner umbiegen. */
void tm_save_CreateFileA(void);
void tm_save_CreateDirectoryA(void);
void tm_save_DeleteFileA(void);
void tm_save_FindFirstFileA(void);

#endif
