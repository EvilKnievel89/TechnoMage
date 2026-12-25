/*
 * Win32-Funktionen, die der gemeinsame Host-Code direkt aufruft, fuer Linux
 * (Linux-Port, NOTES "Schritt 3"). Prototypen aus den Wine-Headern; die
 * Bedeutung wie unter Windows, soweit der Host-Code sie braucht.
 *
 * Pfade kommen wie unter Windows ("C:\TECHMAGE.CFG", "C:\hd\*.tga"): sie
 * gehen ueber hle_path (Laufwerk C: = Spielordner, ohne Gross-/Kleinschreibung,
 * Schreiben in den Ordner fuer Spielstaende, hle_set_overlay in main_lin.c).
 * Nicht die Funktionen des Spiels: die beantwortet win32hle als Shims.
 */
#define _GNU_SOURCE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dirent.h>
#include <fnmatch.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "win32hle.h"

/* ------------------------------------------------------------ Zeit */
DWORD WINAPI GetTickCount(void) { return hle_ticks_ms(); }

BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER* f) {
    f->QuadPart = 1000000000;
    return TRUE;
}

BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER* c) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    c->QuadPart = (LONGLONG)t.tv_sec * 1000000000 + t.tv_nsec;
    return TRUE;
}

void WINAPI Sleep(DWORD ms) {
    struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000 };
    while (nanosleep(&t, &t) != 0) {}
}

void WINAPI GetLocalTime(SYSTEMTIME* st) {
    struct timespec ts;
    struct tm tm;
    clock_gettime(CLOCK_REALTIME, &ts);
    localtime_r(&ts.tv_sec, &tm);
    st->wYear = (WORD)(tm.tm_year + 1900);
    st->wMonth = (WORD)(tm.tm_mon + 1);
    st->wDayOfWeek = (WORD)tm.tm_wday;
    st->wDay = (WORD)tm.tm_mday;
    st->wHour = (WORD)tm.tm_hour;
    st->wMinute = (WORD)tm.tm_min;
    st->wSecond = (WORD)tm.tm_sec;
    st->wMilliseconds = (WORD)(ts.tv_nsec / 1000000);
}

/* ------------------------------------------------------------ Umgebung */
DWORD WINAPI GetEnvironmentVariableA(LPCSTR name, LPSTR buf, DWORD size) {
    const char* v = getenv(name);
    if (!v) return 0;
    DWORD n = (DWORD)strlen(v);
    if (!buf || size <= n) return n + 1;            /* noetige Groesse mit 0 */
    memcpy(buf, v, n + 1);
    return n;
}

/* ------------------------------------------------------------ Threads */
typedef struct { LPTHREAD_START_ROUTINE fn; void* arg; pthread_t t; int joined; } thread_t;

static void* thread_main(void* p) {
    thread_t* t = p;
    LPTHREAD_START_ROUTINE fn = t->fn;
    void* arg = t->arg;
    return (void*)(uintptr_t)fn(arg);
}

HANDLE WINAPI CreateThread(SECURITY_ATTRIBUTES* sa, SIZE_T stack, LPTHREAD_START_ROUTINE fn, LPVOID arg,
                           DWORD flags, DWORD* id) {
    (void)sa, (void)stack, (void)flags;
    thread_t* t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->fn = fn;
    t->arg = arg;
    if (pthread_create(&t->t, NULL, thread_main, t)) {
        free(t);
        return NULL;
    }
    if (id) *id = 0;
    return (HANDLE)t;
}

/* Warten und Schliessen nur fuer Thread-Handles aus CreateThread (der
 * einzige Gebrauch im Host-Code, audio.c), Warten nur ohne Zeitgrenze. */
DWORD WINAPI WaitForSingleObject(HANDLE h, DWORD ms) {
    thread_t* t = (thread_t*)h;
    if (!t || ms != INFINITE) return WAIT_FAILED;
    if (!t->joined && pthread_join(t->t, NULL) == 0) t->joined = 1;
    return t->joined ? WAIT_OBJECT_0 : WAIT_FAILED;
}

BOOL WINAPI CloseHandle(HANDLE h) {
    thread_t* t = (thread_t*)h;
    if (!t) return FALSE;
    if (!t->joined) pthread_detach(t->t);
    free(t);
    return TRUE;
}

