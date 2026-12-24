/*
 * Gamepad ueber SDL2 (Phase 6, Schritt 1 Steuerung; NOTES "Schritt 1
 * Steuerung", Entscheidung des Nutzers: feste Belegung).
 *
 * Das Spiel fragt pro Bild FUN_00537df0 ab: Tastatur (DirectInput, gepuffert)
 * und Joystick (DirectInput, nur lX/lY digital und Knoepfe) werden ueber
 * Belegungstabellen zu Aktions-Bits verodert (ebx bzw. [esp+0x10]), daraus
 * entstehen bei 0x53826B Druck-, Loslass- und Wiederholungs-Bits. Hier werden
 * an genau dieser Stelle die Bits des Controllers dazugemischt (Lift-Patch
 * tm_pad_bits). Joysticks meldet das eigene DirectInput (dinput.c) keine;
 * der Lift-Patch bei 0x426A5E (Joystick nur ohne SDL oeffnen) bleibt dabei.
 *
 * Belegung: [Gamepad] in TechnoMage.ini (Knopf=Aktion), Vorgabe siehe
 * g_default. Linker Stick und Steuerkreuz laufen (Bits wie die Pfeiltasten),
 * der rechte Stick dreht die Kamera, je nach Ausschlag langsam oder schnell
 * (tm_pad_camera). "Menue" schickt die Bits, die Esc in der
 * gerade aktiven Tastaturtabelle hat (im Spiel 0x800, in Menues 0x910).
 * Force Feedback: Die Kraft, die das Spiel jedes Bild an FUN_005387b0
 * uebergibt (x/y, je -127..127, schon mit der Staerke aus den Optionen
 * verrechnet), wird zu Vibration (Lift-Patch bei 0x518C8B). Dazu, nicht im
 * Original: ein kurzer Stoss bei Treffern an der Spielfigur (tm_pad_hit).
 *
 * Mehrere Controller (Wunsch des Nutzers): Alle angeschlossenen (bis PAD_MAX)
 * steuern dieselbe Figur. Knoepfe, Steuerkreuz und rechter Stick werden
 * verodert, beim linken Stick zaehlt der am weitesten ausgelenkte. Vibrieren
 * soll nur der zuletzt benutzte Controller. Sein Typ bestimmt auch, welche
 * Knoepfe Dialoge und Menues zeigen (tasten.c).
 *
 * SDL2.dll wird verzoegert geladen (/DELAYLOAD): fehlt sie, gibt es keinen
 * Controller (die Option Gamepad=DirectInput ist seit 30.10.2026 entfernt).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <SDL.h>
#include "gamepad.h"
#include "tasten.h"
#include "guest.h"
#include "port.h"
#include "plat.h"
#include "settings.h"
#include "shot.h"

#define KBD_TABLE     0x008088DCu   /* aktive Tastaturtabelle, 0 = Vorgabe */
#define KBD_DEFAULT   0x00581908u
#define DIK_ESCAPE    0x01

#define BIT_UP        0x1000u
#define BIT_RIGHT     0x2000u
#define BIT_DOWN      0x4000u
#define BIT_LEFT      0x8000u
#define BIT_CAM_L     0x0001u
#define BIT_CAM_R     0x0002u
#define MENU          TM_PAD_MENU   /* Platzhalter: Bits von Esc */
#define BITS_SELECT   0x00C0u       /* damit waehlen die Menues aus: Aktion, Springen */

/* Stick ab etwa 1/3 Auslenkung, wie die Schwelle des Spiels fuer DirectInput. */
#define STICK_DEAD    11000

/* Kameradrehung mit dem rechten Stick: Hoechsttempo je nach Ausschlag. Ab
 * STICK_FULL gilt das der Tasten, nicht jeder Stick erreicht 32767. */
#define STICK_FULL    30000
#define CAM_FULL      112           /* Grenze des Spiels (0x411E4F), rund 197 Grad/s */
#define CAM_SLOW      10            /* gleich hinter STICK_DEAD */

static const struct { const char* name; uint32_t bits; } g_actions[] = {
    { "Keine", 0 },          { "Aktion", 0x0080 },      { "Springen", 0x0040 },
    { "Zauberspruch", 0x0010 }, { "Tool", 0x0020 },     { "KameraLinks", 0x0001 },
    { "KameraRechts", 0x0002 }, { "Questlog", 0x0004 }, { "Karte", 0x0008 },
    { "Rucksack", 0x0100 },  { "Menue", MENU },
};

