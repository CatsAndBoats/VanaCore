#include "shieldback.hpp"
#include "bonescale.hpp"
#include "game.hpp"
#include "imports.hpp"
#include "log.hpp"
#include "mem.hpp"
#include "scan.hpp"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <unordered_map>
#include <vector>

// The game has no place on the back for a shield: its bone is in the arm, and every motion turns it. So once a pose is worked
// out the shield's bone is laid over the upper spine (the neck's parent, in every race), as far out as the armour worn needs.
// Up the back is the spine's X, out of it Y, across it Z, in every player's skeleton.
namespace vanacore::shieldback {
namespace {

using mem::value_at;
using bonescale::Byte;
using bonescale::kMostBones;
using bonescale::Matrix;
using bonescale::Pose;

constexpr float kGap = 0.007f;     // between the armour and the shield, in the rest pose
constexpr float kIdleGap = 0.005f; // and standing: less than this and the shield moves out,
constexpr float kMostMoved = 0.04f; // by this at most
constexpr float kLeastTilt = 0.26f; // the bottom stands out from the hips, by this many radians
constexpr float kAboveNeck = 0.05f; // where the shield's top is
constexpr float kTaruThickness = 0.07f; // from the middle of a Tarutaru's shield, which is where its bone is, to its inner face
constexpr int kMostParts = 40, kMostVertices = 20000;
constexpr int kBands = 8;

struct Vec {
    float x, y, z;
};

// A model part's mesh. Vertices on one bone come first, then those between two; a reference is two 7-bit places in the bone
// list (the vertex's, and its mirror image's on the body's other side) and the axis that is mirrored.
struct Mesh {
    const std::uint16_t *list, *counts, *references;
    const Byte* vertices;
    int bones;
    bool flat;   // with no normals
    bool listed; // else a reference's places are the bones' own numbers

    explicit Mesh(const Byte* mesh)
        : list(value_at<const std::uint16_t*>(mesh + 0x3c)), counts(value_at<const std::uint16_t*>(mesh + 0x42)),
          references(value_at<const std::uint16_t*>(mesh + 0x48)), vertices(value_at<const Byte*>(mesh + 0x4e)),
          bones(value_at<std::uint16_t>(mesh + 0x40)), flat((mesh[0x32] & 1) != 0),
          listed((mesh[0x32] & 0x80) != 0)
    {
    }
    bool whole() const { return counts && references && vertices && (list || !listed) && counts[0] + counts[1] <= kMostVertices; }
    int bone(int place) const { return !listed ? place : place < bones ? list[place] : kMostBones; }
    int one_size() const { return flat ? 12 : 24; }
    int two_size() const { return flat ? 32 : 56; }
};

// The shield as it's carried: seen from behind, its height along x and its inner face towards the back
struct Outline {
    float low = 0, high = 0, inner = 0;
    float width[kBands]{}; // half of it, from the bottom up

    float half(float height) const
    {
        const float at = std::clamp((height - low) / (high - low) * kBands - 0.5f, 0.0f, kBands - 1.0f);
        const int band = std::min(static_cast<int>(at), kBands - 2);
        return width[band] + (width[band + 1] - width[band]) * (at - static_cast<float>(band));
    }
};

struct Fit {
    std::uint32_t key = 0; // the meshes it was fitted to
    bool placed = false, settled = false;
    Outline shield;
    float up = 0, back = 0, tilt = 0;
    float least = 1.0f; // the smallest gap seen while standing
    ULONGLONG used = 0, standing = 0, measured = 0;
};
std::unordered_map<const Byte*, Fit> g_fits; // by the character's KzObject

struct Model {
    const Byte* meshes[kMostParts]{};
    int count = 0;
    const Byte* shield = nullptr;
    std::uint32_t key = 2166136261u; // FNV-1a of the meshes' addresses
};

bool weapon(const Byte* mesh)
{
    return std::memcmp(mesh + 0x20, "wep", 3) == 0;
}

// The model's parts: the next at +4, its mesh's handle at +8
Model model(const Byte* object, int shield_bone)
{
    Model found;
    for (auto part = value_at<const Byte*>(object + 0x20); part && found.count < kMostParts; part = value_at<const Byte*>(part + 4)) {
        const auto handle = value_at<const Byte* const*>(part + 8);
        if (!handle || !*handle)
            continue;
        const Byte* mesh = *handle;
        found.meshes[found.count++] = mesh;
        found.key = (found.key ^ static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(mesh))) * 16777619u;
        const Mesh m(mesh);
        if (m.whole() && m.listed && m.bone(0) == shield_bone && m.counts[0] > 0 && m.counts[1] == 0)
            found.shield = mesh;
    }
    return found;
}

// out = a * b, for row vectors
void multiply(const Matrix& a, const Matrix& b, Matrix& out)
{
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col)
            out[row * 4 + col] = a[row * 4] * b[col] + a[row * 4 + 1] * b[4 + col] + a[row * 4 + 2] * b[8 + col] + a[row * 4 + 3] * b[12 + col];
}

