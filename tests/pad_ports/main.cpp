// Checks the game pads and the keyboard on the controller ports (src/pad_ports.h, src/context.cpp) with SDL's virtual
// pads, which SDL makes up in memory, so no real pad is needed.
//
// test_pad_ports: how the pads are given ports, without a window:
// - two pads: the first plays controller 1, the second controller 2, and only those; both are plugged in;
// - only the pad that can rumble gives its controller a Rumble Pak;
// - the first pad taken out: controller 2 keeps its pad, and controller 1 (the keyboard's) stays plugged in;
// - three pads plugged in then: the first takes the free controller 1, the next ones 3 and 4;
// - a fifth pad stays on controller 1, as LibUltraShip has it.
//
// test_pad_ports window: LibUltraShip started as the programs start it (src/context.cpp), with a window (SDL's
// offscreen driver will do), two pads that can rumble and one that cannot, and a settings file of its own,
// pad_ports.cfg.json beside the test, which holds the mappings of an older build: the port's first keyboard layout
// (I for C up, U for L, O for R) and a change of the user's (X for A), with that layout's number (1) in
// gControllerDefaults:
// - the old mappings are dropped once, and the user's keyboard and gamepad layouts (docs/GAME_CODE.md) apply: each key
//   and each pad button or stick gives the game its N64 button or stick (ReadPads), on the pad's own controller; the
//   settings file then holds the current number, so that the next start keeps what the user changes from then on;
// - the rumble of controller 1 and controller 2 reaches their own pads, and stops;
// - the game's Rumble Pak (src/game_sdk.c): osMotorInit finds a pak on the controllers whose pad can rumble, and
//   __osMotorAccess starts and stops that pad; a pad taken out stops.
//
// test_pad_ports window lus-file: the same, with a settings file of a build that had no defaults of its own: only
// LibUltraShip's mapping of X for A, and no number. It is dropped too.
// test_pad_ports window kept: a settings file that holds the current number and a change of the user's (X for A):
// the change is kept, and the key that the defaults give A (H) gives nothing.
//
// The controls, which must fail:
//   test_pad_ports unrouted          the pads are not given ports: "FAILED: two pads: controller 2 reads the second
//                                    pad"
//   test_pad_ports window old-file   the old settings file says that it has the current defaults already: "FAILED:
//                                    the keyboard's defaults"
//   test_pad_ports window kept-old   the user's change is in a file with the older number: "FAILED: the user's own
//                                    mapping is kept"
//   test_pad_ports window wrong-port the rumble of controller 2 is asked of controller 1: "FAILED: the rumble of
//                                    controller 2"
// Prints what failed and ends with code 1; 0 when all is right; 77 when there is no screen for the window.
// Adapted in part from Turnbuckle Dive's tests/pad_ports/main.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include <SDL3/SDL.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "context.h"
#include "game_sdk.h"
#include "pad_ports.h"
#include "libultraship/controller/controldeck/ControlDeck.h"
#include "ship/core/Context.h"
#include "ship/controller/physicaldevice/ConnectedPhysicalDeviceManager.h"

namespace {

int gFailures = 0;
std::string gControl;

void Expect(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what.c_str());
        gFailures++;
    }
}

// The last rumble each virtual pad was asked for: low and high frequency, 0 to 0xFFFF. SDL may ask from a thread of
// its own.
struct RumbleSeen {
    std::atomic<int> calls{ 0 };
    std::atomic<unsigned> low{ 0 };
    std::atomic<unsigned> high{ 0 };
};
RumbleSeen gRumble[3];

bool RumbleCallback(void* user, Uint16 low, Uint16 high) {
    auto* seen = static_cast<RumbleSeen*>(user);

    seen->low = low;
    seen->high = high;
    seen->calls++;
    return true;
}

