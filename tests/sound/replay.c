/* synth_replay: the synthesizer alone against the original. It plays the synthesizer calls of a Project64 recording
 * (nm_sound.js's calls.txt: the 's' lines, libmus's six n_audio calls, each with the player tick it was made in) on the
 * port's synthesizer, tick by tick, with the recording's audio frames (its 'b' lines), and writes the sound it makes
 * as 16-bit stereo in the PC's byte order at 28800 Hz. Compare it with the recording's audio.raw:
 *   synth_replay DIR/calls.txt OUT.raw
 *   tools/sound_compare.py DIR --audio OUT.raw
 * With --model the frames come from the port's model of the audio interface instead (retrace_samples, 481.09 by default,
 * which fits Project64's recordings). It needs the player's ROM, as the game does. Exit code 0, or 1 when the ROM or a
 * file cannot be read. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/sound.h"
#include "rom.h"

#define FRAME_US 16666            /* libmus's tick, D_8008D298 */
#define PROJECT64_RETRACE 481.09  /* samples a retrace in Project64's recordings */
#define LINE_LENGTH 512

typedef struct {
    int tick;
    int voice;
    char what[16];
    char first[32];
    char second[32];
} Call;

typedef struct {
    Call *calls;
    size_t count;
    size_t capacity;
    uint16_t *frames;
    size_t frame_count;
    size_t frame_capacity;
    int last_tick;
} Recording;

static FILE *g_out;

static void write_out(void *context, const int16_t *samples, int frames) {
    (void)context;
    fwrite(samples, sizeof(int16_t), (size_t)frames * 2, g_out);
}

static int add_call(Recording *recording, const Call *call) {
    if (recording->count == recording->capacity) {
        size_t capacity = recording->capacity != 0 ? recording->capacity * 2 : 4096;
        Call *grown = realloc(recording->calls, capacity * sizeof(Call));

        if (grown == NULL) {
            return -1;
        }
        recording->calls = grown;
        recording->capacity = capacity;
    }
    recording->calls[recording->count] = *call;
    recording->count++;
    if (call->tick > recording->last_tick) {
        recording->last_tick = call->tick;
    }
    return 0;
}

static int add_frame(Recording *recording, int tick, int bytes) {
    if (recording->frame_count == recording->frame_capacity) {
        size_t capacity = recording->frame_capacity != 0 ? recording->frame_capacity * 2 : 4096;
        uint16_t *grown = realloc(recording->frames, capacity * sizeof(uint16_t));

        if (grown == NULL) {
            return -1;
        }
        recording->frames = grown;
        recording->frame_capacity = capacity;
    }
    recording->frames[recording->frame_count] = (uint16_t)(bytes / 4); /* stereo 16-bit: 4 bytes a sample */
    recording->frame_count++;
    if (tick > recording->last_tick) {
        recording->last_tick = tick;
    }
    return 0;
}

static int read_recording(const char *path, Recording *recording) {
    FILE *in = fopen(path, "r");
    char line[LINE_LENGTH];

    memset(recording, 0, sizeof(*recording));
    if (in == NULL) {
        fprintf(stderr, "synth_replay: cannot read %s\n", path);
        return -1;
    }
    while (fgets(line, sizeof(line), in) != NULL) {
        if (line[0] == 's' && line[1] == ' ') {
            Call call;

            memset(&call, 0, sizeof(call));
            if (sscanf(line + 2, "%d %d %15s %31s %31s", &call.tick, &call.voice, call.what, call.first,
                       call.second) >= 3 && add_call(recording, &call) != 0) {
                fclose(in);
                return -1;
            }
        } else if (line[0] == 'b' && line[1] == ' ') {
            int tick;
            int bytes;

            if (sscanf(line + 2, "%d %d", &tick, &bytes) == 2 && add_frame(recording, tick, bytes) != 0) {
                fclose(in);
                return -1;
            }
        }
    }
    fclose(in);
    return 0;
}

