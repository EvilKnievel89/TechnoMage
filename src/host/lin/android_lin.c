/*
 * Nur Android (NOTES "Android"): Ordner der App, Protokoll, Pause.
 *
 * Alles liegt im App-Ordner auf dem gemeinsamen Speicher
 * (Android/data/<Paket>/files, per ADB oder USB erreichbar, ohne
 * Berechtigung):
 *   Spiel/     Spielordner (TechnoMage_entpackt.exe, Gfx, Lev, ...)
 *   Daten/     Einstellungen, Spielstaende, tm_log.txt, tm_absturz.log
 *   test.env   Testhilfe: Zeilen NAME=WERT fuer die TM_-Umgebungsvariablen
 */
#ifdef __ANDROID__
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unwind.h>
#include <SDL.h>
#include "audio.h"
#include "lin.h"
#include "plat.h"

const char* tm_android_path(const char* name) {
    static char p[4][1024];
    static int n;
    const char* base = SDL_AndroidGetExternalStoragePath();
    char* r = p[n++ & 3];
    snprintf(r, sizeof p[0], "%s/%s", base ? base : SDL_AndroidGetInternalStoragePath(), name);
    return r;
}

static void read_env(void) {
    FILE* f = fopen(tm_android_path("test.env"), "r");
    char l[1024];
    if (!f) return;
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0;
        char* eq = strchr(l, '=');
        if (!eq || l[0] == '#') continue;
        *eq = 0;
        setenv(l, eq + 1, 1);
        fprintf(stderr, "[android] %s=%s\n", l, eq + 1);
    }
    fclose(f);
}

/* Diese Ereignisse meldet SDL nur an Beobachter sicher rechtzeitig: Danach
 * haelt SDL den Thread des Spiels beim Abholen der Ereignisse an. */
static int SDLCALL watch(void* unused, SDL_Event* e) {
    (void)unused;
    if (e->type == SDL_APP_DIDENTERBACKGROUND) tm_audio_pause(1), fprintf(stderr, "[android] Pause\n");
    if (e->type == SDL_APP_DIDENTERFOREGROUND) tm_audio_pause(0), fprintf(stderr, "[android] weiter\n");
    return 1;
}

void tm_android_init(void) {
    mkdir(tm_android_path("Daten"), 0770);
    mkdir(tm_android_path("Spiel"), 0770);
    const char* log = tm_android_path("Daten/tm_log.txt");
    if (!freopen(log, "w", stderr)) SDL_Log("Protokoll %s: %s", log, strerror(errno));
    setvbuf(stderr, NULL, _IOLBF, 4096);
    fprintf(stderr, "[android] Android-API %d, SDL %d.%d.%d\n", SDL_GetAndroidSDKVersion(), SDL_MAJOR_VERSION,
            SDL_MINOR_VERSION, SDL_PATCHLEVEL);
    read_env();
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");    /* Zurueck = Esc (input_lin.c) */
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");
    SDL_AddEventWatch(watch, NULL);
}

/* Waermefuehler des Kernels. Die Namen legt der Hersteller fest; geprueft mit
 * Snapdragon: cpu-0-0, cpuss-0, gpuss-0 ... Je Gruppe gilt der heisseste. */
static int read_line(const char* dir, const char* name, char* out, int n) {
    char p[300];
    snprintf(p, sizeof p, "/sys/class/thermal/%s/%s", dir, name);
    FILE* f = fopen(p, "r");
    int ok = f && fgets(out, n, f);
    if (f) fclose(f);
    return ok;
}

static void thermal(tm_device* d) {
    static struct { char dir[24]; int gpu; } zone[64];
    static int zones = -1;
    char l[64];
    if (zones < 0) {
        zones = 0;
        DIR* dir = opendir("/sys/class/thermal");
        for (struct dirent* e; dir && zones < 64 && (e = readdir(dir));) {
            if (strncmp(e->d_name, "thermal_zone", 12) || strlen(e->d_name) >= sizeof zone[0].dir || !read_line(e->d_name, "type", l, sizeof l)) continue;
            int gpu = !strncmp(l, "gpu", 3);
            if (!gpu && strncmp(l, "cpu", 3)) continue;
            strcpy(zone[zones].dir, e->d_name);
            zone[zones++].gpu = gpu;
        }
        if (dir) closedir(dir);
        fprintf(stderr, "[android] %d Waermefuehler fuer CPU und GPU\n", zones);
    }
    for (int i = 0; i < zones; i++) {
        if (!read_line(zone[i].dir, "temp", l, sizeof l)) continue;
        int t = (atoi(l) + 500) / 1000, *to = zone[i].gpu ? &d->gpu : &d->cpu;     /* Tausendstel Grad */
        if (t > 0 && t < 150 && t > *to) *to = t;
    }
}