/* ------------------------------------------------------------ Pfade */
static void host_path(const char* path, char* out, size_t n) {
    if (path[0] == '/') snprintf(out, n, "%s", path);   /* schon ein Pfad des Hosts (Datenordner) */
    else hle_host_path(path, out, n);
}

DWORD WINAPI GetFileAttributesA(LPCSTR path) {
    char p[1024];
    struct stat st;
    host_path(path, p, sizeof p);
    if (stat(p, &st) != 0) return INVALID_FILE_ATTRIBUTES;
    return S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_ARCHIVE;
}

typedef struct { DIR* d; char dir[1024]; char pat[256]; } find_t;

static BOOL find_next(find_t* f, WIN32_FIND_DATAA* fd) {
    struct dirent* e;
    while ((e = readdir(f->d))) {
        if (fnmatch(f->pat, e->d_name, FNM_CASEFOLD)) continue;
        char full[1400];
        struct stat st;
        snprintf(full, sizeof full, "%s/%s", f->dir, e->d_name);
        memset(fd, 0, sizeof *fd);
        if (stat(full, &st) == 0) {
            fd->dwFileAttributes = S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_ARCHIVE;
            fd->nFileSizeLow = (DWORD)st.st_size;
            fd->nFileSizeHigh = (DWORD)((uint64_t)st.st_size >> 32);
        }
        snprintf(fd->cFileName, sizeof fd->cFileName, "%s", e->d_name);
        return TRUE;
    }
    return FALSE;
}

HANDLE WINAPI FindFirstFileA(LPCSTR pattern, WIN32_FIND_DATAA* fd) {
    char dir[1024];
    const char* slash = strrchr(pattern, '\\');
    const char* alt = strrchr(pattern, '/');
    if (alt && (!slash || alt > slash)) slash = alt;
    if (slash) {
        snprintf(dir, sizeof dir, "%.*s", (int)(slash - pattern), pattern);
        if (!dir[0] || (dir[1] == ':' && !dir[2])) strcat(dir, "\\");
    } else {
        snprintf(dir, sizeof dir, ".");
    }
    find_t* f = calloc(1, sizeof *f);
    if (!f) return INVALID_HANDLE_VALUE;
    host_path(dir, f->dir, sizeof f->dir);
    snprintf(f->pat, sizeof f->pat, "%s", slash ? slash + 1 : pattern);
    f->d = opendir(f->dir);
    if (!f->d || !find_next(f, fd)) {
        if (f->d) closedir(f->d);
        free(f);
        return INVALID_HANDLE_VALUE;
    }
    return (HANDLE)f;
}

BOOL WINAPI FindNextFileA(HANDLE h, WIN32_FIND_DATAA* fd) { return find_next((find_t*)h, fd); }

BOOL WINAPI FindClose(HANDLE h) {
    find_t* f = (find_t*)h;
    if (!f || h == INVALID_HANDLE_VALUE) return FALSE;
    closedir(f->d);
    free(f);
    return TRUE;
}

/* ------------------------------------------------------------ INI
 * Wie die Profil-Funktionen von Windows fuer das, was der Host-Code braucht:
 * Abschnitte und Schluessel ohne Gross-/Kleinschreibung, Wert ohne
 * umgebende Leerzeichen, fehlender Eintrag -> Vorgabe. Schreiben ersetzt
 * den Eintrag oder haengt ihn ans Ende seines Abschnitts (Zeilenende wie in
 * der Datei, neu CRLF). */
