#include "weaponbody.hpp"

#include <windows.h>

namespace vanacore::weaponbody {
namespace {

using namespace weaponparts;

constexpr unsigned kMostPoints = 24000, kMostCorners = 90000, kMostBones = 256;

// A mesh as the game holds it (the DAT's own layout, its offsets made pointers): its vertices, first those on one bone (a point and a
// normal), then those on two (each number twice, a bone's each, and the two weights); the bones of each; and the list of what to draw
constexpr std::uintptr_t kFlags = 0x32, kMirrored = 0x34, kDraws = 0x36, kBones = 0x3C, kCounts = 0x42, kReferences = 0x48, kGeometry = 0x5E, kVertices = 0x6E;
constexpr std::uint16_t kBonesListed = 0x80, kNoNormals = 1;

struct Mesh {
    const std::uint8_t* vertices = nullptr;
    const std::uint16_t *references = nullptr, *bones = nullptr, *draws = nullptr;
    unsigned one = 0, two = 0; // how many vertices are on one bone, and on two
    bool normals = true, mirrored = false;
};

bool read(std::uintptr_t at, Mesh& mesh)
{
    __try {
        const auto flags = *reinterpret_cast<const std::uint16_t*>(at + kFlags);
        const auto geometry = *reinterpret_cast<const std::uintptr_t*>(at + kGeometry);
        const auto* const counts = *reinterpret_cast<const std::uint16_t* const*>(at + kCounts);
        if (geometry == 0 || counts == nullptr)
            return false;
        mesh.vertices = *reinterpret_cast<const std::uint8_t* const*>(geometry + kVertices);
        mesh.references = *reinterpret_cast<const std::uint16_t* const*>(at + kReferences);
        mesh.bones = (flags & kBonesListed) != 0 ? *reinterpret_cast<const std::uint16_t* const*>(at + kBones) : nullptr;
        mesh.draws = *reinterpret_cast<const std::uint16_t* const*>(at + kDraws);
        mesh.one = counts[0], mesh.two = counts[1];
        mesh.normals = (flags & kNoNormals) == 0;
        mesh.mirrored = (*reinterpret_cast<const std::uint8_t*>(at + kMirrored) & 1) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return mesh.vertices != nullptr && mesh.references != nullptr && mesh.draws != nullptr;
}

// One bone's share of a vertex. A reference: the bone in 7 bits, the bone of its mirror image in 7, and which of its numbers that
// image has the other way round, x, y or z
Vec share(const Mesh& mesh, const float (*matrices)[16], unsigned reference, Vec v, float weight, bool image)
{
    unsigned bone = image ? reference >> 7 & 0x7F : reference & 0x7F;
    if (mesh.bones != nullptr)
        bone = mesh.bones[bone];
    if (bone >= kMostBones)
        return {};
    const unsigned flip = image ? reference >> 14 : 0;
    v = {flip == 1 ? -v.x : v.x, flip == 2 ? -v.y : v.y, flip == 3 ? -v.z : v.z};
    const float* const m = matrices[bone];
    return {v.x * m[0] + v.y * m[4] + v.z * m[8] + weight * m[12], v.x * m[1] + v.y * m[5] + v.z * m[9] + weight * m[13],
            v.x * m[2] + v.y * m[6] + v.z * m[10] + weight * m[14]};
}

// The mesh's points in the world, or its mirror image's
bool stand(const Mesh& mesh, const float (*matrices)[16], bool image, Vec* out)
{
    __try {
        const std::uint8_t* at = mesh.vertices;
        const std::uint16_t* reference = mesh.references;
        for (unsigned i = 0; i < mesh.one; ++i, at += mesh.normals ? 24 : 12, reference += 2) {
            Vec v;
            std::memcpy(&v, at, sizeof v);
            *out++ = share(mesh, matrices, reference[0], v, 1, image);
        }
        for (unsigned i = 0; i < mesh.two; ++i, at += mesh.normals ? 56 : 32, reference += 2) {
            float v[8];
            std::memcpy(v, at, sizeof v);
            *out++ = share(mesh, matrices, reference[0], {v[0], v[2], v[4]}, v[6], image) +
                     share(mesh, matrices, reference[1], {v[1], v[3], v[5]}, v[7], image);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

// The corners of what the mesh's list draws, by vertex; how many, 0 when the list isn't as known. An entry is its kind, how many
// triangles, and theirs: each three vertices, or a strip; with a place on the texture for each vertex, or one colour
unsigned corners(const Mesh& mesh, std::uint16_t* out, unsigned most)
{
    constexpr unsigned kEnd = 0xFFFF, kState = 0x8000, kStrip = 0x5453, kThrees = 0x0054, kThreesPlain = 0x0043, kStripPlain = 0x4353;
    constexpr unsigned kPlace = 4, kColour = 2; // in words
    __try {
        unsigned n = 0;
        const std::uint16_t* at = mesh.draws;
        for (unsigned entry = 0; entry < 4096; ++entry) {
            const unsigned kind = *at++;
            if (kind == kEnd)
                return n;
            if ((kind & kState) != 0) { // a texture (0x8000 in the DAT, 0x8001 once it's loaded: its name made a pointer) or a material (0x8010)
                const unsigned which = kind >> 4 & 0xF;
                if (which > 1)
                    return 0;
                at += which == 1 ? 22 : 8;
                continue;
            }
            const bool strip = kind == kStrip || kind == kStripPlain, plain = kind == kThreesPlain || kind == kStripPlain;
            if (!strip && kind != kThrees && !plain)
                return 0;
            const unsigned count = *at++;
            if (n + count * 3 > most)
                return 0;
            for (unsigned i = 0; i < count; ++i, n += 3) {
                if (strip && i > 0) {
                    out[n] = out[n - 2], out[n + 1] = out[n - 1], out[n + 2] = *at++;
                    at += plain ? 0 : kPlace;
                    continue;
                }
                out[n] = at[0], out[n + 1] = at[1], out[n + 2] = at[2];
                at += 3 + (plain ? kColour : 3 * kPlace);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return 0;
}

} // namespace

void Body::clear()
{
    points_.clear();
    corners_.clear();
}

void Body::add(std::uintptr_t mesh, const float (*matrices)[16])
{
    add_from(mesh, matrices, 0, 1);
}

void Body::add_side(std::uintptr_t mesh, const float (*matrices)[16], bool image)
{
    add_from(mesh, matrices, image ? 1 : 0, image ? 1 : -1);
}

// Its images from `first` to `last`, 0 the mesh and 1 its mirror's; last -1: the mesh alone, if it has a mirror's
void Body::add_from(std::uintptr_t at, const float (*matrices)[16], int from, int to)
{
    Mesh mesh;
    if (matrices == nullptr || !read(at, mesh))
        return;
    if (to < 0 && !mesh.mirrored)
        return;
    const unsigned count = mesh.one + mesh.two;
    static std::vector<std::uint16_t> drawn(kMostCorners);
    const unsigned n = corners(mesh, drawn.data(), kMostCorners);
    for (int image = from; image <= std::max(from, to) && image < (mesh.mirrored ? 2 : 1); ++image) {
        const auto first = static_cast<unsigned>(points_.size());
        if (n == 0 || first + count > kMostPoints || corners_.size() + n > kMostCorners)
            return;
        points_.resize(first + count);
        if (!stand(mesh, matrices, image != 0, points_.data() + first)) {
            points_.resize(first);
            return;
        }
        if (first == 0)
            root_ = share(mesh, matrices, mesh.references[0], {}, 1, false);
        for (unsigned i = 0; i + 2 < n; i += 3)
            if (drawn[i] < count && drawn[i + 1] < count && drawn[i + 2] < count)
                for (unsigned k = 0; k < 3; ++k)
                    corners_.push_back(static_cast<std::uint16_t>(first + drawn[i + k]));
    }
}

void Body::rod(const Vec& from, const Vec& to, float radius)
{
    if (points_.size() + 8 > kMostPoints)
        return;
    const Vec way = unit(to - from), x = unit(cross(way, std::fabs(way.y) < 0.8f ? Vec{0, 1, 0} : Vec{1, 0, 0})) * radius, y = cross(way, x);
    const auto first = static_cast<std::uint16_t>(points_.size());
    if (first == 0)
        root_ = from;
    for (const Vec& side : {x, y, x * -1.0f, y * -1.0f})
        points_.push_back(from + side), points_.push_back(to + side);
    for (unsigned i = 0; i < 4; ++i)
        for (const unsigned corner : {i * 2, i * 2 + 1, (i * 2 + 2) % 8, (i * 2 + 2) % 8, i * 2 + 1, (i * 2 + 3) % 8})
            corners_.push_back(static_cast<std::uint16_t>(first + corner));
}

void Body::done()
{
    if (empty())
        return;
    Vec least = points_[corners_[0]], most = least;
    for (const std::uint16_t corner : corners_) {
        const Vec& p = points_[corner];
        least = {std::min(least.x, p.x), std::min(least.y, p.y), std::min(least.z, p.z)};
        most = {std::max(most.x, p.x), std::max(most.y, p.y), std::max(most.z, p.z)};
    }
    middle_ = (least + most) * 0.5f, radius_ = length(most - least) * 0.5f;
    top_ = least.y, bottom_ = most.y;
    if (!(length(middle_) < 1e5f && radius_ < 200.0f)) // (a NaN is neither)
        clear();
}

bool Body::trace(const Vec& from, const Vec& way, float far_, Touch& touch) const
{
    const Vec to = middle_ - from;
    const float along = dot(to, way);
    if (empty() || along < -radius_ || along > far_ + radius_ || dot(to, to) - along * along > radius_ * radius_)
        return false;
    bool any = false;
    touch.t = far_;
    for (std::size_t i = 0; i + 2 < corners_.size(); i += 3) { // (Moller and Trumbore's)
        const Vec &a = points_[corners_[i]], e1 = points_[corners_[i + 1]] - a, e2 = points_[corners_[i + 2]] - a;
        const Vec p = cross(way, e2), s = from - a, q = cross(s, e1);
        const float det = dot(e1, p);
        if (std::fabs(det) < 1e-9f)
            continue;
        const float u = dot(s, p) / det, v = dot(way, q) / det, t = dot(e2, q) / det;
        if (u < 0.0f || v < 0.0f || u + v > 1.0f || t < 0.0f || t >= touch.t)
            continue;
        const Vec normal = unit(cross(e1, e2));
        touch.t = t, touch.normal = dot(normal, way) > 0.0f ? normal * -1.0f : normal;
        any = true;
    }
    touch.at = from + way * touch.t;
    return any;
}

Vec Body::nearest(const Vec& to) const
{
    Vec best = middle_;
    float least = 1e18f;
    for (const std::uint16_t corner : corners_) {
        const Vec away = points_[corner] - to;
        if (const float d = dot(away, away); d < least)
            least = d, best = points_[corner];
    }
    return best;
}

} // namespace vanacore::weaponbody
