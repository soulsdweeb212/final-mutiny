/* Writing the game's archive from the ROM (src/archive.h says what it holds). It reads the resource table the way the
 * game's func_80003AB0 does, unpacks each packed resource with the game's own LZSS (func_80003D64, compiled from the
 * decompilation), and writes the files with libzip, the library LibUltraShip reads .o2r files with.
 * Adapted from Turnbuckle Dive's src/archive_write.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "archive.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zip.h>

#include "game.h"
#include "sha1.h"

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void fail(char *why, size_t why_size, const char *what, const char *detail) {
    snprintf(why, why_size, "%s%s%s", what, detail != NULL ? ": " : "", detail != NULL ? detail : "");
}

/* Adds a file whose bytes libzip takes over (and frees once written, or here when it cannot take them). */
static int add_file(zip_t *zip, const char *name, void *data, size_t size, char *why, size_t why_size) {
    zip_source_t *source = zip_source_buffer(zip, data, size, 1);

    if (source == NULL) {
        free(data);
        fail(why, why_size, "could not add a file to the archive", zip_strerror(zip));
        return -1;
    }
    if (zip_file_add(zip, name, source, ZIP_FL_ENC_UTF_8 | ZIP_FL_OVERWRITE) < 0) {
        zip_source_free(source);
        fail(why, why_size, "could not add a file to the archive", zip_strerror(zip));
        return -1;
    }
    return 0;
}

static int add_copy(zip_t *zip, const char *name, const void *data, size_t size, char *why, size_t why_size) {
    void *copy = malloc(size > 0 ? size : 1);

    if (copy == NULL) {
        fail(why, why_size, "out of memory", NULL);
        return -1;
    }
    memcpy(copy, data, size);
    return add_file(zip, name, copy, size, why, why_size);
}

/* A resource's stored bytes in the ROM, and whether they are packed (func_80003BD0's descriptor). */
typedef struct {
    uint32_t start;
    uint32_t end;
    int packed;
} StoredResource;

static StoredResource stored_resource(const Rom *rom, uint32_t id) {
    const uint8_t *entry = rom->data + FM_ROM_RES_TABLE + (id - 1) * 4;
    const uint32_t word = be32(entry);
    const uint32_t next_word = be32(entry + 4);
    StoredResource stored;

    stored.start = FM_ROM_RES_DATA + (word & ~1u);
    stored.end = FM_ROM_RES_DATA + (next_word & ~1u);
    stored.packed = (word & 1u) != 0;
    return stored;
}

static int same_stored_bytes(const Rom *rom, StoredResource a, StoredResource b) {
    const uint32_t a_size = a.end - a.start;
    const uint32_t b_size = b.end - b.start;

    if (a.packed != b.packed || a_size != b_size) {
        return 0;
    }
    return memcmp(rom->data + a.start, rom->data + b.start, a_size) == 0;
}

/* The id whose file holds each resource's bytes: the first resource stored with the same bytes, found through a hash
 * table of the stored bytes' SHA-1 (its first 8 bytes), with the bytes compared on a match. */
static int find_owners(const Rom *rom, uint16_t owner[GAME_RES_COUNT + 1]) {
    enum { SLOTS = 32768 };
    uint16_t *slot_owner = calloc(SLOTS, sizeof(*slot_owner)); /* resource ids; 0 is a free slot */
    uint32_t id;

    if (slot_owner == NULL) {
        return -1;
    }
    for (id = 1; id <= GAME_RES_COUNT; id++) {
        const StoredResource stored = stored_resource(rom, id);
        Sha1 hash;
        uint8_t digest[20];
        uint64_t key = 0;
        uint32_t slot;
        int i;

        sha1_init(&hash);
        sha1_update(&hash, rom->data + stored.start, stored.end - stored.start);
        sha1_final(&hash, digest);
        for (i = 0; i < 8; i++) {
            key = key << 8 | digest[i];
        }
        for (slot = (uint32_t)(key % SLOTS);; slot = (slot + 1) % SLOTS) {
            if (slot_owner[slot] == 0) {
                slot_owner[slot] = (uint16_t)id;
                owner[id] = (uint16_t)id;
                break;
            }
            if (same_stored_bytes(rom, stored_resource(rom, slot_owner[slot]), stored)) {
                owner[id] = slot_owner[slot];
                break;
            }
        }
    }
    free(slot_owner);
    return 0;
}

/* The resource's bytes as the game's loader leaves them: a packed one unpacked by the game's func_80003D64 (from a
 * copy in a block of its own, as the loader unpacks from a heap block, so the int * it takes is aligned), any other
 * copied. NULL when there is no memory. */