SDL_JoystickID AttachPad(const char* name, RumbleSeen* rumble) {
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = name;
    if (rumble != nullptr) {
        desc.Rumble = RumbleCallback;
        desc.userdata = rumble;
    }
    SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    if (id == 0) {
        std::printf("FAILED: SDL could not make the virtual pad %s: %s\n", name, SDL_GetError());
        gFailures++;
    }
    return id;
}

// Whether port `port` reads exactly the pads `pads` (SDL's numbers).
bool PortReads(Ship::ConnectedPhysicalDeviceManager& devices, int port, std::initializer_list<SDL_JoystickID> pads) {
    auto reads = devices.GetConnectedSDLGamepadsForPort(static_cast<uint8_t>(port));
    if (reads.size() != pads.size()) {
        return false;
    }
    for (SDL_JoystickID pad : pads) {
        if (!reads.contains(pad)) {
            return false;
        }
    }
    return true;
}

unsigned Route(Ship::ConnectedPhysicalDeviceManager& devices) {
    return gControl == "unrouted" ? 0x1u : fm::RoutePads(devices);
}

int TestRouting() {
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        std::printf("FAILED: SDL's game pad part did not start: %s\n", SDL_GetError());
        return 1;
    }
    {
        Ship::ConnectedPhysicalDeviceManager devices;

        SDL_JoystickID a = AttachPad("pad A", &gRumble[0]);
        SDL_JoystickID b = AttachPad("pad B", nullptr);
        devices.RefreshConnectedSDLGamepads();
        unsigned plugged = Route(devices);
        Expect(plugged == 0x3, "two pads: controllers 1 and 2 are plugged in");
        Expect(PortReads(devices, 0, { a }), "two pads: controller 1 reads the first pad only");
        Expect(PortReads(devices, 1, { b }), "two pads: controller 2 reads the second pad only");
        Expect(PortReads(devices, 2, {}) && PortReads(devices, 3, {}), "two pads: controllers 3 and 4 read none");
        Expect(fm::RumblePorts(devices) == 0x1, "two pads: only controller 1's pad can rumble");

        SDL_DetachVirtualJoystick(a);
        devices.RefreshConnectedSDLGamepads();
        plugged = Route(devices);
        Expect(plugged == 0x3, "first pad out: controller 1 (the keyboard's) and controller 2 stay plugged in");
        Expect(PortReads(devices, 0, {}), "first pad out: controller 1 reads no pad");
        Expect(PortReads(devices, 1, { b }), "first pad out: controller 2 keeps its pad");
        Expect(fm::RumblePorts(devices) == 0, "first pad out: no Rumble Pak");

        SDL_JoystickID c = AttachPad("pad C", nullptr);
        SDL_JoystickID d = AttachPad("pad D", nullptr);
        SDL_JoystickID e = AttachPad("pad E", &gRumble[1]);
        devices.RefreshConnectedSDLGamepads();
        plugged = Route(devices);
        Expect(plugged == 0xF, "four pads: all four controllers are plugged in");
        Expect(PortReads(devices, 0, { c }), "four pads: the next pad takes the free controller 1");
        Expect(PortReads(devices, 2, { d }) && PortReads(devices, 3, { e }), "four pads: the others take 3 and 4");
        Expect(fm::RumblePorts(devices) == 0x8, "four pads: controller 4's pad can rumble");

        SDL_JoystickID f = AttachPad("pad F", nullptr);
        devices.RefreshConnectedSDLGamepads();
        plugged = Route(devices);
        Expect(plugged == 0xF, "five pads: still four controllers");
        Expect(PortReads(devices, 0, { c, f }), "five pads: the fifth plays controller 1 too");

        for (SDL_JoystickID pad : { b, c, d, e, f }) {
            SDL_DetachVirtualJoystick(pad);
        }
        devices.RefreshConnectedSDLGamepads();
    }
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    return 0;
}

// ---- With a window ----

std::shared_ptr<LUS::ControlDeck> gDeck;

// The four pads as the game would get them now.
void Read(GamePad pads[4]) {
    SDL_UpdateJoysticks();
    fm::ReadPads(*gDeck, pads);
}