// Every bone with no motion on it. A bone: its parent, a flag, its turn (a quaternion) and its place, within the parent
void rest_pose(const Pose& pose, Matrix* out)
{
    for (int i = 0; i < pose.bones; ++i) {
        const Byte* bone = pose.skeleton + 0x34 + i * 0x1e;
        float q[4], t[3];
        std::memcpy(q, bone + 2, sizeof q);
        std::memcpy(t, bone + 18, sizeof t);
        const float x = q[0], y = q[1], z = q[2], w = q[3];
        const Matrix own = {1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y), 0,
                            2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x), 0,
                            2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y), 0, t[0], t[1], t[2], 1};
        if (pose.parent(i) < i)
            multiply(own, out[pose.parent(i)], out[i]);
        else
            std::memcpy(out[i], own, sizeof own);
    }
}

// The bones the shield isn't fitted round: the head's and the forearms', which move about
void leave_out(const Pose& pose, bool (&skip)[kMostBones])
{
    const auto parent = [&](int bone) { return bone > 0 && bone < pose.bones ? pose.parent(bone) : -1; };
    const int from[] = {bonescale::attachment(pose, bonescale::kNeck),
                        parent(parent(bonescale::attachment(pose, bonescale::kLeftHand))),
                        parent(parent(bonescale::attachment(pose, bonescale::kRightHand)))};
    for (int i = 0; i < pose.bones; ++i)
        skip[i] = std::find(std::begin(from), std::end(from), i) != std::end(from) || (pose.parent(i) < i && skip[pose.parent(i)]);
}

void add(Vec& to, const Vec& v, float weight, const Matrix& m)
{
    to.x += v.x * m[0] + v.y * m[4] + v.z * m[8] + weight * m[12];
    to.y += v.x * m[1] + v.y * m[5] + v.z * m[9] + weight * m[13];
    to.z += v.x * m[2] + v.y * m[6] + v.z * m[10] + weight * m[14];
}

// A body's vertices, posed by `bones`, in a bone's own space
class Body {
public:
    Body(const Pose& pose, const Matrix* bones, int spine) : pose_(pose), bones_(bones), spine_(bones[spine])
    {
        leave_out(pose, skip_);
        size_ = spine_[0] * spine_[0] + spine_[1] * spine_[1] + spine_[2] * spine_[2];
    }

    const std::vector<Vec>& points(const Model& model)
    {
        points_.clear();
        for (int i = 0; i < model.count && size_ > 0; ++i)
            if (const Mesh mesh(model.meshes[i]); model.meshes[i] != model.shield && !weapon(model.meshes[i]) && mesh.whole())
                for (int side = 0; side < 2; ++side)
                    add_mesh(mesh, side);
        return points_;
    }

private:
    void add_mesh(const Mesh& mesh, int side)
    {
        const int one = mesh.counts[0], all = one + mesh.counts[1];
        for (int i = 0; i < all; ++i) {
            Vec at{};
            const Byte* v = mesh.vertices + (i < one ? i * mesh.one_size() : one * mesh.one_size() + (i - one) * mesh.two_size());
            bool on = i < one ? add_bone(mesh, i, 0, side, value_at<Vec>(v), 1.0f, at) : true;
            for (int k = 0; k < 2 && i >= one && on; ++k) { // the two bones' numbers by turns: x x y y z z, then the weights
                const Byte* n = v + k * 4;
                on = add_bone(mesh, i, k, side, {value_at<float>(n), value_at<float>(n + 8), value_at<float>(n + 16)}, value_at<float>(n + 24), at);
            }
            if (on)
                points_.push_back(within(at));
        }
    }

