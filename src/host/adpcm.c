#include <stdlib.h>
#include <stdint.h>
#include "adpcm.h"

/*
 * Microsoft IMA ADPCM (WAVE_FORMAT_IMA_ADPCM 0x11): je Block und Kanal ein
 * Kopf (int16 Startwert, uint8 Index, 1 Byte frei), dann je Kanal abwechselnd
 * 4 Byte = 8 Samples, unteres Nibble zuerst. Tabellen nach dem IMA-Standard;
 * geprueft gegen den ACM-Decoder von Windows (scripts/adpcm_check, NOTES). */
static const int16_t ima_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
    253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
    11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767,
};
static const int8_t ima_index[16] = { -1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8 };

static int16_t ima_nibble(int* pred, int* idx, int n) {
    int step = ima_step[*idx], diff = step >> 3;
    if (n & 1) diff += step >> 2;
    if (n & 2) diff += step >> 1;
    if (n & 4) diff += step;
    if (n & 8) diff = -diff;
    *pred += diff;
    if (*pred > 32767) *pred = 32767;
    if (*pred < -32768) *pred = -32768;
    *idx += ima_index[n];
    if (*idx < 0) *idx = 0;
    if (*idx > 88) *idx = 88;
    return (int16_t)*pred;
}

int16_t* tm_ima_decode(const uint8_t* d, uint32_t len, int ch, int align, int spb, uint32_t* frames) {
    uint32_t blocks = len / align, n = blocks * spb;
    int16_t* out = malloc((size_t)n * ch * 2 + 2);
    if (!out) return NULL;
    tm_ima_decode_blocks(d, blocks, ch, align, spb, out);
    *frames = n;
    return out;
}

void tm_ima_decode_blocks(const uint8_t* d, uint32_t blocks, int ch, int align, int spb, int16_t* out) {
    for (uint32_t b = 0; b < blocks; b++) {
        const uint8_t* p = d + (size_t)b * align;
        int16_t* o = out + (size_t)b * spb * ch;
        int pred[2], idx[2];
        for (int c = 0; c < ch; c++) {
            pred[c] = (int16_t)(p[c * 4] | p[c * 4 + 1] << 8);
            idx[c] = p[c * 4 + 2] > 88 ? 88 : p[c * 4 + 2];
            o[c] = (int16_t)pred[c];
        }
        p += 4 * ch;
        for (int s = 1; s < spb; s += 8) {
            for (int c = 0; c < ch; c++, p += 4)
                for (int k = 0; k < 8 && s + k < spb; k++) {
                    int nib = (p[k >> 1] >> ((k & 1) * 4)) & 15;
                    o[(s + k) * ch + c] = ima_nibble(&pred[c], &idx[c], nib);
                }
        }
    }
}

