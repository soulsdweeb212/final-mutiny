/* The game's sample banks (src/audio/sound_bank.h).
 *
 * The table's layout, from libmus's __MusIntRemapPtrBank (func_80029244), all big-endian:
 * - +0x00: "N64 PtrTablesV2"; +0x10: a word whose top bit libmus sets once it has turned the offsets into addresses;
 * - +0x20: the number of samples; +0x24, +0x28, +0x2C: offsets (from the table's start) of three arrays, one entry a
 *   sample: the detune bytes, the fine tunes (4 bytes each, of which libmus reads the first as a signed number of
 *   hundredths) and the offsets of the samples' records;
 * - a sample's record, the N64's ALWaveTable: +0x0 the data's offset from the samples' start (an address of the 64DD
 *   drive when its top byte is 0xFF), +0x4 its size, +0x8 its type, +0xC the offset of its loop (0: none), +0x10 the
 *   offset of its codebook (ADPCM only);
 * - a loop, ALADPCMloop: start, end and count (32 bits each), then the decoder's state, 16 samples of 16 bits;
 * - a codebook, ALADPCMBook: order and number of predictors (32 bits each), then the coefficients, 16 bits each.
 *
 * Adapted from Turnbuckle Dive's src/audio/sound_bank.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "audio/sound_bank.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/vadpcm.h"

#define TABLE_MAGIC "N64 PtrTablesV2"
#define TABLE_COUNT 0x20
#define TABLE_DETUNES 0x24
#define TABLE_FINE_TUNES 0x28
#define TABLE_RECORDS 0x2C
#define RECORD_BASE 0x0
#define RECORD_LENGTH 0x4
#define RECORD_TYPE 0x8
#define RECORD_LOOP 0xC
#define RECORD_BOOK 0x10
#define RECORD_SIZE 0x14
#define LOOP_STATE 12
#define LOOP_SIZE (LOOP_STATE + 16 * 2)
#define BOOK_COEFFICIENTS 8
#define DETUNE_ZERO 0x30          /* the detune byte of a sample that is not detuned */
#define DISK_ADDRESS 0xFF000000u  /* a sample on the 64DD drive: none in this game */
#define MAX_SAMPLES 4096
#define MAX_ORDER 8
#define MAX_PREDICTORS 16

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static int16_t be16s(const uint8_t *p) {
    return (int16_t)(uint16_t)((unsigned)p[0] << 8 | p[1]);
}

/* Whether size bytes at offset lie inside a table of `length` bytes. */
static int inside(uint32_t offset, uint32_t size, uint32_t length) {
    return offset <= length && size <= length - offset;
}

/* func_80029244: the fine tune in hundredths is divided by 100.0 in double and stored as a float; the detune byte
 * minus 0x30, as a signed byte, is then added in float. */
static float wave_tune(uint8_t detune_byte, uint8_t fine_byte) {
    double fine = (double)(int8_t)fine_byte;
    float tune = (float)(fine / 100.0);
    int8_t detune = (int8_t)(uint8_t)(detune_byte - DETUNE_ZERO);

    tune += (float)detune;
    return tune;
}

/* Checks each record and counts the codebooks' coefficients. Returns -1 for a broken record. */
static int count_book_coefficients(const uint8_t *table, uint32_t length, uint32_t count, uint32_t records,
                                   uint32_t *coefficients) {
    uint32_t i;

    *coefficients = 0;
    for (i = 0; i < count; i++) {
        uint32_t record = be32(table + records + 4 * i);
        uint32_t book_at;
        uint32_t order;
        uint32_t predictors;

        if (!inside(record, RECORD_SIZE, length)) {
            return -1;
        }
        if (table[record + RECORD_TYPE] != SOUND_WAVE_ADPCM) {
            continue;
        }
        book_at = be32(table + record + RECORD_BOOK);
        if (!inside(book_at, BOOK_COEFFICIENTS, length)) {
            return -1;
        }
        order = be32(table + book_at);
        predictors = be32(table + book_at + 4);
        if (order == 0 || order > MAX_ORDER || predictors == 0 || predictors > MAX_PREDICTORS ||
            !inside(book_at + BOOK_COEFFICIENTS, order * predictors * 16, length)) {
            return -1;
        }
        *coefficients += order * predictors * 8;
    }
    return 0;
}

