// Checks the pictures between two of the game's frames (src/frame_blend.h), with frames made here, so no window and no
// ROM are needed:
// - a thing is put halfway between its two places, turned half the way round and kept at its size; all of the way gives
//   the frame's own matrices, none of it the frame before's; both of a block's matrices (one per frame buffer) get it;
// - the parts of a body stay on it while it turns, also what hangs from a part, and a part that is new goes with it;
// - what jumps to another place, faces another way or takes another pose at once is left as the frame has it, with all
//   that hangs from it, and so is what is new; one part of a body may turn far;
// - a mesh is blended whole or not at all;
// - nothing is blended when the camera cuts (beyond what it ever does in a frame, or far beyond the frame before's
//   change, as No Mercy's intro cuts), for the first frame, after Forget, or when another overlay has loaded; a camera
//   that keeps turning or moving fast is blended;
// - when 60 pictures a second may be drawn (FrameRate): not on a slower screen, and not for a while on a computer that
//   cannot.
// Usage: frame_blend [CONTROL]. The controls plant a mistake in the frames this test makes, which the test must find:
//   swapped     the first two frames come in the other order: "FAILED: none of the way"
//   one-overlay the frame after another overlay loaded says the same overlay: "FAILED: nothing is blended after another
//               overlay loaded"
// Prints what failed and ends with code 1; ends with 0 when all is right.
// Adapted from Turnbuckle Dive's tests/frame_blend/main.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "frame_blend.h"

namespace {

int gFailures = 0;
std::string gControl;

void Expect(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what);
        gFailures++;
    }
}

constexpr float kDegrees = 57.29578f;

// A matrix as the game has them: a point (x, y, z, 1) times it.
struct Matrix {
    float m[4][4];
};

Matrix operator*(const Matrix& a, const Matrix& b) {
    Matrix out;

    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            float sum = 0.0f;
            for (int k = 0; k < 4; k++) {
                sum += a.m[i][k] * b.m[k][j];
            }
            out.m[i][j] = sum;
        }
    }
    return out;
}

// Turned about the upright axis, or about the line of sight, then sized and placed.
Matrix Upright(float degrees, float size, float x, float y, float z) {
    const float c = std::cos(degrees / kDegrees) * size;
    const float s = std::sin(degrees / kDegrees) * size;

    return { { { c, 0, -s, 0 }, { 0, size, 0, 0 }, { s, 0, c, 0 }, { x, y, z, 1 } } };
}

Matrix Rolled(float degrees, float size, float x, float y, float z) {
    const float c = std::cos(degrees / kDegrees) * size;
    const float s = std::sin(degrees / kDegrees) * size;

    return { { { c, s, 0, 0 }, { -s, c, 0, 0 }, { 0, 0, size, 0 }, { x, y, z, 1 } } };
}

// A camera at (x, y, z) that looks along -Z, turned about the upright axis: the world moved and turned to it, then a
// perspective with W the distance in front.
Matrix Camera(float degrees, float x, float y, float z) {
    const Matrix place = { { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { -x, -y, -z, 1 } } };
    const Matrix view = { { { 2.53f, 0, 0, 0 }, { 0, 3.38f, 0, 0 }, { 0, 0, -1.05f, -1 }, { 0, 0, -205, 0 } } };

    return place * Upright(degrees, 1, 0, 0, 0) * view;
}

bool Near(const float a[4][4], const float b[4][4], float most) {
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            if (!(std::fabs(a[i][j] - b[i][j]) <= most)) {
                return false;
            }
        }
    }
    return true;
}

// The scene of one frame: objects, and a block for each, drawn with the matrices gMatrices[block] (one for each of the
// game's two frame buffers). The objects are the addresses of gNodes, as the game's are its scene nodes'.
Mtx gMatrices[64][FRAME_SCENE_BANKS];
char gNodes[64];

const void* Node(int number) {
    return &gNodes[number];
}

// The overlays of the frames, which a test changes to load another one.
int32_t gOverlay = 4;

class Frame {
  public:
    Frame(FrameScene& scene, const Matrix& camera) : mScene(scene) {
        std::memcpy(scene.camera, camera.m, sizeof(scene.camera));
        scene.overlays[0] = gOverlay;
        scene.overlays[1] = 0;
        scene.object_count = 0;
        scene.block_count = 0;
    }

