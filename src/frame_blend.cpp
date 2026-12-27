// The pictures between two of the game's frames (frame_blend.h).
// Adapted from Turnbuckle Dive's src/frame_blend.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "frame_blend.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace fm {
namespace {

// What counts as a jump, in degrees and the game's units a frame, measured on No Mercy (frames 1 to 9500 of the boot
// along nine routes through the intro, the menus, the Mall, create-a-wrestler and into matches of six kinds with their
// entrances, 20000 frames of random buttons in the menus, and 30000 frames of developer matches of every kind). The
// camera that follows the action eases towards where it should be: after the action jumps it turns by up to 16.3
// degrees and moves by up to 165 in a frame, a little less in each frame after. Turnbuckle Dive's limits (13 degrees,
// 118) would take those for cuts, and would blend the intro's cuts, which can be as small as 8.7 degrees without a
// move, 2.9 degrees with a move of 100, or 11.1 degrees with 16: each comes after a frame in which the camera hardly
// moved. So a change is a cut when it is beyond what the camera ever does, or when it is more than twice the change of
// the frame before and more than a little: then the camera did not get there by moving.
constexpr float kMostCameraTurn = 20.0f;
constexpr float kMostCameraMove = 200.0f;
constexpr float kCameraSpeedUp = 2.0f;
constexpr float kLeastCameraTurnJump = 2.0f;
constexpr float kLeastCameraMoveJump = 20.0f;
// Things move by up to 110 in a frame; most moves of 80 to 100, and nearly all above, come in a single frame between
// two frames in which the thing stands, so it was put in another place.
constexpr float kMostMove = 120.0f;
// What faces another way altogether is put there at once, as the game does: a picture of it halfway round would show
// a turn that is not in the game. One part of a body may turn as far as it likes, since a kicking leg is really on its
// way round; but when this share of the parts jump, or turn further than kPoseTurn, the body takes another pose at
// once, as when two wrestlers lock up. Turnbuckle Dive's values; on No Mercy's wrestlers, of 18 parts, the halfway
// pictures of strikes, holds and throws looked at show no part out of place.
constexpr float kMostTurn = 90.0f;
constexpr float kPoseTurn = 60.0f;
constexpr float kPoseShare = 0.2f;

// Fast3D turns a replacement into 16.16 fixed point, which holds -32768 to just under 32768.
constexpr float kMostEntry = 32767.0f;

constexpr float kDegrees = 57.29578f;

// The smallest determinant and length that are not taken for 0.
constexpr float kTiny = 1e-12f;
constexpr float kShortest = 1e-6f;

// How far from square to each other a matrix's axes may be and still be read as a turn.
constexpr float kMostSkew = 0.05f;

constexpr int kAxes = 3;
constexpr int kRows = 4;
constexpr int kColumns = 4;
constexpr int kPlaceRow = 3;

float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

float Distance(const float a[3], const float b[3]) {
    const float difference[3] = { a[0] - b[0], a[1] - b[1], a[2] - b[2] };

    return std::sqrt(Dot(difference, difference));
}

float Determinant(const float m[3][3]) {
    const float first = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]);
    const float second = m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]);
    const float third = m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);

    return first - second + third;
}

float Mix(float a, float b, float part) {
    return a + (b - a) * part;
}

struct Camera {
    float forward[3]; // where it looks, a vector of length 1
    float eye[3];     // where it is
    bool valid;
};

// Reads the camera back out of its matrix. A point (x, y, z, 1) times the matrix gives the picture's X, Y, depth and W:
// W is the distance in front of the camera, so its column points where the camera looks; and at the camera itself X, Y
// and W are all 0, three equations for its place (solved with Cramer's rule).
Camera ReadCamera(const float m[4][4]) {
    Camera camera = {};
    const float length = std::sqrt(m[0][3] * m[0][3] + m[1][3] * m[1][3] + m[2][3] * m[2][3]);
    const int columns[3] = { 0, 1, 3 };
    float equations[3][3];

    for (int row = 0; row < 3; row++) {
        for (int i = 0; i < 3; i++) {
            equations[row][i] = m[i][columns[row]];
        }
    }
    const float whole = Determinant(equations);
    if (!(length > 0.0f) || whole == 0.0f || !std::isfinite(whole)) {
        return camera;
    }
    for (int i = 0; i < 3; i++) {
        float replaced[3][3];

        std::copy(&equations[0][0], &equations[0][0] + 9, &replaced[0][0]);
        for (int row = 0; row < 3; row++) {
            replaced[row][i] = -m[3][columns[row]];
        }
        camera.eye[i] = Determinant(replaced) / whole;
        camera.forward[i] = m[i][3] / length;
    }
    camera.valid = true;
    return camera;
}

