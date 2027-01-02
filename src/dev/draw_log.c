/* The draw log (src/dev/draw_log.h): a text file with a line of column names and then a line for each frame: the number
 * of the match and of the frame, how many chains of the scene the frame drew of each draw group, 0 to 7, and how many of
 * group 5's are the HUD, the pause menu and the fade. tests/dev_match/draw_switches.py reads it. */
#include "dev/draw_log.h"

#include <stdio.h>

#include "draw_switches.h"
#include "log_file.h"

#define COLUMNS "match frame 0 1 2 3 4 5 6 7 hud pause fade"

static FILE *g_file;

int draw_log_open(const char *path) {
    g_file = log_file_open(path, COLUMNS "%n");
    if (g_file == NULL) {
        return 0;
    }
    fprintf(g_file, "%s\n", COLUMNS);
    return 1;
}

int draw_log_close(void) {
    int failed = 0;

    if (g_file != NULL) {
        failed = ferror(g_file) != 0;
        failed |= fclose(g_file) != 0;
        g_file = NULL;
    }
    return !failed;
}

void draw_log_frame(uint32_t match, uint32_t frame) {
    DrawnChains drawn;
    int group;

    if (g_file == NULL) {
        return;
    }
    draw_switches_count_drawn(&drawn);
    fprintf(g_file, "%u %u", match, frame);
    for (group = 0; group < DRAW_GROUPS; group++) {
        fprintf(g_file, " %u", drawn.groups[group]);
    }
    fprintf(g_file, " %u %u %u\n", drawn.hud, drawn.pause_menu, drawn.fade);
}
