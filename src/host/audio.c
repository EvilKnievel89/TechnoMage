/*
 * Ton ohne Miles: die vom Spiel benutzte Teilmenge von mss32.dll auf OpenAL
 * Soft (Phase 6, Schritt 2; NOTES "Schritt 2 Ton").
 *
 * Das Spiel ruft rund 45 Miles-Funktionen auf, alle aus dem Tonteil
 * 0x429990-0x42AE00 (Dekompilat analysis/decomp_snd.c):
 *   - 2 Kanaele fuer Musik und Sprache: AIL_set_sample_file mit einem WAV-Abbild
 *     im Speicher (Musik IMA-ADPCM stereo 44,1 kHz, Sprache IMA-ADPCM mono
 *     22,05 kHz), Lautstaerke-Rampen pro Bild, Position merken/setzen;
 *   - bis zu 16 2D-Samples: 16-Bit-mono-PCM im Speicher, Lautstaerke, Pan, Rate;
 *   - bis zu 32 3D-Samples: dasselbe mit Position, Doppler, Abstaenden,
 *     Occlusion/Obstruction und Hallanteil; ein Zuhoerer.
 * Gestartet wird gesammelt pro Bild (AIL_resume_sample/_3D_sample).
 *
 * Die Shims laufen im gelifteten Modell (Argumente ab g_esp + 4, Rueckgabe in
 * g_eax, stdcall: Ruecksprung + Argumente selbst abraeumen), wie in shims.c.
 * Handles sind Zeiger auf eigene Strukturen (32-Bit-Host).
 *
 * Semantik, wo das Spiel sie nicht selbst festlegt (Quelle: openmiles,
 * github.com/maci0/openmiles, src/mss.h und src/engine/digital.zig, Stand
 * 28.10.2026; dort aus dem SDK abgeleitet):
 *   - Status: SMP_DONE 2 nach init und am Ende, SMP_PLAYING 4;
 *   - Lautstaerke 0..127 -> Verstaerkung (v/127)^(10/6), Pan 0..127, 64 Mitte,
 *     linear;
 *   - Schleifenzahl 0 = endlos, 1 = einmal;
 *   - 3D: linkshaendige Koordinaten (Z wird fuer OpenAL umgedreht),
 *     Geschwindigkeit pro Millisekunde;
 *   - AILSOUNDINFO (Miles 6, 36 Byte): format, data_ptr, data_len, rate, bits,
 *     channels, ...
 * Positionen (AIL_sample_position) sind Bytes in den Originaldaten; bei
 * IMA-ADPCM wird auf Bloecke umgerechnet.
 *
 * Lange IMA-ADPCM-Dateien (Musik) werden nicht auf einmal dekodiert (bis 90 ms
 * fuer 21 MB, Haenger beim Musikwechsel, NOTES "Stottern"): sofort nur die
 * ersten HEAD_SEC Sekunden, den Rest ein Hintergrund-Thread in denselben
 * Puffer. Bis er fertig ist, spielt die Quelle Anfang und Rest als zwei
 * Puffer in der Warteschlange; pump() haengt den Rest an, sobald er da ist.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>     /* WAVEFORMATEX fuer dsound.h (WIN32_LEAN_AND_MEAN laesst es weg) */
#include <dsound.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <AL/al.h>
#include <AL/alc.h>
#include <AL/alext.h>
#include <AL/efx.h>
#include "audio.h"
#include "adpcm.h"
#include "perf.h"
#include "guest.h"
#include "port.h"
#include "hcom.h"
#include "plat.h"
#include "settings.h"

#define SMP_DONE     2
#define SMP_PLAYING  4

enum { H_SAMPLE = 0x534D5031, H_LISTENER = 0x4C53544E, H_PROVIDER = 0x50524F56 };

typedef struct {
    uint32_t magic;          /* H_SAMPLE */
    int is3d;
    ALuint src, buf;
    int16_t* pcm;            /* eigene Daten (Datei-Samples), sonst NULL */
    const void* data;        /* PCM im Spielspeicher (Speicher-Samples) */
    uint32_t len;            /* Bytes PCM */
    int channels, rate, base_rate;
    int dirty;               /* Puffer neu fuellen */
    int started;             /* seit init/end gestartet */
    int loop;                /* Schleifenzahl Miles */
    int volume, pan;
    uint32_t pos;            /* Startposition, Bytes Originaldaten */
    /* Umrechnung Position: Originaldaten-Bytes <-> PCM-Frames */
    int adpcm, block_align, spb;
    float occl, obstr, fx;
    /* Hintergrund-Dekodierung (lange ADPCM-Dateien) */
    HANDLE dec;              /* Thread, NULL = keiner */
    volatile LONG dec_done;
    uint8_t* dec_src;        /* Kopie der restlichen ADPCM-Bloecke */
    uint32_t dec_blocks;
    uint32_t head_len;       /* Bytes PCM, die sofort dekodiert wurden; 0 = alles */
    int parts;               /* Quelle spielt Anfang + Rest als Warteschlange */
    int rest_queued;         /* Rest (buf2) in der Warteschlange */
    ALuint buf2;
    ALuint filter;           /* direkter Weg: Occlusion/Obstruction */
    ALuint sfilter;          /* Hall-Send: Hallanteil als Verstaerkung */
    int master;              /* Effekt-Lautstaerke des Spiels beim letzten set_volume, -1 = unbekannt */
} Sample;

/* Handles fuer das Spiel liegen im Gastspeicher (hc_alloc, tm_audio_init). */
static uint32_t *g_listener, *g_provider;
static const char g_provider_name[] = "OpenAL Soft";

static int g_on;
static int g_al;                        /* OpenAL32.dll geladen */
static int g_hrtf = ALC_DONT_CARE_SOFT;
static ALCdevice* g_dev;
static ALCcontext* g_ctx;
static int g_efx;
static ALuint g_slot, g_reverb;
static float g_decay = 1.49f;
static int g_room;                  /* Hall aktiv (Raumtyp gesetzt oder Hall=an) */
enum { HALL_AUS, HALL_SPIEL, HALL_AN };
static int g_hall = HALL_SPIEL;     /* [Ton] Hall */
#ifdef _WIN32
static IDirectSound* g_ds;          /* fuer Bink (Filmton), siehe s_get_DirectSound_info */
#endif
static char* g_redist;                  /* Gastspeicher, MAX_PATH */
static int g_log;                   /* TM_TON_LOG=n: die ersten n Starts protokollieren */

static LPALGENFILTERS p_alGenFilters;
static LPALDELETEFILTERS p_alDeleteFilters;
static LPALFILTERI p_alFilteri;
static LPALFILTERF p_alFilterf;
static LPALGENEFFECTS p_alGenEffects;
static LPALEFFECTI p_alEffecti;
static LPALEFFECTF p_alEffectf;
static LPALGENAUXILIARYEFFECTSLOTS p_alGenAuxiliaryEffectSlots;
static LPALAUXILIARYEFFECTSLOTI p_alAuxiliaryEffectSloti;

