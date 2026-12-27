/*
 * Eigenes DirectInput 7 fuer Tastatur und Mausrad (NOTES "Altlasten
 * entfernen", Teil 3). dinput.dll wird nicht mehr geladen.
 *
 * Was das Spiel benutzt (NOTES "Schritt 1 Steuerung: Analyse DirectInput",
 * Dekompilat analysis/decomp_input.c):
 *   - FUN_00537840: CoCreateInstance(CLSID_DirectInput, IID_IDirectInputA),
 *     Initialize, CreateDevice(GUID_SysKeyboard / GUID_SysMouse), QI auf
 *     IID_IDirectInputDevice7A, SetDataFormat, SetCooperativeLevel,
 *     SetProperty(DIPROP_BUFFERSIZE), Acquire; EnumDevices fuer Joysticks.
 *   - FUN_00537df0 (jedes Bild): Tastatur GetDeviceData(0x10, ..., 32 Eintraege),
 *     dwOfs = DIK-Code, dwData 0x80 = gedrueckt; bei Fehler Zustand loeschen
 *     und Acquire. Tastenname: MapVirtualKeyA, sonst GetObjectInfo(DIPH_BYOFFSET).
 *   - FUN_00537c80: Maus GetDeviceData, nur dwOfs 8 (Rad) wird ausgewertet.
 *   - FUN_00538a40 (DX-Versionspruefung): LoadLibraryA("DINPUT.DLL") und
 *     GetProcAddress("DirectInputCreateA"), nur auf != NULL geprueft.
 * Joysticks gibt es hier keine (Controller ueber SDL, gamepad.c), damit auch
 * kein Force Feedback ueber DirectInput.
 *
 * Quelle der Eingaben: die Fenstermeldungen, die das Spiel mit PeekMessageA
 * (PM_REMOVE) abholt (tm_di_message, Shim in shims.c). Tasten aus
 * WM_(SYS)KEYDOWN/UP: Scancode Bits 16-23, erweitert Bit 24 -> DIK = Scancode
 * | 0x80. Ist das Spielfenster nicht vorne, gehen fuer alle gedrueckten Tasten
 * Loslass-Ereignisse hinaus (vorher blieben Tasten nach Alt+Tab haengen).
 * Signaturen, GUIDs und Konstanten aus dinput.h (SDK 10.0.26100.0).
 */
#define WIN32_LEAN_AND_MEAN
#define DIRECTINPUT_VERSION 0x0700
#include <windows.h>
#ifdef _WIN32
#include <initguid.h>     /* GUIDs aus dinput.h in dieser Datei definieren (Linux: lin/guids_lin.c) */
#endif
#include <dinput.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include "dinput_host.h"
#include "tasten.h"
#include "boden.h"
#include "guest.h"
#include "port.h"
#include "plat.h"
#include "hcom.h"
#include "shot.h"


/* ------------------------------------------------------------ Eingaben */

#define QN 256                          /* Ringpuffer je Geraet */
typedef struct { DWORD ofs, data, time, seq; } ev_t;
typedef struct { ev_t e[QN]; unsigned head, n; int overflow; } queue_t;

static queue_t g_kq, g_mq;
static BYTE g_keys[256];                /* 0x80 = gedrueckt (unser Stand) */
static DWORD g_seq;
static int g_log;

static void push(queue_t* q, DWORD ofs, DWORD data) {
    if (q->n == QN) {                   /* voll: Aeltestes verwerfen */
        q->head = (q->head + 1) % QN;
        q->n--;
        q->overflow = 1;
    }
    ev_t* e = &q->e[(q->head + q->n) % QN];
    e->ofs = ofs;
    e->data = data;
    e->time = GetTickCount();
    e->seq = ++g_seq;
    q->n++;
}

static void key(unsigned dik, int down) {
    BYTE v = down ? 0x80 : 0;
    if (dik > 255 || g_keys[dik] == v) return;      /* Wiederholung / doppelt */
    g_keys[dik] = v;
    if (down && (dik == DIK_F8 || dik == DIK_F10)) tm_boden_key(dik == DIK_F10);
    push(&g_kq, dik, v);
    if (down) tm_keys_kbd();
    if (g_log) fprintf(stderr, "[di] Taste 0x%02X %s\n", dik, down ? "unten" : "oben");
}

int tm_di_key(unsigned dik) { return dik < 256 && g_keys[dik] != 0; }

/* DIK-Code aus WM_KEYDOWN/UP: Scancode, erweitert -> +0x80. Ausnahmen wie in
 * DirectInput: NumLock kommt erweitert (DIK_NUMLOCK 0x45), Pause ohne
 * (DIK_PAUSE 0xC5). Ohne Scancode (eingespeiste Tasten) aus dem VK. */