std::string Describe(const GamePad pads[4]) {
    char text[160];
    std::snprintf(text, sizeof(text), "%04X %d,%d | %04X %d,%d | %04X | %04X", pads[0].buttons, pads[0].stick_x,
                  pads[0].stick_y, pads[1].buttons, pads[1].stick_x, pads[1].stick_y, pads[2].buttons,
                  pads[3].buttons);
    return text;
}

// A key held: controller 1 alone gets `buttons`, and a stick that leans as `x` and `y` say (-1, 0 or 1).
void ExpectKey(Ship::KbScancode key, const char* name, uint16_t buttons, int x, int y) {
    GamePad pads[4];

    gDeck->ProcessKeyboardEvent(Ship::LUS_KB_EVENT_KEY_DOWN, key);
    Read(pads);
    gDeck->ProcessKeyboardEvent(Ship::LUS_KB_EVENT_KEY_UP, key);
    const bool stick = (x == 0 ? pads[0].stick_x == 0 : x * pads[0].stick_x > 40) &&
                       (y == 0 ? pads[0].stick_y == 0 : y * pads[0].stick_y > 40);
    const bool others = pads[1].buttons == 0 && pads[2].buttons == 0 && pads[3].buttons == 0;
    Expect(pads[0].buttons == buttons && stick && others,
           std::string("the keyboard's defaults: ") + name + " gives " + Describe(pads));
}

// A button of the virtual pad `joystick` held, or an axis at `value`: controller `port` alone gets `buttons` and a
// stick that leans as `x` and `y` say.
void ExpectPad(SDL_Joystick* joystick, int port, bool axis, int which, int16_t value, const char* name,
               uint16_t buttons, int x, int y) {
    GamePad pads[4];

    if (axis) {
        SDL_SetJoystickVirtualAxis(joystick, which, value);
    } else {
        SDL_SetJoystickVirtualButton(joystick, which, true);
    }
    Read(pads);
    if (axis) {
        // A virtual pad's triggers rest at the axis' lowest value (SDL_AttachVirtualJoystick), its sticks at 0.
        const bool trigger = which == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || which == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
        SDL_SetJoystickVirtualAxis(joystick, which, trigger ? SDL_JOYSTICK_AXIS_MIN : 0);
    } else {
        SDL_SetJoystickVirtualButton(joystick, which, false);
    }
    bool ok = true;
    for (int i = 0; i < 4; i++) {
        const int sx = i == port ? x : 0;
        const int sy = i == port ? y : 0;
        ok = ok && pads[i].buttons == (i == port ? buttons : 0) &&
             (sx == 0 ? pads[i].stick_x == 0 : sx * pads[i].stick_x > 40) &&
             (sy == 0 ? pads[i].stick_y == 0 : sy * pads[i].stick_y > 40);
    }
    Expect(ok, "the gamepad's defaults on controller " + std::to_string(port + 1) + ": " + name + " gives " +
                   Describe(pads));
}

// Whether virtual pad `pad` rumbles now (it was asked for a rumble after `before` calls).
bool Rumbles(int pad, int before) {
    return gRumble[pad].calls > before && (gRumble[pad].low != 0 || gRumble[pad].high != 0);
}
bool Still(int pad, int before) {
    return gRumble[pad].calls > before && gRumble[pad].low == 0 && gRumble[pad].high == 0;
}

void RumblePad(int channel, int on) {
    fm::Rumble(*gDeck, channel, on != 0);
}

// The number of the current defaults (kControllerDefaultsVersion in src/context.cpp).
constexpr int kDefaultsNow = 2;

// The name of a mapping of a key (LibUltraShip's scancode) to an N64 button (its bit) on controller 1.
std::string KeyId(unsigned bit, int scancode) {
    return "P0-B" + std::to_string(bit) + "-KB" + std::to_string(scancode);
}