/* ------------------------------------------------------------ Hilfen */

#define ARGS ((uint32_t*)ADDR(g_esp + 4))   /* Gaststapel, nie 0 */
#define MRET(v, n) do { g_eax = (uint32_t)(v); g_esp += 4 + (n) * 4; } while (0)

static float argf(const uint32_t* a, int i) {
    float f;
    memcpy(&f, &a[i], 4);
    return f;
}

static Sample* smp(uint32_t h) {
    Sample* s = GP(Sample*, h);
    return s && s->magic == H_SAMPLE ? s : NULL;
}

/* Lautstaerke 0..127 -> Verstaerkung. Linear: Mit der Kurve (v/127)^(10/6)
 * aus openmiles waren die Effekte leiser als mit Miles (Hoervergleich des
 * Nutzers, 28.10.2026); das Spiel gibt vielen 3D-Geraeuschen nur 4..19. */
static float vol_gain(int v) {
    if (v <= 0) return 0.0f;
    if (v >= 127) return 1.0f;
    return v / 127.0f;
}

/* ------------------------------------------------------------ Hintergrund-Dekodierung */
#define HEAD_SEC 3

static DWORD WINAPI dec_thread(LPVOID p) {
    Sample* s = p;
    uint32_t head_frames = s->head_len / (2u * (uint32_t)s->channels);
    tm_ima_decode_blocks(s->dec_src, s->dec_blocks, s->channels, s->block_align, s->spb,
                         s->pcm + (size_t)head_frames * s->channels);
    InterlockedExchange(&s->dec_done, 1);
    return 0;
}

/* Auf den Thread warten und aufraeumen; danach ist s->pcm vollstaendig. */
static void dec_wait(Sample* s) {
    if (!s->dec) return;
    WaitForSingleObject(s->dec, INFINITE);
    CloseHandle(s->dec);
    s->dec = NULL;
    free(s->dec_src);
    s->dec_src = NULL;
}

/* Rest anhaengen, sobald dekodiert (jedes Bild ueber check_master). */
static void pump(Sample* s) {
    if (!s->parts || s->rest_queued || !s->dec_done) return;
    dec_wait(s);
    int64_t t0 = tm_perf_begin();
    uint32_t frame = 2u * (uint32_t)s->channels;
    uint32_t rest = (s->len & ~(frame - 1)) - s->head_len;
    alBufferData(s->buf2, s->channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16,
                 (const uint8_t*)s->pcm + s->head_len, (ALsizei)rest, s->base_rate);
    alSourceQueueBuffers(s->src, 1, &s->buf2);
    s->rest_queued = 1;
    tm_perf_end(PERF_SOUND_START, t0);
    tm_perf_bytes(PERF_SOUND_START, rest);
    ALint st = 0, off = 0;
    alGetSourcei(s->src, AL_SOURCE_STATE, &st);
    alGetSourcei(s->src, AL_SAMPLE_OFFSET, &off);
    fprintf(stderr, "[ton] Rest angehaengt (%u Bytes), Quelle %s bei %.2f s von %.2f s Anfang\n", rest,
            st == AL_PLAYING ? "spielt" : "steht", s->base_rate ? (double)off / s->base_rate : 0.0,
            s->base_rate ? (double)s->head_len / (2.0 * s->channels * s->base_rate) : 0.0);
}

/* WAV-Abbild (RIFF) laden: PCM 16 Bit oder IMA-ADPCM. 1 = ok. */
static int load_wav(Sample* s, const uint8_t* img) {
    if (!img || memcmp(img, "RIFF", 4) || memcmp(img + 8, "WAVE", 4)) return 0;
    uint32_t size = *(const uint32_t*)(img + 4) + 8, off = 12;
    const uint8_t* fmt = NULL;
    const uint8_t* data = NULL;
    uint32_t dlen = 0;
    while (off + 8 <= size) {
        uint32_t cl = *(const uint32_t*)(img + off + 4);
        if (!memcmp(img + off, "fmt ", 4)) fmt = img + off + 8;
        else if (!memcmp(img + off, "data", 4)) { data = img + off + 8; dlen = cl; }
        off += 8 + ((cl + 1) & ~1u);
    }
    if (!fmt || !data) return 0;
    int tag = *(const uint16_t*)fmt, ch = *(const uint16_t*)(fmt + 2);
    int rate = (int)*(const uint32_t*)(fmt + 4), align = *(const uint16_t*)(fmt + 12);
    int bits = *(const uint16_t*)(fmt + 14);
    if (ch < 1 || ch > 2) return 0;
    dec_wait(s);
    free(s->pcm);
    s->pcm = NULL;
    s->data = NULL;
    s->head_len = 0;
    s->dec_done = 0;
    s->parts = s->rest_queued = 0;     /* nie Rest neuer Daten an alte Quelle haengen */
    if (tag == 0x11 && bits == 4 && align > 4 * ch) {
        int spb = *(const uint16_t*)(fmt + 18);
        uint32_t blocks = dlen / align, frames = blocks * spb;
        uint32_t head = spb > 0 ? ((uint32_t)rate * HEAD_SEC + spb - 1) / spb : blocks;
        s->pcm = malloc((size_t)frames * ch * 2 + 2);
        if (!s->pcm) return 0;
        s->len = frames * ch * 2;
        s->adpcm = 1;
        s->block_align = align;
        s->spb = spb;
        s->channels = ch;
        if (blocks > head * 2) {
            /* lang: Anfang jetzt, Rest im Hintergrund (Kopie der Bloecke, das
             * Spiel kann sein WAV-Abbild danach freigeben) */
            tm_ima_decode_blocks(data, head, ch, align, spb, s->pcm);
            s->head_len = head * spb * ch * 2;
            s->dec_blocks = blocks - head;
            s->dec_src = malloc((size_t)s->dec_blocks * align);
            if (s->dec_src) {
                memcpy(s->dec_src, data + (size_t)head * align, (size_t)s->dec_blocks * align);
                s->dec = CreateThread(NULL, 0, dec_thread, s, 0, NULL);
            }
            if (!s->dec) {                     /* Rueckfall: jetzt dekodieren */
                tm_ima_decode_blocks(data + (size_t)head * align, blocks - head, ch, align, spb,
                                     s->pcm + (size_t)head * spb * ch);
                free(s->dec_src);
                s->dec_src = NULL;
                s->head_len = 0;
            }
        } else {
            tm_ima_decode_blocks(data, blocks, ch, align, spb, s->pcm);
        }
    } else if (tag == 1 && bits == 16) {
        s->pcm = malloc(dlen + 2);
        if (!s->pcm) return 0;
        memcpy(s->pcm, data, dlen);
        s->len = dlen;
        s->adpcm = 0;
    } else {
        fprintf(stderr, "[ton] WAV-Format %d/%d Bit nicht unterstuetzt\n", tag, bits);
        return 0;
    }
    s->channels = ch;
    s->rate = s->base_rate = rate;
    s->dirty = 1;
    s->pos = 0;
    return 1;
}

