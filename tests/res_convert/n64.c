/* An interpreter for the part of the N64's instruction set that the game's compiled C uses: 32-bit integer
 * instructions, the FPU with 32 single registers (a double takes an even and an odd one), big-endian memory. The
 * functions that the test calls need no hardware; where they reach Nintendo's code or the heap, a stand-in runs
 * instead (kStandIns). */
#include "n64.h"

#include <math.h>
#include <string.h>

#include "game.h"

#define RAM_SIZE 0x800000u
#define STACK_TOP 0x807FFF00u
#define RETURN_ADDRESS 0x807FFFF0u /* a function that returns here is done */

static uint8_t g_ram[RAM_SIZE];
static uint32_t g_r[32], g_hi, g_lo, g_pc, g_next;
static uint32_t g_f[32];
static int g_condition;
static const Rom *g_rom;
static uint32_t g_heap;
static unsigned long long g_count;
static int g_front_end; /* 1 once n64_load_front_end or n64_load_editor has put overlay 1 where overlay 4 was */

/* The resources that the stand-in for overlay 1's cache hands out (n64_cache_resource). */
#define CACHED_MAX 64
static struct {
    uint32_t id;
    uint32_t address;
} g_cached[CACHED_MAX];
static int g_cached_count;

uint8_t *n64_at(uint32_t address) {
    if (address < 0x80000000u || address >= 0x80000000u + RAM_SIZE) {
        port_fatal("n64: address 0x%08X at pc 0x%08X is outside the memory", address, g_pc);
    }
    return g_ram + (address - 0x80000000u);
}

static uint8_t *aligned(uint32_t address, uint32_t size) {
    if (address % size != 0) {
        port_fatal("n64: address 0x%08X at pc 0x%08X is not a multiple of %u", address, g_pc, size);
    }
    return n64_at(address);
}

