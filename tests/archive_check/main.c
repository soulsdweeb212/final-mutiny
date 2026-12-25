/* archive_check: checks the game's archive (src/archive.h) against the player's ROM.
 *
 * 1. It writes the archive from the ROM (archive_write) into the current folder, says how long that took and how big
 *    the archive is, and opens it again (archive_open), which checks its stamp (the format and the ROM's SHA-1) and
 *    builds the ROM image the game reads when it runs from the archive.
 * 2. It compares that image with the ROM: the same byte for byte outside the resources' data and over every resource
 *    stored unpacked, and each packed resource's first 4 bytes.
 * 3. It loads all 19458 resources with the game's own loader twice, once from the archive and once from the ROM, and
 *    compares one SHA-1 over each run: for each resource, the descriptor the loader writes (start, end, size, packed)
 *    and the bytes it leaves in its buffer, as tests/rom_loader does. The two must be the same.
 * 4. It deletes the archive, which holds the game's data: once the test ends, nothing of it is left.
 *
 * It needs the ROM, so CI never runs it; with no ROM it exits with code 77, which CTest reports as skipped.
 *
 * Usage: archive_check [CONTROL]. Each control damages the archive after it is written, or reads what the archive does
 * not hold, and the check must report it:
 * - changed-byte: one byte of a packed resource's file changed: "FAIL: the resources loaded from the archive differ".
 * - damaged: one byte half way through the archive's file flipped, as a disk might damage it: archive_open must refuse
 *   it ("is damaged").
 * - other-rom: a stamp with another ROM's SHA-1: archive_open must refuse it ("was written from another ROM").
 * - other-format: a stamp with another format: archive_open must refuse it ("was written in another format").
 * - missing-file: a stored resource's file deleted: archive_open must refuse it ("... is missing").
 * - read-inside: reads 8 bytes inside a packed resource from the archive's image, which port_rom_read must refuse by
 *   stopping the program.
 * Exit code: 0 passed, 1 failed, 2 wrong arguments, 3 the program stopped (read-inside), 77 skipped (no ROM).
 * Adapted from Turnbuckle Dive's tests/archive_check/main.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <zip.h>

#include "archive.h"
#include "game.h"
#include "resources.h"
#include "rom.h"
#include "sha1.h"

#define EXIT_SKIP 77
#define ARCHIVE_PATH "archive_check.o2r"

typedef enum {
    CONTROL_NONE,
    CONTROL_CHANGED_BYTE,
    CONTROL_DAMAGED,
    CONTROL_OTHER_ROM,
    CONTROL_OTHER_FORMAT,
    CONTROL_MISSING_FILE,
    CONTROL_READ_INSIDE,
} Control;

static void put_be32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void to_hex(const uint8_t digest[20], char out[41]) {
    static const char hex[] = "0123456789abcdef";
    int i;

    for (i = 0; i < 20; i++) {
        out[2 * i] = hex[digest[i] >> 4];
        out[2 * i + 1] = hex[digest[i] & 15];
    }
    out[40] = '\0';
}

/* Loads every resource of rom with the game's loader and returns the SHA-1 of their descriptors and bytes in hex. */
static void scan(const Rom *rom, char out[41]) {
    Sha1 sha1;
    uint8_t digest[20];
    uint32_t id;

    rom_attach(rom);
    res_init();
    sha1_init(&sha1);
    for (id = 1; id <= GAME_RES_COUNT; id++) {
        GameResDesc desc;
        uint8_t *buf = res_load(id, &desc);
        uint8_t head[16];

        put_be32(head, desc.start);
        put_be32(head + 4, desc.end);
        put_be32(head + 8, (uint32_t)desc.size);
        put_be32(head + 12, (uint32_t)desc.packed);
        sha1_update(&sha1, head, sizeof(head));
        sha1_update(&sha1, buf, (size_t)desc.size);
        free(buf);
    }
    res_shutdown();
    rom_attach(NULL);
    sha1_final(&sha1, digest);
    to_hex(digest, out);
}

/* A resource's place in the ROM, from the ROM's own table. */
typedef struct {
    uint32_t start;
    uint32_t end;
    int packed;
} RomResource;