int sound_bank_load(SoundBank *bank, const uint8_t *rom, size_t rom_size, uint32_t start, uint32_t waves) {
    const uint8_t *table;
    uint32_t length;
    uint32_t count;
    uint32_t detunes;
    uint32_t fine_tunes;
    uint32_t records;
    uint32_t coefficients;
    uint32_t i;
    int16_t *book;

    memset(bank, 0, sizeof(*bank));
    if (waves <= start || waves > rom_size || memcmp(rom + start, TABLE_MAGIC, sizeof(TABLE_MAGIC)) != 0) {
        fprintf(stderr, "sound: no sample bank at ROM 0x%X\n", (unsigned)start);
        return -1;
    }
    table = rom + start;
    length = waves - start;
    count = be32(table + TABLE_COUNT);
    detunes = be32(table + TABLE_DETUNES);
    fine_tunes = be32(table + TABLE_FINE_TUNES);
    records = be32(table + TABLE_RECORDS);
    if (count == 0 || count > MAX_SAMPLES || !inside(detunes, count, length) ||
        !inside(fine_tunes, count * 4, length) || !inside(records, count * 4, length)) {
        fprintf(stderr, "sound: the bank at ROM 0x%X has a broken header\n", (unsigned)start);
        return -1;
    }
    if (count_book_coefficients(table, length, count, records, &coefficients) != 0) {
        goto broken;
    }
    bank->waves = calloc(count, sizeof(SoundWave));
    bank->books = calloc(coefficients != 0 ? coefficients : 1, sizeof(int16_t));
    if (bank->waves == NULL || bank->books == NULL) {
        sound_bank_free(bank);
        return -1;
    }
    bank->count = count;
    bank->waves_rom = waves;
    book = bank->books;
    for (i = 0; i < count; i++) {
        uint32_t record = be32(table + records + 4 * i);
        SoundWave *wave = &bank->waves[i];
        uint32_t base = be32(table + record + RECORD_BASE);
        uint32_t loop = be32(table + record + RECORD_LOOP);

        if ((base & DISK_ADDRESS) == DISK_ADDRESS) {
            wave->rom = 0;
        } else {
            wave->rom = waves + base;
        }
        wave->length = be32(table + record + RECORD_LENGTH);
        wave->type = table[record + RECORD_TYPE];
        wave->tune = wave_tune(table[detunes + i], table[fine_tunes + 4 * i]);
        if (wave->rom == 0 || wave->rom > rom_size || wave->length > rom_size - wave->rom) {
            fprintf(stderr, "sound: sample %u of the bank at ROM 0x%X lies outside the ROM\n", (unsigned)i,
                    (unsigned)start);
            sound_bank_free(bank);
            return -1;
        }
        if (loop != 0) {
            int k;

            if (!inside(loop, LOOP_SIZE, length)) {
                goto broken;
            }
            wave->has_loop = 1;
            wave->loop_start = be32(table + loop);
            wave->loop_end = be32(table + loop + 4);
            wave->loop_count = be32(table + loop + 8);
            for (k = 0; k < 16; k++) {
                wave->loop_state[k] = be16s(table + loop + LOOP_STATE + 2 * k);
            }
        }
        if (wave->type == SOUND_WAVE_ADPCM) {
            uint32_t book_at = be32(table + record + RECORD_BOOK);
            uint32_t book_size;
            uint32_t k;

            wave->order = (int32_t)be32(table + book_at);
            wave->predictors = (int32_t)be32(table + book_at + 4);
            book_size = (uint32_t)(wave->order * wave->predictors * 8);
            for (k = 0; k < book_size; k++) {
                book[k] = be16s(table + book_at + BOOK_COEFFICIENTS + 2 * k);
            }
            wave->book = book;
            book += book_size;
        }
    }
    return 0;

broken:
    fprintf(stderr, "sound: the bank at ROM 0x%X has a broken sample record\n", (unsigned)start);
    sound_bank_free(bank);
    return -1;
}

void sound_bank_free(SoundBank *bank) {
    free(bank->waves);
    free(bank->books);
    memset(bank, 0, sizeof(*bank));
}

uint32_t sound_wave_samples(const SoundWave *wave) {
    if (wave->type == SOUND_WAVE_ADPCM) {
        return wave->length / VADPCM_FRAME_BYTES * VADPCM_FRAME_SAMPLES;
    }
    return wave->length / 2;
}

uint32_t sound_wave_decode(const SoundWave *wave, const uint8_t *rom, size_t rom_size, int16_t *out) {
    uint32_t count = sound_wave_samples(wave);
    const uint8_t *data;
    uint32_t i;

    if (wave->rom > rom_size || wave->length > rom_size - wave->rom) {
        return 0;
    }
    data = rom + wave->rom;
    if (wave->type == SOUND_WAVE_ADPCM) {
        int16_t state[VADPCM_FRAME_SAMPLES] = { 0 };
        uint32_t frames = count / VADPCM_FRAME_SAMPLES;

        for (i = 0; i < frames; i++) {
            const uint8_t *frame = data + VADPCM_FRAME_BYTES * i;
            int16_t *samples = out + VADPCM_FRAME_SAMPLES * i;

            vadpcm_decode_frame(frame, wave->book, wave->order, wave->predictors, state, samples);
        }
    } else {
        for (i = 0; i < count; i++) {
            out[i] = be16s(data + 2 * i);
        }
    }
    return count;
}