/* Knoepfe in TechnoMage.ini, im Menue unter "Steuerung" aenderbar (Xbox-Namen; PS: A Kreuz, B Kreis, X Quadrat,
 * Y Dreieck, LB/RB L1/R1, LT/RT L2/R2, Back Create, Start Options). */
enum { K_A, K_B, K_X, K_Y, K_LB, K_RB, K_LT, K_RT, K_BACK, K_START, K_L3, K_R3, K_GUIDE, K_TOUCHPAD, K_N = TM_PAD_BUTTONS };
static const char* const g_keys[K_N] = {
    "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "Back", "Start", "L3", "R3", "Guide", "Touchpad",
};
static const char* const g_default[K_N] = {
    "Springen", "Zauberspruch", "Aktion", "Tool", "KameraLinks", "KameraRechts", "Karte", "Questlog",
    "Rucksack", "Menue", "Keine", "Keine", "Keine", "Keine",
};

static const SDL_GameControllerButton g_btn[K_N] = {
    SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y,
    SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
    SDL_CONTROLLER_BUTTON_INVALID, SDL_CONTROLLER_BUTTON_INVALID,          /* LT/RT sind Achsen */
    SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_START,
    SDL_CONTROLLER_BUTTON_LEFTSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK,
    SDL_CONTROLLER_BUTTON_GUIDE, SDL_CONTROLLER_BUTTON_TOUCHPAD,
};

#define FF_GAIN       0x0058046Cu   /* Staerke aus den Optionen, Vorgabe 4096 */
#define HIT_MS        220
#define PAD_MAX       4

static int g_on;
static int g_hit_rumble;
static uint32_t g_map[K_N];
static uint32_t g_down;             /* gedrueckte Knoepfe (dieses Bild), tm_pad_down */
static SDL_GameController* g_pads[PAD_MAX];
static SDL_GameController* g_last;  /* zuletzt benutzt, nur der vibriert */
static Uint16 g_rumble;
static DWORD g_rumble_tick;
static DWORD g_hit_until;
static int g_stick;                 /* linker Stick ausgelenkt (dieses Bild) */
static int g_stick_angle;           /* sein Winkel, 0..0xFFF */
static int g_cam = CAM_FULL;        /* Hoechsttempo der Kameradrehung (dieses Bild) */

static uint32_t action_bits(const char* name, const char* key) {
    for (unsigned i = 0; i < sizeof g_actions / sizeof g_actions[0]; i++)
        if (!_stricmp(name, g_actions[i].name)) return g_actions[i].bits;
    fprintf(stderr, "[pad] %s=%s unbekannt, Knopf bleibt frei\n", key, name);
    return 0;
}

int tm_pad_init(const char* game_dir) {
    char ini[MAX_PATH], val[32];
    _snprintf(ini, sizeof ini - 1, "%s", tm_settings_path());
    ini[sizeof ini - 1] = 0;
    /* SDL2.dll ist verzoegert gebunden; vor dem ersten Aufruf pruefen. */
    if (!tm_plat_have_lib("SDL2.dll")) {
        fprintf(stderr, "[pad] SDL2.dll fehlt: kein Controller\n");
        return 0;
    }
    for (int k = 0; k < K_N; k++) {
        GetPrivateProfileStringA("Gamepad", g_keys[k], g_default[k], val, sizeof val, ini);
        g_map[k] = action_bits(val, g_keys[k]);
    }
    g_hit_rumble = GetPrivateProfileIntA("Gamepad", "TrefferVibration", 1, ini) != 0;
    /* Das Fenster gehoert dem Spiel, nicht SDL: ohne diesen Hint haelt SDL
     * die App fuer inaktiv und liefert keine Eingaben. Fokus prueft
     * tm_pad_bits selbst. Ereignisse werden nicht gesammelt (kein
     * SDL_PumpEvents, das wuerde die Nachrichten des Spiels abholen). */
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5_RUMBLE, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
    if (SDL_Init(SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "[pad] SDL_Init: %s\n", SDL_GetError());
        return 0;
    }
    SDL_GameControllerEventState(SDL_IGNORE);
    SDL_JoystickEventState(SDL_IGNORE);
    g_on = 1;
    fprintf(stderr, "[pad] Gamepad ueber SDL %d.%d.%d\n", SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_PATCHLEVEL);
    return 1;
}