// That mapping, as LibUltraShip's settings file keeps it.
std::string KeyMapping(unsigned bit, int scancode) {
    return "\"" + KeyId(bit, scancode) + "\": {\"Bitmask\": " + std::to_string(bit) +
           ", \"ButtonMappingClass\": \"KeyboardKeyToButtonMapping\", \"KeyboardScancode\": " +
           std::to_string(scancode) + "}";
}

// Writes the settings file that the test starts from: `number` in gControllerDefaults (none if below 0) and controller
// 1's keyboard mappings, each an N64 button's bit and a scancode.
void WriteSettings(const std::string& path, int number, const std::vector<std::pair<unsigned, int>>& keys) {
    std::string mappings;
    std::string buttons;
    for (const auto& [bit, scancode] : keys) {
        mappings += (mappings.empty() ? "" : ", ") + KeyMapping(bit, scancode);
        buttons += (buttons.empty() ? "" : ", ") + std::string("\"") + std::to_string(bit) + "ButtonMappingIds\": \"" +
                   KeyId(bit, scancode) + ",\"";
    }
    std::ofstream file(path, std::ios::trunc);
    file << "{\"CVars\": {";
    if (number >= 0) {
        file << "\"gControllerDefaults\": " << number << ", ";
    }
    file << "\"gControllers\": {\"ButtonMappings\": {" << mappings << "}, \"Port1\": {\"Buttons\": {" << buttons
         << "}, \"HasConfig\": 1}}}}\n";
}

// The number in the settings file's gControllerDefaults, or -1.
int SettingsNumber(const std::string& path) {
    std::ifstream file(path);
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const std::string key = "\"gControllerDefaults\":";
    const size_t at = text.find(key);

    return at == std::string::npos ? -1 : std::atoi(text.c_str() + at + key.size());
}

