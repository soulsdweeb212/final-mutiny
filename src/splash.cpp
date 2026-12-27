// The splash screen (src/splash.h). Each window frame is one display list that LibUltraShip's renderer (Fast3D) runs,
// as it runs the game's: a dark background in bands, the cube, and the text, drawn in the game's 480x240 picture,
// which the window shows at 4:3 (fm::ShowGamePicture). The picture's pixels are 1.5 times as tall as they are wide.
//
// The cube: six squares of 100 units around the origin. The four sides wear Kane's mask in red, blue, green and purple,
// the top his other mask, and the bottom, which the cube's tilt never shows, the top's picture too
// (src/splash_faces.c). Every frame it turns a little about the vertical axis and rocks about the horizontal one. Each
// side's vertices get a grey level from how much the side faces a light in front of it, above and to the left, and
// the texels are multiplied by it (G_CC_MODULATEIDECALA), so the sides turning away grow darker. The depth buffer
// keeps the nearest side at every pixel.
//
// The text is drawn with a small pixel font of the port's own, 5x7 dots for each letter: each dot is a rectangle
// filled in fill mode: 4x3 picture pixels for the name and 3x2 for the line under it, which look square on screen, and
// 2x1 for "PRESS START".
// The splash fades in from black and out to black: every colour of the frame is scaled by how far the fade has gone.
//
// Adapted from Turnbuckle Dive's src/splash.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "splash.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

#include "fast/Fast3dWindow.h"
#include "fast/interpreter.h"
#include "frame.h"
#include "libultraship/libultraship.h"
#include "ship/window/gui/Gui.h"
#include "splash_faces.h"

