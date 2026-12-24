#ifndef TM_ADPCM_H
#define TM_ADPCM_H
#include <stdint.h>

/* Microsoft IMA ADPCM (WAV-Format 0x11) -> 16-Bit-PCM, Kanaele verschraenkt.
 * d/len: Daten des "data"-Blocks, ch: Kanaele, align: Blockgroesse,
 * spb: Samples je Block (aus dem fmt-Block). *frames = Anzahl Frames.
 * Rueckgabe mit malloc, NULL bei Fehler. */
int16_t* tm_ima_decode(const uint8_t* d, uint32_t len, int ch, int align, int spb, uint32_t* frames);

/* Ganze Bloecke nach out (blocks * spb * ch Samples). Bloecke sind
 * unabhaengig voneinander, also auch stueckweise dekodierbar. */
void tm_ima_decode_blocks(const uint8_t* d, uint32_t blocks, int ch, int align, int spb, int16_t* out);

#endif
