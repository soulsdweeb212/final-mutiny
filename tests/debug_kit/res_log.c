/* The test of the resource log (src/res_log.h), without a ROM or game code: it reports loads to port_res_loaded, as the
 * game's loader does, and compares the file and the calls of the watch function with what it reported. Before that it
 * has the log opened on files that must stay as they are (src/log_file.h).
 *
 *     res_log_test FILE [FAULT]
 *
 * The faults, each of which the test must report: "no-frame" does not count the frames, "late" opens the file after the
 * first load, and "swap" reports two loads in the other order. */
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "log_file.h"
#include "res_log.h"

#define LOADS 5

static const struct {
    uint32_t frame;
    uint32_t id;
} EXPECTED[LOADS] = { { 0, 0x10 }, { 0, 0x4C02 }, { 1, 0x11 }, { 2, 0x11 }, { 70000, 0x12 } };
static const char EXPECTED_TEXT[] = "frame 0: resource 0x0010\nframe 0: resource 0x4C02\nframe 1: resource 0x0011\n"
                                    "frame 2: resource 0x0011\nframe 70000: resource 0x0012\n";

static int g_failures;
static int g_seen;

static void expect(int ok, const char *what) {
    if (!ok) {
        printf("FAIL: %s\n", what);
        g_failures++;
    }
}

/* Writes text to the file at path, tries to open the log there, and says whether the text is still all there. */
static int kept(const char *path, const char *text) {
    char now[512];
    size_t size;
    FILE *file = fopen(path, "wb");

    if (file == NULL) {
        return 0;
    }
    fputs(text, file);
    fclose(file);
    if (res_log_open(path)) {
        return 0;
    }
    file = fopen(path, "rb");
    size = file != NULL ? fread(now, 1, sizeof(now) - 1, file) : 0;
    now[size] = '\0';
    if (file != NULL) {
        fclose(file);
    }
    return strcmp(now, text) == 0;
}

static void watch(void *user, uint32_t frame, uint32_t id) {
    expect(user == &g_seen, "the watch function gets its own argument");
    expect(g_seen < LOADS && EXPECTED[g_seen].frame == frame && EXPECTED[g_seen].id == id,
           "the watch function sees each load, in order, with its frame");
    g_seen++;
}

int main(int argc, char **argv) {
    const char *fault = argc > 2 ? argv[2] : "";
    uint8_t bytes[4] = { 0, 0, 0, 0 };
    char text[512];
    size_t size;
    FILE *file;
    int i;

    if (argc < 2) {
        fprintf(stderr, "Usage: res_log_test FILE [FAULT]\n");
        return 2;
    }
    expect(!res_log_open("no-such-folder/res_log.txt"), "a file that cannot be written is reported");
    expect(kept(argv[1], "frame 0: a picture\n"), "a file that is no resource log stays as it is");
    expect(kept(argv[1], "match 1 default\nframe seed phase result men ring main draw"), "a match log stays as it is");
    file = fopen(argv[1], "wb");
    if (file != NULL) {
        fputs("frame 12: resource 0x01EF\nframe 12: resou", file);
        fclose(file);
    }
    /* Now the file holds an older resource log, which the new one replaces. */
    expect(strcmp(fault, "late") == 0 || res_log_open(argv[1]), "the file opens");
    res_log_watch(watch, &g_seen);
    for (i = 0; i < LOADS; i++) {
        int n = strcmp(fault, "swap") == 0 && i < 2 ? 1 - i : i;

        if (strcmp(fault, "no-frame") != 0) {
            port_set_frame(EXPECTED[i].frame);
        }
        port_res_loaded(EXPECTED[n].id, bytes, sizeof(bytes));
        if (i == 0 && strcmp(fault, "late") != 0) {
            /* By its content it could be emptied. */
            expect(log_file_open(argv[1], "frame%n") == NULL, "a file that a log is being written to does not open");
        }
        if (i == 0 && strcmp(fault, "late") == 0) {
            expect(res_log_open(argv[1]), "the file opens");
        }
    }
    expect(port_res_last() == 0x12, "port_res_last gives the last load");
    /* The lines are in the file already, for a run that crashes now. */
    for (i = 0; i < 2; i++) {
        file = fopen(argv[1], "r");
        size = file != NULL ? fread(text, 1, sizeof(text) - 1, file) : 0;
        text[size] = '\0';
        if (file != NULL) {
            fclose(file);
        }
        expect(strcmp(text, EXPECTED_TEXT) == 0, "the file holds one line for each load");
        /* After the end, a load goes neither to the file nor to the watch function. */
        expect(res_log_close(), "every line was written");
        res_log_watch(NULL, NULL);
        port_res_loaded(0x13, bytes, sizeof(bytes));
    }
    expect(g_seen == LOADS, "the watch function was called once for each load");
    if (g_failures == 0) {
        printf("ok: %d loads, in the file and in the watch function\n", LOADS);
    }
    return g_failures != 0;
}