// A place in the world or on a parent: a point (x, y, z) is at x * axes[0] + y * axes[1] + z * axes[2] + at.
struct Place {
    float axes[3][3];
    float at[3];
};

Place ReadPlace(const float m[4][4]) {
    Place place;

    for (int i = 0; i < kAxes; i++) {
        std::copy(m[i], m[i] + 3, place.axes[i]);
    }
    std::copy(m[kPlaceRow], m[kPlaceRow] + 3, place.at);
    return place;
}

// v times the axes' matrix. out is not v.
void Through(const float v[3], const float axes[3][3], float out[3]) {
    for (int j = 0; j < 3; j++) {
        out[j] = v[0] * axes[0][j] + v[1] * axes[1][j] + v[2] * axes[2][j];
    }
}

// The place in the world of what is at `place` on a parent at `parent`.
Place Onto(const Place& place, const Place& parent) {
    Place out;

    for (int i = 0; i < kAxes; i++) {
        Through(place.axes[i], parent.axes, out.axes[i]);
    }
    Through(place.at, parent.axes, out.at);
    for (int j = 0; j < 3; j++) {
        out.at[j] += parent.at[j];
    }
    return out;
}

// The opposite: where on the parent something at `place` in the world is. False when the parent has no size.
bool Off(const Place& place, const Place& parent, Place* out) {
    const float(*p)[3] = parent.axes;
    const float whole = Determinant(p);
    float inverse[3][3];

    if (!(std::fabs(whole) > kTiny)) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            const int row0 = (j + 1) % 3;
            const int row1 = (j + 2) % 3;
            const int column0 = (i + 1) % 3;
            const int column1 = (i + 2) % 3;
            const float minor = p[row0][column0] * p[row1][column1] - p[row0][column1] * p[row1][column0];

            inverse[i][j] = minor / whole;
        }
    }
    const float from[3] = { place.at[0] - parent.at[0], place.at[1] - parent.at[1], place.at[2] - parent.at[2] };

    for (int i = 0; i < kAxes; i++) {
        Through(place.axes[i], inverse, out->axes[i]);
    }
    Through(from, inverse, out->at);
    return true;
}

// A place's turn (as a quaternion: x, y, z, w) and its size along each axis, whose third is below 0 for a mirrored one.
struct Turn {
    float q[4];
    float size[3];
};

// False for axes that are no turn and sizes: one has no length, or they are not square to each other.
bool ReadTurn(const float axes[3][3], Turn* out) {
    float m[3][3];

    for (int i = 0; i < kAxes; i++) {
        out->size[i] = std::sqrt(Dot(axes[i], axes[i]));
        if (!(out->size[i] > kShortest)) {
            return false;
        }
        for (int j = 0; j < 3; j++) {
            m[i][j] = axes[i][j] / out->size[i];
        }
    }
    const bool skewed01 = std::fabs(Dot(m[0], m[1])) > kMostSkew;
    const bool skewed02 = std::fabs(Dot(m[0], m[2])) > kMostSkew;
    const bool skewed12 = std::fabs(Dot(m[1], m[2])) > kMostSkew;
    if (skewed01 || skewed02 || skewed12) {
        return false;
    }
    if (Determinant(m) < 0.0f) {
        out->size[2] = -out->size[2];
        for (float& value : m[2]) {
            value = -value;
        }
    }
    // The usual conversion: from the largest of the four parts, so nothing is divided by a small number.
    const float squares[4] = { 1 + m[0][0] - m[1][1] - m[2][2], 1 - m[0][0] + m[1][1] - m[2][2],
                               1 - m[0][0] - m[1][1] + m[2][2], 1 + m[0][0] + m[1][1] + m[2][2] };
    const int largest = (int)(std::max_element(squares, squares + 4) - squares);
    const float twice = std::sqrt(std::max(squares[largest], kTiny));
    const float over = 0.5f / twice;

    if (largest == 3) {
        out->q[0] = (m[1][2] - m[2][1]) * over;
        out->q[1] = (m[2][0] - m[0][2]) * over;
        out->q[2] = (m[0][1] - m[1][0]) * over;
    } else {
        const int i = largest;
        const int j = (i + 1) % 3;
        const int k = (i + 2) % 3;

        out->q[j] = (m[i][j] + m[j][i]) * over;
        out->q[k] = (m[i][k] + m[k][i]) * over;
        out->q[3] = (m[j][k] - m[k][j]) * over;
    }
    out->q[largest] = 0.5f * twice;
    return true;
}