// Every key and pad input of the default layouts (docs/GAME_CODE.md): the keyboard on controller 1, and the pads of
// `joysticks` on controllers 1 and 2.
void ExpectDefaults(SDL_Joystick* const joysticks[3]) {
    // The keyboard plays controller 1. X was A, and I, U and O were C up, L and R, in the old settings file.
    ExpectKey(Ship::LUS_KB_X, "X", 0, 0, 0);
    ExpectKey(Ship::LUS_KB_H, "H", 0x8000, 0, 0);
    ExpectKey(Ship::LUS_KB_Y, "Y", 0x4000, 0, 0);
    ExpectKey(Ship::LUS_KB_T, "T", 0x0020, 0, 0);
    ExpectKey(Ship::LUS_KB_I, "I", 0x0010, 0, 0);
    ExpectKey(Ship::LUS_KB_Z, "Z", 0x2000, 0, 0);
    ExpectKey(Ship::LUS_KB_SPACE, "Space", 0x1000, 0, 0);
    ExpectKey(Ship::LUS_KB_U, "U", 0x0008, 0, 0);
    ExpectKey(Ship::LUS_KB_G, "G", 0x0002, 0, 0);
    ExpectKey(Ship::LUS_KB_J, "J", 0x0004, 0, 0);
    ExpectKey(Ship::LUS_KB_K, "K", 0x0001, 0, 0);
    ExpectKey(Ship::LUS_KB_O, "O", 0, 0, 0);
    ExpectKey(Ship::LUS_KB_L, "L", 0, 0, 0);
    ExpectKey(Ship::LUS_KB_W, "W", 0x0800, 0, 0);
    ExpectKey(Ship::LUS_KB_A, "A", 0x0200, 0, 0);
    ExpectKey(Ship::LUS_KB_S, "S", 0x0400, 0, 0);
    ExpectKey(Ship::LUS_KB_D, "D", 0x0100, 0, 0);
    ExpectKey(Ship::LUS_KB_ARROWKEY_UP, "up", 0, 0, 1);
    ExpectKey(Ship::LUS_KB_ARROWKEY_DOWN, "down", 0, 0, -1);
    ExpectKey(Ship::LUS_KB_ARROWKEY_LEFT, "left", 0, -1, 0);
    ExpectKey(Ship::LUS_KB_ARROWKEY_RIGHT, "right", 0, 1, 0);

    // The pads, by an Xbox pad's names, on controllers 1 and 2 (controller 2's mappings are the ones the program
    // gives controllers 2 to 4).
    for (int port = 0; port < 2; port++) {
        SDL_Joystick* pad = joysticks[port];
        const int16_t full = 32767;
        const int16_t back = -32768;

        ExpectPad(pad, port, false, SDL_GAMEPAD_BUTTON_SOUTH, 0, "A", 0x8000, 0, 0);
        ExpectPad(pad, port, false, SDL_GAMEPAD_BUTTON_WEST, 0, "X", 0x4000, 0, 0);
        ExpectPad(pad, port, false, SDL_GAMEPAD_BUTTON_EAST, 0, "B", 0x0004, 0, 0);
        ExpectPad(pad, port, false, SDL_GAMEPAD_BUTTON_NORTH, 0, "Y", 0x0008, 0, 0);
        ExpectPad(pad, port, false, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 0, "LB", 0x0002, 0, 0);
        ExpectPad(pad, port, false, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 0, "RB", 0x0001, 0, 0);
        ExpectPad(pad, port, false, SDL_GAMEPAD_BUTTON_START, 0, "Menu", 0x1000, 0, 0);
        ExpectPad(pad, port, false, SDL_GAMEPAD_BUTTON_BACK, 0, "View", 0x2000, 0, 0);
        ExpectPad(pad, port, false, SDL_GAMEPAD_BUTTON_DPAD_UP, 0, "d-pad up", 0x0800, 0, 0);
        ExpectPad(pad, port, false, SDL_GAMEPAD_BUTTON_DPAD_DOWN, 0, "d-pad down", 0x0400, 0, 0);
        ExpectPad(pad, port, false, SDL_GAMEPAD_BUTTON_DPAD_LEFT, 0, "d-pad left", 0x0200, 0, 0);
        ExpectPad(pad, port, false, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 0, "d-pad right", 0x0100, 0, 0);
        ExpectPad(pad, port, true, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, full, "LT", 0x0020, 0, 0);
        ExpectPad(pad, port, true, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, full, "RT", 0x0010, 0, 0);
        ExpectPad(pad, port, true, SDL_GAMEPAD_AXIS_LEFTY, back, "left stick up", 0x0800, 0, 0);
        ExpectPad(pad, port, true, SDL_GAMEPAD_AXIS_LEFTY, full, "left stick down", 0x0400, 0, 0);
        ExpectPad(pad, port, true, SDL_GAMEPAD_AXIS_LEFTX, back, "left stick left", 0x0200, 0, 0);
        ExpectPad(pad, port, true, SDL_GAMEPAD_AXIS_LEFTX, full, "left stick right", 0x0100, 0, 0);
        ExpectPad(pad, port, true, SDL_GAMEPAD_AXIS_RIGHTY, back, "right stick up", 0, 0, 1);
        ExpectPad(pad, port, true, SDL_GAMEPAD_AXIS_RIGHTY, full, "right stick down", 0, 0, -1);
        ExpectPad(pad, port, true, SDL_GAMEPAD_AXIS_RIGHTX, back, "right stick left", 0, -1, 0);
        ExpectPad(pad, port, true, SDL_GAMEPAD_AXIS_RIGHTX, full, "right stick right", 0, 1, 0);
    }

}