static RomResource rom_resource(const Rom *rom, uint32_t id) {
    const uint8_t *entry = rom->data + FM_ROM_RES_TABLE + (id - 1) * 4;
    const uint32_t word = be32(entry);
    RomResource resource;

    resource.start = FM_ROM_RES_DATA + (word & ~1u);
    resource.end = FM_ROM_RES_DATA + (be32(entry + 4) & ~1u);
    resource.packed = (word & 1u) != 0;
    return resource;
}

/* The archive's ROM image against the ROM. Returns 1 when they agree. */
static int image_matches(const Rom *image, const Rom *rom) {
    const size_t high_size = rom->size - FM_ROM_RES_TABLE;
    uint32_t id;

    if (image->size != rom->size || memcmp(image->data, rom->data, FM_ROM_RES_DATA) != 0 ||
        memcmp(image->data + FM_ROM_RES_TABLE, rom->data + FM_ROM_RES_TABLE, high_size) != 0) {
        printf("FAIL: the archive's ROM image differs from the ROM outside the resources' data\n");
        return 0;
    }
    for (id = 1; id <= GAME_RES_COUNT; id++) {
        const RomResource resource = rom_resource(rom, id);
        const uint32_t compared = resource.packed ? 4 : resource.end - resource.start;

        if (memcmp(image->data + resource.start, rom->data + resource.start, compared) != 0) {
            printf("FAIL: resource 0x%04X differs in the archive's ROM image (%s)\n", id,
                   resource.packed ? "its first 4 bytes" : "it is stored unpacked, so all of it must be there");
            return 0;
        }
    }
    return 1;
}