void WriteTurn(const Turn& turn, float axes[3][3]) {
    const float x = turn.q[0];
    const float y = turn.q[1];
    const float z = turn.q[2];
    const float w = turn.q[3];
    const float m[3][3] = { { 1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w) },
                            { 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w) },
                            { 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y) } };

    for (int i = 0; i < kAxes; i++) {
        for (int j = 0; j < 3; j++) {
            axes[i][j] = m[i][j] * turn.size[i];
        }
    }
}

float QuaternionDot(const Turn& a, const Turn& b) {
    return a.q[0] * b.q[0] + a.q[1] * b.q[1] + a.q[2] * b.q[2] + a.q[3] * b.q[3];
}

// By how many degrees the turn changes from one place to another; 0 when one of them has no turn.
float Turned(const Place& before, const Place& now) {
    Turn a;
    Turn b;

    if (!ReadTurn(before.axes, &a) || !ReadTurn(now.axes, &b)) {
        return 0.0f;
    }
    const float cosine = std::min(std::fabs(QuaternionDot(a, b)), 1.0f);

    return 2.0f * std::acos(cosine) * kDegrees;
}

Place BlendPlaces(const Place& before, const Place& now, float part) {
    Place out;
    Turn a;
    Turn b;

    for (int i = 0; i < 3; i++) {
        out.at[i] = Mix(before.at[i], now.at[i], part);
    }
    const bool turns = ReadTurn(before.axes, &a) && ReadTurn(now.axes, &b);
    if (turns && (a.size[2] < 0.0f) == (b.size[2] < 0.0f)) {
        // Along the shorter way round (a quaternion and its negative are the same turn). Scaled back to length 1, the
        // mixture is exactly halfway at a half, and near enough elsewhere.
        const float way = QuaternionDot(a, b) < 0.0f ? -1.0f : 1.0f;
        Turn turn;
        float length = 0.0f;

        for (int i = 0; i < 4; i++) {
            turn.q[i] = Mix(a.q[i], b.q[i] * way, part);
            length += turn.q[i] * turn.q[i];
        }
        length = std::sqrt(length);
        for (float& value : turn.q) {
            value /= length;
        }
        for (int i = 0; i < 3; i++) {
            turn.size[i] = Mix(a.size[i], b.size[i], part);
        }
        WriteTurn(turn, out.axes);
    } else {
        for (int i = 0; i < kAxes; i++) {
            for (int j = 0; j < 3; j++) {
                out.axes[i][j] = Mix(before.axes[i][j], now.axes[i][j], part);
            }
        }
    }
    return out;
}

// The objects' places part of the way from one frame to the next.
class ObjectBlend {
  public:
    ObjectBlend(const FrameScene& before, const FrameScene& now, float part) : mNow(now) {
        std::unordered_map<const void*, int> numbers((size_t)before.object_count);
        std::vector<int> parts((size_t)now.object_count);
        std::vector<int> jumped((size_t)now.object_count);

        for (int i = 0; i < before.object_count; i++) {
            numbers[before.objects[i].object] = i;
        }
        mObjects.resize((size_t)now.object_count);
        for (int i = 0; i < now.object_count; i++) {
            Find(before, numbers, i);
        }
        for (int i = 0; i < now.object_count; i++) {
            const Object& object = mObjects[(size_t)i];
            const int parent = now.objects[i].parent;

            if (object.hangs && object.known) {
                const bool moved = Distance(object.before.at, object.now.at) > kMostMove;
                const bool turned = Turned(object.before, object.now) > kPoseTurn;

                parts[(size_t)parent]++;
                if (moved || turned) {
                    jumped[(size_t)parent]++;
                }
            }
        }
        // An object comes before what hangs from it.
        for (int i = 0; i < now.object_count; i++) {
            const float jumpedParts = (float)jumped[(size_t)i];
            const float allParts = (float)parts[(size_t)i];

            Blend(i, part);
            mObjects[(size_t)i].poseJumped = jumped[(size_t)i] > 0 && jumpedParts >= allParts * kPoseShare;
        }
    }

