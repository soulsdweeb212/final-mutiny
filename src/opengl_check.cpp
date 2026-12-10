// Adapted from Turnbuckle Dive's src/opengl_check.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "opengl_check.h"

#include <cstdlib>

#include <SDL3/SDL.h>

namespace fm {

namespace {

// The OpenGL that LibUltraShip needs: its shaders are written for GLSL 1.30, which comes with OpenGL 3.0 (its GUI's
// renderer needs 2.0). kGlVersion is glGetString's name for the version, GL_VERSION in OpenGL's headers, which this
// file does not include.
constexpr int kOpenGlMajor = 3;
constexpr unsigned int kGlVersion = 0x1F02;

// OpenGlProblem's part that needs SDL's video to be started. The settings are the ones LibUltraShip's window asks for
// (GfxWindowBackendSDL::Init).
std::string HiddenWindowProblem() {
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_Window* window = SDL_CreateWindow("OpenGL check", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (window == nullptr) {
        return std::string("no window for OpenGL could be opened: ") + SDL_GetError();
    }
    std::string problem;
    SDL_GLContext context = SDL_GL_CreateContext(window);
    if (context == nullptr) {
        problem = std::string("OpenGL could not be started: ") + SDL_GetError();
    } else {
        problem = CurrentOpenGlProblem();
        SDL_GL_DestroyContext(context);
    }
    SDL_DestroyWindow(window);
    return problem;
}

} // namespace

std::string OpenGlVersionProblem(const char* version) {
    if (version != nullptr && std::atoi(version) >= kOpenGlMajor) {
        return {};
    }
    return "needs OpenGL " + std::to_string(kOpenGlMajor) + ".0 or newer, and this screen offers " +
           (version != nullptr ? version : "none");
}

std::string CurrentOpenGlProblem() {
    using GetString = const unsigned char*(SDLCALL*)(unsigned int);
    auto getString = reinterpret_cast<GetString>(SDL_GL_GetProcAddress("glGetString"));
    return OpenGlVersionProblem(getString != nullptr ? reinterpret_cast<const char*>(getString(kGlVersion)) : nullptr);
}

std::string OpenGlProblem() {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        return std::string("there is no screen to open a window on: ") + SDL_GetError();
    }
    std::string problem = HiddenWindowProblem();
    SDL_GL_ResetAttributes();
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return problem;
}

} // namespace fm