static double seconds_now(void) {
    struct timespec now;

    timespec_get(&now, TIME_UTC);
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

static long file_size(const char *path) {
    FILE *f = fopen(path, "rb");
    long size = -1;

    if (f == NULL) {
        return -1;
    }
    if (fseek(f, 0, SEEK_END) == 0) {
        size = ftell(f);
    }
    fclose(f);
    return size;
}

/* The bytes of one file of an open zip archive, in a block the caller frees; NULL if it has no such file. */
static uint8_t *read_zip_file(zip_t *zip, const char *name, size_t *size) {
    zip_stat_t stat;
    zip_file_t *file;
    uint8_t *bytes;
    zip_int64_t got;

    if (zip_stat(zip, name, 0, &stat) != 0 || !(stat.valid & ZIP_STAT_SIZE)) {
        return NULL;
    }
    *size = (size_t)stat.size;
    bytes = malloc(*size > 0 ? *size : 1);
    file = zip_fopen(zip, name, 0);
    if (bytes == NULL || file == NULL) {
        free(bytes);
        if (file != NULL) {
            zip_fclose(file);
        }
        return NULL;
    }
    got = zip_fread(file, bytes, *size);
    zip_fclose(file);
    if (got < 0 || (size_t)got != *size) {
        free(bytes);
        return NULL;
    }
    return bytes;
}

/* Puts bytes (which libzip takes over) into the open archive as name, in place of the file there. */
static int replace_zip_file(zip_t *zip, const char *name, uint8_t *bytes, size_t size) {
    zip_source_t *source = zip_source_buffer(zip, bytes, size, 1);

    if (source == NULL) {
        free(bytes);
        return -1;
    }
    if (zip_file_add(zip, name, source, ZIP_FL_OVERWRITE | ZIP_FL_ENC_UTF_8) < 0) {
        zip_source_free(source);
        return -1;
    }
    return 0;
}

static int replace_stamp(zip_t *zip, const char *stamp) {
    const size_t size = strlen(stamp);
    uint8_t *bytes = malloc(size);

    if (bytes == NULL) {
        return -1;
    }
    memcpy(bytes, stamp, size);
    return replace_zip_file(zip, FM_ARCHIVE_STAMP, bytes, size);
}

/* The first resource, packed or stored as packed says, that owns its own file in the archive's index. 0 if none. */
static uint32_t first_owner(const Rom *rom, const uint8_t *index, int packed) {
    uint32_t id;

    for (id = 1; id <= GAME_RES_COUNT; id++) {
        const uint8_t *entry = index + (id - 1) * FM_ARCHIVE_INDEX_ENTRY;
        const uint32_t owner = (uint32_t)entry[0] << 8 | entry[1];
        const RomResource resource = rom_resource(rom, id);

        if (owner == id && resource.packed == packed) {
            return id;
        }
    }
    return 0;
}

static int change_one_byte(zip_t *zip, uint32_t id) {
    char name[64];
    size_t size;
    uint8_t *bytes;

    snprintf(name, sizeof(name), FM_ARCHIVE_RES_FILE, id);
    bytes = read_zip_file(zip, name, &size);
    if (bytes == NULL || size == 0) {
        free(bytes);
        return -1;
    }
    bytes[size / 2] ^= 0x01;
    printf("Control: one byte of %s (resource 0x%04X, packed) changed\n", name, id);
    return replace_zip_file(zip, name, bytes, size);
}

static int delete_file(zip_t *zip, uint32_t id) {
    char name[64];
    zip_int64_t place;

    snprintf(name, sizeof(name), FM_ARCHIVE_RES_FILE, id);
    place = zip_name_locate(zip, name, 0);
    if (place < 0) {
        return -1;
    }
    printf("Control: %s (resource 0x%04X, stored) deleted\n", name, id);
    return zip_delete(zip, (zip_uint64_t)place);
}

/* Flips one byte half way through the archive's file, inside the packed bytes of one of its files, behind libzip's
 * back: the file's CRC-32 no longer fits. Returns 0, or -1 if it could not. */
static int flip_middle_byte(const char *path) {
    const long size = file_size(path);
    const long middle = size / 2;
    FILE *f;
    int byte;
    int written;

    if (size <= 0) {
        return -1;
    }
    f = fopen(path, "r+b");
    if (f == NULL) {
        return -1;
    }
    if (fseek(f, middle, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    byte = fgetc(f);
    if (byte == EOF || fseek(f, middle, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    written = fputc(byte ^ 0xFF, f);
    if (fclose(f) != 0 || written == EOF) {
        return -1;
    }
    printf("Control: the byte at %ld of %s flipped\n", middle, path);
    return 0;
}

/* Damages the archive at path as the control says. Returns 0, or -1 if it could not. */
static int damage(const char *path, Control control, const Rom *rom) {
    char stamp[128];
    size_t index_size = 0;
    uint8_t *index;
    int error = 0;
    int result = -1;
    zip_t *zip;

    if (control == CONTROL_DAMAGED) {
        return flip_middle_byte(path);
    }
    zip = zip_open(path, 0, &error);
    if (zip == NULL) {
        return -1;
    }
    index = read_zip_file(zip, FM_ARCHIVE_INDEX, &index_size);
    if (index == NULL || index_size != (size_t)GAME_RES_COUNT * FM_ARCHIVE_INDEX_ENTRY) {
        free(index);
        zip_discard(zip);
        return -1;
    }
    switch (control) {
    case CONTROL_CHANGED_BYTE:
        result = change_one_byte(zip, first_owner(rom, index, 1));
        break;
    case CONTROL_OTHER_ROM:
        snprintf(stamp, sizeof(stamp), "format %d\nrom %s\n", FM_ARCHIVE_FORMAT,
                 "0123456789abcdef0123456789abcdef01234567");
        result = replace_stamp(zip, stamp);
        break;
    case CONTROL_OTHER_FORMAT:
        snprintf(stamp, sizeof(stamp), "format %d\nrom %s\n", FM_ARCHIVE_FORMAT + 1, rom->sha1);
        result = replace_stamp(zip, stamp);
        break;
    case CONTROL_MISSING_FILE:
        result = delete_file(zip, first_owner(rom, index, 0));
        break;
    default:
        break;
    }
    free(index);
    if (result != 0) {
        zip_discard(zip);
        return -1;
    }
    return zip_close(zip) == 0 ? 0 : -1;
}

/* port_fatal ends with abort(), and CTest fails a test that aborts whatever it printed, so read-inside, which must
 * stop, turns abort into a plain exit with code 3 and CTest judges it by its output (as tests/slots/main.c does). */
static void on_abort(int signal_number) {
    (void)signal_number;
    _Exit(3);
}

static void read_inside(const Rom *rom, const Rom *image) {
    uint32_t id;

    signal(SIGABRT, on_abort);
#ifdef _MSC_VER
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    rom_attach(image);
    for (id = 1; id <= GAME_RES_COUNT; id++) {
        const RomResource resource = rom_resource(rom, id);
        uint8_t bytes[8];

        if (resource.packed && resource.end - resource.start >= 16) {
            /* 8 bytes from the resource's 9th byte on: the image does not hold them. */
            port_rom_read(bytes, resource.start + 8, sizeof(bytes));
            break;
        }
    }
    rom_attach(NULL);
}

static Control parse_control(int argc, char **argv) {
    static const struct {
        const char *name;
        Control control;
    } controls[] = {
        { "changed-byte", CONTROL_CHANGED_BYTE }, { "damaged", CONTROL_DAMAGED }, { "other-rom", CONTROL_OTHER_ROM },
        { "other-format", CONTROL_OTHER_FORMAT }, { "missing-file", CONTROL_MISSING_FILE },
        { "read-inside", CONTROL_READ_INSIDE },
    };
    size_t i;

    if (argc == 1) {
        return CONTROL_NONE;
    }
    for (i = 0; argc == 2 && i < sizeof(controls) / sizeof(controls[0]); i++) {
        if (strcmp(argv[1], controls[i].name) == 0) {
            return controls[i].control;
        }
    }
    return (Control)-1;
}

int main(int argc, char **argv) {
    const Control control = parse_control(argc, argv);
    char why[512];
    char from_rom[41];
    char from_archive[41];
    double started;
    double took;
    Rom rom;
    Rom image;
    RomStatus status;
    int ok;

    if ((int)control < 0) {
        fprintf(stderr, "usage: archive_check [changed-byte | damaged | other-rom | other-format | missing-file | "
                        "read-inside]\n");
        return 2;
    }
    status = rom_load(rom_find(NULL), &rom);
    if (status == ROM_NOT_FOUND) {
        printf("SKIP: no ROM (set FM_ROM)\n");
        return EXIT_SKIP;
    }
    if (status != ROM_OK) {
        printf("FAIL: the ROM: %s\n", rom_status_text(status));
        rom_free(&rom);
        return 1;
    }
    started = seconds_now();
    if (archive_write(&rom, ARCHIVE_PATH, why, sizeof(why)) != 0) {
        printf("FAIL: writing the archive: %s\n", why);
        rom_free(&rom);
        return 1;
    }
    took = seconds_now() - started;
    printf("Wrote %s: %ld bytes in %.2f s\n", ARCHIVE_PATH, file_size(ARCHIVE_PATH), took);
    if (control != CONTROL_NONE && control != CONTROL_READ_INSIDE && damage(ARCHIVE_PATH, control, &rom) != 0) {
        printf("FAIL: the control could not damage the archive\n");
        remove(ARCHIVE_PATH);
        rom_free(&rom);
        return 1;
    }
    if (archive_open(ARCHIVE_PATH, &image, why, sizeof(why)) != 0) {
        printf("FAIL: opening the archive: %s\n", why);
        remove(ARCHIVE_PATH);
        rom_free(&rom);
        return 1;
    }
    if (control == CONTROL_READ_INSIDE) {
        remove(ARCHIVE_PATH); /* the program stops in read_inside, and nothing of the archive may stay behind */
        read_inside(&rom, &image);
        printf("FAIL: port_rom_read read inside a packed resource in the archive's image\n");
        return 1;
    }

    ok = image_matches(&image, &rom);
    /* The resources: first from the archive (while it is open, the game's loader takes them from it), then, with the
     * archive closed, from the ROM. */
    scan(&image, from_archive);
    archive_close();
    rom_free(&image);
    remove(ARCHIVE_PATH);
    scan(&rom, from_rom);
    rom_free(&rom);
    printf("ROM:     %s\n", from_rom);
    printf("Archive: %s\n", from_archive);
    if (strcmp(from_rom, from_archive) != 0) {
        printf("FAIL: the resources loaded from the archive differ from those loaded from the ROM\n");
        ok = 0;
    }
    if (ok) {
        printf("PASS: the archive gives the game the same %u resources as the ROM, and the same ROM outside them\n",
               GAME_RES_COUNT);
    }
    return ok ? 0 : 1;
}