int tm_pad_enabled(void) { return g_on; }

const char* tm_pad_button_name(int k) { return g_keys[k]; }

int tm_pad_button(uint32_t bits, int nth) {
    for (int k = 0; k < K_N; k++)
        if (g_map[k] && (bits == MENU ? g_map[k] == MENU : g_map[k] != MENU && (g_map[k] & bits)) && nth-- == 0) return k;
    return -1;
}

uint32_t tm_pad_down(void) { return g_down; }

/* Neue Belegung uebernehmen; nur geaenderte Knoepfe kommen in die INI. */
static void set_map(const uint32_t* map) {
    for (int k = 0; k < K_N; k++) {
        if (map[k] == g_map[k]) continue;
        g_map[k] = map[k];
        for (unsigned i = 0; i < sizeof g_actions / sizeof g_actions[0]; i++)
            if (g_actions[i].bits == map[k]) {
                WritePrivateProfileStringA("Gamepad", g_keys[k], g_actions[i].name, tm_settings_path());
                fprintf(stderr, "[pad] %s=%s\n", g_keys[k], g_actions[i].name);
            }
    }
}

int tm_pad_bind(uint32_t bits, int nth, int k) {
    uint32_t map[K_N];
    int old = tm_pad_button(bits, nth), select = 0, menu = 0;
    memcpy(map, g_map, sizeof map);
    if (old >= 0) map[old] = map[k];
    map[k] = bits;
    for (int i = 0; i < K_N; i++) {
        if (map[i] == MENU) menu = 1;
        else if (map[i] & BITS_SELECT) select = 1;
    }
    if (!menu || !select) return 0;
    set_map(map);
    return 1;
}

void tm_pad_defaults(void) {
    uint32_t map[K_N];
    for (int k = 0; k < K_N; k++) map[k] = action_bits(g_default[k], g_keys[k]);
    set_map(map);
}

/* Welche Knoepfe dieser Controller zeigt. Alles ausser PlayStation bekommt die
 * Xbox-Namen, die auch in der INI stehen. */
static int pad_style(SDL_GameController* c) {
    switch (SDL_GameControllerGetType(c)) {
    case SDL_CONTROLLER_TYPE_PS3: case SDL_CONTROLLER_TYPE_PS4: case SDL_CONTROLLER_TYPE_PS5: return TM_KEYS_PS;
    default: return TM_KEYS_XBOX;
    }
}

/* Testhilfe TM_PAD="s:X.<Knopf>:dauer,s:P.<Knopf>:dauer,...": zwei gedachte
 * Controller (Xbox und DualSense) ueber SDL, die zeitgesteuert druecken; wie
 * TM_TASTEN (dinput.c), Zeit wie TM_SHOT (shot.h). Statt eines Knopfs auch
 * RX=<-1..1> (rechter Stick zur Seite) und SDL-Namen (dpup, dpdown, ...). */
