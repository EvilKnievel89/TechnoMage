/*
 * TechnoMage recomp host, Linux (win32hle, 64 Bit, Gastspeicher als Block bei
 * RECOMP_MEM_BASE). Gegenstueck zu main.c (native32, Windows).
 *
 *   tm_recomp [--spiel ORDNER] [--image DATEI] [--aufloesung BxH]
 *             [--fenster | --vollbild] [--sichtweite N] [--perspektive 0|1] [--ruhige-ecken 0|1]
 *             [--laden [N]] [--messen] [--keine-hd]
 *
 * Spielordner: --spiel, sonst der Ordner des Programms, wenn das Spiel dort
 * liegt, sonst das Arbeitsverzeichnis. Er ist fuer das Spiel
 * Laufwerk C:, die EXE ist C:\TechnoMage_entpackt.exe. Alles, was das Spiel
 * dort schreibt (TECHMAGE.CFG) und die TechnoMage.ini (settings.c) aus dem
 * Einstellungsmenue, landet in $XDG_DATA_HOME/TechnoMage (Vorgabe
 * ~/.local/share/TechnoMage); gelesen wird zuerst dort (hle_set_overlay).
 * Der Spielordner selbst wird nie veraendert.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <SDL.h>
#include "win32hle.h"
#include "host.h"
#include "hcom.h"
#include "display.h"
#include "steady.h"
#include "texrep.h"
#include "persp.h"
#include "grafik.h"
#include "audio.h"
#include "gamepad.h"
#include "tasten.h"
#include "menu.h"
#include "perf.h"
#include "lin.h"
#include "plat.h"
#include "settings.h"
#include "lang.h"
#ifdef TM_SPIELCODE_DLL
#include "spielcode.h"
#endif

#define GAME_DIR "C:"                       /* Spielordner, wie der Host-Code ihn anspricht */
#define GUEST_THREAD_STACK (64u << 20)      /* geliftete Funktionen haben grosse Rahmen */

extern int tm_load_slot;                    /* gamefix.c */

/* Testhilfe TM_WATCH=1: alle 2 s die gerade laufende Spielfunktion (g_cur_func). */
static void* watch_thread(void* unused) {
    (void)unused;
    for (;;) {
        sleep(2);
        fprintf(stderr, "[watch] Spielfunktion 0x%08X\n", g_cur_func);
    }
    return NULL;
}

static void* guest_thread(void* unused) {
    (void)unused;
    tm_crash_lin_thread();
    uint32_t code = recomp_host_run();
    hle_exit((int)code);
    return NULL;
}

/* Ordner des Programms, wenn das Spiel daneben liegt (Start aus dem Startmenue) */
static const char* program_dir(const char* image) {
    static char dir[1024];
    char p[1200];
    ssize_t n = readlink("/proc/self/exe", dir, sizeof dir - 1);
    char* end = n > 0 ? (dir[n] = 0, strrchr(dir, '/')) : NULL;
    if (!end) return ".";
    *end = 0;
    snprintf(p, sizeof p, "%s/%s", dir, image);
    return access(p, R_OK) == 0 ? dir : ".";
}

int main(int argc, char** argv) {
    const char* game = NULL;
    const char* image = "TechnoMage_entpackt.exe";
    unsigned res_w = 0, res_h = 0;
    int window = -1;                        /* -1 = aus TechnoMage.ini */
#ifdef __ANDROID__
    tm_android_init();
    game = tm_android_path("Spiel");
    char need[1200];
    snprintf(need, sizeof need, "%s/%s", game, image);
    if (access(need, R_OK) != 0) {
        char t[1400];
        snprintf(t, sizeof t, "Die Spieldateien fehlen. Kopiere den Spielordner nach\n%s", game);
        tm_plat_warn(t);
        return 3;
    }
#endif
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--spiel") && i + 1 < argc) game = argv[++i];
        else if (!strcmp(argv[i], "--image") && i + 1 < argc) image = argv[++i];
        else if (!strcmp(argv[i], "--keine-hd")) tm_texrep_off = 1;
        else if (!strcmp(argv[i], "--aufloesung") || !strcmp(argv[i], "--res")) {
            if (i + 1 >= argc || sscanf(argv[i + 1], "%u%*[xX]%u", &res_w, &res_h) != 2 || !res_w || !res_h) {
                fprintf(stderr, "[host] %s braucht BxH, z. B. 1280x720 oder 2560x1440\n", argv[i]);
                return 2;
            }
            i++;
        }
        else if (!strcmp(argv[i], "--sichtweite") && i + 1 < argc) tm_view_arg = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--perspektive") && i + 1 < argc) tm_persp_arg = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--ruhige-ecken") && i + 1 < argc) tm_steady_arg = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--laden")) {
            /* Platz N (1..99), ohne Zahl der Schnellspeicherplatz 10 */
            tm_load_slot = 10;
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') tm_load_slot = atoi(argv[++i]);
            if (tm_load_slot < 1 || tm_load_slot > 99) {
                fprintf(stderr, "[host] --laden braucht einen Platz 1..99\n");
                return 2;
            }
        }
        else if (!strcmp(argv[i], "--messen")) tm_dx7_perf = 1;
        else if (!strcmp(argv[i], "--fenster")) window = 1;
        else if (!strcmp(argv[i], "--vollbild")) window = 0;
        else if (!strcmp(argv[i], "--help")) {
            fprintf(stderr, "tm_recomp [--spiel ORDNER] [--image DATEI] [--aufloesung BxH] [--fenster | --vollbild] [--sichtweite N] [--perspektive 0|1] [--ruhige-ecken 0|1] [--laden [N]] [--messen] [--keine-hd]\n");
            return 0;
        } else {
            fprintf(stderr, "[host] unbekannte Option %s\n", argv[i]);
            return 2;
        }
    }

    tm_crash_lin_init();
    if (!game) game = program_dir(image);
    char game_abs[4096];                    /* PATH_MAX, verlangt realpath */
    if (!realpath(game, game_abs) || chdir(game_abs) != 0) {
        fprintf(stderr, "[host] Spielordner %s nicht gefunden\n", game);
        return 3;
    }
