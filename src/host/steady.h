#ifndef TM_STEADY_H
#define TM_STEADY_H
#include <stdint.h>

/* Ruhige Eckpunkte (steady.c, NOTES "Ruhige Eckpunkte"): Die Welt wird an den
 * ungerundeten Stellen der Projektion gezeichnet statt auf ganzen Bildpunkten. */
extern int tm_steady_on;                /* [Anzeige] RuhigeEcken */
extern int tm_steady_arg;               /* --ruhige-ecken 0|1, -1 = aus TechnoMage.ini */

/* on: aus grafik.c; die Option --ruhige-ecken geht vor. */
void tm_steady_init(int on);

/* Lift-Patches in FUN_0053bb70 (n = 1) und FUN_0053bcf0 (n = 3): Punkte vor
 * der Projektion lesen, danach mit dem Ergebnis des Spiels merken. */
void tm_steady_before(int n);
void tm_steady_after(void);

/* Lift-Patches in den Thunks der Figuren (0x401910), ihres Schattens (0x4024C8)
 * und des Umhangs (0x4025EF): was dazwischen entsteht, folgt dem Punkt der Figur. */
enum { TM_STEADY_FIGURE, TM_STEADY_SHADOW, TM_STEADY_CAPE };
void tm_steady_char_begin(int kind, uint32_t object);
void tm_steady_char_end(void);

/* Genaue Kamera (stadt.c, je Bild vor dem Zeichnen; NULL = aus). m: die vier
 * Kameramatrizen des Spiels (0x14F6D00, je 90 Grad weiter) in Kommazahlen,
 * 1.0 = 4096; rest: Nachkommateil des Kameraorts 0x14F6C80..88. */
void tm_steady_camera(const float m[4][9], const float rest[3]);
/* Im Spiel mit neuem Boden: dieselbe Kamera wie der Boden (die Werte des
 * Spiels), aber Netze ohne die auf ganze Einheiten gerundete Verschiebung.
 * Sonst wackeln Modelle auf dem ruhigen Boden um 1 bis 3 Bildpunkte. */
void tm_steady_play(int on);
/* Kamera des Bildes: Lage = m * (Punkt - Kameraort 0x14F6C80) + t. Genau, wenn
 * tm_steady_camera sie kennt (Rueckgabe 1), sonst aus den Werten des Spiels. */
int  tm_steady_view(float m[9], float t[3]);
/* Lift-Patches: FUN_0053b380 (Matrix a mal b) und die Verschiebung
 * einer Bodenkachel in FUN_004482e0 (0x448990). */
void tm_steady_product(uint32_t a, uint32_t b);
void tm_steady_tile(uint32_t x, uint32_t y, uint32_t z);

/* Lift-Patch um das Zeichnen der Tiefenliste (0x4281E7). */
void tm_steady_frame(int begin);

/* persp.c: Eintrag e hat die Eckpunkte v0..v1 (Guest-Adressen, je 28 Byte)
 * geschrieben. Nach der Zuordnung der Tiefen aufrufen (sucht ganze Bildpunkte).
 * world: sicher Welt, auch vor der Grenze zur 2D-Ebene. */
void tm_steady_entry(uint32_t e, uint32_t v0, uint32_t v1, int world);

#endif