    // Null when the object is drawn as the frame now has it.
    const Place* At(int object) const {
        const Object& found = mObjects[(size_t)object];

        return found.moves ? &found.place : nullptr;
    }

  private:
    struct Object {
        Place before;            // where it was: on its parent when it hangs from one, else in the world
        Place now;               // where it is, the same way
        bool hangs = false;      // whether now is on a parent
        bool known = false;      // whether before is known, on the same parent or also on none
        bool poseJumped = false; // whether what hangs from it takes another pose
        bool moves = false;      // whether it is drawn at `place`, in the world, rather than where it is now
        Place place;
    };

    void Find(const FrameScene& before, const std::unordered_map<const void*, int>& numbers, int i) {
        const FrameObject& now = mNow.objects[i];
        const auto found = numbers.find(now.object);
        const FrameObject* was = found != numbers.end() ? &before.objects[found->second] : nullptr;
        Object& object = mObjects[(size_t)i];
        const Place inWorld = ReadPlace(now.world);

        object.now = inWorld;
        if (now.parent >= 0) {
            const FrameObject& parentNow = mNow.objects[now.parent];

            object.hangs = Off(inWorld, ReadPlace(parentNow.world), &object.now);
            if (object.hangs && was != nullptr && was->parent >= 0) {
                const FrameObject& parentBefore = before.objects[was->parent];
                const bool sameParent = parentBefore.object == parentNow.object;

                object.known = sameParent && Off(ReadPlace(was->world), ReadPlace(parentBefore.world), &object.before);
            }
        }
        if (!object.hangs && was != nullptr) {
            object.before = ReadPlace(was->world);
            object.known = now.parent < 0 && was->parent < 0;
        }
    }

    void Blend(int i, float part) {
        Object& object = mObjects[(size_t)i];

        if (object.hangs) {
            const Object& parent = mObjects[(size_t)mNow.objects[i].parent];

            if (!parent.moves || parent.poseJumped) {
                return;
            }
            // A part that is new on its parent, or was elsewhere on it, goes along with the parent.
            const bool together = object.known && Distance(object.before.at, object.now.at) <= kMostMove;
            const Place onParent = together ? BlendPlaces(object.before, object.now, part) : object.now;

            object.place = Onto(onParent, parent.place);
            object.moves = true;
            return;
        }
        if (!object.known) {
            return;
        }
        const bool near = Distance(object.before.at, object.now.at) <= kMostMove;
        const bool sameWay = Turned(object.before, object.now) <= kMostTurn;
        if (near && sameWay) {
            object.place = BlendPlaces(object.before, object.now, part);
            object.moves = true;
        }
    }

    const FrameScene& mNow;
    std::vector<Object> mObjects;
};

// The matrix that draws what is at `place` through the camera, as the game's own (the place times the camera), with
// each entry kept in the range of Fast3D's fixed point.
void WriteMatrix(const Place& place, const float camera[4][4], MtxF* out) {
    for (int row = 0; row < kRows; row++) {
        const bool isPlace = row == kPlaceRow;
        const float* v = isPlace ? place.at : place.axes[row];

        for (int column = 0; column < kColumns; column++) {
            const float placed = isPlace ? camera[3][column] : 0.0f;
            const float value = v[0] * camera[0][column] + v[1] * camera[1][column] + v[2] * camera[2][column] + placed;

            out->mf[row][column] = std::clamp(value, -kMostEntry, kMostEntry);
        }
    }
}

bool SameOverlays(const FrameScene& before, const FrameScene& now) {
    return before.overlays[0] == now.overlays[0] && before.overlays[1] == now.overlays[1];
}

} // namespace

CameraChange MeasureCameraChange(const float before[4][4], const float now[4][4]) {
    const Camera a = ReadCamera(before);
    const Camera b = ReadCamera(now);
    CameraChange change = {};

    if (!a.valid || !b.valid) {
        return change;
    }
    const float cosine = std::clamp(Dot(a.forward, b.forward), -1.0f, 1.0f);

    change.valid = true;
    change.turnDegrees = std::acos(cosine) * kDegrees;
    change.move = Distance(a.eye, b.eye);
    return change;
}

