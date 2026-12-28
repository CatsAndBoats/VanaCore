#include "footground.hpp"

#include <atomic>
#include <exception>
#include <memory>
#include <thread>

#include "grass_floors.hpp"
#include "zonefloor.hpp"

namespace vanacore::footground {
namespace {

using namespace weaponparts;

constexpr float kNear = 0.7f; // the ground is no farther from where the foot is than this, up or down
constexpr float kStep = 0.4f; // ... and a print goes no farther up or down than this from its middle

struct Placed { // a mesh of the collision in the world: which, where, and the box round it across the ground
    std::uint32_t mesh = 0, matrix = 0;
    float x0 = 0, x1 = 0, z0 = 0, z1 = 0;
};
struct Ground { // a zone's, read on a thread
    zonefloor::Floors floors;
    std::vector<Placed> placed;
    std::atomic<bool> done{false};
};
std::shared_ptr<Ground> g_ground;
int g_zone = 0;

Vec corner(const zonefloor::Floors& f, std::uint32_t triangle, int which, const float* m)
{
    const float* const p = &f.tris[triangle * 9u + static_cast<unsigned>(which) * 3u];
    return {m[0] * p[0] + m[3] * p[1] + m[6] * p[2] + m[9], m[1] * p[0] + m[4] * p[1] + m[7] * p[2] + m[10], m[2] * p[0] + m[5] * p[1] + m[8] * p[2] + m[11]};
}

void place(const zonefloor::Floors& f, std::vector<Placed>& placed)
{
    placed.reserve(f.pairs.size() / 2);
    for (std::size_t i = 0; i + 1 < f.pairs.size(); i += 2) {
        Placed one{f.pairs[i + 1], f.pairs[i], 1e9f, -1e9f, 1e9f, -1e9f};
        for (std::uint32_t t = f.mesh_first[one.mesh]; t < f.mesh_first[one.mesh + 1]; ++t)
            for (int k = 0; k < 3; ++k) {
                const Vec p = corner(f, t, k, &f.matrices[one.matrix * 12u]);
                one.x0 = std::min(one.x0, p.x), one.x1 = std::max(one.x1, p.x), one.z0 = std::min(one.z0, p.z), one.z1 = std::max(one.z1, p.z);
            }
        if (one.x0 <= one.x1)
            placed.push_back(one);
    }
}

// (an exception left out of a thread ends the game at once: short of memory, no ground, and the prints lie level)
void read(std::shared_ptr<Ground> ground, int zone)
{
    try {
        if (grass_floors::read_plain(zone, ground->floors))
            place(ground->floors, ground->placed);
    } catch (const std::exception&) {
        ground->placed.clear();
    }
    ground->done = true;
}

struct Triangle {
    Vec at[3];
};
// The ground's triangles that come within `far_` of there across the ground
void around(const Ground& ground, const Vec& at, float far_, std::vector<Triangle>& out)
{
    const zonefloor::Floors& floors = ground.floors;
    const auto apart = [&](float x0, float x1, float z0, float z1) { return x0 > at.x + far_ || x1 < at.x - far_ || z0 > at.z + far_ || z1 < at.z - far_; };
    for (const Placed& one : ground.placed) {
        if (apart(one.x0, one.x1, one.z0, one.z1))
            continue;
        for (std::uint32_t t = floors.mesh_first[one.mesh]; t < floors.mesh_first[one.mesh + 1]; ++t) {
            Triangle tri;
            for (int k = 0; k < 3; ++k)
                tri.at[k] = corner(floors, t, k, &floors.matrices[one.matrix * 12u]);
            const Vec &a = tri.at[0], &b = tri.at[1], &c = tri.at[2];
            if (!apart(std::min({a.x, b.x, c.x}), std::max({a.x, b.x, c.x}), std::min({a.z, b.z, c.z}), std::max({a.z, b.z, c.z})))
                out.push_back(tri);
        }
    }
}

// How high a triangle is at a place inside it, looked at from above; false when it's not over it
bool height(const Triangle& t, const Vec& at, float& y)
{
    const Vec e = t.at[1] - t.at[0], f = t.at[2] - t.at[0];
    const float all = e.x * f.z - e.z * f.x, x = at.x - t.at[0].x, z = at.z - t.at[0].z;
    if (std::fabs(all) < 1e-6f)
        return false;
    const float u = (x * f.z - z * f.x) / all, v = (e.x * z - e.z * x) / all;
    if (!(u >= -1e-3f && v >= -1e-3f && u + v <= 1.002f))
        return false;
    y = t.at[0].y + e.y * u + f.y * v;
    return true;
}

struct Point { // a corner of what's being cut: where it is, and on the square, -1 to 1 each way
    Vec at;
    float u = 0, v = 0;
};
// What's on the near side of one of the square's edges: the side, u or v, times `way`, up to 1
int cut(const Point* in, int n, Point* out, bool up, float way)
{
    int m = 0;
    const auto over = [&](const Point& p) { return (up ? p.v : p.u) * way - 1; };
    for (int i = 0; i < n; ++i) {
        const Point &a = in[i], &b = in[(i + 1) % n];
        const float da = over(a), db = over(b);
        if (da <= 0)
            out[m++] = a;
        if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
            const float t = da / (da - db);
            out[m++] = {a.at + (b.at - a.at) * t, a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t};
        }
    }
    return m;
}

void add(const Point* p, int n, std::vector<Cut>& out)
{
    for (int i = 2; i < n; ++i) {
        Cut one;
        const Point* const corners[3] = {p, p + i - 1, p + i};
        for (int k = 0; k < 3; ++k)
            one.at[k] = corners[k]->at, one.u[k] = 0.5f + 0.5f * corners[k]->u, one.v[k] = 0.5f - 0.5f * corners[k]->v;
        out.push_back(one);
    }
}

// The triangle's part of the square, and how much of the square's 4 that is
float lay_one(const Triangle& t, const Square& s, std::vector<Cut>& out)
{
    Point a[8], b[8];
    for (int k = 0; k < 3; ++k) {
        const Vec to = t.at[k] - s.middle;
        a[k] = {t.at[k], (to.x * s.right.x + to.z * s.right.z) / s.half, (to.x * s.ahead.x + to.z * s.ahead.z) / s.half};
    }
    int n = cut(a, 3, b, false, 1);
    n = cut(b, n, a, false, -1), n = cut(a, n, b, true, 1), n = cut(b, n, a, true, -1);
    float area = 0, y = 0;
    for (int i = 0; i < n; ++i) {
        const Point& next = a[(i + 1) % n];
        area += 0.5f * (a[i].u * next.v - a[i].v * next.u), y += a[i].at.y / static_cast<float>(n);
    }
    area = std::fabs(area);
    if (n < 3 || area < 1e-4f || std::fabs(y - s.middle.y) > kStep)
        return 0;
    add(a, n, out);
    return area;
}

} // namespace

