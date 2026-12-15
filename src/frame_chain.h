// One picture from a frame's graphics tasks. The game splits each frame into several tasks (about five in a match),
// each with a display list of its own, which the N64 draws one after another into the same frame buffer. Fast3D draws a
// whole picture from one display list and clears the picture before each list that it is given. So the tasks' lists are
// chained into one. C++ only; it uses LibUltraShip's Gfx (16-byte commands).
#ifndef FM_FRAME_CHAIN_H
#define FM_FRAME_CHAIN_H

#include <cstdint>
#include <vector>

#include "libultraship/libultraship.h"

namespace fm {

class FrameChain {
  public:
    // Adds one task's display list: count commands, the last one G_ENDDL. The commands are copied, because the game
    // builds all its tasks in two buffers that it uses in turn. What the commands point at is not copied: it must stay
    // as it is until the picture is drawn. (The game's does: src/dev/match_window.cpp says why.)
    void Add(const void* commands, uint32_t count);

    // How many tasks have been added since Clear.
    uint32_t Tasks() const {
        return mTasks;
    }

    // The frame's display list, with its G_ENDDL; valid until the next Add or Clear.
    Gfx* List();

    // Begins the next frame.
    void Clear();

  private:
    std::vector<Gfx> mCommands;
    uint32_t mTasks = 0;
    bool mEnded = false; // the last command is List's G_ENDDL
};

} // namespace fm

#endif