/* Position in Originaldaten-Bytes <-> PCM-Frames */
static uint32_t pos_to_frames(const Sample* s, uint32_t pos) {
    if (s->adpcm) return pos / s->block_align * s->spb;
    return pos / (2 * s->channels);
}

static uint32_t frames_to_pos(const Sample* s, uint32_t f) {
    if (s->adpcm) return f / s->spb * s->block_align;
    return f * 2 * s->channels;
}

/* ------------------------------------------------------------ Quellen */

/* Effekt-Lautstaerke des Spiels (0..127, FUN_0042ad80; Optionen "Lautstaerke
 * Sounds"). Das Spiel rechnet sie beim Starten und bei Positions-Updates in
 * die Lautstaerke jedes Geraeuschs ein (FUN_0042a5b0, FUN_0042a2f0,
 * FUN_0042a240), laufende Dauergeraeusche (Umgebung, mit Hall) behalten aber
 * die alte. Hier wird die Verstaerkung von Speicher-Samples (Geraeusche, nicht
 * Musik/Sprache) nachgefuehrt, wenn sie sich aendert (Meldung des Nutzers:
 * Hall blieb laut, obwohl alles auf leise stand). */
#define SFX_MASTER ((int32_t)G32(0x0055B838u))

static Sample* g_all[128];
static int g_last_master = -1;

static void apply_gain(Sample* s) {
    float g = vol_gain(s->volume);
    if (!s->pcm && s->master > 0) {
        g *= (float)SFX_MASTER / (float)s->master;
        if (g > 1.0f) g = 1.0f;
    }
    alSourcef(s->src, AL_GAIN, g);
}

/* Testhilfe (Wunsch des Nutzers): Mit INFERNAL_MENU in TECHMAGE.CFG (0x7FD568)
 * aendern Num+ / Num- die Nachhallzeit um 0,1 s und Num* / Num/ die Hallstaerke
 * (Faktor auf den Hallanteil des Spiels) um 0,1; die Werte stehen im Log. Nur
 * wenn ein Fenster des Spiels vorne ist. Wirkt sofort auf alle hallenden
 * Geraeusche (Effekt im gemeinsamen Effekt-Slot). */
#define INFERNAL_MENU ((int32_t)G32(0x007FD568u))

static int g_decay_user;            /* per Taste gesetzt: Vorgabe des Spiels nicht mehr uebernehmen */
static float g_fx_scale = 1.0f;     /* Faktor auf den Hallanteil des Spiels (Testhilfe) */
static float g_last_fx;             /* zuletzt vom Spiel gesetzter Hallanteil, fuers Log */
static void apply_filter(Sample* s);

/* Taste neu gedrueckt? (nur wenn ein Fenster des Spiels vorne ist) */
static int pressed(int vk, int* prev, int front) {
    int down = front && tm_plat_key_down(vk);
    int hit = down && !*prev;
    *prev = down;
    return hit;
}

static void debug_keys(void) {
    static int p_plus, p_minus, p_mul, p_div;
    if (!g_efx || !INFERNAL_MENU) return;
    int front = tm_plat_focused();
    float ds = pressed(VK_MULTIPLY, &p_mul, front) ? 0.1f : pressed(VK_DIVIDE, &p_div, front) ? -0.1f : 0.0f;
    if (ds != 0.0f) {
        g_fx_scale += ds;
        if (g_fx_scale < 0.0f) g_fx_scale = 0.0f;
        if (g_fx_scale > 3.0f) g_fx_scale = 3.0f;
        for (int i = 0; i < (int)(sizeof g_all / sizeof g_all[0]); i++)
            if (g_all[i]) apply_filter(g_all[i]);
        fprintf(stderr, "[ton] Hallstaerke x%.1f (Hallanteil der Gegend zuletzt %.3f, Hall %s)\n", g_fx_scale,
                g_last_fx, g_room ? "an" : "aus");
    }
    float d = pressed(VK_ADD, &p_plus, front) ? 0.1f : pressed(VK_SUBTRACT, &p_minus, front) ? -0.1f : 0.0f;
    if (d == 0.0f) return;
    g_decay_user = 1;
    g_decay += d;
    if (g_decay < 0.1f) g_decay = 0.1f;
    if (g_decay > 20.0f) g_decay = 20.0f;
    p_alEffectf(g_reverb, AL_REVERB_DECAY_TIME, g_decay);
    p_alAuxiliaryEffectSloti(g_slot, AL_EFFECTSLOT_EFFECT, (ALint)g_reverb);
    fprintf(stderr, "[ton] Nachhallzeit %.1f s (Hall %s)\n", g_decay, g_room ? "an" : "aus");
}

/* Hallanteil der Gegend wie FUN_00519dd0 ihn an die Geraeusche gibt
 * (FUN_0042a1f0): Byte +6 des Gegend-Eintrags [0x55FBD0], nur bei EAX-Modus 3,
 * mal 0x59CC7C (= Byte beim Levelstart / 127, FUN_0042a6f0), / 127. Jede
 * Aenderung ins Log (Wunsch des Nutzers). */
uint32_t tm_audio_eax_mode(uint32_t mode);

static void hall_watch(void) {
    static float last = -1.0f;
    uint32_t area = G32(0x0055FBD0u);
    int now = area ? (int)(int8_t)G8(area + 6) : 0;
    float load = MEMF(0x0059CC7Cu);
    int eax = tm_audio_eax_mode(G32(0x0059CAFCu)) == 3;
    float fx = eax ? (float)now * load / 127.0f : 0.0f;
    if (fabsf(fx - last) < 0.0005f) return;
    last = fx;
    fprintf(stderr, "[ton] Hallanteil vom Spiel %.3f (Gegend %d, Levelstart %d, Hall %s)\n", fx, now,
            (int)(load * 127.0f + 0.5f), g_room ? "an" : "aus");
}

static void check_master(void) {
    debug_keys();
    hall_watch();
    for (int i = 0; i < (int)(sizeof g_all / sizeof g_all[0]); i++)
        if (g_all[i]) pump(g_all[i]);
    int m = SFX_MASTER;
    if (m == g_last_master) return;
    g_last_master = m;
    for (int i = 0; i < (int)(sizeof g_all / sizeof g_all[0]); i++)
        if (g_all[i] && !g_all[i]->pcm) apply_gain(g_all[i]);
}

static void apply_pan(Sample* s) {
    if (s->is3d || s->channels != 1) return;
    /* Kopfrelativ auf einem Halbkreis vor dem Zuhoerer: -1 links .. 1 rechts. */
    float x = (s->pan - 64) / 64.0f;
    if (x < -1) x = -1;
    if (x > 1) x = 1;
    alSource3f(s->src, AL_POSITION, x, 0.0f, -sqrtf(1.0f - x * x));
}