void update(int zone)
{
    if (zone == g_zone)
        return;
    g_zone = zone;
    g_ground.reset(); // (another zone's read finishes on its own, unheard)
    if (zone == 0)
        return;
    g_ground = std::make_shared<Ground>();
    std::thread(read, g_ground, zone).detach();
}

void lay(Square& square, std::vector<Cut>& out)
{
    static std::vector<Triangle> near_;
    near_.clear();
    out.clear();
    if (g_ground && g_ground->done)
        around(*g_ground, square.middle, square.half * 1.5f, near_);
    const Triangle* under = nullptr;
    float least = kNear, ground = square.middle.y;
    for (const Triangle& t : near_)
        if (float y = 0; height(t, square.middle, y) && std::fabs(y - square.middle.y) < least)
            least = std::fabs(y - square.middle.y), ground = y, under = &t;
    square.middle.y = ground;
    float all = 0;
    for (const Triangle& t : near_)
        if (under != nullptr)
            all += lay_one(t, square, out);
    if (under != nullptr && all < 4.1f)
        return;
    // no ground known, or one floor lying in another: the square whole, on the one that's under its middle
    Point corners[4];
    out.clear();
    Vec normal = under != nullptr ? unit(cross(under->at[1] - under->at[0], under->at[2] - under->at[0])) : Vec{0, 1, 0};
    if (std::fabs(normal.y) < 0.3f)
        normal = {0, 1, 0};
    for (int i = 0; i < 4; ++i) {
        const float u = i == 1 || i == 2 ? 1.0f : -1.0f, v = i > 1 ? -1.0f : 1.0f;
        Vec to = square.right * (u * square.half) + square.ahead * (v * square.half);
        to.y = -(to.x * normal.x + to.z * normal.z) / normal.y;
        corners[i] = {square.middle + to, u, v};
    }
    add(corners, 4, out);
}

} // namespace vanacore::footground