static int g_test;
static void test_pads(void) {
    static const char* list;
    static SDL_JoystickID id[2];
    static int down = -1, axis = -1;
    static SDL_Joystick* joy;
    static unsigned until;
    if (!list) {
        list = getenv("TM_PAD");
        if (!list) list = "";
        for (int i = 0; i < 2 && *list; i++) {
            SDL_VirtualJoystickDesc d;
            memset(&d, 0, sizeof d);
            d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
            d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
            d.naxes = SDL_CONTROLLER_AXIS_MAX;
            d.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
            d.vendor_id = i ? 0x054C : 0x045E;
            d.product_id = i ? 0x0CE6 : 0x02EA;     /* DualSense, Xbox One S */
            d.name = i ? "Test PlayStation" : "Test Xbox";
            int dev = SDL_JoystickAttachVirtualEx(&d);
            if (dev < 0) fprintf(stderr, "[pad] Testcontroller: %s\n", SDL_GetError());
            else id[i] = SDL_JoystickGetDeviceInstanceID(dev), g_test = 1;
        }
    }
    unsigned now = tm_test_ms();
    if (until && now >= until) {
        if (down >= 0) SDL_JoystickSetVirtualButton(joy, down, 0);
        if (axis >= 0) SDL_JoystickSetVirtualAxis(joy, axis, axis == SDL_CONTROLLER_AXIS_RIGHTX ? 0 : SDL_JOYSTICK_AXIS_MIN);
        until = 0, down = -1, axis = -1;
    }
    if (until || !*list || !now || now < (unsigned)(strtod(list, NULL) * 1000.0)) return;
    char pad = 0, name[16] = "";
    double t = 0, dur = 0;
    sscanf(list, "%lf:%c.%15[^:]:%lf", &t, &pad, name, &dur);
    list = strchr(list, ',') ? strchr(list, ',') + 1 : "";
    joy = SDL_JoystickFromInstanceID(id[pad == 'P']);
    for (int k = 0; k < K_N; k++)
        if (!_stricmp(name, g_keys[k])) down = g_btn[k];
    if (down < 0) down = SDL_GameControllerGetButtonFromString(name);
    if (!_strnicmp(name, "RX=", 3)) axis = SDL_CONTROLLER_AXIS_RIGHTX;
    if (!_stricmp(name, "LT")) axis = SDL_CONTROLLER_AXIS_TRIGGERLEFT;
    if (!_stricmp(name, "RT")) axis = SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
    if (!joy || (down < 0 && axis < 0)) { down = axis = -1; return; }
    if (axis >= 0) SDL_JoystickSetVirtualAxis(joy, axis, (Sint16)((name[0] == 'R' && name[2] == '=' ? atof(name + 3) : 1.0) * 32767.0));
    else SDL_JoystickSetVirtualButton(joy, down, 1);
    until = now + (unsigned)(dur * 1000.0) + 1u;
    fprintf(stderr, "[pad] Testknopf %c.%s fuer %.2f s\n", pad, name, dur);
}

int tm_pad_vibration(void) { return G8(0x0055B828u) != 0; }     /* Force Feedback des Spiels */

void tm_pad_set_vibration(int on) {
    G32(0x0055B828u) = on ? 1u : 0u;
    g_hit_rumble = on;
    WritePrivateProfileStringA("Gamepad", "TrefferVibration", on ? "1" : "0", tm_settings_path());
}

/* Alle angeschlossenen Controller offen halten, auch nach Ein- oder
 * Umstecken. Gibt die Zahl der offenen zurueck. */
static int pads(void) {
    int n = 0;
    for (int j = 0; j < PAD_MAX; j++) {
        SDL_GameController* p = g_pads[j];
        if (!p) continue;
        if (SDL_GameControllerGetAttached(p)) {
            n++;
            continue;
        }
        if (p == g_last) g_last = NULL;
        SDL_GameControllerClose(p);
        g_pads[j] = NULL;
        fprintf(stderr, "[pad] Controller %d getrennt\n", j + 1);
    }
    for (int i = 0; i < SDL_NumJoysticks() && n < PAD_MAX; i++) {
        if (!SDL_IsGameController(i)) continue;
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
        int known = 0;
        for (int j = 0; j < PAD_MAX; j++)
            if (g_pads[j] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_pads[j])) == id) known = 1;
        if (known) continue;
        for (int j = 0; j < PAD_MAX; j++) {
            if (g_pads[j]) continue;
            if ((g_pads[j] = SDL_GameControllerOpen(i)) != NULL) {
                fprintf(stderr, "[pad] Controller %d: %s\n", j + 1, SDL_GameControllerName(g_pads[j]));
                n++;
            }
            break;
        }
    }
    return n;
}

/* Controller fuer Vibration: der zuletzt benutzte, sonst der erste offene. */
static SDL_GameController* rumble_pad(void) {
    if (g_last) return g_last;
    for (int j = 0; j < PAD_MAX; j++)
        if (g_pads[j]) return g_pads[j];
    return NULL;
}

static void set_last(SDL_GameController* c) {
    SDL_GameController* old = rumble_pad();
    if (c != old) {
        if (old) SDL_GameControllerRumble(old, 0, 0, 0);
        g_rumble = 0;               /* laufende Kraft am neuen neu senden */
    }
    g_last = c;
}