    // Adds an object, the node `number`, on the parent of that place in the list (-1: none), and a block for it.
    int Add(int number, const Matrix& world, int parent = -1, const void* mesh = nullptr) {
        FrameObject& object = mScene.objects[mScene.object_count];
        FrameBlock& block = mScene.blocks[mScene.block_count];

        object.object = Node(number);
        object.parent = parent;
        std::memcpy(object.world, world.m, sizeof(object.world));
        block.matrix[0] = &gMatrices[mScene.block_count][0];
        block.matrix[1] = &gMatrices[mScene.block_count][1];
        block.mesh = mesh != nullptr ? mesh : block.matrix[0];
        block.object = mScene.object_count;
        mScene.object_count++;
        mScene.block_count++;
        return mScene.block_count - 1;
    }

  private:
    FrameScene& mScene;
};

// The blended matrix of block `block`, or null when it is left as the frame has it. Both of its matrices must have the
// same one.
const float (*At(const fm::Matrices& matrices, int block))[4] {
    const auto first = matrices.find(&gMatrices[block][0]);
    const auto second = matrices.find(&gMatrices[block][1]);

    if (first == matrices.end() || second == matrices.end()) {
        return nullptr;
    }
    if (std::memcmp(&first->second, &second->second, sizeof(MtxF)) != 0) {
        return nullptr;
    }
    return first->second.mf;
}

// How many blocks are blended.
size_t Blocks(const fm::Matrices& matrices) {
    return matrices.size() / FRAME_SCENE_BANKS;
}

bool Is(const fm::Matrices& matrices, int block, const Matrix& world, const Matrix& camera) {
    const auto found = At(matrices, block);
    const Matrix wanted = world * camera;

    return found != nullptr && Near(found, wanted.m, 0.5f);
}

const Matrix kCamera = Camera(10, 300, 200, 900);

void CheckPlaces() {
    fm::FrameBlender blender;
    const Matrix before = Upright(20, 0.5f, 100, 0, -50);
    const Matrix now = Upright(80, 0.7f, 140, 20, -10);
    const bool swapped = gControl == "swapped";

    Frame a(blender.Scene(), kCamera);
    a.Add(1, swapped ? now : before);
    blender.Next();
    Expect(blender.Blend(0.5f).empty(), "the first frame");
    Frame b(blender.Scene(), kCamera);
    b.Add(1, swapped ? before : now);
    blender.Next();
    Expect(Is(blender.Blend(0.5f), 0, Upright(50, 0.6f, 120, 10, -30), kCamera), "halfway: place, turn and size");
    Expect(Is(blender.Blend(0.0f), 0, before, kCamera), "none of the way");
    Expect(Is(blender.Blend(1.0f), 0, now, kCamera), "all of the way");

    // The shorter way round, over the half turn; a mirrored thing; and a camera that moves with it.
    const Matrix mirror = { { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, -1, 0 }, { 0, 0, 0, 1 } } };
    const Matrix moved = Camera(11, 305, 200, 895);
    Frame c(blender.Scene(), kCamera);
    c.Add(1, Upright(170, 1, 0, 0, 0));
    c.Add(2, mirror * Upright(10, 1, 50, 0, 0));
    c.Add(3, Upright(-100, 1, 0, 0, 0));
    blender.Next();
    Frame d(blender.Scene(), kCamera);
    d.Add(1, Upright(-170, 1, 0, 0, 0));
    d.Add(2, mirror * Upright(40, 1, 50, 0, 0));
    d.Add(3, Upright(-80, 1, 0, 0, 0));
    blender.Next();
    Expect(Is(blender.Blend(0.5f), 0, Upright(180, 1, 0, 0, 0), kCamera), "the shorter way round");
    Expect(Is(blender.Blend(0.5f), 2, Upright(-90, 1, 0, 0, 0), kCamera), "the shorter way round, either way");
    Expect(Is(blender.Blend(0.5f), 1, mirror * Upright(25, 1, 50, 0, 0), kCamera), "a mirrored thing");
    Frame e(blender.Scene(), moved);
    e.Add(1, Upright(-170, 1, 0, 0, 0));
    blender.Next();
    Matrix between;
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            between.m[i][j] = (kCamera.m[i][j] + moved.m[i][j]) / 2;
        }
    }
    Expect(Is(blender.Blend(0.5f), 0, Upright(-170, 1, 0, 0, 0), between), "a moving camera");

    // With no size, or a shape that is no turn, the numbers themselves are mixed.
    const Matrix nothing = Upright(0, 0, 10, 0, 0);
    Frame f(blender.Scene(), kCamera);
    f.Add(1, nothing);
    blender.Next();
    Frame g(blender.Scene(), kCamera);
    g.Add(1, Upright(0, 1, 30, 0, 0));
    blender.Next();
    Expect(Is(blender.Blend(0.5f), 0, Upright(0, 0.5f, 20, 0, 0), kCamera), "a thing that grows from nothing");
}

