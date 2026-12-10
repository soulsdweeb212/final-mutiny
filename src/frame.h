// What the port's window programs share about one frame of the game's picture: its size, the N64 fixed-point matrices
// that place things in it, and the corner markers and the read-back that the --check runs use. C++ only; it uses
// LibUltraShip's Gfx (16-byte commands).
// Adapted from Turnbuckle Dive's src/frame.h (MIT, Copyright (c) 2026 soulsdweeb212).
#ifndef FM_FRAME_H
#define FM_FRAME_H

#include <cstdint>
#include <memory>
#include <vector>

#include "libultraship/libultraship.h"

namespace Fast {
class Fast3dWindow;
} // namespace Fast

namespace fm {

// The game draws a 480x240 picture, which the N64 shows at 4:3. No Mercy's func_80002BB4 sets a colour image 480
// pixels wide and clears it in 80 strips of 3 lines, lines 0 to 239.
constexpr uint32_t kGameWidth = 480;
constexpr uint32_t kGameHeight = 240;

// The background colour of the test pictures, a dark blue. CheckCorners tells it apart from the white markers.
constexpr uint32_t kBackgroundR = 16;
constexpr uint32_t kBackgroundG = 24;
constexpr uint32_t kBackgroundB = 72;

// The N64's fixed-point matrix layout: 16 words of integer halves, then 16 of fractions, two elements per word.
void MatrixFromFloat(Mtx* m, const float f[4][4]);

// Multiplies two matrices the N64 way round: a point (a row) is transformed by a first, then by b.
void MultiplyMatrices(const float a[4][4], const float b[4][4], float out[4][4]);

// A fill colour for gDPSetFillColor in a 16-bit colour image: the RGBA5551 colour twice, one per pixel of a word.
uint32_t Fill(uint32_t r, uint32_t g, uint32_t b);

// A colour as it reads back: 5 bits per channel, without the alpha bit.
constexpr uint16_t Rgb5(uint32_t r, uint32_t g, uint32_t b) {
    return (uint16_t)(((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1));
}

// Appends one-pixel white markers at (0,0) and (479,239), drawn in fill mode, and returns the next free command.
// CheckCorners finds them in the picture read back. Drawn last, so nothing covers them.
Gfx* AddCornerMarkers(Gfx* g);

// The game picture read back from Fast3D's framebuffer: w x h RGBA5551 pixels for the 480x240 picture, row after row
// in the order they were read. Fast3D's framebuffer may be stored upside down; CheckCorners finds out which way.
struct Picture {
    uint32_t w = 0;
    uint32_t h = 0;
    std::vector<uint16_t> px;
    bool topDown = false; // the first row read is the picture's top row
};

// Reads the picture of the frame just drawn into pic. Only works when Fast3D draws into its own framebuffer, which
// ShowGamePicture(window, true) (src/context.h) arranges.
bool ReadPicture(const std::shared_ptr<Fast::Fast3dWindow>& window, Picture* pic);

// Checks that the markers are in two opposite corners and the other two corners show the background. Either diagonal
// counts if it is consistent, and it tells which way up the rows were read (pic->topDown).
bool CheckCorners(Picture* pic);

} // namespace fm

#endif
