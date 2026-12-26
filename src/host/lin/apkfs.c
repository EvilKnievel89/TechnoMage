/*
 * Nur Android, App ohne eigenen Spielcode (cmake: TM_HUELLE): Die Spieldaten
 * stecken in der APK unter assets/Spiel/ und sollen nicht ausgepackt werden,
 * sonst laegen sie doppelt auf dem Handy.
 *
 * Der Linker leitet die Dateifunktionen dieses Programms hierher um (--wrap).
 * Alles unter APK_ROOT kommt aus der APK: open und fopen kopieren die Datei
 * (gespeichert oder mit Deflate gepackt) in eine namenlose Datei im Speicher
 * (memfd), danach lesen Spiel, ffmpeg usw. ganz normal. Alle anderen Pfade
 * gehen unveraendert weiter. Schreiben faengt vorher hle_set_overlay ab.
 */
#if defined(__ANDROID__) && defined(TM_SPIELCODE_DLL)
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>
#include "lin.h"

#define APK_ROOT "/apk"
#define IN_APK "assets/Spiel/"

int __real_open(const char* path, int flags, ...);
FILE* __real_fopen(const char* path, const char* mode);
int __real_stat(const char* path, struct stat* st);
int __real_lstat(const char* path, struct stat* st);
int __real_access(const char* path, int mode);
DIR* __real_opendir(const char* path);
struct dirent* __real_readdir(DIR* d);
int __real_closedir(DIR* d);
char* __real_realpath(const char* path, char* out);
int __real_chdir(const char* path);
char* __real_getcwd(char* buf, size_t n);

typedef struct { const char* name; uint32_t size, packed, local; int method; } entry_t;
static entry_t* g_e;
static int g_n, g_cwd;                  /* g_cwd: Arbeitsverzeichnis ist APK_ROOT */
static const uint8_t* g_map;
static size_t g_size;

static uint32_t u16(const uint8_t* p) { return p[0] | p[1] << 8; }
static uint32_t u32(const uint8_t* p) { return u16(p) | u16(p + 2) << 16; }
static int by_name(const void* a, const void* b) { return strcmp(((const entry_t*)a)->name, ((const entry_t*)b)->name); }

/* Verzeichnis der APK lesen; 0 = keine Spieldaten darin */
int tm_apkfs_init(const char* apk) {
    int fd = __real_open(apk, O_RDONLY | O_CLOEXEC);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) != 0 || st.st_size < 22) return 0;
    g_size = (size_t)st.st_size;
    g_map = mmap(NULL, g_size, PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (g_map == MAP_FAILED) return 0;
    const uint8_t* e = g_map + g_size - 22;                 /* Ende-Eintrag, ohne Kommentar gepackt */
    if (u32(e) != 0x06054B50) return 0;
    uint32_t n = u16(e + 10), len = u32(e + 12), at = u32(e + 16);
    if ((size_t)at + len > g_size) return 0;
    g_e = calloc(n + 1, sizeof *g_e);
    const size_t skip = strlen(IN_APK);
    for (const uint8_t *p = g_map + at, *end = p + len; n-- && p + 46 <= end && u32(p) == 0x02014B50;) {
        uint32_t nl = u16(p + 28);
        if (nl > skip && !memcmp(p + 46, IN_APK, skip) && p[46 + nl - 1] != '/') {
            entry_t* x = &g_e[g_n++];
            x->name = strndup((const char*)p + 46 + skip, nl - skip);
            x->method = (int)u16(p + 10);
            x->packed = u32(p + 20);
            x->size = u32(p + 24);
            x->local = u32(p + 42);
        }
        p += 46 + nl + u16(p + 30) + u16(p + 32);
    }
    qsort(g_e, (size_t)g_n, sizeof *g_e, by_name);
    fprintf(stderr, "[apk] %d Spieldateien in %s (%.0f MB)\n", g_n, apk, (double)g_size / 1e6);
    return g_n;
}

/* Pfad innerhalb von APK_ROOT ("" = Wurzel, ohne "." und "..") oder NULL */
static const char* inside(const char* path, char* out, size_t n) {
    if (!g_n || !path) return NULL;
    size_t l = strlen(APK_ROOT);
    if (path[0] == '/') {
        if (strncmp(path, APK_ROOT, l) || (path[l] && path[l] != '/')) return NULL;
        path += l;
    } else if (!g_cwd) return NULL;
    size_t o = 0;
    out[0] = 0;
    while (*path) {
        while (*path == '/') path++;
        size_t c = strcspn(path, "/");
        if (c == 2 && path[0] == '.' && path[1] == '.') {
            char* s = strrchr(out, '/');
            o = s ? (size_t)(s - out) : 0;
        } else if (c && !(c == 1 && path[0] == '.')) {
            if (o + c + 2 > n) return NULL;
            if (o) out[o++] = '/';
            memcpy(out + o, path, c);
            o += c;
        }
        out[o] = 0;
        path += c;
    }
    return out;
}

