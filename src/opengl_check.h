// Whether OpenGL can draw the game on this computer. LibUltraShip's window draws with OpenGL on Linux and, unless its
// settings file names DirectX 11, on Windows. On a Windows PC whose graphics driver has no OpenGL 3 (a virtual machine,
// or a PC on Windows' own basic display driver) LibUltraShip ends the program as the window's menus start, so
// StartLibUltraShip (src/context.cpp) asks here first, and draws with DirectX 11 when OpenGL cannot. C++ only.
// Adapted from Turnbuckle Dive's src/opengl_check.h (MIT, Copyright (c) 2026 soulsdweeb212).
#ifndef FM_OPENGL_CHECK_H
#define FM_OPENGL_CHECK_H

#include <string>

namespace fm {

// Why the OpenGL that calls itself `version` (glGetString's GL_VERSION; null when there is none) cannot draw the game:
// LibUltraShip's shaders need OpenGL 3.0. Empty when it can.
std::string OpenGlVersionProblem(const char* version);

// The same for the OpenGL context that is current. Empty when it can draw the game.
std::string CurrentOpenGlProblem();

// Tries OpenGL: opens a small window that is never shown, with the settings LibUltraShip's window has, starts OpenGL in
// it, and closes it again. Returns why OpenGL cannot draw the game, or an empty string when it can. Call it before any
// other window is open; it leaves SDL's video as it found it, not started.
std::string OpenGlProblem();

} // namespace fm

#endif
