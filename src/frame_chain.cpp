#include "frame_chain.h"

namespace fm {

// A task's list stands here without its G_ENDDL, which would end the picture after the first task. Each task of the
// game sets its segments, its texture, geometry and other modes and its scissor again at its start (the game's
// func_80002BB4 and the list in segment 1), as the N64 starts each one with a new RSP program: so nothing has to be put
// back between two tasks.
void FrameChain::Add(const void* commands, uint32_t count) {
    const Gfx* list = static_cast<const Gfx*>(commands);

    if (mEnded) {
        mCommands.pop_back();
        mEnded = false;
    }
    if (count > 0) {
        mCommands.insert(mCommands.end(), list, list + (count - 1));
    }
    mTasks++;
}

Gfx* FrameChain::List() {
    if (!mEnded) {
        Gfx end;

        end.words.w0 = (uintptr_t)(uint8_t)G_ENDDL << 24;
        end.words.w1 = 0;
        mCommands.push_back(end);
        mEnded = true;
    }
    return mCommands.data();
}

void FrameChain::Clear() {
    mCommands.clear();
    mEnded = false;
    mTasks = 0;
}

} // namespace fm