static void apply_filter(Sample* s) {
    if (!g_efx || !s->is3d) return;
    /* Occlusion daempft direkt und im Hall, Obstruction nur direkt;
     * jeweils als Hoehenabsenkung (wie bei DS3D/EAX ueblich). */
    float direct = 1.0f - 0.75f * (s->occl > s->obstr ? s->occl : s->obstr);
    p_alFilterf(s->filter, AL_LOWPASS_GAIN, 1.0f);
    p_alFilterf(s->filter, AL_LOWPASS_GAINHF, direct < 0.05f ? 0.05f : direct);
    alSourcei(s->src, AL_DIRECT_FILTER, (ALint)s->filter);
    /* Hallanteil nur mit Hall, also wenn das Spiel EAX eingeschaltet hat
     * (AIL_set_3D_room_type); ohne EAX-Provider wirkt er auch bei Miles nicht. */
    /* Der Hallanteil ist die Verstaerkung des Sends (ueber einen Filter, OpenAL
     * hat keine Send-Lautstaerke). Vorher schaltete er den Send nur an oder aus,
     * jedes hallende Geraeusch bekam also vollen Hall (Meldung des Nutzers:
     * Hall in manchen Bereichen zu laut). g_fx_scale: Testhilfe Num* / Num/. */
    float send = g_room ? s->fx * g_fx_scale * (1.0f - 0.5f * s->occl) : 0.0f;
    if (send > 1.0f) send = 1.0f;
    p_alFilterf(s->sfilter, AL_LOWPASS_GAIN, send > 0.0f ? send : 0.0f);
    p_alFilterf(s->sfilter, AL_LOWPASS_GAINHF, 1.0f);
    alSource3i(s->src, AL_AUXILIARY_SEND_FILTER, send > 0.001f ? (ALint)g_slot : AL_EFFECTSLOT_NULL, 0,
               (ALint)s->sfilter);
}

static void reset(Sample* s) {
    alSourceStop(s->src);
    alSourcei(s->src, AL_BUFFER, 0);
    dec_wait(s);
    s->head_len = 0;
    s->parts = s->rest_queued = 0;
    free(s->pcm);
    s->pcm = NULL;
    s->data = NULL;
    s->len = 0;
    s->channels = 1;
    s->rate = s->base_rate = 22050;
    s->dirty = 1;
    s->started = 0;
    s->loop = 1;
    s->volume = 127;
    s->pan = 64;
    s->pos = 0;
    s->adpcm = 0;
    s->occl = s->obstr = s->fx = 0;
    s->master = -1;
    alSourcef(s->src, AL_PITCH, 1.0f);
    alSourcei(s->src, AL_LOOPING, AL_FALSE);
    if (s->is3d) {
        alSourcei(s->src, AL_SOURCE_RELATIVE, AL_FALSE);
        alSourcef(s->src, AL_ROLLOFF_FACTOR, 1.0f);
        alSourcef(s->src, AL_REFERENCE_DISTANCE, 1.0f);
        alSourcef(s->src, AL_MAX_DISTANCE, 200.0f);
        alSource3f(s->src, AL_POSITION, 0, 0, 0);
        alSource3f(s->src, AL_VELOCITY, 0, 0, 0);
        apply_filter(s);
    } else {
        alSourcei(s->src, AL_SOURCE_RELATIVE, AL_TRUE);
        alSourcef(s->src, AL_ROLLOFF_FACTOR, 0.0f);
        alSource3f(s->src, AL_POSITION, 0, 0, -1);
    }
    apply_gain(s);
}

static Sample* new_sample(int is3d) {
    Sample* s = hc_alloc(sizeof *s);          /* Handle fuer das Spiel: Gastadresse */
    s->magic = H_SAMPLE;
    s->is3d = is3d;
    alGenSources(1, &s->src);
    alGenBuffers(1, &s->buf);
    alGenBuffers(1, &s->buf2);
    if (g_efx) {
        p_alGenFilters(1, &s->filter), p_alFilteri(s->filter, AL_FILTER_TYPE, AL_FILTER_LOWPASS);
        p_alGenFilters(1, &s->sfilter), p_alFilteri(s->sfilter, AL_FILTER_TYPE, AL_FILTER_LOWPASS);
    }
    reset(s);
    for (int i = 0; i < (int)(sizeof g_all / sizeof g_all[0]); i++)
        if (!g_all[i]) { g_all[i] = s; break; }
    return s;
}

static void free_sample(Sample* s) {
    if (!s) return;
    for (int i = 0; i < (int)(sizeof g_all / sizeof g_all[0]); i++)
        if (g_all[i] == s) g_all[i] = NULL;
    alSourceStop(s->src);
    alSourcei(s->src, AL_BUFFER, 0);
    dec_wait(s);
    alDeleteSources(1, &s->src);
    alDeleteBuffers(1, &s->buf);
    alDeleteBuffers(1, &s->buf2);
    if (g_efx && s->filter) p_alDeleteFilters(1, &s->filter);
    if (g_efx && s->sfilter) p_alDeleteFilters(1, &s->sfilter);
    free(s->pcm);
    s->magic = 0;
    hc_free(s);
}

static uint32_t total_frames(const Sample* s) {
    return s->len / (2u * (uint32_t)s->channels);
}

/* Wie Miles (openmiles nach dem SDK, wavefile.cpp): Am Ende bleibt die
 * Position am Ende stehen, AIL_end_sample spult nicht zurueck; erst neue Daten
 * oder AIL_set_sample_position setzen sie. Ein spaeteres AIL_resume_sample
 * spielt dann nichts. Vorher stand die Position wieder auf 0, und ein spaetes
 * resume spielte den Anfang noch einmal an (Meldung des Nutzers: am Ende des
 * Halls ein Stueck vom Anfang des Effekts). */
static int status(Sample* s) {
    if (!s->started) return SMP_DONE;
    ALint st = AL_STOPPED;
    alGetSourcei(s->src, AL_SOURCE_STATE, &st);
    if (st == AL_PLAYING || st == AL_PAUSED) return SMP_PLAYING;
    if (s->parts && !s->rest_queued)
        fprintf(stderr, "[ton] WARNUNG: Anfang zu Ende, bevor der Rest dekodiert war\n");
    s->started = 0;
    s->pos = frames_to_pos(s, total_frames(s));
    return SMP_DONE;
}