void CheckBody() {
    fm::FrameBlender blender;
    const Matrix arm = Rolled(0, 1, 30, 10, 0);
    const Matrix raised = Rolled(40, 1, 30, 14, 0);
    const Matrix hat = Rolled(5, 1, 0, 8, 0);

    Frame a(blender.Scene(), kCamera);
    int body = a.Add(1, Upright(0, 2, 0, 0, 0));
    int hand = a.Add(2, arm * Upright(0, 2, 0, 0, 0), body);
    a.Add(3, hat * arm * Upright(0, 2, 0, 0, 0), hand);
    blender.Next();
    Frame b(blender.Scene(), kCamera);
    body = b.Add(1, Upright(80, 2, 40, 0, 0));
    hand = b.Add(2, raised * Upright(80, 2, 40, 0, 0), body);
    b.Add(3, hat * raised * Upright(80, 2, 40, 0, 0), hand);
    b.Add(4, arm * Upright(80, 2, 40, 0, 0), body);
    blender.Next();

    const fm::Matrices half = blender.Blend(0.5f);
    const Matrix on = Upright(40, 2, 20, 0, 0);
    Expect(Is(half, 0, on, kCamera), "a body that turns");
    Expect(Is(half, 1, Rolled(20, 1, 30, 12, 0) * on, kCamera), "a part on a body that turns");
    Expect(Is(half, 2, hat * Rolled(20, 1, 30, 12, 0) * on, kCamera), "what hangs from a part");
    Expect(Is(half, 3, arm * on, kCamera), "a new part goes with the body");
}

// A body with ten parts, `turned` of them by so many degrees, at x.
void AddBody(FrameScene& scene, int turned, float degrees, float x, float facing = 0) {
    Frame frame(scene, kCamera);
    const Matrix place = Upright(facing, 1, x, 0, 0);
    const int body = frame.Add(1, place);

    for (int i = 0; i < 10; i++) {
        const float partTurn = i < turned ? degrees : 0.0f;
        frame.Add(10 + i, Rolled(partTurn, 1, (float)(10 * i), 0, 0) * place, body);
    }
}

void CheckJumps() {
    fm::FrameBlender blender;

    AddBody(blender.Scene(), 0, 0, 0);
    blender.Next();
    AddBody(blender.Scene(), 1, 120, 0);
    blender.Next();
    Expect(Is(blender.Blend(0.5f), 1, Rolled(60, 1, 0, 0, 0), kCamera), "one part that turns far");
    AddBody(blender.Scene(), 0, 0, 0);
    blender.Next();
    AddBody(blender.Scene(), 10, 50, 10);
    blender.Next();
    Expect(Blocks(blender.Blend(0.5f)) == 11, "all parts that turn by less than a pose does");
    AddBody(blender.Scene(), 8, -20, 10);
    blender.Next();
    fm::Matrices half = blender.Blend(0.5f);
    Expect(Blocks(half) == 1 && At(half, 0) != nullptr, "another pose: the parts stay");
    AddBody(blender.Scene(), 8, -20, 10 + 250);
    blender.Next();
    Expect(blender.Blend(0.5f).empty(), "a body in another place");
    AddBody(blender.Scene(), 8, -20, 10 + 250, 100);
    blender.Next();
    Expect(blender.Blend(0.5f).empty(), "a body that faces another way");
    AddBody(blender.Scene(), 8, -20, 10 + 250 + 110, 100);
    blender.Next();
    Expect(Blocks(blender.Blend(0.5f)) == 11, "a body that moves fast");

    // New things, a block that belongs to another object now, and meshes of two parts.
    static const int mesh = 0;
    Frame a(blender.Scene(), kCamera);
    a.Add(1, Upright(0, 1, 0, 0, 0), -1, &mesh);
    a.Add(2, Upright(0, 1, 0, 0, 0), -1, &mesh);
    a.Add(3, Upright(0, 1, 0, 0, 0));
    blender.Next();
    Frame b(blender.Scene(), kCamera);
    b.Add(1, Upright(0, 1, 10, 0, 0), -1, &mesh);
    b.Add(2, Upright(0, 1, 500, 0, 0), -1, &mesh);
    b.Add(3, Upright(0, 1, 10, 0, 0));
    b.Add(4, Upright(0, 1, 10, 0, 0));
    blender.Next();
    half = blender.Blend(0.5f);
    Expect(Blocks(half) == 1 && At(half, 2) != nullptr, "a mesh with a part that jumped, and a new thing");
    // What hung from one thing and hangs from another now.
    Frame c(blender.Scene(), kCamera);
    c.Add(1, Upright(0, 1, 10, 0, 0));
    const int parent = c.Add(5, Upright(0, 1, 10, 0, 0));
    c.Add(3, Upright(0, 1, 10, 0, 0), parent);
    blender.Next();
    half = blender.Blend(0.5f);
    Expect(Blocks(half) == 1 && At(half, 0) != nullptr, "a thing on another parent");
}