static char* read_file(const char* path, size_t* len) {
    char p[1024];
    host_path(path, p, sizeof p);
    FILE* f = fopen(p, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* s = malloc((size_t)n + 1);
    if (s && fread(s, 1, (size_t)n, f) != (size_t)n) { free(s); s = NULL; }
    fclose(f);
    if (s) s[n] = 0, *len = (size_t)n;
    return s;
}

static const char* skip_ws(const char* p, const char* e) {
    while (p < e && (*p == ' ' || *p == '\t')) p++;
    return p;
}
static const char* trim_end(const char* b, const char* e) {
    while (e > b && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) e--;
    return e;
}

/* Sucht key in section. Rueckgabe 1: Wert in [*vb, *ve), ganze Zeile in [*lb, *le).
 * Sonst *sec_end = Ende des Abschnitts (Zeilenanfang danach) oder NULL. */
static int ini_find(const char* s, size_t len, const char* section, const char* key, const char** vb,
                    const char** ve, const char** lb, const char** le, const char** sec_end) {
    const char* end = s + len;
    int in = 0;
    *sec_end = NULL;
    for (const char* line = s; line < end;) {
        const char* nl = memchr(line, '\n', (size_t)(end - line));
        const char* next = nl ? nl + 1 : end;
        const char* b = skip_ws(line, next);
        const char* e = trim_end(b, nl ? nl : end);
        if (b < e && *b == '[') {
            const char* c = memchr(b, ']', (size_t)(e - b));
            if (in) return 0;
            in = c && (size_t)(c - b - 1) == strlen(section) && !strncasecmp(b + 1, section, (size_t)(c - b - 1));
            if (in) *sec_end = next;
        } else if (in && b < e && *b != ';') {
            const char* eq = memchr(b, '=', (size_t)(e - b));
            if (eq) {
                const char* ke = trim_end(b, eq);
                if ((size_t)(ke - b) == strlen(key) && !strncasecmp(b, key, (size_t)(ke - b))) {
                    *vb = skip_ws(eq + 1, e);
                    *ve = e;
                    *lb = line;
                    *le = next;
                    return 1;
                }
            }
            *sec_end = next;
        }
        line = next;
    }
    return 0;
}

INT WINAPI GetPrivateProfileStringA(LPCSTR section, LPCSTR key, LPCSTR def, LPSTR buf, UINT size, LPCSTR file) {
    if (!buf || !size) return 0;
    size_t len = 0;
    char* s = section && key ? read_file(file, &len) : NULL;
    const char *vb = NULL, *ve = NULL, *lb, *le, *se;
    if (!(s && ini_find(s, len, section, key, &vb, &ve, &lb, &le, &se))) {
        vb = def ? def : "";
        ve = trim_end(vb, vb + strlen(vb));
    }
    if (ve - vb >= 2 && (*vb == '"' || *vb == '\'') && ve[-1] == *vb) vb++, ve--;
    DWORD n = (DWORD)(ve - vb);
    if (n > size - 1) n = size - 1;
    memcpy(buf, vb, n);
    buf[n] = 0;
    free(s);
    return n;
}

UINT WINAPI GetPrivateProfileIntA(LPCSTR section, LPCSTR key, INT def, LPCSTR file) {
    char v[64];
    if (!GetPrivateProfileStringA(section, key, "\x01", v, sizeof v, file) || v[0] == 1) return (UINT)def;
    return (UINT)strtol(v, NULL, 10);
}

BOOL WINAPI WritePrivateProfileStringA(LPCSTR section, LPCSTR key, LPCSTR value, LPCSTR file) {
    if (!section || !key) return FALSE;
    size_t len = 0;
    char* s = read_file(file, &len);
    if (!s) s = calloc(1, 1);
    if (!s) return FALSE;
    const char* eol = strstr(s, "\r\n") || !strchr(s, '\n') ? "\r\n" : "\n";
    const char *vb, *ve, *lb = NULL, *le = NULL, *se = NULL;
    int found = ini_find(s, len, section, key, &vb, &ve, &lb, &le, &se);
    char line[1024];
    if (value) snprintf(line, sizeof line, "%s=%s%s", key, value, eol);
    else line[0] = 0;
    char p[1024];
    if (file[0] == '/') snprintf(p, sizeof p, "%s", file);
    else hle_host_path_for_write(file, p, sizeof p, 0);
    FILE* f = fopen(p, "wb");
    if (!f) { free(s); return FALSE; }
    if (found) {
        fwrite(s, 1, (size_t)(lb - s), f);
        fputs(line, f);
        fwrite(le, 1, len - (size_t)(le - s), f);
    } else if (se) {
        size_t at = (size_t)(se - s);
        fwrite(s, 1, at, f);
        if (at && s[at - 1] != '\n') fputs(eol, f);
        fputs(line, f);
        fwrite(se, 1, len - at, f);
    } else if (value) {
        fwrite(s, 1, len, f);
        if (len && s[len - 1] != '\n') fputs(eol, f);
        fprintf(f, "[%s]%s%s", section, eol, line);
    } else {
        fwrite(s, 1, len, f);
    }
    fclose(f);
    free(s);
    return TRUE;
}