static unsigned dik_of(WPARAM vk, LPARAM lp) {
    unsigned sc = (unsigned)(lp >> 16) & 0xFF, ext = (unsigned)(lp >> 24) & 1;
    if (!sc) sc = MapVirtualKeyA((UINT)vk, MAPVK_VK_TO_VSC);
    if (sc == 0x45) return ext ? DIK_NUMLOCK : DIK_PAUSE;
    return sc | (ext ? 0x80u : 0u);
}

/* Testhilfe TM_TASTEN (shot.h): "s:dik:dauer,..." haelt Tasten zeitgesteuert. */
static BYTE g_test[256];                /* 1 = von TM_TASTEN gedrueckt */

static void test_keys(void) {
    static const char* list;
    static unsigned dik, until;
    if (!list && !(list = getenv("TM_TASTEN"))) list = "";
    unsigned now = tm_test_ms();
    if (until && now >= until) {
        g_test[dik] = 0;
        key(dik, 0);
        until = 0;
    }
    if (until || !*list || !now) return;
    char* e;
    double s = strtod(list, &e);
    if (now < (unsigned)(s * 1000.0)) return;
    dik = (unsigned)strtoul(*e == ':' ? e + 1 : e, &e, 16) & 0xFF;
    double d = strtod(*e == ':' ? e + 1 : e, &e);
    list = *e == ',' ? e + 1 : "";
    until = now + (unsigned)(d * 1000.0) + 1u;
    g_test[dik] = 1;
    key(dik, 1);
    fprintf(stderr, "[di] Testtaste 0x%02X fuer %.2f s\n", dik, d);
}

/* Fokus weg: alle gedrueckten Tasten loslassen, Rad verwerfen. */
static void focus_check(void) {
    test_keys();
    if (tm_plat_focused()) return;
    for (unsigned k = 0; k < 256; k++)
        if (g_keys[k] && !g_test[k]) key(k, 0);
    g_mq.n = 0;
}

void tm_di_message(const MSG* m) {
    tm_keys_message(m);
    switch (m->message) {
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        key(dik_of(m->wParam, m->lParam), 1);
        break;
    case WM_KEYUP: case WM_SYSKEYUP:
        /* Druck-Taste meldet Windows nur beim Loslassen */
        if (m->wParam == VK_SNAPSHOT) key(dik_of(m->wParam, m->lParam), 1);
        key(dik_of(m->wParam, m->lParam), 0);
        break;
    case WM_MOUSEWHEEL:
        push(&g_mq, DIMOFS_Z, (DWORD)(LONG)(SHORT)HIWORD(m->wParam));
        if (g_log) fprintf(stderr, "[di] Mausrad %d\n", (SHORT)HIWORD(m->wParam));
        break;
    }
}

/* ------------------------------------------------------------ Objekte
 * Shims (hcom.h): Objekte im Gastspeicher, Arg0 = this (Gastadresse).
 * Methoden-Reihenfolge und Argumentzahl aus dinput.h (IDirectInput7A,
 * IDirectInputDevice7A). */

typedef struct di_s  { uint32_t vtbl; LONG ref; } di_t;
typedef struct dev_s { uint32_t vtbl; LONG ref; int mouse; } didev_t;

static uint32_t g_vt_di, g_vt_dev;

#define THIS_DEV  GP(didev_t*, HC_ARG(0))
#define THIS_DI   GP(di_t*, HC_ARG(0))
#define GUIDP(i)  GP(const GUID*, HC_ARG(i))

static int is_iid(const GUID* g, const GUID* const* ok) {
    if (!g) return 0;
    for (; *ok; ok++) if (IsEqualGUID(g, *ok)) return 1;
    return 0;
}

static const GUID* const k_dev_iids[] = { &IID_IUnknown, &IID_IDirectInputDeviceA, &IID_IDirectInputDevice2A,
                                          &IID_IDirectInputDevice7A, NULL };
static const GUID* const k_di_iids[] = { &IID_IUnknown, &IID_IDirectInputA, &IID_IDirectInput2A,
                                         &IID_IDirectInput7A, NULL };

/* QueryInterface(this, riid, ppv) fuer beide Klassen */
static void qi(const GUID* const* ok, LONG* ref) {
    uint32_t out = HC_ARG(2);
    if (is_iid(GUIDP(1), ok)) {
        (*ref)++;
        if (out) G32(out) = HC_ARG(0);
        HC_RET(S_OK, 3);
    }
    if (out) G32(out) = 0;
    HC_RET(E_NOINTERFACE, 3);
}