// Whether the camera cut from before to now, after earlier (nullptr: not known).
bool Cut(const Matrix* earlier, const Matrix& before, const Matrix& now) {
    return fm::IsCameraCut(earlier != nullptr ? earlier->m : nullptr, before.m, now.m);
}

void CheckCamera() {
    Expect(!Cut(&kCamera, kCamera, kCamera), "a camera at rest");
    Expect(!Cut(nullptr, kCamera, Camera(11.5f, 305, 200, 890)), "a camera that starts to move");
    const Matrix turned = Camera(0, 300, 200, 900);
    Expect(!Cut(&turned, kCamera, Camera(21, 300, 200, 900)), "a camera that keeps turning");
    const Matrix fastTurn = Camera(-6, 300, 200, 900);
    Expect(!Cut(&fastTurn, kCamera, Camera(29, 300, 200, 900)), "a camera that turns fast, a little faster");
    const Matrix moved = Camera(10, 230, 200, 980);
    Expect(!Cut(&moved, kCamera, Camera(10, 370, 200, 820)), "a camera that keeps moving");
    const Matrix fastMove = Camera(10, 200, 200, 900);
    Expect(!Cut(&fastMove, kCamera, Camera(10, 480, 200, 900)), "a camera that moves fast, a little faster");
    Expect(Cut(&turned, kCamera, Camera(31, 300, 200, 900)), "a cut: further round than the camera ever turns");
    Expect(Cut(&fastMove, kCamera, Camera(10, 510, 200, 900)), "a cut: further than the camera ever moves");
    const Matrix still = Camera(9.8f, 300, 200, 900);
    Expect(Cut(&still, kCamera, Camera(18.7f, 300, 200, 900)), "a cut: a small turn after a camera that stood");
    const Matrix slow = Camera(10, 300, 200, 903.4f);
    Expect(Cut(&slow, kCamera, Camera(12.9f, 300, 200, 800)), "a cut: a small move after a slow one");
    Expect(Cut(nullptr, kCamera, Camera(25, 300, 200, 900)), "a cut: another direction");
    Expect(Cut(nullptr, kCamera, Camera(10, 430, 200, 900)), "a cut: another place");
    Expect(Cut(&kCamera, kCamera, Matrix{}), "no camera");

    fm::FrameBlender blender;
    for (float degrees : { 10.0f, 60.0f }) {
        Frame frame(blender.Scene(), Camera(degrees, 300, 200, 900));
        frame.Add(1, Upright(0, 1, 0, 0, 0));
        blender.Next();
    }
    Expect(blender.Blend(0.5f).empty(), "nothing is blended over a cut");
    for (int i = 0; i < 2; i++) {
        Frame frame(blender.Scene(), kCamera);
        frame.Add(1, Upright(0, 1, 0, 0, 0));
        blender.Next();
    }
    Expect(Blocks(blender.Blend(0.5f)) == 1, "after the cut");
    blender.Forget();
    Expect(blender.Blend(0.5f).empty(), "after Forget");
    Frame afterForget(blender.Scene(), kCamera);
    afterForget.Add(1, Upright(0, 1, 5, 0, 0));
    blender.Next();
    Expect(blender.Blend(0.5f).empty(), "the first frame after Forget");

    // The intro's small cut, a camera that stood still and turns 8.7 degrees; a fast turn after one as fast.
    for (float degrees : { 9.8f, 10.0f, 18.7f }) {
        Frame frame(blender.Scene(), Camera(degrees, 300, 200, 900));
        frame.Add(1, Upright(0, 1, 0, 0, 0));
        blender.Next();
    }
    Expect(blender.Blend(0.5f).empty(), "nothing is blended over a small cut");
    blender.Forget();
    for (float degrees : { 0.0f, 14.0f, 28.0f }) {
        Frame frame(blender.Scene(), Camera(degrees, 300, 200, 900));
        frame.Add(1, Upright(0, 1, 0, 0, 0));
        blender.Next();
    }
    Expect(Blocks(blender.Blend(0.5f)) == 1, "a camera that keeps turning fast is blended");
    blender.Forget();

    // Fast3D's fixed point holds no more.
    Frame a(blender.Scene(), kCamera);
    a.Add(1, Upright(0, 1, 30000, 0, 0));
    blender.Next();
    Frame b(blender.Scene(), kCamera);
    b.Add(1, Upright(0, 1, 30010, 0, 0));
    blender.Next();
    const fm::Matrices far = blender.Blend(0.5f);
    const auto m = At(far, 0);
    const auto inRange = [](float v) { return std::fabs(v) < 32768.0f; };
    Expect(m != nullptr && std::all_of(&m[0][0], &m[0][0] + 16, inRange), "a thing too far away for the matrix");
}

