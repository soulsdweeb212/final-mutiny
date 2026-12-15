/* frame_capture: the capture of single frames (src/dev/frame_capture.c) on display lists of the test's own, so it needs
 * no ROM, no game code and no window. The first frame is a list that sets a segment, calls a list in it and branches
 * to another one: the capture must write it whole, with each command as deep as it is called. That frame is the
 * control for the others, each a list that is broken in one way, which the capture must refuse with its reason
 * instead of crashing or writing without end:
 *
 * - a list that calls a list in a segment that the task has not set, and one that loads vertices from there;
 * - a list that calls a list at the address 0;
 * - a list whose last command branches back to its first one;
 * - a list that calls itself.
 *
 * Usage: frame_capture FOLDER. The captures go into FOLDER, which must exist.
 * Exit code: 0 passed, 1 failed, 2 wrong arguments. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dev/frame_capture.h"

typedef struct {
    uintptr_t w0;
    uintptr_t w1;
} Command;

#define G_VTX 0x01000000u
#define G_DL 0xDE000000u
#define G_DL_BRANCH 0xDE010000u
#define G_MOVEWORD_SEGMENT 0xDB060000u
#define G_ENDDL 0xDF000000u
#define G_SETPRIMCOLOR 0xFA000000u

static const char *g_folder;
static int g_failed;

static void check(int ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    g_failed |= !ok;
}

/* A segmented address, as the port writes one (the decompilation's include/port.h): bit 0 set. */
static uintptr_t segmented(uint32_t segment, uint32_t offset) {
    return ((uintptr_t)segment << 24) | offset | 1;
}

/* Captures one frame of one task. Returns what frame_capture_task returned. */
static int capture(uint32_t frame, const Command *list) {
    GameSdkTask task;

    memset(&task, 0, sizeof(task));
    task.commands = list;
    task.count = 1;
    task.last = 1;
    return frame_capture_task(frame, &task);
}

/* Whether the capture of the frame holds the line. */
static int has_line(uint32_t frame, const char *wanted) {
    char path[1024];
    char line[256];
    FILE *file;
    int found = 0;

    snprintf(path, sizeof(path), "%s/dl_%05u.txt", g_folder, frame);
    file = fopen(path, "r");
    if (file == NULL) {
        return 0;
    }
    while (!found && fgets(line, sizeof(line), file) != NULL) {
        line[strcspn(line, "\n")] = '\0';
        found = strcmp(line, wanted) == 0;
    }
    fclose(file);
    return found;
}

/* A broken list must be refused, with the reason. */
static void refused(uint32_t frame, const Command *list, const char *reason, const char *what) {
    const int ok = capture(frame, list);

    if (ok || strstr(frame_capture_error(), reason) == NULL) {
        printf("frame %u: frame_capture_task returned %d, \"%s\"\n", frame, ok, frame_capture_error());
    }
    check(!ok && strstr(frame_capture_error(), reason) != NULL, what);
}

int main(int argc, char **argv) {
    static Command called[2], later[2], whole[5], unset[2], vertices[2], zero[2], loop[2], itself[2];

    if (argc != 2) {
        fprintf(stderr, "usage: frame_capture FOLDER\n");
        return 2;
    }
    g_folder = argv[1];
    if (!frame_capture_open(g_folder, "1-6")) {
        fprintf(stderr, "frame_capture: the list of frames is refused\n");
        return 1;
    }

    called[0] = (Command){ G_SETPRIMCOLOR, 0x11111111 };
    called[1] = (Command){ G_ENDDL, 0 };
    later[0] = (Command){ G_SETPRIMCOLOR, 0x22222222 };
    later[1] = (Command){ G_ENDDL, 0 };
    whole[0] = (Command){ G_MOVEWORD_SEGMENT | (5 << 2), (uintptr_t)called };
    whole[1] = (Command){ G_DL, segmented(5, 0) };
    whole[2] = (Command){ G_DL_BRANCH, (uintptr_t)later };
    whole[3] = (Command){ G_SETPRIMCOLOR, 0x33333333 }; /* the branch does not come back here */
    whole[4] = (Command){ G_ENDDL, 0 };
    check(capture(1, whole) == 1, "a list that sets a segment, calls a list in it and branches is captured");
    check(has_line(1, "1 FA000000 11111111"), "the list in the segment is written one deeper");
    check(has_line(1, "0 FA000000 22222222") && !has_line(1, "0 FA000000 33333333"),
          "the branch goes on in the other list and does not come back");

    unset[0] = (Command){ G_DL, segmented(7, 0x40) };
    unset[1] = (Command){ G_ENDDL, 0 };
    refused(2, unset, "frame 2: a command leads into segment 7, which the task has not set",
            "a list called in a segment that is not set is refused");
    vertices[0] = (Command){ G_VTX | (4 << 12), segmented(3, 0) };
    vertices[1] = (Command){ G_ENDDL, 0 };
    refused(3, vertices, "frame 3: a command leads into segment 3, which the task has not set",
            "vertices in a segment that is not set are refused");
    zero[0] = (Command){ G_DL, 0 };
    zero[1] = (Command){ G_ENDDL, 0 };
    refused(4, zero, "frame 4: a command leads to the address 0", "a list called at the address 0 is refused");
    loop[0] = (Command){ G_SETPRIMCOLOR, 0x44444444 };
    loop[1] = (Command){ G_DL_BRANCH, (uintptr_t)loop };
    refused(5, loop, "frame 5: its display lists do not end within 100000 commands",
            "a list that branches back to its start is refused");
    itself[0] = (Command){ G_DL, (uintptr_t)itself };
    itself[1] = (Command){ G_ENDDL, 0 };
    refused(6, itself, "frame 6: its display lists call each other without end", "a list that calls itself is refused");

    frame_capture_close();
    return g_failed;
}
