/* The N64's ADPCM decoder (src/audio/vadpcm.h).
 * Adapted from Turnbuckle Dive's src/audio/vadpcm.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "audio/vadpcm.h"

#define HALF_SAMPLES 8
#define COEFFICIENT_SHIFT 11 /* the coefficients have 11 fractional bits */

static int16_t clamp16(int32_t value) {
    if (value < -32768) {
        return -32768;
    }
    if (value > 32767) {
        return 32767;
    }
    return (int16_t)value;
}

/* The 16 four-bit values of a frame, sign-extended and scaled. */
static void frame_values(const uint8_t frame[VADPCM_FRAME_BYTES], int32_t values[VADPCM_FRAME_SAMPLES]) {
    int32_t scale = 1 << (frame[0] >> 4);
    int i;

    for (i = 0; i < VADPCM_FRAME_SAMPLES; i++) {
        uint8_t byte = frame[1 + i / 2];
        int32_t nibble = (i % 2 == 0) ? (byte >> 4) : (byte & 0xF);
        int32_t value = nibble >= 8 ? nibble - 16 : nibble;

        values[i] = value * scale;
    }
}

void vadpcm_decode_frame(const uint8_t frame[VADPCM_FRAME_BYTES], const int16_t *book, int32_t order,
                         int32_t predictors, int16_t state[VADPCM_FRAME_SAMPLES], int16_t out[VADPCM_FRAME_SAMPLES]) {
    int32_t predictor = frame[0] & 0xF;
    const int16_t *coefficients;
    int32_t values[VADPCM_FRAME_SAMPLES];
    int half;
    int i;

    if (predictor >= predictors) {
        predictor = 0;
    }
    coefficients = book + predictor * order * HALF_SAMPLES;
    frame_values(frame, values);
    /* Two halves of 8 samples. Each sample is its value shifted up by 11, plus each of the `order` samples before the
     * half times its coefficient for this position, plus each earlier value of the same half times the last
     * coefficient row moved along (the predictor run forward over the half), all shifted back down by 11. */
    for (half = 0; half < 2; half++) {
        int16_t before[HALF_SAMPLES];
        const int32_t *in = values + half * HALF_SAMPLES;
        int k;

        for (k = 0; k < order; k++) {
            if (half == 0) {
                before[k] = state[VADPCM_FRAME_SAMPLES - order + k];
            } else {
                before[k] = out[HALF_SAMPLES - order + k];
            }
        }
        for (i = 0; i < HALF_SAMPLES; i++) {
            int32_t sum = in[i] * (1 << COEFFICIENT_SHIFT);
            int j;

            for (k = 0; k < order; k++) {
                sum += coefficients[k * HALF_SAMPLES + i] * before[k];
            }
            for (j = 0; j < i; j++) {
                sum += coefficients[(order - 1) * HALF_SAMPLES + (i - 1 - j)] * in[j];
            }
            out[half * HALF_SAMPLES + i] = clamp16(sum >> COEFFICIENT_SHIFT);
        }
    }
    for (i = 0; i < VADPCM_FRAME_SAMPLES; i++) {
        state[i] = out[i];
    }
}
