// The game pads and the keyboard on the N64's four controller ports, as the other LibUltraShip ports give them
// (docs/GAME_CODE.md, "Playing with a game pad or the keyboard"). LibUltraShip shows every game pad to controller 1 and
// hides it from controllers 2 to 4, which suits a game for one player; No Mercy takes four. So each pad gets a port of
// its own, in the order the pads were plugged in: the first pad controller 1 (with the keyboard), the second
// controller 2, and so on. A pad keeps its port while it stays plugged in, and one plugged in later takes the lowest
// free port. A fifth pad stays on controller 1, as LibUltraShip has it. The player can still change which pads a port
// reads in F1, Settings, Input Editor. C++ only.
// Adapted from Turnbuckle Dive's src/pad_ports.h (MIT, Copyright (c) 2026 soulsdweeb212).
#ifndef FM_PAD_PORTS_H
#define FM_PAD_PORTS_H

#include "game_sdk.h"

namespace Ship {
class ConnectedPhysicalDeviceManager;
class ControlDeck;
} // namespace Ship

namespace fm {

// Gives each newly plugged-in pad its port, and forgets the pads taken out. Call it once a frame, before the pads are
// read; `devices` is the control deck's (GetConnectedPhysicalDeviceManager). Returns which controllers are plugged in:
// bit n for controller n + 1. Controller 1 always is (the keyboard). tests/pad_ports checks it with SDL's virtual pads.
unsigned RoutePads(Ship::ConnectedPhysicalDeviceManager& devices);

// Which controllers have a pad that can rumble (bit n for controller n + 1): those have a Rumble Pak for the game.
unsigned RumblePorts(Ship::ConnectedPhysicalDeviceManager& devices);

// The four controllers' buttons and sticks as the control deck maps them (the keyboard and the game pads), in the
// game's form. LibUltraShip writes its own pad records, which are larger than the game's (OSContPad, 20 bytes for
// the game's 6), for every port it has: it writes them into an array of its own size here, which is then copied.
void ReadPads(Ship::ControlDeck& deck, GamePad pads[4]);

// Starts or stops controller `port`'s rumble (0 to 3), on the pads its rumble setting names (F1, Settings, Input
// Editor). StopRumble stops all four, as the program ends: SDL could otherwise leave a pad rumbling.
void Rumble(Ship::ControlDeck& deck, int port, bool on);
void StopRumble(Ship::ControlDeck& deck);

} // namespace fm

#endif