static void start(Sample* s) {
    if (status(s) == SMP_PLAYING) return;
    const void* pcm = s->pcm ? (const void*)s->pcm : s->data;
    if (!pcm || !s->len) return;
    if (pos_to_frames(s, s->pos) >= total_frames(s)) return;     /* steht am Ende */
    /* Start hinter dem schon dekodierten Anfang: auf den Rest warten */
    if (s->dec && (uint64_t)pos_to_frames(s, s->pos) * 2 * s->channels >= s->head_len) {
        dec_wait(s);
        s->dirty = 1;
    }
    if (s->dirty) {
        int64_t t0 = tm_perf_begin();
        alSourcei(s->src, AL_BUFFER, 0);
        /* Rest noch im Hintergrund: erst nur den Anfang */
        s->parts = s->dec != NULL;
        s->rest_queued = 0;
        uint32_t n = s->parts ? s->head_len : s->len & ~(uint32_t)(2 * s->channels - 1);
        alBufferData(s->buf, s->channels == 2 ? AL_FORMAT_STEREO16 : AL_FORMAT_MONO16, pcm, (ALsizei)n, s->rate);
        s->base_rate = s->rate;
        s->dirty = 0;
        tm_perf_end(PERF_SOUND_START, t0);
        tm_perf_bytes(PERF_SOUND_START, n);
    }
    alSourcei(s->src, AL_BUFFER, 0);
    if (s->parts) {
        alSourceQueueBuffers(s->src, 1, &s->buf);
        if (s->rest_queued) alSourceQueueBuffers(s->src, 1, &s->buf2);
        else pump(s);
    } else {
        alSourcei(s->src, AL_BUFFER, (ALint)s->buf);
    }
    alSourcef(s->src, AL_PITCH, s->base_rate ? (float)s->rate / s->base_rate : 1.0f);
    alSourcei(s->src, AL_LOOPING, s->loop == 0 ? AL_TRUE : AL_FALSE);
    /* Stereo (Musik) ohne Raumklang/HRTF, unveraendert an die Lautsprecher. */
    alSourcei(s->src, AL_DIRECT_CHANNELS_SOFT, s->channels == 2 ? AL_REMIX_UNMATCHED_SOFT : AL_FALSE);
    alSourcei(s->src, AL_SAMPLE_OFFSET, (ALint)pos_to_frames(s, s->pos));
    alSourcePlay(s->src);
    s->started = 1;
    if (g_log && g_log-- > 0)
        fprintf(stderr, "[ton] Start %s %p: %d Kanal/Kanaele, %d Hz, %u Bytes, Lautstaerke %d, Schleife %d\n",
                s->is3d ? "3D" : (s->pcm ? "Datei" : "2D"), (void*)s, s->channels, s->rate, s->len, s->volume, s->loop);
}

/* ------------------------------------------------------------ System */

static void open_device(void) {
    if (g_ctx || !g_al) return;
    g_dev = alcOpenDevice(NULL);
    if (!g_dev) {
        fprintf(stderr, "[ton] OpenAL: kein Ausgabegeraet\n");
        return;
    }
    ALCint attr[] = { ALC_HRTF_SOFT, g_hrtf, ALC_MAX_AUXILIARY_SENDS, 1, 0 };
    g_ctx = alcCreateContext(g_dev, attr);
    if (!g_ctx || !alcMakeContextCurrent(g_ctx)) {
        fprintf(stderr, "[ton] OpenAL: Kontext fehlgeschlagen\n");
        return;
    }
    ALCint hrtf = 0;
    alcGetIntegerv(g_dev, ALC_HRTF_SOFT, 1, &hrtf);
    alDistanceModel(AL_INVERSE_DISTANCE_CLAMPED);
    alSpeedOfSound(343.3f);
    g_efx = alcIsExtensionPresent(g_dev, "ALC_EXT_EFX");
    if (g_efx) {
#define LOAD(n) (p_##n = (void*)alGetProcAddress(#n)) != NULL
        g_efx = LOAD(alGenFilters) && LOAD(alDeleteFilters) && LOAD(alFilteri) && LOAD(alFilterf) &&
                LOAD(alGenEffects) && LOAD(alEffecti) && LOAD(alEffectf) &&
                LOAD(alGenAuxiliaryEffectSlots) && LOAD(alAuxiliaryEffectSloti);
#undef LOAD
    }
    if (g_efx) {
        p_alGenEffects(1, &g_reverb);
        p_alEffecti(g_reverb, AL_EFFECT_TYPE, AL_EFFECT_REVERB);
        p_alGenAuxiliaryEffectSlots(1, &g_slot);
        if (g_hall == HALL_AN) {
            /* Wie mit EAX im Setup: Nachhallzeit 3,0 s (FUN_00429ed0). */
            g_decay = 3.0f;
            p_alEffectf(g_reverb, AL_REVERB_DECAY_TIME, g_decay);
            g_room = 1;
        }
        p_alAuxiliaryEffectSloti(g_slot, AL_EFFECTSLOT_EFFECT, (ALint)g_reverb);
    }
    fprintf(stderr, "[ton] OpenAL Soft: %s, HRTF %s, EFX %s, Hall %s\n", alcGetString(g_dev, ALC_DEVICE_SPECIFIER),
            hrtf ? "an" : "aus", g_efx ? "ja" : "nein",
            g_hall == HALL_AN ? "an" : g_hall == HALL_AUS ? "aus" : "wie im Spiel (EAX)");
}

/* ------------------------------------------------------------ Shims */

static void s_startup(void) { MRET(1, 0); }                       /* AIL_startup@0 */
static void s_shutdown(void) { MRET(0, 0); }                      /* AIL_shutdown@0 */

static void s_set_redist_directory(void) {                      /* @4 */
    const char* d = GP(const char*, ARGS[0]);
    if (d) { strncpy(g_redist, d, MAX_PATH - 1); }
    MRET(GVA(g_redist), 1);
}

static void s_set_preference(void) { MRET(0, 2); }                /* @8 */

static void s_waveOutOpen(void) {                                /* @16 (drv*, hwo*, id, fmt) */
    uint32_t* a = ARGS;
    open_device();
    if (a[0]) G32(a[0]) = g_ctx ? GVA(g_provider) : 0;
    if (a[1]) G32(a[1]) = 0;
    MRET(g_ctx ? 0 : 1, 4);
}

static void s_waveOutClose(void) { MRET(0, 1); }                  /* @4 */

/* FUN_004299f0 holt hier das DirectSound-Objekt von Miles und gibt es an
 * Bink (BinkSetSoundSystem(BinkOpenDirectSound, ds), FUN_0053c8c0, Aufruf
 * 0x454C0D). Ohne Objekt ruft das Spiel BinkSetSoundSystem nicht auf, und die
 * Filme sind stumm (Beobachtung des Nutzers). Unter Windows bekommt Bink
 * deshalb ein eigenes DirectSound-Objekt (System-dsound.dll, Fenster des
 * Spiels, DSSCL_PRIORITY wie FUN_00539960). */
#ifdef _WIN32
typedef HRESULT (WINAPI *dscreate_t)(LPCGUID, LPDIRECTSOUND*, LPUNKNOWN);
#define GAME_HWND GH(HWND, G32(0x0080552Cu))

static void s_get_DirectSound_info(void) {                       /* @12 (S, lpDS*, lpDSB*) */
    uint32_t* a = ARGS;
    if (!g_ds && GAME_HWND) {
        HMODULE m = LoadLibraryA("dsound.dll");
        dscreate_t create = m ? (dscreate_t)GetProcAddress(m, "DirectSoundCreate") : NULL;
        if (create && SUCCEEDED(create(NULL, &g_ds, NULL))) {
            if (FAILED(g_ds->lpVtbl->SetCooperativeLevel(g_ds, GAME_HWND, DSSCL_PRIORITY))) {
                g_ds->lpVtbl->Release(g_ds);
                g_ds = NULL;
            }
        }
        fprintf(stderr, "[ton] DirectSound fuer Filmton: %s\n", g_ds ? "ok" : "fehlgeschlagen");
    }
    if (a[1]) G32(a[1]) = HOST32(g_ds);         /* nur Windows: an die native binkw32.dll */
    if (a[2]) G32(a[2]) = 0;
    MRET(0, 3);
}
#else
/* Linux: Bink ist win32hle/bink.c und spielt den Filmton selbst (SDL-Audio);
 * das Spiel braucht nur ein Objekt ungleich 0, damit es BinkSetSoundSystem
 * aufruft. */
