/*
 * Fehler des Originalspiels (NOTES "Fehler des Originalspiels").
 *
 * Alle Funktionen hier laufen am Anfang (bzw. an einer Stelle) der genannten
 * Spielfunktion, aufgerufen von den Host-Patches in run_lift.py. TM_ORIGFIX=0
 * schaltet alle ab (Testhilfe zum Vergleich mit dem Original).
 *
 * Fehlerbeschreibungen, Adressen und Verfahren nach TechnoMageRecomp
 * (github.com/GameRecomp), docs/ORIGINAL-BUGS.md und games/technomage/src/
 * patches.rs, fans.rs, race.rs; MIT-Lizenz, Copyright (c) 2026 GameRecomp.
 * Hier neu in C. Abweichung: Der aufgeladene Schlag beruecksichtigt auch die
 * Maustasten (tm_fix_blow).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "guest.h"
#include "stadt.h"
#include "tempo.h"

#define WORLD        0x00563C6Cu   /* Welt (LEVEL) und Abschnitt (STAGE) */
#define STAGE        0x00563C70u
#define GAME_STATE   0x00563C84u
#define ST_PLAYED    0x800u        /* genau dieser Wert: Held wird gespielt, kein Menue/Karte/Gespraech */
#define ST_SCENE     0x8u          /* im Rennen: der Kaefer laeuft von allein */
#define ST_LOADING   0x10000u      /* Spielstand wird geladen */
#define FRAME_TIME   0x00DE8F60u   /* Dauer des Spielbilds, 4096 = 1/30 s */

#define MOUSE        0x0055B7B8u   /* Bit 0 Maus benutzt, Bit 1 Zeiger sichtbar (nur dann zaehlen die Tasten) */
#define MOUSE_USED   1u
#define POINTER_ON   2u
#define MOUSE_HELD   0x00F0ADFCu   /* uint16: Aktionen der gehaltenen Maustasten, jetzt ... */
#define MOUSE_BEFORE 0x00F0ADF4u   /* ... und beim letzten Lesen (FUN_00428030) */
#define BUTTONS_DOWN 0x008088C0u   /* uint16: Aktionen von Tastatur und Controller, zuletzt gelesen (0x538292) */
#define PAD_BITS     0x00EE93A4u   /* gedrueckte Aktionen aller Geraete */
#define BIT_ACTION   0x80u
#define BITS_CAMERA  0x0003u
#define BITS_LEFT    0x8001u
#define BITS_RIGHT   0x2002u

static int fixes_on(void) {
    static int on = -1;
    if (on < 0) {
        const char* v = getenv("TM_ORIGFIX");
        on = !(v && v[0] == '0');
        if (!on) fprintf(stderr, "[original] Korrekturen aus (TM_ORIGFIX=0)\n");
    }
    return on;
}

/* ------------------------------------------------- Turm: Schluessel */

#define TOWER_STATE   0x00579248u  /* Zeiger; ab +0 acht Zeitgeber zu 12 Byte, zuerst die Kennung */
#define DREAMER_STATE 0x00567FD8u  /* Dreamertown, ebenso */
#define TIMERS        8
#define TIMER_FREE    0xDEADBEEFu
#define TOWER_FLAGS   0x60u
#define FIGHT_RUNS    4u
#define FIGHT_TIMER   0x101u

/* FUN_004df260 (Ereignis im Turm, Name des Gebiets): Der Kampf um die beiden
 * Schluessel in Abschnitt 6 setzt "laeuft" (+0x60, Bit 2) und einen Zeitgeber,
 * der die Schluessel nach dem Tod der Geister zeigt. Beim Betreten eines
 * Abschnitts loescht das Spiel die Zeitgeber, das Bit nicht: Wer den Kampf
 * verliess, bekam die Schluessel nie. Steht das Bit ohne Zeitgeber, wird es
 * hier geloescht, das Ereignis startet den Kampf dann neu. */
void tm_fix_tower_event(uint32_t name) {
    if (!fixes_on() || G32(STAGE) != 6 || !name) return;
    uint32_t st = G32(TOWER_STATE);
    if (!st || strcmp(GP(const char*, name), "W_BATTLEENTER")) return;
    uint32_t flags = G32(st + TOWER_FLAGS);
    if (!(flags & FIGHT_RUNS)) return;
    for (uint32_t i = 0; i < TIMERS; i++)
        if (G32(st + 12 * i) == FIGHT_TIMER) return;
    G32(st + TOWER_FLAGS) = flags & ~FIGHT_RUNS;
    fprintf(stderr, "[original] Turm: Kampf um die Schluessel ohne Zeitgeber, wird neu gestartet\n");
}