static int lower(const char* name) {        /* erster Eintrag >= name */
    int a = 0, b = g_n;
    while (a < b) {
        int m = (a + b) / 2;
        if (strcmp(g_e[m].name, name) < 0) a = m + 1; else b = m;
    }
    return a;
}

static const entry_t* file(const char* p) {
    int i = lower(p);
    return i < g_n && !strcmp(g_e[i].name, p) ? &g_e[i] : NULL;
}

/* Ordner sind nur Anfaenge von Namen: erster Eintrag darin oder -1 */
static int folder(const char* p, char* prefix, size_t n) {
    snprintf(prefix, n, "%s%s", p, *p ? "/" : "");
    int i = lower(prefix);
    return i < g_n && !strncmp(g_e[i].name, prefix, strlen(prefix)) ? i : -1;
}

static int fill(const char* p, struct stat* st) {
    char pre[1024];
    const entry_t* e = file(p);
    if (!e && folder(p, pre, sizeof pre) < 0) { errno = ENOENT; return -1; }
    memset(st, 0, sizeof *st);
    st->st_mode = e ? S_IFREG | 0444 : S_IFDIR | 0555;
    st->st_nlink = 1;
    st->st_size = e ? e->size : 0;
    st->st_ino = e ? (ino_t)(e - g_e) + 2 : 1;
    st->st_mtime = st->st_ctime = st->st_atime = 984960000;     /* fest: 19.03.2001 */
    return 0;
}

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static int unpack(const entry_t* e) {
    double t = now_ms();
    if ((size_t)e->local + 30 > g_size) { errno = EIO; return -1; }
    const uint8_t* h = g_map + e->local;
    const uint8_t* d = h + 30 + u16(h + 26) + u16(h + 28);
    if (u32(h) != 0x04034B50 || d + e->packed > g_map + g_size) { errno = EIO; return -1; }
    int fd = (int)syscall(__NR_memfd_create, "tm", 1u /* MFD_CLOEXEC */), ok = fd >= 0 && ftruncate(fd, e->size) == 0;
    if (ok && e->method == 0) {
        for (size_t done = 0; ok && done < e->size;) {
            ssize_t w = write(fd, d + done, e->size - done);
            if (w <= 0) ok = 0; else done += (size_t)w;
        }
        lseek(fd, 0, SEEK_SET);
    } else if (ok && e->size) {
        void* m = mmap(NULL, e->size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        z_stream z = { .next_in = (Bytef*)d, .avail_in = e->packed, .next_out = m, .avail_out = e->size };
        ok = m != MAP_FAILED && inflateInit2(&z, -15) == Z_OK;
        if (ok) ok = inflate(&z, Z_FINISH) == Z_STREAM_END && z.total_out == e->size, inflateEnd(&z);
        if (m != MAP_FAILED) munmap(m, e->size);
    }
    if (!ok) {
        fprintf(stderr, "[apk] %s laesst sich nicht lesen\n", e->name);
        if (fd >= 0) close(fd);
        errno = EIO;
        return -1;
    }
    if (getenv("TM_APK_LOG")) fprintf(stderr, "[apk] %s %.2f MB %.1f ms\n", e->name, e->size / 1e6, now_ms() - t);
    return fd;
}

static int open_in(const char* p, int flags) {
    const entry_t* e = file(p);
    if ((flags & O_ACCMODE) != O_RDONLY || (flags & (O_CREAT | O_TRUNC))) { errno = EROFS; return -1; }
    if (!e) { errno = ENOENT; return -1; }
    return unpack(e);
}

int __wrap_open(const char* path, int flags, ...) {
    char b[1024];
    const char* p = inside(path, b, sizeof b);
    if (p) return open_in(p, flags);
    mode_t mode = 0;
    if (flags & O_CREAT) {
        va_list a;
        va_start(a, flags);
        mode = (mode_t)va_arg(a, int);
        va_end(a);
    }
    return __real_open(path, flags, mode);
}

int __wrap___open_2(const char* path, int flags) { return __wrap_open(path, flags); }

FILE* __wrap_fopen(const char* path, const char* mode) {
    char b[1024];
    const char* p = inside(path, b, sizeof b);
    if (!p) return __real_fopen(path, mode);
    if (mode[0] != 'r' || strchr(mode, '+')) {              /* Messungen usw.: in den Datenordner */
        const char* s = strrchr(p, '/');
        char d[1200];
        snprintf(d, sizeof d, "Daten/%s", s ? s + 1 : p);
        return __real_fopen(tm_android_path(d), mode);
    }
    int fd = open_in(p, O_RDONLY);
    return fd < 0 ? NULL : fdopen(fd, "rb");
}

int __wrap_stat(const char* path, struct stat* st) {
    char b[1024];
    const char* p = inside(path, b, sizeof b);
    return p ? fill(p, st) : __real_stat(path, st);
}

int __wrap_lstat(const char* path, struct stat* st) {
    char b[1024];
    const char* p = inside(path, b, sizeof b);
    return p ? fill(p, st) : __real_lstat(path, st);
}

int __wrap_access(const char* path, int mode) {
    char b[1024];
    struct stat st;
    const char* p = inside(path, b, sizeof b);
    if (!p) return __real_access(path, mode);
    if (mode & W_OK) { errno = EROFS; return -1; }
    return fill(p, &st);
}

/* Offene Ordner der APK; readdir und closedir erkennen sie an der Adresse */
typedef struct { int used, at; char prefix[512]; struct dirent e; } dir_t;
static dir_t g_dir[16];
static pthread_mutex_t g_dir_lock = PTHREAD_MUTEX_INITIALIZER;

static int ours(DIR* d) { return (uintptr_t)d >= (uintptr_t)g_dir && (uintptr_t)d < (uintptr_t)(g_dir + 16); }

DIR* __wrap_opendir(const char* path) {
    char b[1024], pre[1024];
    const char* p = inside(path, b, sizeof b);
    if (!p) return __real_opendir(path);
    int at = file(p) ? -1 : folder(p, pre, sizeof pre);
    if (at < 0) { errno = ENOENT; return NULL; }
    dir_t* d = NULL;
    pthread_mutex_lock(&g_dir_lock);
    for (int i = 0; i < 16 && !d; i++) if (!g_dir[i].used) d = &g_dir[i], d->used = 1;
    pthread_mutex_unlock(&g_dir_lock);
    if (!d) { errno = EMFILE; return NULL; }
    d->at = at;
    snprintf(d->prefix, sizeof d->prefix, "%s", pre);
    return (DIR*)d;
}

struct dirent* __wrap_readdir(DIR* dir) {
    if (!ours(dir)) return __real_readdir(dir);
    dir_t* d = (dir_t*)dir;
    size_t l = strlen(d->prefix);
    if (d->at >= g_n || strncmp(g_e[d->at].name, d->prefix, l)) return NULL;
    const char* name = g_e[d->at].name + l;
    size_t c = strcspn(name, "/");
    memset(&d->e, 0, sizeof d->e);
    d->e.d_ino = (ino_t)d->at + 2;
    d->e.d_type = name[c] ? DT_DIR : DT_REG;
    snprintf(d->e.d_name, sizeof d->e.d_name, "%.*s", (int)c, name);
    if (name[c]) {                                          /* Unterordner nur einmal nennen */
        const char* first = name;
        while (d->at < g_n && !strncmp(g_e[d->at].name, d->prefix, l) && !strncmp(g_e[d->at].name + l, first, c + 1)) d->at++;
    } else d->at++;
    return &d->e;
}

int __wrap_closedir(DIR* dir) {
    if (!ours(dir)) return __real_closedir(dir);
    ((dir_t*)dir)->used = 0;
    return 0;
}

char* __wrap_realpath(const char* path, char* out) {
    char b[1024], r[1100];
    struct stat st;
    const char* p = inside(path, b, sizeof b);
    if (!p) return __real_realpath(path, out);
    if (fill(p, &st) != 0) return NULL;
    snprintf(r, sizeof r, "%s%s%s", APK_ROOT, *p ? "/" : "", p);
    return out ? strcpy(out, r) : strdup(r);
}

int __wrap_chdir(const char* path) {
    char b[1024];
    const char* p = inside(path, b, sizeof b);
    if (p && *p) { errno = ENOENT; return -1; }             /* nur die Wurzel, mehr braucht das Spiel nicht */
    int r = p ? 0 : __real_chdir(path);
    if (r == 0) g_cwd = p != NULL;
    return r;
}

char* __wrap_getcwd(char* buf, size_t n) {
    if (!g_cwd) return __real_getcwd(buf, n);
    if (n <= strlen(APK_ROOT)) { errno = ERANGE; return NULL; }
    return strcpy(buf, APK_ROOT);
}
#endif