bool IsCameraCut(const float (*earlier)[4], const float before[4][4], const float now[4][4]) {
    const CameraChange change = MeasureCameraChange(before, now);

    if (!change.valid) {
        return true;
    }
    if (change.turnDegrees > kMostCameraTurn || change.move > kMostCameraMove) {
        return true;
    }
    CameraChange previous = {};
    if (earlier != nullptr) {
        previous = MeasureCameraChange(earlier, before);
    }
    const float previousTurn = previous.valid ? previous.turnDegrees : 0.0f;
    const float previousMove = previous.valid ? previous.move : 0.0f;
    const bool turnJumped = change.turnDegrees > kCameraSpeedUp * previousTurn + kLeastCameraTurnJump;
    const bool moveJumped = change.move > kCameraSpeedUp * previousMove + kLeastCameraMoveJump;

    return turnJumped || moveJumped;
}

FrameBlender::FrameBlender()
    : mNow(std::make_unique<FrameScene>()), mBefore(std::make_unique<FrameScene>()),
      mNext(std::make_unique<FrameScene>()) {
}

FrameBlender::~FrameBlender() = default;

FrameScene& FrameBlender::Scene() {
    return *mNext;
}

void FrameBlender::Next() {
    if (mHaveBefore) {
        std::memcpy(mEarlierCamera, mBefore->camera, sizeof(mEarlierCamera));
    }
    mHaveEarlier = mHaveBefore;
    // The oldest is what the next frame is read into.
    std::swap(mBefore, mNow);
    std::swap(mNow, mNext);
    mHaveBefore = mHaveNow;
    mHaveNow = true;
}

void FrameBlender::Forget() {
    mHaveNow = false;
    mHaveBefore = false;
    mHaveEarlier = false;
}

Matrices FrameBlender::Blend(float part) const {
    Matrices out;

    if (!mHaveNow || !mHaveBefore) {
        return out;
    }
    const float(*earlier)[4] = mHaveEarlier ? mEarlierCamera : nullptr;
    if (!SameOverlays(*mBefore, *mNow) || IsCameraCut(earlier, mBefore->camera, mNow->camera)) {
        return out;
    }
    float camera[4][4];
    for (int row = 0; row < kRows; row++) {
        for (int column = 0; column < kColumns; column++) {
            camera[row][column] = Mix(mBefore->camera[row][column], mNow->camera[row][column], part);
        }
    }
    const ObjectBlend objects(*mBefore, *mNow, part);
    const int blockCount = mNow->block_count;
    int first = 0;

    while (first < blockCount) {
        // A mesh's blocks follow each other, and go together or not at all.
        const void* mesh = mNow->blocks[first].mesh;
        bool whole = true;
        int end = first;

        while (end < blockCount && mNow->blocks[end].mesh == mesh) {
            whole = whole && objects.At(mNow->blocks[end].object) != nullptr;
            end++;
        }
        for (int i = first; whole && i < end; i++) {
            const FrameBlock& block = mNow->blocks[i];
            const Place& place = *objects.At(block.object);
            MtxF matrix;

            WriteMatrix(place, camera, &matrix);
            // Only the one the frame's display list uses is ever looked up.
            for (const void* bank : block.matrix) {
                out[static_cast<Mtx*>(const_cast<void*>(bank))] = matrix;
            }
        }
        first = end;
    }
    return out;
}

bool FrameRate::Sixty(bool wanted, uint32_t screenRate) {
    if (wanted != mWanted) {
        mWanted = wanted;
        mLate = 0;
        mRest = 0;
        mNextRest = kFirstRest;
    }
    if (mRest > 0) {
        mRest--;
    }
    const bool screenFastEnough = screenRate == 0 || screenRate >= kLeastScreenFor60;

    return mWanted && mRest == 0 && screenFastEnough;
}

void FrameRate::FrameTook(double milliseconds) {
    if (milliseconds > kLateFrame) {
        mLate++;
    } else {
        mLate = 0;
    }
    if (mLate == kLateFrames) {
        mLate = 0;
        mRest = mNextRest;
        mNextRest = std::min(mNextRest * 2, kLongestRest);
    }
}

} // namespace fm