    bool add_bone(const Mesh& mesh, int vertex, int which, int side, Vec v, float weight, Vec& to) const
    {
        const int reference = mesh.references[vertex * 2 + which];
        const int place = (reference >> (side * 7)) & 127, axis = reference >> 14;
        const int bone = mesh.bone(place);
        if (bone >= pose_.bones || skip_[bone])
            return false;
        if (side == 1 && axis != 0)
            (axis == 1 ? v.x : axis == 2 ? v.y : v.z) *= -1.0f;
        add(to, v, weight, bones_[bone]);
        return true;
    }

    Vec within(const Vec& at) const
    {
        const float x = at.x - spine_[12], y = at.y - spine_[13], z = at.z - spine_[14];
        return {(x * spine_[0] + y * spine_[1] + z * spine_[2]) / size_, (x * spine_[4] + y * spine_[5] + z * spine_[6]) / size_,
                (x * spine_[8] + y * spine_[9] + z * spine_[10]) / size_};
    }

    const Pose& pose_;
    const Matrix* bones_;
    const Matrix& spine_;
    float size_ = 0;
    bool skip_[kMostBones]{};
    std::vector<Vec> points_;
};

// How a race's shield is modelled, turned to the others' (up is y, the outer face to -z): a Tarutaru's is along other axes
void upright(const bonescale::Player& player, Matrix& out)
{
    const float s = player.shield_size;
    const bool taru = player.bones == 93;
    const Matrix others = {s, 0, 0, 0, 0, s, 0, 0, 0, 0, s, 0, 0, 0, 0, 1};
    const Matrix tarus = {0, 0, -s, 0, s, 0, 0, 0, 0, -s, 0, 0, 0, 0, -kTaruThickness * s, 1};
    std::copy_n(taru ? tarus : others, std::size(others), out);
}

Outline outline(const Byte* shield, const bonescale::Player& player)
{
    const Mesh mesh(shield);
    Matrix turn;
    upright(player, turn);
    std::vector<Vec> points(mesh.counts[0]);
    Outline out{1e9f, -1e9f, -1e9f, {}};
    for (std::size_t i = 0; i < points.size(); ++i) {
        points[i] = {};
        add(points[i], value_at<Vec>(mesh.vertices + i * mesh.one_size()), 1.0f, turn);
        out.low = std::min(out.low, points[i].y);
        out.high = std::max(out.high, points[i].y);
        out.inner = std::max(out.inner, points[i].z);
    }
    const float band = (out.high - out.low) / kBands;
    for (const Vec& p : points)
        for (int i = 0; i < kBands; ++i)
            if (p.y >= out.low + i * band - 0.05f && p.y <= out.low + (i + 1) * band + 0.05f)
                out.width[i] = std::max(out.width[i], std::fabs(p.x));
    return out;
}

// How far back the shield has to be for its inner face to touch the body and no more; -1 where nothing is behind it.
// `sway`: room for the hips, which swing
float touching(const std::vector<Vec>& body, const Fit& fit, bool sway)
{
    const float cosine = std::cos(fit.tilt), slope = std::tan(fit.tilt);
    float most = -1.0f;
    for (const Vec& p : body) {
        const float height = (p.x - fit.up) / cosine;
        if (height <= fit.shield.low || height >= fit.shield.high || std::fabs(p.z) >= fit.shield.half(height))
            continue;
        float at = p.y + slope * (p.x - fit.up) + fit.shield.inner;
        if (sway && p.x < -0.1f)
            at += 0.04f + 0.36f * std::max(0.0f, -0.2f - p.x);
        most = std::max(most, at);
    }
    return most;
}

// The tilt and height that keep the shield's top close to the shoulders, with as little of either as does it (a Mithra's
// tail and a Galka's back need more)
void place(Fit& fit, const std::vector<Vec>& body, float neck)
{
    float best = 1e9f;
    Fit at = fit;
    for (int step = 0; step < 8 * 9; ++step) {
        const float lift = 0.02f * static_cast<float>(step % 9);
        at.tilt = kLeastTilt + 0.04f * static_cast<float>(step / 9);
        at.up = neck + kAboveNeck + lift - fit.shield.high * std::cos(at.tilt);
        const float touch = touching(body, at, true);
        if (touch <= -1.0f)
            continue;
        at.back = touch + kGap;
        const float cost = at.back * 1.25f - std::tan(at.tilt) * fit.shield.high + 0.6f * (at.tilt - kLeastTilt) + lift + 3 * std::max(0.0f, lift - 0.08f);
        if (cost < best - 1e-6f) {
            best = cost;
            fit.up = at.up, fit.back = at.back, fit.tilt = at.tilt;
            fit.placed = true;
        }
    }
}

