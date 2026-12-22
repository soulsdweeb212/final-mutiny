/* Stand-ins for what the developer boot does not have: the functions and variables of overlays 3 (the menus) and 5
 * (create-a-wrestler) that the boot's game files name. Overlay 1, the front end, runs beside overlay 2, 3 or 5 and has
 * code for all three; its calls into overlays 3 and 5 run only while one of them is loaded, which the boot stops at
 * (src/overlay.c). The program must still link, so each such function has a stand-in here, which stops the program with
 * its name and what it is, and each such variable a definition, which the boot checks (stand_ins_check).
 *
 * The decompilation's tools/port_filelist.py lists the functions (STAND_INS, the set devboot): a new call into
 * overlay 3 or 5 in a boot file stops that tool, and then the link here, until it gets a stand-in. Each stand-in has the types of
 * the caller's declaration, so the debugger shows what the call passed.
 *
 * Compiled with the game's settings, so that the variables have the types that the decompilation's include/port_decls.h
 * gives them and the compiler checks the definitions against those declarations. */
#include "common.h"

#include "stand_ins.h"

/* Stops the program: overlay 1 has called a function of an overlay the developer boot does not have. */
_Noreturn static void stand_in_reached(const char *name, int overlay, const char *what) {
    port_fatal("%s: overlay %d's %s, which the developer boot does not have (step 16, phase %s); overlay 1 called it "
               "while overlay %d is loaded in slot 2",
               name, overlay, what, overlay == 3 ? "C" : "D", (int)port_loaded_overlay(PORT_SLOT_2));
}

/* ---- The entries of the second slot ----
 * Overlay 1 calls the first, second and third function of the overlay in slot 2 (func_800DA0B0_ovl1,
 * func_800DA26C_ovl1, func_800DAAE8_ovl1, which ask port_loaded_overlay). Overlay 3 or 5 is never loaded here. */

void func_80106760_ovl3(void) {
    stand_in_reached("func_80106760_ovl3", 3, "first entry (its set-up)");
}

void func_8010677C_ovl3(void) {
    stand_in_reached("func_8010677C_ovl3", 3, "second entry");
}

s32 func_80106798_ovl3(void) {
    stand_in_reached("func_80106798_ovl3", 3, "third entry (one frame)");
}

void func_80106760_ovl5(void) {
    stand_in_reached("func_80106760_ovl5", 5, "first entry (its set-up)");
}

void func_8010677C_ovl5(void) {
    stand_in_reached("func_8010677C_ovl5", 5, "second entry");
}

s32 func_80106798_ovl5(void) {
    stand_in_reached("func_80106798_ovl5", 5, "third entry (one frame)");
}

/* ---- Overlay 5, called by func_800E6EBC_ovl1 in the state that create-a-wrestler uses ---- */

void func_8010684C_ovl5(s32 wrestler) {
    (void)wrestler;
    stand_in_reached("func_8010684C_ovl5", 5, "function for each wrestler of create-a-wrestler's screen");
}

/* ---- Overlay 3, called by overlay 1 in the menus' states and screens ----
 * In brackets: the overlay 1 functions that call it (their names on wwf-no-mercy main). */

s8 func_801091F0_ovl3(void) {
    stand_in_reached("func_801091F0_ovl3", 3, "function (func_800E8F74_ovl1, func_800EA774_ovl1: the save menu)");
}

void func_80109238_ovl3(u8 *state) {
    (void)state;
    stand_in_reached("func_80109238_ovl3", 3, "function (func_800EBC40_ovl1, func_800ED28C_ovl1: a run's matches)");
}

u8 *func_8010AD64_ovl3(s32 index) {
    (void)index;
    stand_in_reached("func_8010AD64_ovl3", 3, "function (func_800EA474_ovl1: drawTwoCounts)");
}

s32 func_8010B254_ovl3(s32 a, s32 b, s32 c, s32 d) {
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    stand_in_reached("func_8010B254_ovl3", 3, "function (func_800E9CA0_ovl1: placeScreenWrestlers)");
}

void func_8010B428_ovl3(s32 slot, s32 index, s32 flags, s32 level) {
    (void)slot;
    (void)index;
    (void)flags;
    (void)level;
    stand_in_reached("func_8010B428_ovl3", 3, "function (func_800E9CA0_ovl1: placeScreenWrestlers)");
}