/* Bits von Esc in der aktiven Tastaturtabelle (Eintraege: Code, -, Bits u16). */
static uint32_t menu_bits(void) {
    const uint8_t* t = GP(const uint8_t*, G32(KBD_TABLE) ? G32(KBD_TABLE) : KBD_DEFAULT);
    uint32_t bits = 0;
    for (; t[0] != 0xFF; t += 4)
        if (t[0] == DIK_ESCAPE) bits |= *(const uint16_t*)(t + 2);
    return bits ? bits : 0x0800u;
}

static uint32_t pad_bits(uint32_t bits) {
    g_stick = 0;
    g_cam = CAM_FULL;
    g_down = 0;
    if (!g_on) return bits;
    test_pads();
    SDL_GameControllerUpdate();
    if (!pads()) {
        tm_keys_pad(TM_KEYS_KBD);
        return bits;
    }
    if (!tm_plat_focused() && !g_test) return bits;

    uint32_t dpad = 0, more = 0, cam = 0;
    int turn = 0;                       /* groesster Ausschlag der rechten Sticks zur Seite */
    double best = (double)STICK_DEAD * STICK_DEAD;
    int lx = 0, ly = 0, stick = 0;
    SDL_GameController* used = NULL;
    for (int j = 0; j < PAD_MAX; j++) {
        SDL_GameController* c = g_pads[j];
        if (!c) continue;
        uint32_t d = 0, m = 0;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_LEFT))  d |= BIT_LEFT;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) d |= BIT_RIGHT;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_UP))    d |= BIT_UP;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_DOWN))  d |= BIT_DOWN;
        int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX);
        int y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
        int rx = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_RIGHTX);
        double mag = (double)x * x + (double)y * y;
        int act = d != 0 || mag > (double)STICK_DEAD * STICK_DEAD;
        if (mag > best) {
            best = mag;
            lx = x;
            ly = y;
            stick = 1;
        }
        for (int k = 0; k < K_N; k++) {
            int down;
            if (k == K_LT)      down = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000;
            else if (k == K_RT) down = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000;
            else                down = SDL_GameControllerGetButton(c, g_btn[k]);
            if (down) {
                m |= g_map[k] == MENU ? menu_bits() : g_map[k];
                g_down |= 1u << k;
                act = 1;
            }
        }
        if (d) g_down |= TM_PAD_DPAD;
        more |= m;
        if (abs(rx) > STICK_DEAD) {
            cam |= rx < 0 ? BIT_CAM_L : BIT_CAM_R;
            if (abs(rx) > turn) turn = abs(rx);
            act = 1;
        }
        if (m) act = 1;
        dpad |= d;
        /* Benutzen beide zugleich, bleibt der bisherige der zuletzt benutzte. */
        if (act && (!used || c == g_last)) used = c;
    }
    if (used) {
        set_last(used);
        tm_keys_pad(pad_style(used));
    }

    if (dpad) {
        bits |= dpad;
    } else if (stick) {
        /* Freier Winkel in der Einheit des Spiels: 0x1000 = Vollkreis, oben 0,
         * rechts 0x400, unten 0x800, links 0xC00 (Tabelle 0x559884). Die
         * Richtungs-Bits zeigen das passende Achtel, damit das Spiel "laufen"
         * erkennt; den genauen Winkel holt es sich ueber tm_pad_angle. */
        double a = atan2((double)lx, (double)-ly) * (4096.0 / (2.0 * 3.14159265358979));
        g_stick_angle = ((int)floor(a + 0.5)) & 0xFFF;
        g_stick = 1;
        static const uint32_t oct[8] = {
            BIT_UP, BIT_UP | BIT_RIGHT, BIT_RIGHT, BIT_DOWN | BIT_RIGHT,
            BIT_DOWN, BIT_DOWN | BIT_LEFT, BIT_LEFT, BIT_UP | BIT_LEFT,
        };
        bits |= oct[((g_stick_angle + 0x100) >> 9) & 7];
    }
    /* Dreht nur der Stick, bestimmt sein Ausschlag das Tempo. Mit Taste oder
     * Knopf bleibt es beim Tempo des Spiels. Quadratisch, damit sich kleine
     * Ausschlaege fein dosieren lassen. */
    if (cam && !((bits | more) & (BIT_CAM_L | BIT_CAM_R)) && turn < STICK_FULL) {
        double t = (double)(turn - STICK_DEAD) / (STICK_FULL - STICK_DEAD);
        g_cam = CAM_SLOW + (int)((CAM_FULL - CAM_SLOW) * t * t + 0.5);
    }
    more |= cam;
    /* Kamera links und rechts zugleich (zwei Controller) heben sich auf. */
    if ((more & (BIT_CAM_L | BIT_CAM_R)) == (BIT_CAM_L | BIT_CAM_R)) more &= ~(BIT_CAM_L | BIT_CAM_R);
    bits |= more;
    /* Oben + unten zugleich ist im Spiel "Laufen mit Maus" (0x5000). */
    if ((bits & (BIT_UP | BIT_DOWN)) == (BIT_UP | BIT_DOWN)) bits &= ~(BIT_UP | BIT_DOWN);
    return bits;
}

