// Adapted from Turnbuckle Dive's src/frame.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "frame.h"

#include <cstdio>
#include <cstring>
#include <vector>

#include "fast/Fast3dWindow.h"
#include "fast/interpreter.h"

namespace fm {

void MatrixFromFloat(Mtx* m, const float f[4][4]) {
    int32_t* intWords = &m->m[0][0];
    int32_t* fracWords = &m->m[2][0];

    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j += 2) {
            int32_t a = (int32_t)(f[i][j] * 65536.0f);
            int32_t b = (int32_t)(f[i][j + 1] * 65536.0f);

            *intWords++ = (int32_t)(((uint32_t)a & 0xFFFF0000u) | ((uint32_t)b >> 16));
            *fracWords++ = (int32_t)(((uint32_t)a << 16) | ((uint32_t)b & 0xFFFFu));
        }
    }
}

void MultiplyMatrices(const float a[4][4], const float b[4][4], float out[4][4]) {
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            out[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + a[i][3] * b[3][j];
        }
    }
}

uint32_t Fill(uint32_t r, uint32_t g, uint32_t b) {
    uint32_t c = GPACK_RGBA5551(r, g, b, 1);

    return (c << 16) | c;
}

Gfx* AddCornerMarkers(Gfx* g) {
    gDPPipeSync(g++);
    gDPSetCycleType(g++, G_CYC_FILL);
    gDPSetRenderMode(g++, G_RM_NOOP, G_RM_NOOP2);
    gDPSetFillColor(g++, Fill(255, 255, 255));
    gDPFillRectangle(g++, 0, 0, 0, 0);
    gDPFillRectangle(g++, kGameWidth - 1, kGameHeight - 1, kGameWidth - 1, kGameHeight - 1);
    return g;
}

bool ReadPicture(const std::shared_ptr<Fast::Fast3dWindow>& window, Picture* pic) {
    auto interp = window->GetInterpreterWeak().lock();

    if (interp == nullptr || !interp->mRendersToFb) {
        std::printf("check: the picture is drawn straight to the window, so it cannot be read back\n");
        return false;
    }

    pic->w = interp->mCurDimensions.width;
    pic->h = interp->mCurDimensions.height;
    pic->px.resize(pic->w * pic->h);
    interp->mRapi->ReadFramebufferToCPU(interp->mGameFb, pic->w, pic->h, pic->px.data());
    std::printf("check: framebuffer %ux%u for a %ux%u picture (%.2fx)\n", pic->w, pic->h, kGameWidth, kGameHeight,
                (double)pic->h / kGameHeight);
    return true;
}

namespace {

const char* Describe(uint16_t px) {
    uint32_t r = px >> 11, g = (px >> 6) & 0x1F, b = (px >> 1) & 0x1F;

    if (r == 31 && g == 31 && b == 31) {
        return "white";
    }
    return (r < 8 && g < 8 && b > 4) ? "background" : "other";
}

} // namespace

bool CheckCorners(Picture* pic) {
    uint32_t w = pic->w;
    uint32_t h = pic->h;
    const std::vector<uint16_t>& px = pic->px;

    // Sample the middle of each corner pixel of the 480x240 picture as it lands in the w x h framebuffer.
    uint32_t dx = (uint32_t)(0.5f * w / kGameWidth);
    uint32_t dy = (uint32_t)(0.5f * h / kGameHeight);
    uint16_t lowLeft = px[dy * w + dx];
    uint16_t lowRight = px[dy * w + (w - 1 - dx)];
    uint16_t highLeft = px[(h - 1 - dy) * w + dx];
    uint16_t highRight = px[(h - 1 - dy) * w + (w - 1 - dx)];

    std::printf("check: corners, first row read: left %s, right %s; last row read: left %s, right %s\n",
                Describe(lowLeft), Describe(lowRight), Describe(highLeft), Describe(highRight));

    auto is = [](uint16_t p, const char* what) { return std::strcmp(Describe(p), what) == 0; };
    bool upright = is(highLeft, "white") && is(lowRight, "white") && is(lowLeft, "background") &&
                   is(highRight, "background");
    bool flipped = is(lowLeft, "white") && is(highRight, "white") && is(highLeft, "background") &&
                   is(lowRight, "background");

    if (upright || flipped) {
        pic->topDown = flipped;
        std::printf("check: PASS, markers at (0,0) and (479,239) are in the picture's corners (%s rows)\n",
                    upright ? "bottom-up" : "top-down");
        return true;
    }
    std::printf("check: FAIL, the markers are not in two opposite corners\n");
    return false;
}

} // namespace fm