static uint8_t *unpacked_bytes(const Rom *rom, StoredResource stored, uint32_t *size) {
    const uint32_t stored_size = stored.end - stored.start;
    uint8_t *bytes;
    int *packed;

    *size = stored.packed ? be32(rom->data + stored.start) : stored_size;
    bytes = malloc(*size > 0 ? *size : 1);
    if (bytes == NULL) {
        return NULL;
    }
    if (!stored.packed) {
        memcpy(bytes, rom->data + stored.start, stored_size);
        return bytes;
    }
    packed = malloc(stored_size);
    if (packed == NULL) {
        free(bytes);
        return NULL;
    }
    memcpy(packed, rom->data + stored.start, stored_size);
    func_80003D64(packed, bytes);
    free(packed);
    return bytes;
}

/* Adds every file of the archive to zip (src/archive.h). */
static int add_contents(zip_t *zip, const Rom *rom, const uint16_t owner[GAME_RES_COUNT + 1], char *why,
                        size_t why_size) {
    const size_t index_size = (size_t)GAME_RES_COUNT * FM_ARCHIVE_INDEX_ENTRY;
    char stamp[128];
    char name[64];
    uint8_t *index;
    uint32_t id;

    snprintf(stamp, sizeof(stamp), "format %d\nrom %s\n", FM_ARCHIVE_FORMAT, rom->sha1);
    if (add_copy(zip, FM_ARCHIVE_STAMP, stamp, strlen(stamp), why, why_size) != 0) {
        return -1;
    }
    if (add_copy(zip, FM_ARCHIVE_ROM_LOW, rom->data, FM_ROM_RES_DATA, why, why_size) != 0) {
        return -1;
    }
    if (add_copy(zip, FM_ARCHIVE_ROM_HIGH, rom->data + FM_ROM_RES_TABLE, rom->size - FM_ROM_RES_TABLE, why,
                 why_size) != 0) {
        return -1;
    }
    index = malloc(index_size);
    if (index == NULL) {
        fail(why, why_size, "out of memory", NULL);
        return -1;
    }
    for (id = 1; id <= GAME_RES_COUNT; id++) {
        const StoredResource stored = stored_resource(rom, id);
        uint8_t *entry = index + (id - 1) * FM_ARCHIVE_INDEX_ENTRY;
        uint8_t *bytes;
        uint32_t size;

        entry[0] = (uint8_t)(owner[id] >> 8);
        entry[1] = (uint8_t)owner[id];
        memcpy(entry + 2, rom->data + stored.start, 4);
        if (owner[id] != id) {
            continue;
        }
        bytes = unpacked_bytes(rom, stored, &size);
        if (bytes == NULL) {
            free(index);
            fail(why, why_size, "out of memory", NULL);
            return -1;
        }
        snprintf(name, sizeof(name), FM_ARCHIVE_RES_FILE, id);
        if (add_file(zip, name, bytes, size, why, why_size) != 0) {
            free(index);
            return -1;
        }
    }
    return add_file(zip, FM_ARCHIVE_INDEX, index, index_size, why, why_size);
}

int archive_write(const Rom *rom, const char *path, char *why, size_t why_size) {
    static uint16_t owner[GAME_RES_COUNT + 1];
    char part[4096];
    int error = 0;
    zip_t *zip;

    if (rom == NULL || rom->data == NULL || rom->sparse || strcmp(rom->sha1, FM_ROM_SHA1) != 0 ||
        rom->size < FM_ROM_RES_TABLE + FM_ROM_RES_TABLE_SIZE) {
        fail(why, why_size, "the archive is written only from the supported ROM", NULL);
        return -1;
    }
    if (snprintf(part, sizeof(part), "%s.part", path) >= (int)sizeof(part)) {
        fail(why, why_size, "the archive's path is too long", NULL);
        return -1;
    }
    if (find_owners(rom, owner) != 0) {
        fail(why, why_size, "out of memory", NULL);
        return -1;
    }
    zip = zip_open(part, ZIP_CREATE | ZIP_TRUNCATE, &error);
    if (zip == NULL) {
        zip_error_t zip_error;

        zip_error_init_with_code(&zip_error, error);
        fail(why, why_size, "could not create the archive", zip_error_strerror(&zip_error));
        zip_error_fini(&zip_error);
        return -1;
    }
    if (add_contents(zip, rom, owner, why, why_size) != 0) {
        zip_discard(zip);
        remove(part);
        return -1;
    }
    if (zip_close(zip) != 0) {
        fail(why, why_size, "could not write the archive", zip_strerror(zip));
        zip_discard(zip);
        remove(part);
        return -1;
    }
#ifdef _WIN32
    /* Windows' rename does not replace an existing file; elsewhere rename replaces it in one step. */
    remove(path);
#endif
    if (rename(part, path) != 0) {
        fail(why, why_size, "could not rename the finished archive into place", path);
        remove(part);
        return -1;
    }
    return 0;
}