static void s_get_DirectSound_info(void) {                       /* @12 (S, lpDS*, lpDSB*) */
    static void* dummy;
    uint32_t* a = ARGS;
    if (!dummy) dummy = hc_alloc(16);
    if (a[1]) G32(a[1]) = GVA(dummy);
    if (a[2]) G32(a[2]) = 0;
    MRET(0, 3);
}
#endif

static void s_allocate_sample_handle(void) {                     /* @4 */
    MRET(GVA(g_ctx ? new_sample(0) : NULL), 1);
}

static void s_allocate_3D_sample_handle(void) {                  /* @4 */
    MRET(GVA(g_ctx ? new_sample(1) : NULL), 1);
}

static void s_release_sample_handle(void) {                      /* @4, auch 3D */
    free_sample(smp(ARGS[0]));
    MRET(0, 1);
}

static void s_init_sample(void) {                                /* @4 */
    Sample* s = smp(ARGS[0]);
    if (s) reset(s);
    MRET(1, 1);
}

static void s_set_sample_type(void) {                            /* @12 (S, format, flags) */
    Sample* s = smp(ARGS[0]);
    if (s) { s->channels = (ARGS[1] & 2) ? 2 : 1; s->dirty = 1; }
    MRET(0, 3);
}

static void s_set_sample_address(void) {                         /* @12 (S, start, len) */
    Sample* s = smp(ARGS[0]);
    if (s) {
        dec_wait(s);
        s->head_len = 0;
        free(s->pcm);
        s->pcm = NULL;
        s->data = GP(const void*, ARGS[1]);
        s->len = ARGS[2];
        s->pos = 0;
        s->adpcm = 0;
        s->dirty = 1;
    }
    MRET(0, 3);
}

static void s_set_sample_file(void) {                            /* @12 (S, image, block) */
    Sample* s = smp(ARGS[0]);
    int64_t t0 = tm_perf_begin();
    int ok = s && load_wav(s, GP(const uint8_t*, ARGS[1]));
    tm_perf_end(PERF_SOUND_LOAD, t0);
    if (ok) tm_perf_bytes(PERF_SOUND_LOAD, s->len);
    MRET(ok, 3);
}

static void s_set_3D_sample_info(void) {                         /* @8 (S, AILSOUNDINFO*) */
    Sample* s = smp(ARGS[0]);
    const int32_t* info = GP(const int32_t*, ARGS[1]);
    int ok = 0;
    if (s && info && info[0] == 1 && info[4] == 16) {            /* PCM, 16 Bit */
        dec_wait(s);
        s->head_len = 0;
        free(s->pcm);
        s->pcm = NULL;
        s->data = GP(const void*, info[1]);
        s->len = (uint32_t)info[2];
        s->pos = 0;
        s->rate = s->base_rate = info[3];
        s->channels = info[5] == 2 ? 2 : 1;
        s->adpcm = 0;
        s->dirty = 1;
        ok = 1;
    }
    MRET(ok, 2);
}

static void s_set_loop_count(void) {                             /* @8, auch 3D */
    Sample* s = smp(ARGS[0]);
    if (s) { s->loop = (int)ARGS[1]; alSourcei(s->src, AL_LOOPING, s->loop == 0 ? AL_TRUE : AL_FALSE); }
    MRET(0, 2);
}

static void s_set_sample_position(void) {                        /* @8 */
    Sample* s = smp(ARGS[0]);
    if (s) {
        s->pos = ARGS[1];
        if (status(s) == SMP_PLAYING) {
            /* Sprung hinter den Anfang, bevor der Rest in der Warteschlange ist */
            if (s->parts && !s->rest_queued && (uint64_t)pos_to_frames(s, s->pos) * 2 * s->channels >= s->head_len) {
                dec_wait(s);
                InterlockedExchange(&s->dec_done, 1);
                pump(s);
            }
            alSourcei(s->src, AL_SAMPLE_OFFSET, (ALint)pos_to_frames(s, s->pos));
        }
    }
    MRET(0, 2);
}

static void s_sample_position(void) {                            /* @4 */
    Sample* s = smp(ARGS[0]);
    uint32_t pos = 0;
    if (s) {
        pos = s->pos;
        if (status(s) == SMP_PLAYING) {
            ALint f = 0;
            alGetSourcei(s->src, AL_SAMPLE_OFFSET, &f);
            pos = frames_to_pos(s, (uint32_t)f);
        }
    }
    MRET(pos, 1);
}

static void s_set_playback_rate(void) {                          /* @8, auch 3D */
    Sample* s = smp(ARGS[0]);
    if (s && (int)ARGS[1] > 0) {
        s->rate = (int)ARGS[1];
        if (s->started && s->base_rate) alSourcef(s->src, AL_PITCH, (float)s->rate / s->base_rate);
        else s->dirty = 1;
    }
    MRET(0, 2);
}

static void s_set_sample_pan(void) {                             /* @8 */
    Sample* s = smp(ARGS[0]);
    if (s) { s->pan = (int)ARGS[1]; apply_pan(s); }
    MRET(0, 2);
}

static void s_set_volume(void) {                                 /* @8, auch 3D */
    Sample* s = smp(ARGS[0]);
    check_master();
    if (s) { s->volume = (int)ARGS[1]; s->master = SFX_MASTER; apply_gain(s); }
    MRET(0, 2);
}

static void s_resume(void) {                                     /* @4, auch 3D */
    Sample* s = smp(ARGS[0]);
    check_master();
    if (s) start(s);
    MRET(0, 1);
}

static void s_end(void) {                                        /* @4, auch 3D */
    Sample* s = smp(ARGS[0]);
    if (s) {
        if (status(s) == SMP_PLAYING) {             /* Position merken, nicht zurueckspulen */
            ALint f = 0;
            alGetSourcei(s->src, AL_SAMPLE_OFFSET, &f);
            s->pos = frames_to_pos(s, (uint32_t)f);
        }
        alSourceStop(s->src);
        s->started = 0;
    }
    MRET(0, 1);
}

static void s_sample_status(void) {                              /* @4 */
    Sample* s = smp(ARGS[0]);
    check_master();                     /* jedes Bild (FUN_0042a9f0) */
    MRET(s ? status(s) : SMP_DONE, 1);
}