int tm_android_device(tm_device* d) {
    JNIEnv* e = SDL_AndroidGetJNIEnv();
    jobject a = SDL_AndroidGetActivity();
    int ok = 0;
    d->battery = d->cpu = d->gpu = TM_NO_TEMP;
    if (!e || !a) return 0;
    jclass c = (*e)->GetObjectClass(e, a);
    jmethodID m = (*e)->GetMethodID(e, c, "akku", "()[I");
    jintArray r = m ? (*e)->CallObjectMethod(e, a, m) : NULL;
    if ((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e), r = NULL;
    if (r) {
        jint v[3];
        (*e)->GetIntArrayRegion(e, r, 0, 3, v);
        d->percent = v[0], d->charging = v[1];
        if (v[2] > 0) d->battery = (v[2] + 5) / 10;                                /* Zehntelgrad */
        ok = 1;
        (*e)->DeleteLocalRef(e, r);
    }
    (*e)->DeleteLocalRef(e, c);
    (*e)->DeleteLocalRef(e, a);
    if (ok) thermal(d);
    return ok;
}

static void call_int(const char* name, int v) {     /* void name(int) in TechnoMage.java */
    JNIEnv* e = SDL_AndroidGetJNIEnv();
    jobject a = SDL_AndroidGetActivity();
    if (!e || !a) return;
    jclass c = (*e)->GetObjectClass(e, a);
    jmethodID m = (*e)->GetMethodID(e, c, name, "(I)V");
    if (m) (*e)->CallVoidMethod(e, a, m, (jint)v);
    if ((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e);
    (*e)->DeleteLocalRef(e, c);
    (*e)->DeleteLocalRef(e, a);
}

void tm_android_brightness(int tenths) { call_int("helligkeit", tenths); }
void tm_android_want_rate(int fps) { call_int("bildrate", fps); }

/* SDL kennt auf Android nur die Bildrate, die der Bildschirm gerade hat. */
int tm_android_rates(int* hz, int max) {
    JNIEnv* e = SDL_AndroidGetJNIEnv();
    jobject a = SDL_AndroidGetActivity();
    int n = 0;
    if (!e || !a) return 0;
    jclass c = (*e)->GetObjectClass(e, a);
    jmethodID m = (*e)->GetMethodID(e, c, "raten", "()[I");
    jintArray r = m ? (*e)->CallObjectMethod(e, a, m) : NULL;
    if ((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e), r = NULL;
    if (r) {
        n = (*e)->GetArrayLength(e, r);
        if (n > max) n = max;
        jint v[64];
        if (n > 64) n = 64;
        (*e)->GetIntArrayRegion(e, r, 0, n, v);
        for (int i = 0; i < n; i++) hz[i] = v[i];
        (*e)->DeleteLocalRef(e, r);
    }
    (*e)->DeleteLocalRef(e, c);
    (*e)->DeleteLocalRef(e, a);
    return n;
}

#ifdef TM_SPIELCODE_DLL
/* App aus dem Installer: Spieldaten und Spielcode liegen in der APK. libspielcode.so
 * nennt libmain.so als Abhaengigkeit und findet darin Register und Funktionen. */
#include "spielcode.h"

const recomp_dispatch_entry_t* tm_spielcode_table;
uint32_t tm_spielcode_count;
void* const tm_spielcode_keep[] = { &g_flag_k, &g_flag_a, &g_flag_b, &g_flag_cf,
                                    &recomp_yield_hook, &g_backedges, g_st_i64 };

int tm_spielcode_load(void) {
    typedef const recomp_dispatch_entry_t* (*table_fn)(uint32_t version, uint32_t* count);
    void* m = dlopen("libspielcode.so", RTLD_NOW | RTLD_LOCAL);
    table_fn get = m ? (table_fn)dlsym(m, "tm_spielcode") : NULL;
    if (get) tm_spielcode_table = get(TM_SPIELCODE_VERSION, &tm_spielcode_count);
    if (!tm_spielcode_table || !tm_spielcode_count) {
        const char* why = m ? "libspielcode.so: falsche Version" : dlerror();
        fprintf(stderr, "[spielcode] %s\n", why);
        tm_plat_warn(why);
        return 0;
    }
    fprintf(stderr, "[spielcode] %u Funktionen\n", tm_spielcode_count);
    return 1;
}

const char* tm_android_game(void) {
    JNIEnv* e = SDL_AndroidGetJNIEnv();
    jobject a = SDL_AndroidGetActivity();
    int n = 0;
    if (e && a) {
        jclass c = (*e)->GetObjectClass(e, a);
        jmethodID m = (*e)->GetMethodID(e, c, "getPackageCodePath", "()Ljava/lang/String;");
        jstring s = m ? (*e)->CallObjectMethod(e, a, m) : NULL;
        const char* apk = s ? (*e)->GetStringUTFChars(e, s, NULL) : NULL;
        if (apk) n = tm_apkfs_init(apk), (*e)->ReleaseStringUTFChars(e, s, apk);
        if ((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e);
        (*e)->DeleteLocalRef(e, c);
        (*e)->DeleteLocalRef(e, a);
    }
    return n ? "/apk" : tm_android_path("Spiel");
}
#else
const char* tm_android_game(void) { return tm_android_path("Spiel"); }
#endif

/* Aufrufkette fuer den Absturzbericht (crash_lin.c); execinfo.h gibt es erst ab API 33. */
static _Unwind_Reason_Code frame(struct _Unwind_Context* c, void* arg) {
    FILE* f = arg;
    void* pc = (void*)_Unwind_GetIP(c);
    Dl_info i;
    if (pc && dladdr(pc, &i) && i.dli_fname)
        fprintf(f, "%s+0x%zx (%s)\n", i.dli_fname, (size_t)((char*)pc - (char*)i.dli_fbase), i.dli_sname ? i.dli_sname : "?");
    else
        fprintf(f, "%p\n", pc);
    return _URC_NO_REASON;
}
void tm_android_backtrace(FILE* f) { _Unwind_Backtrace(frame, f); }
#else
typedef int tm_android_lin_leer;            /* Linux: nichts */
#endif