// The rumble of controllers 1 and 2 and the game's Rumble Pak, with the pads that TestWindow plugged in.
void ExpectRumble(Ship::ConnectedPhysicalDeviceManager& devices, unsigned plugged) {
    // The rumble of each controller reaches its own pad.
    int before[2] = { gRumble[0].calls, gRumble[1].calls };
    fm::Rumble(*gDeck, 0, true);
    Expect(Rumbles(0, before[0]) && gRumble[1].calls == before[1], "the rumble of controller 1 reaches its pad only");
    before[0] = gRumble[0].calls;
    fm::Rumble(*gDeck, 0, false);
    Expect(Still(0, before[0]), "controller 1's rumble stops");
    before[0] = gRumble[0].calls;
    before[1] = gRumble[1].calls;
    fm::Rumble(*gDeck, gControl == "wrong-port" ? 0 : 1, true);
    Expect(Rumbles(1, before[1]) && gRumble[0].calls == before[0], "the rumble of controller 2 reaches its pad only");
    before[1] = gRumble[1].calls;
    fm::StopRumble(*gDeck);
    Expect(Still(1, before[1]), "StopRumble stops controller 2's rumble");

    // The game's Rumble Pak: called here on the program's thread, as when the game is not running.
    uint8_t paks[4][0x68] = {};
    game_sdk_set_plugged(plugged);
    game_sdk_set_rumble_paks(fm::RumblePorts(devices) & plugged);
    game_sdk_set_rumble(RumblePad);
    Expect(func_800399D4(nullptr, paks[0], 0) == 0 && func_800399D4(nullptr, paks[1], 1) == 0 &&
               func_800399D4(nullptr, paks[2], 2) == 1,
           "osMotorInit finds a Rumble Pak on controllers 1 and 2 only");
    before[0] = gRumble[0].calls;
    Expect(func_80039890(paks[0], 1) == 0 && Rumbles(0, before[0]), "__osMotorAccess starts controller 1's pad");
    before[0] = gRumble[0].calls;
    Expect(func_80039890(paks[0], 0) == 0 && Still(0, before[0]), "__osMotorAccess stops controller 1's pad");
    before[1] = gRumble[1].calls;
    Expect(func_80039890(paks[1], 1) == 0 && Rumbles(1, before[1]), "__osMotorAccess starts controller 2's pad");
    before[1] = gRumble[1].calls;
    game_sdk_set_plugged(0x5); // controller 2's pad taken out, as RoutePads would then say
    Expect(Still(1, before[1]), "a pad taken out stops rumbling");
    Expect(func_80039890(paks[1], 0) == 4, "its pak does not answer any more");
    game_sdk_set_rumble_paks(0);
    game_sdk_set_rumble(nullptr);
    game_sdk_set_plugged(0xF);
}