#ifdef TM_SPIELCODE_DLL
    if (!tm_spielcode_load()) return 3;     /* spielcode.so neben dem Programm */
#endif
    /* Ordner fuer alles, was geschrieben wird (XDG Base Directory). */
    const char* data = tm_plat_data_dir();
    hle_mem_init();
    hle_set_drive('C', game_abs);
    hle_set_overlay(game_abs, data);
    hle_set_drive('S', data);              /* Spielstaende (shims_lin.c: "Saves\..." -> S:\...) */
    /* Fruehere Linux-Fassung: Spielstaende in <Datenordner>/Saves. Jetzt direkt
     * im Datenordner (wie unter Windows); vorhandene Dateien nicht ueberschreiben. */
    char old_saves[1100];
    snprintf(old_saves, sizeof old_saves, "%s/Saves", data);
    DIR* sd = opendir(old_saves);
    if (sd) {
        struct dirent* de;
        while ((de = readdir(sd))) {
            char from[1400], to[1400];
            struct stat st;
            if (de->d_name[0] == '.') continue;
            snprintf(from, sizeof from, "%s/%s", old_saves, de->d_name);
            snprintf(to, sizeof to, "%s/%s", data, de->d_name);
            if (stat(to, &st) != 0 && rename(from, to) == 0)
                fprintf(stderr, "[saves] %s in den Datenordner verschoben\n", de->d_name);
        }
        closedir(sd);
        rmdir(old_saves);                   /* nur, wenn leer */
    }
    fprintf(stderr, "[host] Spielordner %s, Spielstaende und Einstellungen %s\n", game_abs, data);

    /* WSL: ohne GALLIUM_DRIVER rendert Mesa in Software (llvmpipe); d3d12
     * reicht an die Grafikkarte von Windows durch (NOTES "WSL-Umgebung"). */
    if (getenv("WSL_DISTRO_NAME") && !getenv("GALLIUM_DRIVER")) {
        setenv("GALLIUM_DRIVER", "d3d12", 0);
        fprintf(stderr, "[host] WSL: GALLIUM_DRIVER=d3d12\n");
    }
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "[host] SDL_Init: %s\n", SDL_GetError());
        return 3;
    }
    /* Bildschirmgroesse fuer das Spiel (GetSystemMetrics usw.): die echte des
     * Desktops wie unter Windows. Sonst rechnet win32hle mit 640x480, das Spiel
     * zentriert sein groesseres Fenster darauf und bekommt eine negative
     * Fensterposition; der Film-Player (sub_0053CB30) schreibt dann vor die
     * Primary in den Gaststapel. */
    unsigned dw = 640, dh = 480;
    tm_plat_desktop(&dw, &dh, NULL);
    hle_set_screen_size((int)dw, (int)dh);

    /* Eigene Shims vor denen von win32hle registrieren (erster Name gewinnt). */
    tm_shim_t* shims;
    tm_shims_lin_init(GAME_DIR, &shims);
    win32hle_register(shims);
    recomp_host_init();

    char img[1100];
    snprintf(img, sizeof img, "%s/%s", game_abs, image);
    hle_set_command_line("C:\\TechnoMage_entpackt.exe");
    if (recomp_host_boot_permissive(img) != 0) {
        fprintf(stderr, "[host] %s nicht ladbar\n", img);
        return 3;
    }

    /* Fenster/Vollbild und Aufloesung (TechnoMage.ini, Optionen) in den Guest. */
    tm_settings_init(GAME_DIR);          /* TechnoMage.ini im Datenordner, vor allen Lesern */
    tm_audio_config();                   /* HRTF, Hall */
    tm_grafik_init();                    /* Retro/Modern, FPS, VSync, Verbesserungen */
    tm_display_init(GAME_DIR, res_w, res_h, window);
    tm_texrep_init(GAME_DIR);
    tm_pad_init(GAME_DIR);
    tm_keys_init(GAME_DIR);
    tm_lang_init(GAME_DIR);              /* Sprache (lang.c), vor dem Menue */
    tm_menu_init(GAME_DIR);
    tm_input_lin_init();

    pthread_attr_t at;
    pthread_t t;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, GUEST_THREAD_STACK);
    if (pthread_create(&t, &at, guest_thread, NULL)) {
        fprintf(stderr, "[host] Thread fuer das Spiel nicht startbar\n");
        return 4;
    }
    if (getenv("TM_WATCH")) {
        pthread_t w;
        pthread_create(&w, NULL, watch_thread, NULL);
    }
    pthread_join(t, NULL);
    return 0;
}