/* 3D-System: ein Provider, ein Zuhoerer. */
static void s_enumerate_3D_providers(void) {                     /* @12 (next*, dest*, name*) */
    uint32_t* a = ARGS;
    uint32_t* next = GP(uint32_t*, a[0]);
    if (!next || *next) MRET(0, 3);
    else {
        *next = 1;
        if (a[1]) G32(a[1]) = GVA(g_provider);
        if (a[2]) G32(a[2]) = hc_str(g_provider_name);
        MRET(1, 3);
    }
}

static void s_open_3D_provider(void) { MRET(g_ctx ? 0 : 1, 1); }  /* @4, 0 = M3D_NOERR */
static void s_close_3D_provider(void) { MRET(0, 1); }             /* @4 */
static void s_set_3D_speaker_type(void) { MRET(0, 2); }           /* @8 */
static void s_open_3D_listener(void) { MRET(GVA(g_listener), 1); }   /* @4 */
static void s_close_3D_listener(void) { MRET(0, 1); }             /* @4 */

static void s_set_3D_room_type(void) {                           /* @8 (provider, room) */
    /* Nur mit EAX im Setup (0x59CAFC). Hall mit der Nachhallzeit aus
     * AIL_set_3D_provider_preference("EAX decay time"); der Raumtyp waehlt
     * hier keine eigene Voreinstellung. */
    if (g_efx && g_hall != HALL_AUS) {
        p_alEffectf(g_reverb, AL_REVERB_DECAY_TIME, g_decay);
        p_alAuxiliaryEffectSloti(g_slot, AL_EFFECTSLOT_EFFECT, (ALint)g_reverb);
        if (!g_room) fprintf(stderr, "[ton] Hall an (Raumtyp %d, Nachhall %.2f s)\n", (int)ARGS[1], g_decay);
        g_room = 1;
    }
    MRET(0, 2);
}

static void s_set_3D_provider_preference(void) {                 /* @12 (provider, name, value*) */
    uint32_t* a = ARGS;
    const char* name = GP(const char*, a[1]);
    if (name && a[2] && !strcmp(name, "EAX decay time")) {
        float t;
        memcpy(&t, GP(const void*, a[2]), 4);
        if (t >= 0.1f && t <= 20.0f && !g_decay_user) g_decay = t;
        if (g_efx) {
            p_alEffectf(g_reverb, AL_REVERB_DECAY_TIME, g_decay);
            p_alAuxiliaryEffectSloti(g_slot, AL_EFFECTSLOT_EFFECT, (ALint)g_reverb);
        }
    }
    MRET(0, 3);
}

/* Linkshaendig (Miles/DS3D) -> rechtshaendig (OpenAL): Z umdrehen. */
static void s_set_3D_position(void) {                            /* @16 (obj, x, y, z) */
    uint32_t* a = ARGS;
    float x = argf(a, 1), y = argf(a, 2), z = -argf(a, 3);
    if (a[0] == GVA(g_listener)) alListener3f(AL_POSITION, x, y, z);
    else {
        Sample* s = smp(a[0]);
        if (s && s->is3d) alSource3f(s->src, AL_POSITION, x, y, z);
    }
    MRET(0, 4);
}

static void s_set_3D_orientation(void) {                         /* @28 (obj, front xyz, up xyz) */
    uint32_t* a = ARGS;
    if (a[0] == GVA(g_listener)) {
        float o[6] = { argf(a, 1), argf(a, 2), -argf(a, 3), argf(a, 4), argf(a, 5), -argf(a, 6) };
        alListenerfv(AL_ORIENTATION, o);
    }
    MRET(0, 7);
}

static void s_set_3D_velocity_vector(void) {                     /* @16 (obj, x, y, z), pro ms */
    uint32_t* a = ARGS;
    Sample* s = smp(a[0]);
    if (s && s->is3d) alSource3f(s->src, AL_VELOCITY, argf(a, 1) * 1000.0f, argf(a, 2) * 1000.0f, -argf(a, 3) * 1000.0f);
    MRET(0, 4);
}

static void s_set_3D_sample_distances(void) {                    /* @12 (S, max, min) */
    uint32_t* a = ARGS;
    Sample* s = smp(a[0]);
    if (s && s->is3d) {
        float mx = argf(a, 1), mn = argf(a, 2);
        if (mn <= 0) mn = 0.001f;
        if (mx < mn) mx = mn;
        alSourcef(s->src, AL_REFERENCE_DISTANCE, mn);
        alSourcef(s->src, AL_MAX_DISTANCE, mx);
    }
    MRET(0, 3);
}

static void s_set_3D_occlusion(void) {                           /* @8 (S, 0..1) */
    Sample* s = smp(ARGS[0]);
    if (s) { s->occl = argf(ARGS, 1); apply_filter(s); }
    MRET(0, 2);
}

static void s_set_3D_obstruction(void) {                         /* @8 (S, 0..1) */
    Sample* s = smp(ARGS[0]);
    if (s) { s->obstr = argf(ARGS, 1); apply_filter(s); }
    MRET(0, 2);
}

static void s_set_3D_effects_level(void) {                       /* @8 (S, 0..1) */
    Sample* s = smp(ARGS[0]);
    if (s) {
        s->fx = argf(ARGS, 1);
        if (s->fx > 0.0f) g_last_fx = s->fx;
        apply_filter(s);
    }
    MRET(0, 2);
}

/* Vor dem Prozessende (ExitProcess-Shim, tm_plat_exit): Kontext und Geraet
 * schliessen, damit OpenAL Soft seine Threads selbst beendet. Sonst beendet
 * ExitProcess sie hart und beim Entladen der DLL meldet libstdc++ (MinGW-Build
 * von OpenAL32.dll) "std::__condvar::~__condvar(): Assertion '__e != 16'"
 * (NOTES, Meldung 04.11.2026). Nur vom Spiel-Thread aus aufrufen. */
void tm_audio_close(void) {
    if (!g_dev) return;
    if (g_ctx) {
        alcMakeContextCurrent(NULL);
        alcDestroyContext(g_ctx);
        g_ctx = NULL;
    }
    alcCloseDevice(g_dev);
    g_dev = NULL;
    fprintf(stderr, "[ton] OpenAL geschlossen\n");
}

void tm_audio_pause(int on) {
    if (!g_dev || !alcIsExtensionPresent(g_dev, "ALC_SOFT_pause_device")) return;
    LPALCDEVICEPAUSESOFT f = (LPALCDEVICEPAUSESOFT)alcGetProcAddress(g_dev, on ? "alcDevicePauseSOFT" : "alcDeviceResumeSOFT");
    if (f) f(g_dev);
}

int tm_audio_hrtf(void) {
    ALCint on = 0;
    if (g_dev) alcGetIntegerv(g_dev, ALC_HRTF_SOFT, 1, &on);
    else return g_hrtf == ALC_TRUE;
    return on != 0;
}