/* ----------------------------------------- Zeitgeber nach dem Laden */

/* FUN_0047a370 (Dreamertown) und FUN_004dde20 (Turm), Abschnitt betreten: Beim
 * Speichern werden kurze Zeitgeber mit 0 ueberschrieben statt mit der Marke
 * fuer "frei", und die Zahl der benutzten sinkt. Nach dem Laden haelt das
 * Spiel die 0 fuer abgelaufen und zaehlt noch einmal herunter. Unter 0 gilt
 * die Zahl als "alle belegt": kein neuer Zeitgeber, die Fackeltuer im Turm
 * blieb zu. Hier werden die 0 zu "frei" und die Zahl neu gezaehlt. */
void tm_fix_timers(int tower) {
    if (!fixes_on() || !(G32(GAME_STATE) & ST_LOADING)) return;   /* sonst loescht das Spiel sie selbst */
    uint32_t st = G32(tower ? TOWER_STATE : DREAMER_STATE);
    if (!st) return;
    uint32_t used = st + (tower ? 0x7Bu : 0x90u);
    int n = 0, zero = 0;
    for (uint32_t t = st; t < st + 12 * TIMERS; t += 12) {
        if (G32(t) == 0) {
            G32(t) = G32(t + 4) = G32(t + 8) = TIMER_FREE;
            zero++;
        } else if (G32(t) != TIMER_FREE) {
            n++;
        }
    }
    if (zero || G8(used) != n)
        fprintf(stderr, "[original] %s: Zeitgeber nach dem Laden berichtigt (%d frei gemacht, Anzahl %d statt %d)\n",
                tower ? "Turm" : "Dreamertown", zero, n, (int)(int8_t)G8(used));
    G8(used) = (uint8_t)n;
}

/* ------------------------------------------------ Eingabe je Bild */

/* Eine Maustaste holt den Zeiger zurueck. */
static void wake_pointer(void) {
    uint32_t m = G32(MOUSE);
    if (m & MOUSE_USED) G32(MOUSE) = m | POINTER_ON;
}

/* FUN_00426cc0 (Fenster-Nachrichten), msg = Nachricht: Das Spiel wertet
 * Maustasten nur aus, solange der Zeiger zu sehen ist, also erst nach einigen
 * Mausbewegungen und nach jedem Schritt mit der Tastatur wieder nicht. */
uint32_t tm_fix_message(uint32_t msg) {
    msg = tm_stadt_message(msg);
    if ((msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN) && fixes_on())
        wake_pointer();
    return msg;
}

#define BLOW_LET_GO  0x00559880u   /* 0 vom Beginn eines Schlags, bis das Loslassen gesehen wurde */
#define BLOW_HELD    0x0059A464u   /* wie lange gehalten */
#define BLOW_CHARGE  0x005913CCu   /* gesammelte Ladung */
#define DEMO         0x0059C374u   /* nicht 0: Demo laeuft, Tasten kommen nicht von den Geraeten */

/* Aufgeladener Schlag: Das Spiel sucht das Loslassen der Taste nur, solange
 * der Held gespielt wird. Losgelassen bei offener Karte oder bevor ein zu
 * frueh verlangter Schlag beginnt, laedt der Held allein weiter; danach zaehlt
 * jeder einfache Schlag als Teil eines aufgeladenen und trifft niemanden.
 * Hier endet ein Schlag, dessen Taste nicht mehr gehalten wird.
 * Die Aktion liegt auch auf der Maus (Vorgabe links), deren Tasten stehen nicht
 * in BUTTONS_DOWN. MOUSE_BEFORE zaehlt mit: Ein eben erst losgelassener Schlag
 * gehoert noch dem Spiel, das ihn in diesem Bild ausfuehrt.
 * Rueckgabe 1: Anzeige der Ladung beenden (FUN_0052a700(0)). */
static int blow_let_go(void) {
    if (G32(BLOW_LET_GO) || G32(GAME_STATE) != ST_PLAYED || G32(DEMO)) return 0;
    if ((G16(BUTTONS_DOWN) | G16(MOUSE_HELD) | G16(MOUSE_BEFORE)) & BIT_ACTION) return 0;
    uint32_t charge = G32(BLOW_CHARGE);
    G32(BLOW_LET_GO) = 1;
    G32(BLOW_HELD) = 0;
    G32(BLOW_CHARGE) = 0;
    fprintf(stderr, "[original] Schlag beendet, dessen Taste schon losgelassen war (Ladung %u)\n", charge);
    return charge != 0;
}