// The game loads another overlay between two frames: a node's address may then hold another node.
void CheckOverlay() {
    fm::FrameBlender blender;

    gOverlay = 1;
    Frame a(blender.Scene(), kCamera);
    a.Add(1, Upright(0, 1, 0, 0, 0));
    blender.Next();
    gOverlay = gControl == "one-overlay" ? 1 : 4;
    Frame b(blender.Scene(), kCamera);
    b.Add(1, Upright(0, 1, 10, 0, 0));
    blender.Next();
    Expect(blender.Blend(0.5f).empty(), "nothing is blended after another overlay loaded");
    Frame c(blender.Scene(), kCamera);
    c.Add(1, Upright(0, 1, 20, 0, 0));
    blender.Next();
    Expect(Blocks(blender.Blend(0.5f)) == 1, "blended again in the overlay's second frame");
}

void CheckRate() {
    fm::FrameRate rate;

    Expect(!rate.Sixty(false, 60), "30 wanted");
    const bool everyScreen = rate.Sixty(true, 60) && rate.Sixty(true, 59) && rate.Sixty(true, 144);
    Expect(everyScreen && rate.Sixty(true, 0), "60 wanted");
    Expect(!rate.Sixty(true, 50) && !rate.Sixty(true, 30), "a slower screen");
    // Late frames with one in time among them, then half a second of them.
    const double inTime = 17.0;
    const double late = 50.0;
    for (int i = 0; i < 100; i++) {
        rate.FrameTook(i % 10 == 0 ? inTime : late);
    }
    Expect(rate.Sixty(true, 60), "frames that are late now and then");
    for (int rest : { fm::FrameRate::kFirstRest, fm::FrameRate::kFirstRest * 2 }) {
        for (int i = 0; i < fm::FrameRate::kLateFrames; i++) {
            rate.FrameTook(late);
        }
        int frames = 0;
        while (!rate.Sixty(true, 60) && frames < 100000) {
            frames++;
        }
        Expect(frames == rest - 1, "the rest of a computer that cannot draw 60");
        rate.FrameTook(inTime);
    }
    for (int i = 0; i < fm::FrameRate::kLateFrames; i++) {
        rate.FrameTook(late);
    }
    Expect(!rate.Sixty(true, 60), "resting");
    Expect(!rate.Sixty(false, 60) && rate.Sixty(true, 60), "chosen again");
}

} // namespace

int main(int argc, char** argv) {
    gControl = argc > 1 ? argv[1] : "";
    if (!gControl.empty() && gControl != "swapped" && gControl != "one-overlay") {
        std::fprintf(stderr, "usage: frame_blend [swapped | one-overlay]\n");
        return 2;
    }
    CheckPlaces();
    CheckBody();
    CheckJumps();
    CheckCamera();
    CheckOverlay();
    CheckRate();
    if (gFailures == 0) {
        std::printf("frame_blend: all right\n");
    }
    return gFailures == 0 ? 0 : 1;
}