int TestWindow(const std::string& file) {
    const std::string settings = Ship::Context::GetPathRelativeToAppDirectory("pad_ports.cfg.json");
    // X (45) for A, as the user may have changed it; the first layout's I (23) for C up, U (22) for L, O (24) for R.
    const std::vector<std::pair<unsigned, int>> userX = { { 0x8000, 45 } };
    const std::vector<std::pair<unsigned, int>> firstLayout = { { 0x8000, 45 }, { 0x0008, 23 }, { 0x0020, 22 },
                                                                { 0x0010, 24 } };
    if (file == "kept") {
        WriteSettings(settings, gControl == "kept-old" ? 1 : kDefaultsNow, userX);
    } else if (file == "lus-file") {
        WriteSettings(settings, -1, userX);
    } else {
        WriteSettings(settings, gControl == "old-file" ? kDefaultsNow : 1, firstLayout);
    }
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        std::printf("FAILED: SDL's game pad part did not start: %s\n", SDL_GetError());
        return 1;
    }
    SDL_JoystickID a = AttachPad("pad A", &gRumble[0]);
    SDL_JoystickID b = AttachPad("pad B", &gRumble[1]);
    SDL_JoystickID c = AttachPad("pad C", nullptr);
    SDL_Joystick* joysticks[3] = { SDL_OpenJoystick(a), SDL_OpenJoystick(b), SDL_OpenJoystick(c) };

    fm::LibUltraShip lus = fm::StartLibUltraShip("pad_ports", false);
    if (lus.window == nullptr) {
        for (SDL_Joystick* joystick : joysticks) {
            SDL_CloseJoystick(joystick);
        }
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        if (lus.noScreen) {
            std::printf("pad_ports: skipped, no screen for the window\n");
            return 77;
        }
        std::printf("FAILED: LibUltraShip did not start\n");
        return 1;
    }
    gDeck = lus.ctx->GetChildren().GetFirst<LUS::ControlDeck>();
    auto devices = gDeck->GetConnectedPhysicalDeviceManager();
    const unsigned plugged = fm::RoutePads(*devices);
    Expect(plugged == 0x7, "three pads: controllers 1 to 3 are plugged in");
    Expect(PortReads(*devices, 0, { a }) && PortReads(*devices, 1, { b }) && PortReads(*devices, 2, { c }),
           "each pad plays a controller of its own");
    Expect(fm::RumblePorts(*devices) == 0x3, "the pads of controllers 1 and 2 can rumble");

    GamePad pads[4];
    Read(pads);
    Expect(Describe(pads) == "0000 0,0 | 0000 0,0 | 0000 | 0000", "nothing pressed: " + Describe(pads));
    Expect(SettingsNumber(settings) == kDefaultsNow,
           "the settings file holds the current defaults' number: " + std::to_string(SettingsNumber(settings)));

    if (file == "kept") {
        // The user's own change stays; the defaults are not put back over it.
        GamePad x[4];
        gDeck->ProcessKeyboardEvent(Ship::LUS_KB_EVENT_KEY_DOWN, Ship::LUS_KB_X);
        Read(x);
        gDeck->ProcessKeyboardEvent(Ship::LUS_KB_EVENT_KEY_UP, Ship::LUS_KB_X);
        GamePad h[4];
        gDeck->ProcessKeyboardEvent(Ship::LUS_KB_EVENT_KEY_DOWN, Ship::LUS_KB_H);
        Read(h);
        gDeck->ProcessKeyboardEvent(Ship::LUS_KB_EVENT_KEY_UP, Ship::LUS_KB_H);
        Expect(x[0].buttons == 0x8000 && h[0].buttons == 0,
               "the user's own mapping is kept: X gives " + Describe(x) + ", H gives " + Describe(h));
    } else {
        // (The user's file of the test above has no rumble mappings, which these checks need.)
        ExpectDefaults(joysticks);
        ExpectRumble(*devices, plugged);
    }

    gDeck = nullptr;
    fm::StopLibUltraShip(&lus);
    for (SDL_Joystick* joystick : joysticks) {
        SDL_CloseJoystick(joystick);
    }
    for (SDL_JoystickID pad : { a, b, c }) {
        SDL_DetachVirtualJoystick(pad);
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    const bool window = argc >= 2 && std::strcmp(argv[1], "window") == 0;
    int at = window ? 2 : 1;
    // The settings file that the window test starts from (see the top of this file): an older build's by default.
    std::string file;
    if (window && argc > at && (std::strcmp(argv[at], "lus-file") == 0 || std::strcmp(argv[at], "kept") == 0)) {
        file = argv[at++];
    }
    if (argc > at) {
        gControl = argv[at++];
    }
    std::vector<std::string> controls = { "", "unrouted" };
    if (window) {
        controls = { "", "old-file", "wrong-port" };
        if (file == "kept") {
            controls = { "", "kept-old" };
        } else if (file == "lus-file") {
            controls = { "" };
        }
    }
    bool known = false;
    for (const std::string& control : controls) {
        known = known || control == gControl;
    }
    if (!known || argc > at) {
        std::fprintf(stderr, "usage: test_pad_ports [unrouted] | test_pad_ports window [old-file | wrong-port] |\n"
                             "       test_pad_ports window lus-file | test_pad_ports window kept [kept-old]\n");
        return 2;
    }
    const int code = window ? TestWindow(file) : TestRouting();
    if (code != 0) {
        return code;
    }
    if (gFailures == 0) {
        std::printf("pad_ports: all checks passed\n");
    }
    return gFailures == 0 ? 0 : 1;
}