/* ------------------------------------------------------------ Geraet */

static void dev_qi(void)      { qi(k_dev_iids, &THIS_DEV->ref); }
static void dev_addref(void)  { HC_RET(++THIS_DEV->ref, 1); }
static void dev_release(void) {
    didev_t* d = THIS_DEV;
    LONG r = --d->ref;
    if (r <= 0) hc_free(d);
    HC_RET(r > 0 ? r : 0, 1);
}
static void dev_caps(void) {                                    /* (this, LPDIDEVCAPS) */
    didev_t* d = THIS_DEV;
    LPDIDEVCAPS c = GP(LPDIDEVCAPS, HC_ARG(1));
    if (!c) HC_RET(E_POINTER, 2);
    DWORD size = c->dwSize;
    memset(c, 0, size);
    c->dwSize = size;
    c->dwFlags = DIDC_ATTACHED;
    c->dwDevType = d->mouse ? DIDEVTYPE_MOUSE : DIDEVTYPE_KEYBOARD;
    c->dwButtons = d->mouse ? 3 : 128;
    c->dwAxes = d->mouse ? 3 : 0;
    HC_RET(DI_OK, 2);
}
static void dev_enumobj(void) { HC_RET(DIERR_UNSUPPORTED, 4); }  /* (this, cb, ctx, flags) */
/* GetProperty(this, rguidProp, LPDIPROPHEADER): DIPROP_BUFFERSIZE ist MAKEDIPROP(1),
 * also die Zahl 1 statt eines GUID-Zeigers. */
static void dev_getprop(void) {
    LPDIPROPHEADER h = GP(LPDIPROPHEADER, HC_ARG(2));
    if (HC_ARG(1) == 1 && h && h->dwSize >= sizeof(DIPROPDWORD)) {
        ((LPDIPROPDWORD)h)->dwData = QN;
        HC_RET(DI_OK, 3);
    }
    HC_RET(DIERR_UNSUPPORTED, 3);
}
static void dev_setprop(void)   { HC_RET(DI_OK, 3); }           /* Puffergroesse: fest QN */
static void dev_acquire(void)   { HC_RET(DI_OK, 1); }
static void dev_unacquire(void) { HC_RET(DI_OK, 1); }

static void dev_state(void) {                                   /* (this, cbData, lpvData) */
    didev_t* d = THIS_DEV;
    DWORD cb = HC_ARG(1);
    BYTE* out = GP(BYTE*, HC_ARG(2));
    if (!out) HC_RET(E_POINTER, 3);
    focus_check();
    memset(out, 0, cb);
    if (!d->mouse) memcpy(out, g_keys, cb < 256 ? cb : 256);
    HC_RET(DI_OK, 3);
}

/* GetDeviceData(this, cbObjectData, rgdod, pdwInOut, dwFlags) */
static void dev_data(void) {
    didev_t* d = THIS_DEV;
    DWORD cb = HC_ARG(1), fl = HC_ARG(4);
    BYTE* out = GP(BYTE*, HC_ARG(2));
    DWORD* inout = GP(DWORD*, HC_ARG(3));
    if (!inout) HC_RET(E_POINTER, 5);
    focus_check();
    queue_t* q = d->mouse ? &g_mq : &g_kq;
    HRESULT hr = q->overflow ? DI_BUFFEROVERFLOW : DI_OK;
    if (!(fl & DIGDD_PEEK)) q->overflow = 0;
    DWORD n = *inout < q->n ? *inout : q->n;
    if (out) {
        if (cb < 16) HC_RET(DIERR_INVALIDPARAM, 5);
        for (DWORD i = 0; i < n; i++) {
            const ev_t* e = &q->e[(q->head + i) % QN];
            DIDEVICEOBJECTDATA* o = (DIDEVICEOBJECTDATA*)(out + i * cb);
            o->dwOfs = e->ofs;
            o->dwData = e->data;
            o->dwTimeStamp = e->time;
            o->dwSequence = e->seq;
        }
    }                                   /* ohne Puffer: nur zaehlen bzw. leeren */
    if (!(fl & DIGDD_PEEK)) { q->head = (q->head + n) % QN; q->n -= n; }
    *inout = n;
    HC_RET(hr, 5);
}
static void dev_format(void) { HC_RET(DI_OK, 2); }              /* (this, LPCDIDATAFORMAT) */
static void dev_event(void)  { HC_RET(DI_OK, 2); }              /* (this, HANDLE) */
static void dev_coop(void)   { HC_RET(DI_OK, 3); }              /* (this, HWND, flags) */