void func_8010B468_ovl3(s32 a, s32 b, s32 c, s32 d) {
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    stand_in_reached("func_8010B468_ovl3", 3, "function (func_800E9D48_ovl1: placeEntrantsOnScreen)");
}

void func_801100B4_ovl3(s32 value) {
    (void)value;
    stand_in_reached("func_801100B4_ovl3", 3, "function (func_800EA774_ovl1: the save menu)");
}

void func_80110FD0_ovl3(s32 a, s32 b) {
    (void)a;
    (void)b;
    stand_in_reached("func_80110FD0_ovl3", 3, "function (func_800E8F74_ovl1: finishPakAction)");
}

s32 func_80118064_ovl3(void) {
    stand_in_reached("func_80118064_ovl3", 3, "function (func_800EA774_ovl1: the save menu)");
}

void func_8011B9E8_ovl3(s32 wrestler, s32 a, s32 b) {
    (void)wrestler;
    (void)a;
    (void)b;
    stand_in_reached("func_8011B9E8_ovl3", 3, "function for each wrestler of a menu screen (func_800E6EBC_ovl1)");
}

void func_8012D2EC_ovl3(s32 value) {
    (void)value;
    stand_in_reached("func_8012D2EC_ovl3", 3, "function (func_800EA774_ovl1: the save menu)");
}

s32 func_8012E2F4_ovl3(s32 value) {
    (void)value;
    stand_in_reached("func_8012E2F4_ovl3", 3, "function (func_800E8F74_ovl1: finishPakAction)");
}

void func_8012E670_ovl3(s32 value) {
    (void)value;
    stand_in_reached("func_8012E670_ovl3", 3, "function (func_800EF478_ovl1: setupAttractDemo, which overlay 3 calls)");
}

s32 func_80130B38_ovl3(s32 ignored, u8 *entries) {
    (void)ignored;
    (void)entries;
    stand_in_reached("func_80130B38_ovl3", 3, "function (func_800EA774_ovl1: the save menu)");
}

void func_80133FBC_ovl3(void) {
    stand_in_reached("func_80133FBC_ovl3", 3, "function (func_800EEE28_ovl1: stepRun)");
}

void func_80135728_ovl3(s32 value) {
    (void)value;
    stand_in_reached("func_80135728_ovl3", 3, "function (func_800EE640_ovl1: setupRunMatch)");
}

void func_80135EE8_ovl3(void) {
    stand_in_reached("func_80135EE8_ovl3", 3, "function (func_800EF478_ovl1: setupAttractDemo, which overlay 3 calls)");
}

void func_80136CC8_ovl3(s32 value) {
    (void)value;
    stand_in_reached("func_80136CC8_ovl3", 3, "function (func_800EF478_ovl1: setupAttractDemo, which overlay 3 calls)");
}

void func_80137714_ovl3(s32 value) {
    (void)value;
    stand_in_reached("func_80137714_ovl3", 3, "function (func_800E8F74_ovl1: finishPakAction)");
}

s32 func_80138360_ovl3(void) {
    stand_in_reached("func_80138360_ovl3", 3, "function (func_800EE1F0_ovl1: findNextRunMatch)");
}

void func_801392F0_ovl3(void) {
    stand_in_reached("func_801392F0_ovl3", 3, "function (func_800E8F74_ovl1, func_800EA774_ovl1: the save menu)");
}

void func_80139DCC_ovl3(void) {
    stand_in_reached("func_80139DCC_ovl3", 3, "function (func_800E8F74_ovl1: finishPakAction)");
}

s32 func_8013B24C_ovl3(s32 a, s32 b, s32 c, s32 d, s32 e) {
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    (void)e;
    stand_in_reached("func_8013B24C_ovl3", 3, "function (func_800EA774_ovl1: the save menu)");
}

void func_8013BA38_ovl3(void) {
    stand_in_reached("func_8013BA38_ovl3", 3, "function (func_800E8F74_ovl1: finishPakAction)");
}

void func_8013CD50_ovl3(s32 value) {
    (void)value;
    stand_in_reached("func_8013CD50_ovl3", 3, "function (func_800E8F74_ovl1: finishPakAction)");
}

void func_801409E0_ovl3(s32 a, s32 b, s32 c) {
    (void)a;
    (void)b;
    (void)c;
    stand_in_reached("func_801409E0_ovl3", 3, "function (func_800EA774_ovl1: the save menu)");
}