uint32_t n64_u32(uint32_t address) {
    const uint8_t *p = aligned(address, 4);

    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

uint16_t n64_u16(uint32_t address) {
    const uint8_t *p = aligned(address, 2);

    return (uint16_t)(p[0] << 8 | p[1]);
}

void n64_set_u32(uint32_t address, uint32_t value) {
    uint8_t *p = aligned(address, 4);

    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

void n64_set_u16(uint32_t address, uint16_t value) {
    uint8_t *p = aligned(address, 2);

    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

unsigned long long n64_instructions(void) {
    return g_count;
}

/* ---- Stand-ins: what the game's functions call, with their arguments in a0 to a3 ---- */

static void read_rom(uint32_t rom, uint32_t ram, uint32_t size) {
    if (rom > g_rom->size || size > g_rom->size - rom || ram - 0x80000000u > RAM_SIZE - size) {
        port_fatal("n64: a read of 0x%X bytes at ROM address 0x%X to 0x%08X", size, rom, ram);
    }
    memcpy(n64_at(ram), g_rom->data + rom, size);
}

static void do_nothing(void) {
    g_r[2] = 0;
}

static void do_rom_read(void) { /* func_8000062C(rom, ram, size) */
    read_rom(g_r[4], g_r[5], g_r[6]);
}

static void do_start_read(void) { /* func_8002EDA0(handle, request, direction): the whole read at once */
    uint32_t request = g_r[5];

    read_rom(n64_u32(request + 0xC), n64_u32(request + 8), n64_u32(request + 0x10));
    g_r[2] = 0;
}

/* Blocks are only taken back all at once, by n64_call; none that a function keeps comes from here. */
static void do_allocate(void) { /* func_800007D4(size) */
    g_r[2] = g_heap;
    g_heap += (g_r[4] + 15) & ~15u;
    if (g_heap > STACK_TOP - 0x10000) {
        port_fatal("n64: the heap is full");
    }
    memset(n64_at(g_r[2]), 0, g_heap - g_r[2]);
}

/* func_800DF3BC_ovl1(key, flags), overlay 1's cache: the address of the resource key that the test put there with
 * n64_cache_resource, or 0 (NULL) for another key. */
static void do_cache_fetch(void) {
    int i;

    g_r[2] = 0;
    for (i = 0; i < g_cached_count; i++) {
        if (g_cached[i].id == g_r[4]) {
            g_r[2] = g_cached[i].address;
        }
    }
}

static const struct {
    uint32_t address;
    void (*run)(void);
    int frontEndOnly; /* 1: only with overlays 1 and 2 loaded (overlay 4 has other code at the address) */
} kStandIns[] = {
    { 0x8000062Cu, do_rom_read, 0 },    /* func_8000062C */
    { 0x800007D4u, do_allocate, 0 },    /* func_800007D4 */
    { 0x8000093Cu, do_nothing, 0 },     /* func_8000093C */
    { 0x8002EDA0u, do_start_read, 0 },  /* func_8002EDA0 */
    { 0x80036CD0u, do_nothing, 0 },     /* func_80036CD0: the read is done already */
    { 0x80034310u, do_nothing, 0 },     /* osInvalDCache */
    { 0x8002EE40u, do_nothing, 0 },     /* osCartRomInit */
    { 0x800DF3BCu, do_cache_fetch, 1 }, /* func_800DF3BC_ovl1 */
};

/* The stand-in for the function at address, or -1 when the ROM's instructions run there. */
static int stand_in_at(uint32_t address) {
    int i;
    int count = (int)(sizeof(kStandIns) / sizeof(kStandIns[0]));

    for (i = 0; i < count; i++) {
        int active = !kStandIns[i].frontEndOnly || g_front_end;

        if (kStandIns[i].address == address && active) {
            return i;
        }
    }
    return -1;
}

/* ---- Instructions ---- */

static float get_single(unsigned i) {
    float f;

    memcpy(&f, &g_f[i], 4);
    return f;
}

static void set_single(unsigned i, float f) {
    memcpy(&g_f[i], &f, 4);
}

static double get_double(unsigned i) {
    uint64_t bits = (uint64_t)g_f[i | 1] << 32 | g_f[i & ~1u];
    double d;

    memcpy(&d, &bits, 8);
    return d;
}

static void set_double(unsigned i, double d) {
    uint64_t bits;

    memcpy(&bits, &d, 8);
    g_f[i | 1] = (uint32_t)(bits >> 32);
    g_f[i & ~1u] = (uint32_t)bits;
}

static uint32_t to_word(double d) {
    return d >= 2147483648.0 || d < -2147483648.0 || d != d ? 0x7FFFFFFFu : (uint32_t)(int32_t)d;
}

static void unknown(uint32_t w) {
    port_fatal("n64: instruction 0x%08X at pc 0x%08X is not in the interpreter", w, g_pc);
}

static void execute(uint32_t w);

/* Runs the instruction after a jump or a branch, then goes to target. */
static void jump(uint32_t target) {
    g_pc += 4;
    execute(n64_u32(g_pc));
    g_next = target;
}

static void branch(int taken, int likely, uint32_t w) {
    uint32_t target = g_pc + 4 + ((uint32_t)(int32_t)(int16_t)w << 2);

    if (taken) {
        jump(target);
    } else if (likely) {
        g_next = g_pc + 8;
    }
}

static void execute_special(uint32_t w) {
    uint32_t s = g_r[w >> 21 & 31], t = g_r[w >> 16 & 31], d = w >> 11 & 31, shift = w >> 6 & 31;
    uint64_t product;

    switch (w & 63) {
    case 0: g_r[d] = t << shift; break;
    case 2: g_r[d] = t >> shift; break;
    case 3: g_r[d] = (uint32_t)((int32_t)t >> shift); break;
    case 4: g_r[d] = t << (s & 31); break;
    case 6: g_r[d] = t >> (s & 31); break;
    case 7: g_r[d] = (uint32_t)((int32_t)t >> (s & 31)); break;
    case 8: jump(s); break;
    case 9: g_r[d] = g_pc + 8; jump(s); break;
    case 16: g_r[d] = g_hi; break;
    case 18: g_r[d] = g_lo; break;
    case 24:
        product = (uint64_t)((int64_t)(int32_t)s * (int32_t)t);
        g_lo = (uint32_t)product;
        g_hi = (uint32_t)(product >> 32);
        break;
    case 25:
        product = (uint64_t)s * t;
        g_lo = (uint32_t)product;
        g_hi = (uint32_t)(product >> 32);
        break;
    case 26:
        if (t != 0 && !(s == 0x80000000u && t == 0xFFFFFFFFu)) {
            g_lo = (uint32_t)((int32_t)s / (int32_t)t);
            g_hi = (uint32_t)((int32_t)s % (int32_t)t);
        }
        break;
    case 27:
        if (t != 0) {
            g_lo = s / t;
            g_hi = s % t;
        }
        break;
    case 32: /* add: as addu, the overflow trap left out (libultra's _Printf, for the editor's readers) */
    case 33: g_r[d] = s + t; break;
    case 35: g_r[d] = s - t; break;
    case 36: g_r[d] = s & t; break;
    case 37: g_r[d] = s | t; break;
    case 38: g_r[d] = s ^ t; break;
    case 39: g_r[d] = ~(s | t); break;
    case 42: g_r[d] = (int32_t)s < (int32_t)t; break;
    case 43: g_r[d] = s < t; break;
    case 52: break; /* teq: the compiler's check for a division by 0 */
    default: unknown(w);
    }
}

static void execute_float(uint32_t w) {
    unsigned t = w >> 16 & 31, s = w >> 11 & 31, d = w >> 6 & 31, f = w & 63;

    switch (w >> 21 & 31) {
    case 0: g_r[t] = g_f[s]; return;
    case 4: g_f[s] = g_r[t]; return;
    case 8: branch(g_condition == (int)(t & 1), (int)(t >> 1 & 1), w); return;
    case 16:
        switch (f) {
        case 0: set_single(d, get_single(s) + get_single(t)); return;
        case 1: set_single(d, get_single(s) - get_single(t)); return;
        case 2: set_single(d, get_single(s) * get_single(t)); return;
        case 3: set_single(d, get_single(s) / get_single(t)); return;
        case 4: set_single(d, sqrtf(get_single(s))); return;
        case 5: g_f[d] = g_f[s] & 0x7FFFFFFFu; return;
        case 6: g_f[d] = g_f[s]; return;
        case 7: g_f[d] = g_f[s] ^ 0x80000000u; return;
        case 13: g_f[d] = to_word(trunc((double)get_single(s))); return;
        case 33: set_double(d, (double)get_single(s)); return;
        case 50: g_condition = get_single(s) == get_single(t); return;
        case 60: g_condition = get_single(s) < get_single(t); return;
        case 62: g_condition = get_single(s) <= get_single(t); return;
        default: unknown(w);
        }
        return;
    case 17:
        switch (f) {
        case 0: set_double(d, get_double(s) + get_double(t)); return;
        case 1: set_double(d, get_double(s) - get_double(t)); return;
        case 2: set_double(d, get_double(s) * get_double(t)); return;
        case 3: set_double(d, get_double(s) / get_double(t)); return;
        case 6: set_double(d, get_double(s)); return;
        case 7: set_double(d, -get_double(s)); return;
        case 13: g_f[d] = to_word(trunc(get_double(s))); return;
        case 32: set_single(d, (float)get_double(s)); return;
        case 50: g_condition = get_double(s) == get_double(t); return;
        case 60: g_condition = get_double(s) < get_double(t); return;
        case 62: g_condition = get_double(s) <= get_double(t); return;
        default: unknown(w);
        }
        return;
    case 20:
        if (f == 32) {
            set_single(d, (float)(int32_t)g_f[s]);
        } else if (f == 33) {
            set_double(d, (double)(int32_t)g_f[s]);
        } else {
            unknown(w);
        }
        return;
    default: unknown(w);
    }
}

/* lwl, lwr, swl and swr: the left or the right part of a word that does not lie on a multiple of 4. */
static void execute_part(uint32_t w, uint32_t address) {
    uint32_t t = w >> 16 & 31, place = address & 3, i;
    int left = (w >> 28 & 1) == 0;

    for (i = 0; i < 4; i++) { /* byte i of the register, from the left */
        uint32_t shift = 24 - 8 * i;
        uint32_t from;

        if (left ? i < 4 - place : i >= 3 - place) {
            from = left ? address + i : address - (3 - i);
            if (w >> 26 < 40) {
                g_r[t] = (g_r[t] & ~(0xFFu << shift)) | (uint32_t)*n64_at(from) << shift;
            } else {
                *n64_at(from) = (uint8_t)(g_r[t] >> shift);
            }
        }
    }
}

static void execute(uint32_t w) {
    uint32_t op = w >> 26, s = g_r[w >> 21 & 31], t = w >> 16 & 31;
    uint32_t value = (uint32_t)(int32_t)(int16_t)w, address = s + value;

    g_count++;
    switch (op) {
    case 0: execute_special(w); break;
    case 1:
        if (t > 3) {
            unknown(w);
        }
        branch((t & 1) ? (int32_t)s >= 0 : (int32_t)s < 0, (int)(t >> 1), w);
        break;
    case 2: jump((g_pc & 0xF0000000u) | (w & 0x3FFFFFFu) << 2); break;
    case 3: g_r[31] = g_pc + 8; jump((g_pc & 0xF0000000u) | (w & 0x3FFFFFFu) << 2); break;
    case 4: case 20: branch(s == g_r[t], op == 20, w); break;
    case 5: case 21: branch(s != g_r[t], op == 21, w); break;
    case 6: case 22: branch((int32_t)s <= 0, op == 22, w); break;
    case 7: case 23: branch((int32_t)s > 0, op == 23, w); break;
    case 8: case 9: g_r[t] = address; break;
    case 10: g_r[t] = (int32_t)s < (int32_t)value; break;
    case 11: g_r[t] = s < value; break;
    case 12: g_r[t] = s & (w & 0xFFFF); break;
    case 13: g_r[t] = s | (w & 0xFFFF); break;
    case 14: g_r[t] = s ^ (w & 0xFFFF); break;
    case 15: g_r[t] = w << 16; break;
    case 17: execute_float(w); break;
    case 32: g_r[t] = (uint32_t)(int32_t)(int8_t)*n64_at(address); break;
    case 33: g_r[t] = (uint32_t)(int32_t)(int16_t)n64_u16(address); break;
    case 35: g_r[t] = n64_u32(address); break;
    case 36: g_r[t] = *n64_at(address); break;
    case 37: g_r[t] = n64_u16(address); break;
    case 34: case 38: case 42: case 46: execute_part(w, address); break;
    case 40: *n64_at(address) = (uint8_t)g_r[t]; break;
    case 41: n64_set_u16(address, (uint16_t)g_r[t]); break;
    case 43: n64_set_u32(address, g_r[t]); break;
    case 49: g_f[t] = n64_u32(address); break;
    case 53: g_f[t | 1] = n64_u32(address); g_f[t & ~1u] = n64_u32(address + 4); break;
    case 57: n64_set_u32(address, g_f[t]); break;
    case 61: n64_set_u32(address, g_f[t | 1]); n64_set_u32(address + 4, g_f[t & ~1u]); break;
    default: unknown(w);
    }
    g_r[0] = 0;
}

/* ---- The test's side ---- */

void n64_start(const Rom *rom) {
    g_rom = rom;
    memset(g_ram, 0, sizeof(g_ram));
    read_rom(0x1060, 0x80000460u, 0x57270 - 0x1060);     /* the main segment's code and data */
    read_rom(0x144BE0, 0x800D9960u, 0x1BD150 - 0x144BE0); /* overlay 4's */
    g_heap = N64_FREE_END;
    n64_call(0x80003AB0u, 0, 0, 0, 0); /* func_80003AB0: the resource tables, which stay */
}

void n64_load_front_end(void) {
    read_rom(0x57310, 0x800D9960u, 0x81210 - 0x57310); /* overlay 1's code and data */
    memset(n64_at(0x80103860u), 0, 0x80106760u - 0x80103860u); /* its zeroed memory */
    read_rom(0x81210, 0x80106760u, 0xAE390 - 0x81210); /* overlay 2's code and data */
    memset(n64_at(0x801338E0u), 0, 0x8016CDD0u - 0x801338E0u); /* its zeroed memory */
    g_front_end = 1;
    g_cached_count = 0;
}

void n64_load_editor(void) {
    read_rom(0x57310, 0x800D9960u, 0x81210 - 0x57310); /* overlay 1's code and data */
    memset(n64_at(0x80103860u), 0, 0x80106760u - 0x80103860u); /* its zeroed memory */
    read_rom(0xFD250, 0x80106760u, 0x144BE0 - 0xFD250); /* overlay 5's code and data */
    memset(n64_at(0x8014E0F0u), 0, 0x1F940); /* its zeroed memory */
    g_front_end = 1; /* overlay 1 is there */
    g_cached_count = 0;
}

void n64_cache_resource(uint32_t id, uint32_t address) {
    if (g_cached_count == CACHED_MAX) {
        port_fatal("n64: more than %d resources in the stand-in for overlay 1's cache", CACHED_MAX);
    }
    n64_load(id, address);
    g_cached[g_cached_count].id = id;
    g_cached[g_cached_count].address = address;
    g_cached_count++;
}

void n64_stack_argument(int index, uint32_t value) {
    n64_set_u32(STACK_TOP + 4 * (uint32_t)index, value);
}

uint32_t n64_call(uint32_t address, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    g_r[4] = a0;
    g_r[5] = a1;
    g_r[6] = a2;
    g_r[7] = a3;
    g_r[29] = STACK_TOP;
    g_r[31] = RETURN_ADDRESS;
    g_pc = address;
    while (g_pc != RETURN_ADDRESS) {
        int standIn = stand_in_at(g_pc);

        if (standIn >= 0) {
            kStandIns[standIn].run();
            g_pc = g_r[31];
            continue;
        }
        g_next = g_pc + 4;
        execute(n64_u32(g_pc));
        g_pc = g_next;
    }
    return g_r[2];
}

void n64_load(uint32_t id, uint32_t address) {
    uint32_t heap = g_heap;

    /* The function returns a 16-byte record, at the address in a0; here at the end of the test's memory. */
    n64_call(0x80003C94u, N64_FREE_END - 16, id, address, 0);
    g_heap = heap;
}