void fit_shield(Fit& fit, const Pose& pose, const Model& model, const bonescale::Player& player, int spine)
{
    static Matrix rest[kMostBones]; // only the game's own thread poses characters
    rest_pose(pose, rest);
    const int neck = bonescale::attachment(pose, bonescale::kNeck);
    const float away[] = {rest[neck][12] - rest[spine][12], rest[neck][13] - rest[spine][13], rest[neck][14] - rest[spine][14]};
    fit.key = model.key;
    fit.placed = fit.settled = false;
    fit.standing = 0;
    fit.least = 1.0f;
    fit.shield = outline(model.shield, player);
    if (fit.shield.high > fit.shield.low)
        place(fit, Body(pose, rest, spine).points(model), std::sqrt(away[0] * away[0] + away[1] * away[1] + away[2] * away[2]));
}

// The three letters of the motion the legs are in: the first layer's first track
bool in_motion(const Byte* object, const char* name)
{
    const auto track = value_at<const Byte*>(object + 0x28);
    return track && std::memcmp(track + 0x30, name, 3) == 0;
}

bool in_battle(const Byte* object, const Byte* actor)
{
    if (actor)
        if (const auto entity = value_at<const Byte*>(actor + 0x70); entity && value_at<const Byte*>(entity + 0xa0) == actor)
            if (value_at<std::uint32_t>(entity + 0x170) == 1) // engaged
                return true;
    return in_motion(object, "btl");
}

// Standing brings some races' shoulders further back than the rest pose: watched for two seconds, then the shield moves out,
// once for each change of gear
void settle(Fit& fit, const Byte* object, const Pose& pose, const Model& model, int spine, ULONGLONG now)
{
    if (fit.settled || !in_motion(object, "idl"))
        return;
    if (fit.standing == 0)
        fit.standing = now;
    if (now - fit.standing < 800 || now - fit.measured < 100)
        return;
    fit.measured = now;
    fit.least = std::min(fit.least, fit.back - touching(Body(pose, pose.matrices, spine).points(model), fit, false));
    if (now - fit.standing < 2500)
        return;
    fit.settled = true;
    fit.back += std::clamp(kIdleGap - fit.least, 0.0f, kMostMoved);
}

void lay_on_back(const Fit& fit, const bonescale::Player& player, const Matrix& spine, Matrix& shield)
{
    const float c = std::cos(fit.tilt), s = std::sin(fit.tilt);
    const Matrix onto = {0, 0, -1, 0, c, -s, 0, 0, -s, -c, 0, 0, fit.up, fit.back, 0, 1};
    Matrix turn, placed;
    upright(player, turn);
    multiply(turn, onto, placed);
    multiply(placed, spine, shield);
}

Fit& fit_of(const Byte* object, ULONGLONG now)
{
    constexpr std::size_t kMany = 128;
    if (g_fits.size() > kMany)
        std::erase_if(g_fits, [&](const auto& fit) { return now - fit.second.used > 5000; });
    Fit& fit = g_fits[object];
    fit.used = now;
    return fit;
}
}

void carry(Byte* object, const Byte* actor)
{
    const Pose pose(object);
    const bonescale::Player* player = pose.bones ? bonescale::player(pose) : nullptr;
    const int neck = player ? bonescale::attachment(pose, bonescale::kNeck) : 0;
    if (neck <= 0 || neck >= pose.bones || in_battle(object, actor))
        return;
    const int spine = pose.parent(neck);
    const Model worn = model(object, player->shield);
    if (!worn.shield)
        return;
    const ULONGLONG now = GetTickCount64();
    static ULONGLONG fitted; // one a tick: a crowd's take turns
    Fit& fit = fit_of(object, now);
    if (fit.key != worn.key && fitted != now) {
        fitted = now;
        fit_shield(fit, pose, worn, *player, spine);
    }
    if (!fit.placed)
        return;
    if (fit.key == worn.key)
        settle(fit, object, pose, worn, spine, now);
    lay_on_back(fit, *player, pose.matrices[spine], pose.matrices[player->shield]);
}
}

#include "shieldback_motion.h"