/* Einstellungsmenue (menu.c): Lautsprecher/Kopfhoerer. */
void tm_audio_set_hrtf(int on) {
    g_hrtf = on ? ALC_TRUE : ALC_FALSE;
    if (!g_dev || tm_audio_hrtf() == (on != 0)) return;
    LPALCRESETDEVICESOFT reset = (LPALCRESETDEVICESOFT)alcGetProcAddress(g_dev, "alcResetDeviceSOFT");
    ALCint attr[] = { ALC_HRTF_SOFT, g_hrtf, ALC_MAX_AUXILIARY_SENDS, 1, 0 };
    if (reset) reset(g_dev, attr);
    fprintf(stderr, "[ton] HRTF jetzt %s\n", tm_audio_hrtf() ? "an" : "aus");
}

/* Lift-Patches 0x429ED1/0x519DED: EAX-Modus des Spiels (0x59CAFC; 3 = EAX,
 * Bit 0 = Raumtyp setzen). Mit Hall=an gilt er als EAX, so liefert das Spiel
 * Raumtyp, Nachhallzeit und den Hallanteil der Gegend, wie mit einer
 * EAX-Soundkarte. Mit Miles oder Hall=Spiel/aus unveraendert. */
uint32_t tm_audio_eax_mode(uint32_t mode) {
    return g_on && g_hall == HALL_AN ? 3u : mode;
}

static tm_shim_t g_audio_shims[] = {
    { "_AIL_startup@0", s_startup },
    { "_AIL_shutdown@0", s_shutdown },
    { "_AIL_set_redist_directory@4", s_set_redist_directory },
    { "_AIL_set_preference@8", s_set_preference },
    { "_AIL_waveOutOpen@16", s_waveOutOpen },
    { "_AIL_waveOutClose@4", s_waveOutClose },
    { "_AIL_get_DirectSound_info@12", s_get_DirectSound_info },
    { "_AIL_allocate_sample_handle@4", s_allocate_sample_handle },
    { "_AIL_release_sample_handle@4", s_release_sample_handle },
    { "_AIL_init_sample@4", s_init_sample },
    { "_AIL_set_sample_type@12", s_set_sample_type },
    { "_AIL_set_sample_address@12", s_set_sample_address },
    { "_AIL_set_sample_file@12", s_set_sample_file },
    { "_AIL_set_sample_loop_count@8", s_set_loop_count },
    { "_AIL_set_sample_position@8", s_set_sample_position },
    { "_AIL_sample_position@4", s_sample_position },
    { "_AIL_set_sample_playback_rate@8", s_set_playback_rate },
    { "_AIL_set_sample_pan@8", s_set_sample_pan },
    { "_AIL_set_sample_volume@8", s_set_volume },
    { "_AIL_resume_sample@4", s_resume },
    { "_AIL_end_sample@4", s_end },
    { "_AIL_sample_status@4", s_sample_status },
    { "_AIL_enumerate_3D_providers@12", s_enumerate_3D_providers },
    { "_AIL_open_3D_provider@4", s_open_3D_provider },
    { "_AIL_close_3D_provider@4", s_close_3D_provider },
    { "_AIL_set_3D_speaker_type@8", s_set_3D_speaker_type },
    { "_AIL_set_3D_provider_preference@12", s_set_3D_provider_preference },
    { "_AIL_set_3D_room_type@8", s_set_3D_room_type },
    { "_AIL_open_3D_listener@4", s_open_3D_listener },
    { "_AIL_close_3D_listener@4", s_close_3D_listener },
    { "_AIL_allocate_3D_sample_handle@4", s_allocate_3D_sample_handle },
    { "_AIL_release_3D_sample_handle@4", s_release_sample_handle },
    { "_AIL_set_3D_sample_info@8", s_set_3D_sample_info },
    { "_AIL_set_3D_sample_loop_count@8", s_set_loop_count },
    { "_AIL_set_3D_sample_playback_rate@8", s_set_playback_rate },
    { "_AIL_set_3D_sample_volume@8", s_set_volume },
    { "_AIL_set_3D_sample_effects_level@8", s_set_3D_effects_level },
    { "_AIL_set_3D_sample_occlusion@8", s_set_3D_occlusion },
    { "_AIL_set_3D_sample_obstruction@8", s_set_3D_obstruction },
    { "_AIL_set_3D_sample_distances@12", s_set_3D_sample_distances },
    { "_AIL_set_3D_position@16", s_set_3D_position },
    { "_AIL_set_3D_orientation@28", s_set_3D_orientation },
    { "_AIL_set_3D_velocity_vector@16", s_set_3D_velocity_vector },
    { "_AIL_resume_3D_sample@4", s_resume },
    { "_AIL_end_3D_sample@4", s_end },
};

/* [Ton] aus der TechnoMage.ini, nach tm_settings_init und tm_audio_init. */
void tm_audio_config(void) {
    char ini[MAX_PATH], val[32];
    _snprintf(ini, sizeof ini - 1, "%s", tm_settings_path());
    ini[sizeof ini - 1] = 0;
    GetPrivateProfileStringA("Ton", "HRTF", "auto", val, sizeof val, ini);
    g_hrtf = !_stricmp(val, "an") ? ALC_TRUE : !_stricmp(val, "aus") ? ALC_FALSE : ALC_DONT_CARE_SOFT;
    char hall[16];
    /* [Ton] EAX (vorher Hall): an = Hall der Gegend immer (dem Spiel EAX-Modus 3
     * melden), aus = nie. Das EAX-Feld des Spiels selbst steht nicht mehr in
     * der Datei (settings.c setzt es auf 0). */
    GetPrivateProfileStringA("Ton", "EAX", "an", hall, sizeof hall, ini);
    g_hall = !_stricmp(hall, "aus") ? HALL_AUS : HALL_AN;
    if (g_al) fprintf(stderr, "[ton] Miles-Ersatz ueber OpenAL Soft (HRTF %s, Hall %s)\n", val, g_hall == HALL_AN ? "an" : "aus");
}

int tm_audio_init(const char* game_dir, tm_shim_t** shims) {
    char val[32];
    *shims = NULL;
    /* OpenAL32.dll (OpenAL Soft) ist verzoegert gebunden; vorher pruefen.
     * Ohne sie bleiben die Shims aktiv (mss32.dll wird nie geladen), finden
     * aber kein Geraet: das Spiel laeuft wie ohne Soundkarte stumm weiter. */
    g_al = tm_plat_have_lib("OpenAL32.dll");
    if (!g_al) {
        fprintf(stderr, "[ton] OpenAL32.dll fehlt: Spiel laeuft ohne Ton\n");
        tm_plat_warn("OpenAL32.dll fehlt neben tm_recomp.exe.\nDas Spiel l\xe4uft ohne Ton.");
    }
    g_on = 1;
    g_listener = hc_alloc(4);
    *g_listener = H_LISTENER;
    g_provider = hc_alloc(4);
    *g_provider = H_PROVIDER;
    g_redist = hc_alloc(MAX_PATH);
    if (GetEnvironmentVariableA("TM_TON_LOG", val, sizeof val)) g_log = atoi(val);
    *shims = g_audio_shims;
    return (int)(sizeof g_audio_shims / sizeof g_audio_shims[0]);
}