#define RACING       0x0059A514u   /* nicht 0 im Kaeferrennen */

/* FUN_00428030 (Eingabe lesen, einmal je Bild). Rueckgabe wie blow_let_go. */
int tm_fix_input(void) {
    tm_stadt_input();
    if (!fixes_on()) return 0;
    /* eine gehaltene Maustaste zaehlt weiter, waehrend eine Taste den Helden
     * bewegt, und ihr Loslassen wird gesehen */
    if (G16(MOUSE_HELD) | G16(MOUSE_BEFORE)) wake_pointer();
    /* Kaeferrennen: Die Kameratasten lenken wie links/rechts, aber nicht bei
     * sichtbarem Zeiger (dann folgt der Kaefer der Maus). Sie blenden ihn jetzt
     * aus wie die Richtungstasten. */
    if (G32(RACING) && (G32(PAD_BITS) & BITS_CAMERA)) G32(MOUSE) &= ~POINTER_ON;
    return blow_let_go();
}

/* --------------------------------------------- Mine: Ventilatoren */

/* Die zwoelf Ventilatoren der Mine (Welt 5, Canyon): Abschnitt und Kachel (x, z).
 * Das Spiel merkt sich nicht, welche gesprengt sind; nach dem Verlassen des
 * Abschnitts oder Laden hingen alle wieder. Gemerkt wird es in zwei Bytes des
 * Weltzustands (+0x3E), die kein Code des Spiels benutzt, also auch im
 * Spielstand (dasselbe Format wie TechnoMageRecomp). */
static const struct { uint8_t stage; int16_t x, z; } k_fans[12] = {
    { 9, 20, 30 }, { 9, 32, 25 }, { 10, 24, 57 }, { 10, 29, 64 }, { 10, 35, 66 }, { 10, 39, 59 },
    { 10, 42, 75 }, { 10, 23, 100 }, { 10, 34, 113 }, { 10, 26, 93 }, { 10, 22, 112 }, { 10, 13, 102 },
};
#define CANYON_STATE 0x00564DF8u   /* Zeiger */
#define FANS_DOWN    0x3Eu
/* Ventilator: +0x8C 0 haengt, 1 fliegt, 2 liegt; +0x70 Flugdauer bis 0x400;
 * +0x74/+0x7C Platz x/z, +0x80/+0x84 Flugrichtung, +0x20/+0x28 Ort x/z */
#define FAN_DOING    0x8Cu
#define FLIGHT       0x400u

static int fan_index(uint32_t fan) {
    if (G32(WORLD) != 5 || !G32(CANYON_STATE)) return -1;
    uint32_t stage = G32(STAGE);
    int32_t x = (int32_t)G32(fan + 0x74) >> 11, z = (int32_t)G32(fan + 0x7C) >> 11;
    for (int i = 0; i < 12; i++)
        if (k_fans[i].stage == stage && k_fans[i].x == x && k_fans[i].z == z) return i;
    return -1;
}

/* 0x475005: Bombe in der Naehe, der Ventilator fliegt weg. */
void tm_fix_fan_blown(uint32_t fan) {
    int i = fixes_on() ? fan_index(fan) : -1;
    if (i < 0) return;
    G16(G32(CANYON_STATE) + FANS_DOWN) |= (uint16_t)(1u << i);
    fprintf(stderr, "[original] Mine: Ventilator %d gesprengt, gemerkt\n", i + 1);
}

/* FUN_00474fc0 (Ventilator, jedes Bild): einen frueher gesprengten ans Ende
 * seines Flugs setzen, das Spiel laesst ihn dort zu Boden fallen. Rueckgabe:
 * Bild der drehenden Fluegel, das FUN_0051b2c0 beenden soll (0 = keins). */
uint32_t tm_fix_fan(uint32_t fan) {
    if (!fixes_on() || G8(fan + FAN_DOING) != 0) return 0;
    int i = fan_index(fan);
    if (i < 0 || !(G16(G32(CANYON_STATE) + FANS_DOWN) >> i & 1)) return 0;
    G32(fan + 0x20) = G32(fan + 0x74) + (G32(fan + 0x80) * FLIGHT >> 10);   /* wie 0x47505F */
    G32(fan + 0x28) = G32(fan + 0x7C) + (G32(fan + 0x84) * FLIGHT >> 10);
    G32(fan + 0x70) = FLIGHT;
    G8(fan + FAN_DOING) = 1;
    G16(fan + 0x42) = 0x400;                   /* liegt flach */
    G16(fan + 0x44) = 0xC00;
    G16(fan + 0xFC) = 0;                       /* faellt */
    G32(fan + 0xDC) |= 1;
    fprintf(stderr, "[original] Mine: Ventilator %d bleibt gesprengt\n", i + 1);
    return G32(fan + 0x88);
}

