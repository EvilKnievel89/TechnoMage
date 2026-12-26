#ifndef TM_AUDIO_H
#define TM_AUDIO_H
#include "hcom.h"

/* Liest [Ton] HRTF (auto | an | aus) und EAX (an | aus) aus der TechnoMage.ini (settings.c).
 * *shims = Ersatz fuer alle vom Spiel benutzten mss32-Funktionen (Miles wird
 * nie geladen), Rueckgabe ihre Anzahl. Ohne OpenAL32.dll stumm. */
int tm_audio_init(const char* game_dir, tm_shim_t** shims);
/* [Ton] HRTF und EAX aus der TechnoMage.ini, nach tm_settings_init. */
void tm_audio_config(void);

/* HRTF gerade an? Umschalten im laufenden Betrieb (alcResetDeviceSOFT);
 * ohne OpenAL ohne Wirkung. */
int tm_audio_hrtf(void);
void tm_audio_set_hrtf(int on);

/* Ton anhalten, solange die App im Hintergrund ist (Android). */
void tm_audio_pause(int on);

/* OpenAL-Kontext und -Geraet schliessen (vor dem Prozessende). */
void tm_audio_close(void);

#endif