/* The recording names a sample bank by the game's variable that holds it. */
static const SoundBank *bank_named(const char *name) {
    if (strcmp(name, "songs_ptr") == 0) {
        return sound_bank(SOUND_BANK_SONGS);
    }
    if (strcmp(name, "effects_ptr") == 0) {
        return sound_bank(SOUND_BANK_EFFECTS);
    }
    if (strcmp(name, "jingles_ptr") == 0) {
        return sound_bank(SOUND_BANK_JINGLES);
    }
    return NULL;
}

static void play_call(Synth *synth, const Call *call) {
    if (strcmp(call->what, "start") == 0) {
        const SoundBank *bank = bank_named(call->first);
        unsigned long wave = strtoul(call->second, NULL, 0);

        if (bank == NULL || wave >= bank->count) {
            fprintf(stderr, "synth_replay: no wave %s %s\n", call->first, call->second);
            return;
        }
        synth_voice_play(synth, call->voice, &bank->waves[wave]);
    } else if (strcmp(call->what, "stop") == 0) {
        synth_voice_stop(synth, call->voice);
    } else if (strcmp(call->what, "vol") == 0) {
        synth_voice_set_volume(synth, call->voice, (int16_t)atoi(call->first), atoi(call->second));
    } else if (strcmp(call->what, "pitch") == 0) {
        uint32_t bits = (uint32_t)strtoul(call->first, NULL, 16);
        float ratio;

        memcpy(&ratio, &bits, sizeof(ratio));
        synth_voice_set_pitch(synth, call->voice, ratio);
    } else if (strcmp(call->what, "pan") == 0) {
        synth_voice_set_pan(synth, call->voice, atoi(call->first));
    } else if (strcmp(call->what, "fx") == 0) {
        synth_voice_set_fxmix(synth, call->voice, atoi(call->first));
    } else {
        fprintf(stderr, "synth_replay: unknown call %s\n", call->what);
    }
}

int main(int argc, char **argv) {
    Recording recording;
    Rom rom;
    Synth *synth;
    size_t next = 0;
    int model = argc > 3 && strcmp(argv[3], "--model") == 0;
    int tick;

    if (argc < 3) {
        fprintf(stderr, "usage: synth_replay CALLS.txt OUT.raw [--model [SAMPLES_A_RETRACE]]\n");
        return 1;
    }
    if (read_recording(argv[1], &recording) != 0) {
        return 1;
    }
    if (rom_load(rom_find(NULL), &rom) != ROM_OK || sound_start(rom.data, rom.size) != 0) {
        fprintf(stderr, "synth_replay: no supported ROM\n");
        return 1;
    }
    g_out = fopen(argv[2], "wb");
    if (g_out == NULL) {
        fprintf(stderr, "synth_replay: cannot write %s\n", argv[2]);
        return 1;
    }
    synth = sound_synth();
    synth->output = write_out;
    if (model) {
        synth->retrace_samples = argc > 4 ? atof(argv[4]) : PROJECT64_RETRACE;
    } else {
        synth->frame_lengths = recording.frames;
        synth->frame_lengths_left = recording.frame_count;
    }
    /* Tick n is due at sample 480 x (n - 1); two more ticks let the last frames be made. */
    for (tick = 1; tick <= recording.last_tick + 2; tick++) {
        synth_tick_begin(synth);
        while (next < recording.count && recording.calls[next].tick == tick) {
            play_call(synth, &recording.calls[next]);
            next++;
        }
        synth_tick_end(synth, FRAME_US);
    }
    fclose(g_out);
    printf("synth_replay: %zu calls in %d ticks, %zu frames, %lld samples, %u updates lost\n", recording.count,
           recording.last_tick, recording.frame_count, (long long)synth->time, (unsigned)synth->updates_lost);
    sound_end();
    rom_free(&rom);
    free(recording.calls);
    free(recording.frames);
    return 0;
}
