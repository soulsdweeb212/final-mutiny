// frame_chain: one display list from the tasks of a frame (src/frame_chain.h), with lists of the test's own. It needs
// no ROM, no game code and no window. Like the game, the test builds its tasks in two buffers in turn, so the third one
// is written over the first. It walks the chained list as Fast3D runs it and checks that every command of every task
// comes once, in order, that the list ends once, and that a frame leaves nothing in the next one. Last comes a task
// whose list branches back to its start, so that the chained list never ends: the walk must stop and say so, where it
// says for the frames before that their lists end.
//
// frame_chain FAULT plants a fault, which the test must report:
//     late    the tasks' commands are taken when the frame is drawn, not when each task comes
//     no-clear  the next frame begins without Clear
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "frame.h"
#include "frame_chain.h"

namespace {

bool sFailed = false;

void Check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    sFailed = sFailed || !ok;
}

Gfx Command(uint32_t w0, uint32_t w1) {
    Gfx command;

    command.words.w0 = w0;
    command.words.w1 = w1;
    return command;
}

constexpr uint32_t kTasks = 5;
constexpr uint32_t kCommands = 7; // of each task, its G_ENDDL included
constexpr uint32_t kEndDl = 0xDF000000;
constexpr uint32_t kPrimColour = 0xFA000000;
constexpr uint32_t kBranch = 0xDE010000; // G_DL that goes on in the list it names and does not come back

// Builds a frame's tasks and chains them. Each command's second word says which one it is.
void AddFrame(fm::FrameChain* chain, uint32_t number, bool late) {
    static Gfx buffers[2][kCommands];

    for (uint32_t task = 0; task < kTasks; task++) {
        Gfx* list = buffers[task % 2];

        for (uint32_t i = 0; i + 1 < kCommands; i++) {
            list[i] = Command(kPrimColour, number * 10000 + task * 100 + i);
        }
        list[kCommands - 1] = Command(kEndDl, 0);
        if (!late) {
            chain->Add(list, kCommands);
        }
    }
    for (uint32_t task = 0; late && task < kTasks; task++) {
        chain->Add(buffers[task % 2], kCommands);
    }
}

// The second words of the frame's commands in the order that Fast3D runs them, without its G_ENDDL. A list that does
// not end gives none.
std::vector<uint32_t> Walk(fm::FrameChain* chain, uint32_t* ends) {
    std::vector<uint32_t> words;

    *ends = 0;
    bool ended = fm::WalkDisplayList(chain->List(), [&](const fm::DisplayListStep& step) {
        if (step.cmd->words.w0 == kEndDl) {
            ++*ends;
        } else {
            words.push_back((uint32_t)step.cmd->words.w1);
        }
    });
    return ended ? words : std::vector<uint32_t>();
}

std::vector<uint32_t> Expected(uint32_t number) {
    std::vector<uint32_t> words;

    for (uint32_t task = 0; task < kTasks; task++) {
        for (uint32_t i = 0; i + 1 < kCommands; i++) {
            words.push_back(number * 10000 + task * 100 + i);
        }
    }
    return words;
}

} // namespace

int main(int argc, char** argv) {
    const bool late = argc > 1 && std::strcmp(argv[1], "late") == 0;
    const bool noClear = argc > 1 && std::strcmp(argv[1], "no-clear") == 0;
    fm::FrameChain chain;
    uint32_t ends = 0;

    AddFrame(&chain, 1, late);
    Check(chain.Tasks() == kTasks, "the chain counts the tasks");
    Check(Walk(&chain, &ends) == Expected(1), "every command of every task comes once, in order");
    Check(ends == 1, "the frame's list ends once");
    Check(Walk(&chain, &ends) == Expected(1) && ends == 1, "the list is the same when it is asked for again");
    if (!noClear) {
        chain.Clear();
    }
    AddFrame(&chain, 2, late);
    Check(Walk(&chain, &ends) == Expected(2) && ends == 1, "the next frame has its own commands only");

    static Gfx loop[3];
    loop[0] = Command(kPrimColour, 1);
    loop[1].words.w0 = kBranch;
    loop[1].words.w1 = (uintptr_t)loop;
    loop[2] = Command(kEndDl, 0);
    chain.Clear();
    chain.Add(loop, 3);
    uint32_t steps = 0;
    bool ended = fm::WalkDisplayList(chain.List(), [&](const fm::DisplayListStep&) { steps++; }, 1000);
    Check(!ended && steps == 1000, "a list that branches back to its start: the walk stops at its limit and says so");
    return sFailed ? 1 : 0;
}