void func_80141284_ovl3(void *record, s32 a, s32 b) {
    (void)record;
    (void)a;
    (void)b;
    stand_in_reached("func_80141284_ovl3", 3, "function (func_800E9C50_ovl1)");
}

void func_8014419C_ovl3(s32 value) {
    (void)value;
    stand_in_reached("func_8014419C_ovl3", 3, "function (func_800EA774_ovl1: the save menu)");
}

s32 func_80144FE0_ovl3(s16 arg0) {
    (void)arg0;
    stand_in_reached("func_80144FE0_ovl3", 3, "function (func_800EA774_ovl1: the save menu)");
}

void func_801453D4_ovl3(void) {
    stand_in_reached("func_801453D4_ovl3", 3, "function (func_800EA774_ovl1: the save menu)");
}

void func_80145FC4_ovl3(void *record) {
    (void)record;
    stand_in_reached("func_80145FC4_ovl3", 3, "function (func_800EA774_ovl1: the save menu)");
}

/* ---- Overlay 3's variables that overlay 1 names ----
 * On the N64 their addresses lie inside overlay 2's own memory (its picture cache D_80152750 and its frame bank
 * D_8015A750) while overlay 2 is loaded, so overlay 1's files call them by overlay 3's mark (port_decls.h, "Overlay 1:
 * the rest"). Overlay 1 reaches them only in the menus' states (inferred: the decompilation's wave B2 notes). Here they
 * start as zeros and must stay so while the boot runs: stand_ins_check stops the program when one does not. */

s16 D_801581C0_ovl3;
s8 D_801581E8_ovl3;
s32 D_801582C8_ovl3[0x18];
s16 D_8015832C_ovl3;
u16 D_801595B2_ovl3;
MenuList D_80159F68_ovl3;
u16 D_8015A932_ovl3;
u8 *D_8015ACE4_ovl3;
s32 D_8015B9E0_ovl3;

/* Overlay 2's objects that hold these addresses on the N64 (port/game_vars_devboot.tsv). */
#define PICTURE_CACHE "overlay 2's picture cache D_80152750"
#define FRAME_BANK "overlay 2's frame bank D_8015A750"

/* Stops the program with the name if any byte of the variable is not 0. owner: what the N64 has at that address while
 * overlay 2 is loaded. */
static void check_untouched(const char *name, const void *variable, u32 bytes, const char *owner) {
    const u8 *byte = variable;
    u32 i;

    for (i = 0; i < bytes; i++) {
        if (byte[i] != 0) {
            port_fatal("%s, overlay 3's variable, was written at +0x%X while overlay %d is loaded in slot 2: on the "
                       "N64 that memory belongs to the overlay in slot 2 (%s). The game reached code of the menus "
                       "(overlay 3), which the developer boot does not have",
                       name, (unsigned)i, (int)port_loaded_overlay(PORT_SLOT_2), owner);
        }
    }
}

void stand_ins_check(void) {
    check_untouched("D_801581C0_ovl3", &D_801581C0_ovl3, sizeof(D_801581C0_ovl3), PICTURE_CACHE);
    check_untouched("D_801581E8_ovl3", &D_801581E8_ovl3, sizeof(D_801581E8_ovl3), PICTURE_CACHE);
    check_untouched("D_801582C8_ovl3", D_801582C8_ovl3, sizeof(D_801582C8_ovl3), PICTURE_CACHE);
    check_untouched("D_8015832C_ovl3", &D_8015832C_ovl3, sizeof(D_8015832C_ovl3), PICTURE_CACHE);
    check_untouched("D_801595B2_ovl3", &D_801595B2_ovl3, sizeof(D_801595B2_ovl3), PICTURE_CACHE);
    check_untouched("D_80159F68_ovl3", &D_80159F68_ovl3, sizeof(D_80159F68_ovl3), PICTURE_CACHE);
    check_untouched("D_8015A932_ovl3", &D_8015A932_ovl3, sizeof(D_8015A932_ovl3), FRAME_BANK);
    check_untouched("D_8015ACE4_ovl3", &D_8015ACE4_ovl3, sizeof(D_8015ACE4_ovl3), FRAME_BANK);
    check_untouched("D_8015B9E0_ovl3", &D_8015B9E0_ovl3, sizeof(D_8015B9E0_ovl3), FRAME_BANK);
}
