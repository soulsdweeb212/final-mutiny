// Checks how the program finds out whether OpenGL can draw the game (src/opengl_check.h), which decides on Windows
// whether the window draws with DirectX 11 instead. No screen and no graphics driver is needed:
// - the versions OpenGL gives itself: 3.0 and newer draw, older ones and none do not, and the reason names the version;
// - on SDL's dummy screen, which has no OpenGL, OpenGlProblem gives a reason, and leaves SDL's video not started;
// - on Windows, the same when SDL is told to load an OpenGL library that is not there. (Not on Linux: there SDL would
//   open the computer's own X11 or Wayland screen first, whose libraries keep memory that LeakSanitizer reports.)
// Prints what failed and ends with code 1; ends with 0 when all is right.
// opengl_check --here only says what OpenGlProblem finds on this computer's screen.
// Adapted from Turnbuckle Dive's tests/opengl_check/main.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include <SDL3/SDL.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "opengl_check.h"

namespace {

int gFailures = 0;

void Expect(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what);
        gFailures++;
    }
}

bool Has(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}

void CheckVersions() {
    for (const char* version : { "3.0", "3.1.0 - Build 9.17.10", "4.6.0 NVIDIA 566.36", "4.1 (Compatibility Profile)",
                                 "10.0" }) {
        Expect(fm::OpenGlVersionProblem(version).empty(), version);
    }
    // 1.1.0 is what Windows' own OpenGL gives where the graphics driver has none.
    for (const char* version : { "1.1.0", "2.1 Mesa 24.2.8", "2.0.6914" }) {
        Expect(Has(fm::OpenGlVersionProblem(version), version), version);
        Expect(Has(fm::OpenGlVersionProblem(version), "3.0 or newer"), version);
    }
    Expect(Has(fm::OpenGlVersionProblem(nullptr), "offers none"), "no OpenGL at all");
    Expect(!fm::OpenGlVersionProblem("").empty(), "an empty version");
}

// OpenGlProblem with SDL's hint set to `value`, where OpenGL cannot start.
void CheckMissing(const char* hint, const char* value) {
    SDL_SetHintWithPriority(hint, value, SDL_HINT_OVERRIDE);
    for (int i = 0; i < 2; i++) { // twice: the first call leaves nothing behind that stops the second
        std::string problem = fm::OpenGlProblem();
        std::printf("%s=%s: %s\n", hint, value, problem.empty() ? "OpenGL works" : problem.c_str());
        Expect(!problem.empty(), "OpenGL that cannot start has a reason");
        Expect(SDL_WasInit(SDL_INIT_VIDEO) == 0, "SDL's video is not started afterwards");
    }
    SDL_ResetHint(hint);
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "--here") == 0) {
        std::string problem = fm::OpenGlProblem();
        std::printf("%s\n", problem.empty() ? "OpenGL can draw here" : problem.c_str());
        return 0;
    }
    CheckVersions();
    CheckMissing(SDL_HINT_VIDEO_DRIVER, "dummy");
#ifdef _WIN32
    CheckMissing(SDL_HINT_OPENGL_LIBRARY, "fm-no-such-library");
#endif
    if (gFailures == 0) {
        std::printf("opengl_check: all right\n");
    }
    return gFailures == 0 ? 0 : 1;
}