/* GetObjectInfo(this, LPDIDEVICEOBJECTINSTANCEA, dwObj, dwHow): Tastenname
 * wie in DirectInput aus dem Tastaturlayout (GetKeyNameTextA). */
static void dev_objinfo(void) {
    didev_t* d = THIS_DEV;
    LPDIDEVICEOBJECTINSTANCEA o = GP(LPDIDEVICEOBJECTINSTANCEA, HC_ARG(1));
    DWORD obj = HC_ARG(2), how = HC_ARG(3);
    if (!o || o->dwSize < offsetof(DIDEVICEOBJECTINSTANCEA, tszName) + sizeof o->tszName) HC_RET(DIERR_INVALIDPARAM, 4);
    if (d->mouse || how != DIPH_BYOFFSET || obj > 255) HC_RET(DIERR_OBJECTNOTFOUND, 4);
    DWORD size = o->dwSize;
    memset(o, 0, size);
    o->dwSize = size;
    o->guidType = GUID_Key;
    o->dwOfs = obj;
    o->dwType = DIDFT_PSHBUTTON | DIDFT_MAKEINSTANCE(obj);
    LONG lp = (LONG)((obj & 0x7F) << 16 | (obj & 0x80 ? 1u << 24 : 0u));
    if (obj == DIK_PAUSE) lp = 0x45 << 16;
    else if (obj == DIK_NUMLOCK) lp = 0x45 << 16 | 1 << 24;
    if (!GetKeyNameTextA(lp, o->tszName, sizeof o->tszName))
        _snprintf(o->tszName, sizeof o->tszName - 1, "Taste %02X", (unsigned)obj);
    HC_RET(DI_OK, 4);
}
static void dev_devinfo(void) {                                 /* (this, LPDIDEVICEINSTANCEA) */
    didev_t* d = THIS_DEV;
    LPDIDEVICEINSTANCEA i = GP(LPDIDEVICEINSTANCEA, HC_ARG(1));
    if (!i) HC_RET(E_POINTER, 2);
    DWORD size = i->dwSize;
    memset(i, 0, size);
    i->dwSize = size;
    i->guidInstance = i->guidProduct = d->mouse ? GUID_SysMouse : GUID_SysKeyboard;
    i->dwDevType = d->mouse ? DIDEVTYPE_MOUSE : DIDEVTYPE_KEYBOARD;
    strcpy(i->tszInstanceName, d->mouse ? "Maus" : "Tastatur");
    strcpy(i->tszProductName, i->tszInstanceName);
    HC_RET(DI_OK, 2);
}
static void dev_cpl(void)          { HC_RET(DI_OK, 3); }        /* (this, HWND, flags) */
static void dev_init(void)         { HC_RET(DI_OK, 4); }        /* (this, hinst, version, rguid) */
static void dev_createeffect(void) {                            /* (this, rguid, lpeff, ppdeff, punkOuter) */
    if (HC_ARG(3)) G32(HC_ARG(3)) = 0;
    HC_RET(DIERR_UNSUPPORTED, 5);
}
static void dev_enumeffects(void)  { HC_RET(DI_OK, 4); }        /* (this, cb, ctx, type) */
static void dev_effectinfo(void)   { HC_RET(DIERR_UNSUPPORTED, 3); }
static void dev_ffstate(void)      { HC_RET(DIERR_UNSUPPORTED, 2); }
static void dev_ffcmd(void)        { HC_RET(DIERR_UNSUPPORTED, 2); }
static void dev_enumcreated(void)  { HC_RET(DI_OK, 4); }
static void dev_escape(void)       { HC_RET(DIERR_UNSUPPORTED, 2); }
static void dev_poll(void)         { HC_RET(DI_NOEFFECT, 1); }
static void dev_send(void)         { HC_RET(DIERR_UNSUPPORTED, 5); }
static void dev_fxfile(void)       { HC_RET(DIERR_UNSUPPORTED, 5); }
static void dev_fxwrite(void)      { HC_RET(DIERR_UNSUPPORTED, 5); }

static const hc_fn k_vt_dev[] = {
    dev_qi, dev_addref, dev_release, dev_caps, dev_enumobj, dev_getprop, dev_setprop,
    dev_acquire, dev_unacquire, dev_state, dev_data, dev_format, dev_event, dev_coop,
    dev_objinfo, dev_devinfo, dev_cpl, dev_init, dev_createeffect, dev_enumeffects,
    dev_effectinfo, dev_ffstate, dev_ffcmd, dev_enumcreated, dev_escape, dev_poll,
    dev_send, dev_fxfile, dev_fxwrite,
};

/* ------------------------------------------------------------ DirectInput */