/* --------------------------------------------------- Kaeferrennen */

#define STEERING     0x0059A4D4u   /* Lenkung, links > 0, hoechstens 112 */
#define DIRECTION    0x00598AB0u   /* Richtung der Kamera und des Kaefers, 4096 = ganze Drehung */
#define TO_POINTER   0x014DB400u   /* uint16: Richtung vom Helden zum Zeiger */
#define SINE         0x00586A30u   /* 4096 Eintraege zu 4 Byte, int16 */
#define PUT_ON       14            /* Lenkung je 1/30 s dazu ... */
#define TAKEN_OFF    10            /* ... und weg */
#define HARDEST      112
#define STEP         2048          /* 1/60 s */

/* FUN_00410320 (Held je Bild): Das Spiel zieht je Bild 10 Teile der Bilddauer
 * von der Lenkung ab und gibt 14 dazu, beides auf ganze Zahlen abgeschnitten.
 * Bei 140 bis 149 und ab 210 Bildern/s sind beide gleich, der Kaefer lenkt
 * nicht. Hier wird die Lenkung in Schritten von 1/60 s mit Nachkommastellen
 * gerechnet; die Werte des Spiels werden so gesetzt, dass seine Rechnung auf
 * dasselbe kommt (seit tempo.c verteilt auch das Spiel den Rest, daher
 * tm_tempo_taken). Der Rest der Funktion bleibt unveraendert. */
static struct { float steering, turned; int32_t time; } g_race;

static int32_t race_frame(int32_t dt, int32_t by) {
    for (g_race.time += dt; g_race.time >= STEP; g_race.time -= STEP) {
        const float part = STEP / 4096.0f;
        float s = g_race.steering, off = fminf(TAKEN_OFF * part, fabsf(s));
        s += (s < 0 ? off : -off) + by * part;
        g_race.steering = s < -HARDEST ? -HARDEST : s > HARDEST ? HARDEST : s;
    }
    g_race.turned += g_race.steering * 2.0f / 3.0f * (float)dt / 4096.0f;
    int32_t whole = (int32_t)g_race.turned;
    g_race.turned -= (float)whole;
    return whole;
}

/* Lenkung durch den Zeiger, rechts > 0 (wie 0x41073B) */
static int32_t pointer_steers(int32_t direction) {
    uint32_t a = (uint32_t)(G16(TO_POINTER) + direction) & 0xFFFu;
    int32_t s = (int16_t)G16(SINE + 4 * a) * 22 / 4096;
    return s < -PUT_ON ? -PUT_ON : s > PUT_ON ? PUT_ON : s;
}

void tm_fix_race(void) {
    if (!G32(RACING) || !fixes_on()) return;
    int32_t dt = (int32_t)G32(FRAME_TIME), dir = (int32_t)G32(DIRECTION), now = (int32_t)G32(STEERING);
    int scene = (G32(GAME_STATE) & ST_SCENE) != 0, mouse = (G32(MOUSE) & POINTER_ON) != 0;
    uint32_t pad = G32(PAD_BITS);
    int32_t keys = ((pad & BITS_LEFT) != 0) - ((pad & BITS_RIGHT) != 0);
    if (lroundf(g_race.steering) != now) {     /* Rennen begonnen oder geladen */
        g_race.steering = (float)now;
        g_race.turned = 0;
        g_race.time = 0;
    }
    int32_t turns = race_frame(dt, scene ? 0 : mouse ? -pointer_steers(dir) : keys * PUT_ON);
    int32_t s = (int32_t)lroundf(g_race.steering);
    dir += turns - tm_tempo_taken(s * 2 / 3 * dt);   /* den zweiten Teil dreht das Spiel selbst (0x411E46) */
    G32(DIRECTION) = (uint32_t)dir;
    /* was das Spiel in diesem Bild dazugibt, abgeschnitten wie dort ... */
    int32_t on = scene ? 0 : mouse ? -tm_tempo_taken(dt * pointer_steers(dir)) : keys * tm_tempo_taken(dt * PUT_ON);
    /* ... und abzieht: Startwert, aus dem das Spiel s macht */
    int32_t left = s - on, off = tm_tempo_taken(dt * TAKEN_OFF);
    G32(STEERING) = (uint32_t)(left + (left > 0 ? off : left < 0 ? -off : 0));
}