namespace fm {
namespace {

constexpr int kFrames = 240; // four seconds at 60 frames a second, the fade in and the fade out included
constexpr int kFade = 20;    // frames of each fade
constexpr int kHalf = 50;    // half a side of the cube, in model units
constexpr int kBlink = 30;   // frames that "PRESS START" shows, then as many that it does not

// The cube's turn: radians a second about the vertical axis, and its rocking about the horizontal one.
constexpr float kYawPerSecond = 1.6f;
constexpr float kPitchMiddle = 0.45f;
constexpr float kPitchSwing = 0.25f;
constexpr float kPitchPerSecond = 1.3f;

// Where the three lines of text start (their top row of picture pixels).
constexpr int kNameTop = 168;
constexpr int kSubtitleTop = 196;
constexpr int kPressStartTop = 226;

// The font: 5x7 dots for each letter, a row of the picture per string ('#' a dot). Letters missing here are drawn as
// spaces; lower case is drawn as upper case.
constexpr int kGlyphColumns = 5;
constexpr int kGlyphRows = 7;
constexpr int kGlyphAdvance = 6; // columns from one letter to the next, the gap included

struct Glyph {
    char c;
    const char* rows[kGlyphRows];
};
constexpr Glyph kFont[] = {
    { 'A', { ".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" } },
    { 'B', { "####.", "#...#", "#...#", "####.", "#...#", "#...#", "####." } },
    { 'C', { ".###.", "#...#", "#....", "#....", "#....", "#...#", ".###." } },
    { 'D', { "####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####." } },
    { 'E', { "#####", "#....", "#....", "####.", "#....", "#....", "#####" } },
    { 'F', { "#####", "#....", "#....", "####.", "#....", "#....", "#...." } },
    { 'G', { ".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####" } },
    { 'H', { "#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" } },
    { 'I', { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "#####" } },
    { 'J', { "..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.." } },
    { 'K', { "#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#" } },
    { 'L', { "#....", "#....", "#....", "#....", "#....", "#....", "#####" } },
    { 'M', { "#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#" } },
    { 'N', { "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#" } },
    { 'O', { ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." } },
    { 'P', { "####.", "#...#", "#...#", "####.", "#....", "#....", "#...." } },
    { 'Q', { ".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#" } },
    { 'R', { "####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#" } },
    { 'S', { ".####", "#....", "#....", ".###.", "....#", "....#", "####." } },
    { 'T', { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." } },
    { 'U', { "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." } },
    { 'V', { "#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.." } },
    { 'W', { "#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#." } },
    { 'X', { "#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#" } },
    { 'Y', { "#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.." } },
    { 'Z', { "#####", "....#", "...#.", "..#..", ".#...", "#....", "#####" } },
};

const Glyph* FindGlyph(char c) {
    const char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

    for (const Glyph& glyph : kFont) {
        if (glyph.c == upper) {
            return &glyph;
        }
    }
    return nullptr;
}

// A colour of the text or the background, from 0 to 255 each.
struct Colour {
    int r;
    int g;
    int b;
};

constexpr Colour kGold = { 255, 204, 64 };
constexpr Colour kWhite = { 224, 224, 232 };
constexpr Colour kShadow = { 90, 16, 16 };
constexpr Colour kDark = { 8, 8, 20 };

// What the frame's commands point at. The colour and depth images' addresses only matter to Fast3D's rules for them.
uint16_t sColorImage[1];
uint16_t sDepthImage[1];
Vp sViewport = { { { kGameWidth * 2, kGameHeight * 2, G_MAXZ / 2, 0 },
                   { kGameWidth * 2, kGameHeight * 2, G_MAXZ / 2, 0 } } };
Mtx sProjection;
Mtx sModelview;
Vtx sCube[24];
Gfx sFrame[4096];

// A colour scaled by the fade (0 to 1), as a fill colour.
uint32_t FadedFill(const Colour& colour, float fade) {
    const uint32_t red = static_cast<uint32_t>(static_cast<float>(colour.r) * fade);
    const uint32_t green = static_cast<uint32_t>(static_cast<float>(colour.g) * fade);
    const uint32_t blue = static_cast<uint32_t>(static_cast<float>(colour.b) * fade);

    return Fill(red, green, blue);
}

// Draws text centred on the picture, moved right by shift picture pixels, its top at y, each dot dx by dy picture
// pixels, in fill mode.
Gfx* DrawText(Gfx* g, const char* text, int y, int dx, int dy, uint32_t fill, int shift = 0) {
    const int letters = static_cast<int>(std::strlen(text));
    const int width = letters * kGlyphAdvance * dx - dx;
    int x = (static_cast<int>(kGameWidth) - width) / 2 + shift;

    gDPPipeSync(g++);
    gDPSetFillColor(g++, fill);
    for (const char* p = text; *p != '\0'; p++, x += kGlyphAdvance * dx) {
        const Glyph* glyph = FindGlyph(*p);

        if (glyph == nullptr) {
            continue;
        }
        for (int row = 0; row < kGlyphRows; row++) {
            for (int column = 0; column < kGlyphColumns; column++) {
                if (glyph->rows[row][column] != '#') {
                    continue;
                }
                const int left = x + column * dx;
                const int top = y + row * dy;
                gDPFillRectangle(g++, left, top, left + dx - 1, top + dy - 1);
            }
        }
    }
    return g;
}

// Text with a shadow one dot down and to the right.
Gfx* DrawShadowedText(Gfx* g, const char* text, int y, int dx, int dy, const Colour& colour, const Colour& shadow,
                      float fade) {
    g = DrawText(g, text, y + dy, dx, dy, FadedFill(shadow, fade), dx);
    return DrawText(g, text, y, dx, dy, FadedFill(colour, fade));
}

// A side of the cube: the direction it faces (its normal) and its up direction.
struct CubeSide {
    float normal[3];
    float up[3];
};

// FillCube's order: front, right, back, left, top, bottom.
constexpr CubeSide kCubeSides[6] = {
    { { 0, 0, 1 }, { 0, 1, 0 } },  { { 1, 0, 0 }, { 0, 1, 0 } },  { { 0, 0, -1 }, { 0, 1, 0 } },
    { { -1, 0, 0 }, { 0, 1, 0 } }, { { 0, 1, 0 }, { 0, 0, -1 } }, { { 0, -1, 0 }, { 0, 0, 1 } },
};

// The face each side wears (src/splash_faces.h): the four sides in turn, then the top's on the top and the bottom.
constexpr int kFaceOfSide[6] = { 0, 1, 2, 3, SPLASH_TOP_FACE, SPLASH_TOP_FACE };

// Towards the light: in front, above and to the left.
constexpr float kLight[3] = { -0.35f, 0.55f, 0.76f };
constexpr float kAmbient = 0.3f; // the grey level of a side that faces away from the light
constexpr float kDiffuse = 0.75f;

// Fills the cube's 24 vertices for this frame: 4 for each side, which has its normal n and its up direction u; its
// right direction is u x n. The texture runs from the side's top left (s, t = 0) to its bottom right (64 texels, in
// 1/32 texel). turn: the cube's rotation (a point p goes to p * turn), which gives each side its grey level.
void FillCube(const float turn[3][3], float fade) {
    for (int side = 0; side < 6; side++) {
        const float* n = kCubeSides[side].normal;
        const float* u = kCubeSides[side].up;
        const float right[3] = { u[1] * n[2] - u[2] * n[1], u[2] * n[0] - u[0] * n[2], u[0] * n[1] - u[1] * n[0] };
        float turned[3];

        for (int j = 0; j < 3; j++) {
            turned[j] = n[0] * turn[0][j] + n[1] * turn[1][j] + n[2] * turn[2][j];
        }
        const float towardsLight = turned[0] * kLight[0] + turned[1] * kLight[1] + turned[2] * kLight[2];
        const float facing = std::max(0.0f, towardsLight);
        const float brightness = 255.0f * (kAmbient + kDiffuse * facing) * fade;
        const uint8_t grey = static_cast<uint8_t>(std::min(255.0f, brightness));

        for (int corner = 0; corner < 4; corner++) {
            // Corners: top left, top right, bottom right, bottom left.
            const int sx = corner == 0 || corner == 3 ? -1 : 1;
            const int sy = corner < 2 ? 1 : -1;
            Vtx* v = &sCube[side * 4 + corner];

            for (int j = 0; j < 3; j++) {
                const float position = static_cast<float>(kHalf) * (n[j] + sx * right[j] + sy * u[j]);
                v->v.ob[j] = static_cast<short>(position);
            }
            v->v.flag = 0;
            v->v.tc[0] = static_cast<short>(sx < 0 ? 0 : SPLASH_FACE_SIZE << 5);
            v->v.tc[1] = static_cast<short>(sy > 0 ? 0 : SPLASH_FACE_SIZE << 5);
            v->v.cn[0] = grey;
            v->v.cn[1] = grey;
            v->v.cn[2] = grey;
            v->v.cn[3] = 0xFF;
        }
    }
}

// The matrices: the cube turned by yaw about the vertical axis and pitch about the horizontal one, 400 units in front
// of the camera; a perspective of 40 degrees from top to bottom, for a picture of 4:3, moved up so that the cube sits
// above the text. Points are rows, as on the N64: a point p goes to p * modelview * projection.
void SetMatrices(float yaw, float pitch, float turn[3][3]) {
    const float cosYaw = std::cos(yaw);
    const float sinYaw = std::sin(yaw);
    const float cosPitch = std::cos(pitch);
    const float sinPitch = std::sin(pitch);
    const float spin[4][4] = { { cosYaw, 0, -sinYaw, 0 }, { 0, 1, 0, 0 }, { sinYaw, 0, cosYaw, 0 }, { 0, 0, 0, 1 } };
    const float tilt[4][4] = {
        { 1, 0, 0, 0 }, { 0, cosPitch, sinPitch, 0 }, { 0, -sinPitch, cosPitch, 0 }, { 0, 0, 0, 1 }
    };
    const float away[4][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, -400, 1 } };
    const float focal = 1.0f / std::tan(20.0f * 3.14159265f / 180.0f);
    const float nearZ = 100.0f;
    const float farZ = 1000.0f;
    const float projection[4][4] = { { focal * 3.0f / 4.0f, 0, 0, 0 },
                                     { 0, focal, 0, 0 },
                                     { 0, -0.3f, (farZ + nearZ) / (nearZ - farZ), -1 },
                                     { 0, 0, 2 * farZ * nearZ / (nearZ - farZ), 0 } };
    float turned[4][4];
    float modelview[4][4];

    MultiplyMatrices(spin, tilt, turned);
    MultiplyMatrices(turned, away, modelview);
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            turn[i][j] = turned[i][j];
        }
    }
    MatrixFromFloat(&sModelview, modelview);
    MatrixFromFloat(&sProjection, projection);
}

// The background: 16 bands, from a dark blue at the top to black at the bottom.
Gfx* DrawBackground(Gfx* g, float fade) {
    constexpr int kBands = 16;

    for (int band = 0; band < kBands; band++) {
        const int top = band * static_cast<int>(kGameHeight) / kBands;
        const int bottom = (band + 1) * static_cast<int>(kGameHeight) / kBands - 1;
        const int k = kBands - 1 - band;
        const Colour colour = { 2 * k, 3 * k, 8 + 5 * k };

        gDPPipeSync(g++);
        gDPSetFillColor(g++, FadedFill(colour, fade));
        gDPFillRectangle(g++, 0, top, kGameWidth - 1, bottom);
    }
    return g;
}

Gfx* DrawCube(Gfx* g, const uint8_t* faces) {
    gDPPipeSync(g++);
    gDPSetCycleType(g++, G_CYC_1CYCLE);
    gSPTexture(g++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gSPClearGeometryMode(g++, 0xFFFFFFFF);
    gSPSetGeometryMode(g++, G_SHADE | G_SHADING_SMOOTH | G_ZBUFFER);
    gDPSetTextureLUT(g++, G_TT_NONE);
    gDPSetTexturePersp(g++, G_TP_PERSP);
    gDPSetTextureFilter(g++, G_TF_BILERP);
    gDPSetAlphaCompare(g++, G_AC_NONE);
    gDPSetRenderMode(g++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    gDPSetCombineMode(g++, G_CC_MODULATEIDECALA, G_CC_MODULATEIDECALA);
    gSPViewport(g++, &sViewport);
    gSPMatrix(g++, &sProjection, G_MTX_PROJECTION | G_MTX_LOAD | G_MTX_NOPUSH);
    gSPMatrix(g++, &sModelview, G_MTX_MODELVIEW | G_MTX_LOAD | G_MTX_NOPUSH);
    for (int side = 0; side < 6; side++) {
        const uint8_t* face = faces + kFaceOfSide[side] * SPLASH_FACE_BYTES;

        gDPLoadTextureBlock(g++, face, G_IM_FMT_RGBA, G_IM_SIZ_16b, SPLASH_FACE_SIZE, SPLASH_FACE_SIZE, 0,
                            G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK,
                            G_TX_NOLOD, G_TX_NOLOD);
        __gSPVertex(g++, &sCube[side * 4], 4, 0);
        gSP2Triangles(g++, 0, 1, 2, 0, 0, 2, 3, 0);
    }
    gSPClearGeometryMode(g++, G_ZBUFFER);
    return g;
}

Gfx* DrawTexts(Gfx* g, int frame, float fade) {
    const bool pressStartShown = frame > kFade && (frame / kBlink) % 2 == 0;

    gDPPipeSync(g++);
    gDPSetCycleType(g++, G_CYC_FILL);
    gDPSetRenderMode(g++, G_RM_NOOP, G_RM_NOOP2);
    g = DrawShadowedText(g, "FINAL MUTINY", kNameTop, 4, 3, kGold, kShadow, fade);
    g = DrawShadowedText(g, "A NATIVE PORT", kSubtitleTop, 3, 2, kWhite, kDark, fade);
    if (pressStartShown) {
        g = DrawText(g, "PRESS START", kPressStartTop, 2, 1, FadedFill(kWhite, fade));
    }
    return g;
}

// The frame's display list for splash frame `frame`, faded by fade (0 to 1).
void BuildFrame(int frame, float fade, const uint8_t* faces) {
    const float seconds = static_cast<float>(frame) / 60.0f;
    const float yaw = seconds * kYawPerSecond;
    const float pitch = kPitchMiddle + kPitchSwing * std::sin(seconds * kPitchPerSecond);
    float turn[3][3];
    Gfx* g = sFrame;

    gDPPipeSync(g++);
    gDPSetColorImage(g++, G_IM_FMT_RGBA, G_IM_SIZ_16b, kGameWidth, sColorImage);
    gDPSetDepthImage(g++, sDepthImage);
    gDPSetScissor(g++, G_SC_NON_INTERLACE, 0, 0, kGameWidth, kGameHeight);
    gDPSetCycleType(g++, G_CYC_FILL);
    gDPSetRenderMode(g++, G_RM_NOOP, G_RM_NOOP2);
    g = DrawBackground(g, fade);
    SetMatrices(yaw, pitch, turn);
    FillCube(turn, fade);
    g = DrawCube(g, faces);
    g = DrawTexts(g, frame, fade);
    gDPPipeSync(g++);
    gDPFullSync(g++);
    gSPEndDisplayList(g++);
}

// How far the fade has gone at frame, for a splash that ends at end: from 0 at the start up to 1, and down to 0 at
// end.
float FadeAt(int frame, int end) {
    const float fadeIn = static_cast<float>(frame) / kFade;
    const float fadeOut = static_cast<float>(end - frame) / kFade;

    return std::min({ 1.0f, fadeIn, fadeOut });
}

} // namespace

bool RunSplash(const std::shared_ptr<Fast::Fast3dWindow>& window, const uint8_t* faces,
               const std::function<bool()>& pressed, const std::function<void(int)>& shown) {
    bool armed = !pressed(); // a button held from before the splash does not end it
    int end = kFrames;       // the frame the fade out ends at

    for (int frame = 0; frame < end; frame++) {
        window->HandleEvents();
        if (!WindowIsRunning()) {
            return false;
        }
        const bool down = pressed();
        const bool fadingOut = end <= frame + kFade;
        if (armed && down && !fadingOut) {
            end = frame + kFade; // fade out from here
        }
        armed = armed || !down;
        BuildFrame(frame, FadeAt(frame, end), faces);
        window->GetMouseStateManager()->StartFrame();
        window->GetGui()->StartDraw();
        window->StartFrame();
        window->GetInterpreterWeak().lock()->Run(sFrame, {});
        window->GetGui()->EndDraw();
        window->EndFrame(); // shows the frame, and waits for the next one at the target rate
        if (shown) {
            shown(frame);
        }
    }
    return true;
}

} // namespace fm