uint32_t tm_pad_bits(uint32_t bits) {
    bits = pad_bits(bits);
    tm_keys_frame();
    return bits;
}

/* Laufrichtung (FUN_00410320, Lift-Patches 0x411524/0x411606): Das Spiel
 * liest den Winkel aus der Tabelle 0x559884 nach den Richtungs-Bits (nur 8
 * Richtungen; -1 = keine, -2 = Maus-Laufen). Ist der Stick ausgelenkt, gilt
 * stattdessen sein genauer Winkel. Die Kamera rechnet das Spiel danach ab. */
uint32_t tm_pad_angle(uint32_t index, uint32_t angle) {
    (void)index;
    return g_stick && (int32_t)angle >= 0 ? (uint32_t)g_stick_angle : angle;
}

/* Das Spiel zieht vom Drehtempo (links > 0) in jedem Bild Reibung ab und gibt
 * bei gedrueckter Kamerataste doppelt so viel dazu, bis CAM_FULL erreicht ist.
 * Mit dem Stick endet das Dazugeben beim Tempo zu seinem Ausschlag; dreht die
 * Kamera noch schneller, bremst die Reibung sie bis dorthin. */
uint32_t tm_pad_camera(uint32_t speed, uint32_t added) {
    if (g_cam >= CAM_FULL) return speed;
    int left = (int32_t)added >= 0;
    int32_t now = left ? (int32_t)speed : -(int32_t)speed;
    int32_t before = now - abs((int32_t)added);
    if (now > g_cam) now = before > g_cam ? before : g_cam;
    return (uint32_t)(left ? now : -now);
}

void tm_pad_force(uint32_t x, uint32_t y) {
    SDL_GameController* c = g_on ? rumble_pad() : NULL;
    if (!c) return;
    double m = sqrt((double)(int32_t)x * (int32_t)x + (double)(int32_t)y * (int32_t)y) / 127.0;
    Uint16 s = (Uint16)(m >= 1.0 ? 0xFFFF : m * 0xFFFF);
    DWORD now = GetTickCount();
    if ((int32_t)(g_hit_until - now) > 0) return;     /* Treffer-Stoss laeuft */
    /* Das Spiel ruft das jedes Bild auf: nur bei Aenderung oder zum
     * Auffrischen senden, die Dauer deckt die Luecke bis zum naechsten Bild. */
    if (s == g_rumble && (s == 0 || now - g_rumble_tick < 100)) return;
    SDL_GameControllerRumble(c, s, s / 2, s ? 250 : 0);
    g_rumble = s;
    g_rumble_tick = now;
}

/* Erweiterung gegenueber dem Original (Wunsch des Nutzers): kurzer Stoss,
 * wenn die Spielfigur getroffen wird (FUN_00413870 setzt die Schutzzeit,
 * Lift-Patch 0x413958). Mit der Force-Feedback-Staerke des Spiels verrechnet. */
void tm_pad_hit(void) {
    SDL_GameController* c = g_on && g_hit_rumble ? rumble_pad() : NULL;
    if (!c) return;
    int32_t gain = (int32_t)G32(FF_GAIN);
    if (gain <= 0) return;
    double m = gain >= 4096 ? 1.0 : gain / 4096.0;
    SDL_GameControllerRumble(c, (Uint16)(0xC000 * m), (Uint16)(0xA000 * m), HIT_MS);
    g_hit_until = GetTickCount() + HIT_MS;
    g_rumble = 0xFFFF;                  /* danach neu senden lassen */
}