static uint32_t new_device(const GUID* g) {
    int mouse = g && IsEqualGUID(g, &GUID_SysMouse);
    if (!mouse && !(g && IsEqualGUID(g, &GUID_SysKeyboard))) {
        fprintf(stderr, "[di] CreateDevice: unbekanntes Geraet\n");
        return 0;
    }
    if (!g_vt_dev) g_vt_dev = hc_vtable(k_vt_dev, (int)(sizeof k_vt_dev / sizeof k_vt_dev[0]));
    didev_t* d = hc_alloc(sizeof *d);
    d->vtbl = g_vt_dev;
    d->ref = 1;
    d->mouse = mouse;
    fprintf(stderr, "[di] %s angelegt\n", mouse ? "Maus" : "Tastatur");
    return GVA(d);
}

static void di_qi(void)      { qi(k_di_iids, &THIS_DI->ref); }
static void di_addref(void)  { HC_RET(++THIS_DI->ref, 1); }
static void di_release(void) {
    di_t* d = THIS_DI;
    LONG r = --d->ref;
    if (r <= 0) hc_free(d);
    HC_RET(r > 0 ? r : 0, 1);
}
static void di_createdev(void) {                                /* (this, rguid, lplpDevice, punkOuter) */
    uint32_t out = HC_ARG(2);
    if (!out) HC_RET(E_POINTER, 4);
    uint32_t d = new_device(GUIDP(1));
    G32(out) = d;
    HC_RET(d ? DI_OK : DIERR_DEVICENOTREG, 4);
}
/* EnumDevices(this, type, cb, ctx, flags): keine Joysticks (Controller ueber SDL). */
static void di_enum(void) { HC_RET(DI_OK, 5); }
static void di_status(void) {                                   /* (this, rguidInstance) */
    const GUID* g = GUIDP(1);
    HC_RET(g && (IsEqualGUID(g, &GUID_SysMouse) || IsEqualGUID(g, &GUID_SysKeyboard)) ? DI_OK : DI_NOTATTACHED, 2);
}
static void di_cpl(void)  { HC_RET(DI_OK, 3); }                 /* (this, HWND, flags) */
static void di_init(void) { HC_RET(DI_OK, 3); }                 /* (this, hinst, version) */
static void di_find(void) { HC_RET(DIERR_DEVICENOTREG, 4); }    /* (this, rguidClass, name, pguid) */
static void di_createex(void) {                                 /* (this, rguid, riid, pvOut, punkOuter) */
    uint32_t out = HC_ARG(3);
    if (!out) HC_RET(E_POINTER, 5);
    G32(out) = 0;
    if (!is_iid(GUIDP(2), k_dev_iids)) HC_RET(E_NOINTERFACE, 5);
    uint32_t d = new_device(GUIDP(1));
    G32(out) = d;
    HC_RET(d ? DI_OK : DIERR_DEVICENOTREG, 5);
}

static const hc_fn k_vt_di[] = {
    di_qi, di_addref, di_release, di_createdev, di_enum, di_status, di_cpl, di_init, di_find, di_createex,
};

int tm_di_is_clsid(const void* clsid) {
    return IsEqualCLSID((const CLSID*)clsid, &CLSID_DirectInput);
}

static HRESULT create_di(const GUID* iid, uint32_t* out) {
    *out = 0;
    if (!is_iid(iid, k_di_iids)) return E_NOINTERFACE;
    if (!g_vt_di) g_vt_di = hc_vtable(k_vt_di, (int)(sizeof k_vt_di / sizeof k_vt_di[0]));
    di_t* d = hc_alloc(sizeof *d);
    d->vtbl = g_vt_di;
    d->ref = 1;
    g_log = GetEnvironmentVariableA("TM_DI_LOG", NULL, 0) > 0;
    *out = GVA(d);
    return S_OK;
}

/* Neues DirectInput-Objekt fuer die Schnittstelle iid (Gastadresse der GUID). */
HRESULT tm_di_create(uint32_t iid, uint32_t* out) {
    return create_di(GP(const GUID*, iid), out);
}

/* DirectInputCreateA(hinst, version, LPDIRECTINPUTA* out, punkOuter) fuer die
 * Versionspruefung (GetProcAddress auf das Schein-Modul "dinput.dll"). */
static void di_create_a(void) {
    uint32_t out = HC_ARG(2), obj = 0;
    HRESULT hr = out ? create_di(&IID_IDirectInputA, &obj) : E_POINTER;
    if (out) G32(out) = obj;
    HC_RET(hr, 4);
}

uint32_t tm_di_export(const char* name) {
    if (!strcmp(name, "DirectInputCreateA")) return hc_shim_va(di_create_a);
    return 0;
}
