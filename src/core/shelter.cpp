#include "shelter.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace vanacore::shelter {
namespace {

constexpr float kCell = 0.5f;       // a cell's side, at the least
constexpr float kMostCells = 6.0e6f; // ... more in a zone too wide for this many of them (12 MB)
constexpr float kPast = 48.0f;      // yalms the grid goes on past what one can walk on
constexpr float kDeep = 2.0f;       // a surface facing up is a roof with something this far under it: a lid on the ground, a crate, isn't
constexpr float kLow = 0.3f;        // ... and one with a ceiling (a surface facing down) with this much room under it
constexpr float kUnder = 0.2f;      // the shelter begins this far under the roof's own surface, which takes the snow
constexpr float kAwning = 1.0f;     // a collision surface this near a drawn cut-out's is the cut-out's: an awning's cloth is a roof
constexpr float kGap = 1.0f;        // a gap up to twice this wide between roofs, or a roof and a wall's inside, is closed
constexpr float kWall = 2.5f;       // how far into a wall's inside (nothing over or under it) the roof beside it goes on
constexpr float kPocket = 10.0f;    // square yalms: a hole in a roof smaller than this is one in its mesh, not a way out
constexpr float kStep = 1.0f;       // how far a higher roof goes on over a ceiling's back: a door's lintel under the hall's
constexpr float kRooms = 0.3f;      // a house's rooms: the shelter begins this far over their ceiling, just enough to have the ceiling in it
                                    // whole (snow_roofed fades it in over a quarter of a yalm). No further: Port Jeuno has a cellar
                                    // under its road, and at 1.6 its vault kept the snow off a strip of the road (2026-12-24)
constexpr int kBand = 256;          // rows laid at a time: the sums below are kept for these alone (the game has 32 bits of address)

constexpr float kLid = 35.0f;       // with no meshes: a collision surface further than this over the next is the zone's invisible lid

constexpr float kWaterUp = 0.3f;    // no snow lies from this far over the water's floor on down: the bed, the river painted on it
constexpr float kShore = 1.0f;      // ... and as far as this past its edge, on what lies as low: the bank itself stands higher
constexpr float kWaterDeep = 1.0f;  // ... nor on what is drawn up to this far over that floor, as the water's surface

constexpr float kPaintOn = 0.3f;    // a blended part this near the topmost surface lies on it
constexpr float kPaintWet = 0.1f;   // ground painted as water is water where this much of the zone's is over the floors that splash
constexpr int kTile = 32;           // ... and where it is no higher than the water near it: squares of this many cells a side

constexpr float kNone = 1e9f;

enum Kind : std::uint8_t {
    kEmpty,   // nothing can be seen there from above: a wall's inside, or the back of a ceiling with no room under it
    kOpen,    // its top is under the sky
    kRoof,    // something is over it
    kCeiling, // ... and the topmost is a ceiling's back: whatever is over that is a wall's inside
    kFilled   // given its roof by a cell beside it
};

// What is seen of a cell from straight above: which way its triangle faces (the world's, turned to the sky), and how many times the
// cell's own ground it covers. cover 0: nothing drawn there
struct Facing {
    float x = 0, up = 0, z = 0, cover = 0;
};

// what the surfaces cast through each of a band's cells come to (y counts down: the topmost is the least)
struct Band {
    std::vector<float> top;     // the topmost that can be seen
    std::vector<float> ceiling; // the topmost facing down
    std::vector<float> leaf;    // the topmost cut out by its texture; with no meshes the second of the collision's
    std::vector<float> lowest;  // the lowest of all
    std::vector<float> water;   // the topmost of the floors the game's footsteps splash on
    std::vector<float> dry;     // ... and how near the topmost that can be seen any other floor lies
    std::vector<float> paint;   // how much of the topmost is painted as water (Mesh::paint), 0 to 1; empty in a zone with none
    std::vector<Facing> face;   // which way the topmost that can be seen faces
    int j0 = 0, rows = 0;       // its first row and how many, with those laid again beside it for the slopes' sake
    int skip = 0, own = 0;      // ... and which of them are its own
};

struct Frame {
    int nx = 0, nz = 0;
    float lo[2] = {0, 0}, cell = kCell;
};

// The cells of the band whose middle lies in the triangle (a, b, c), each with how much of each corner is in it: put(k, wa, wb, wc). Not
// one so near upright (within a degree) that its height there says nothing
template <class Put>
void cover(const Frame& f, const Band& band, const float* a, const float* b, const float* c, const Put& put)
{
    const float z0 = std::min({a[2], b[2], c[2]}), z1 = std::max({a[2], b[2], c[2]});
    const int j0 = std::max(band.j0, static_cast<int>(std::ceil((z0 - f.lo[1]) / f.cell - 0.5f)));
    const int j1 = std::min(band.j0 + band.rows - 1, static_cast<int>(std::floor((z1 - f.lo[1]) / f.cell - 0.5f)));
    if (j0 > j1)
        return;
    const int i0 = std::max(0, static_cast<int>(std::ceil((std::min({a[0], b[0], c[0]}) - f.lo[0]) / f.cell - 0.5f)));
    const int i1 = std::min(f.nx - 1, static_cast<int>(std::floor((std::max({a[0], b[0], c[0]}) - f.lo[0]) / f.cell - 0.5f)));
    const float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
    const float px = uy * vz - uz * vy, py = uz * vx - ux * vz, pz = ux * vy - uy * vx;
    if (i0 > i1 || !(py * py > 0.0003f * (px * px + py * py + pz * pz)))
        return;
    for (int j = j0; j <= j1; ++j)
        for (int i = i0; i <= i1; ++i) {
            const float x = f.lo[0] + (static_cast<float>(i) + 0.5f) * f.cell, z = f.lo[1] + (static_cast<float>(j) + 0.5f) * f.cell;
            const float d0 = ux * (z - a[2]) - uz * (x - a[0]);
            const float d1 = (c[0] - b[0]) * (z - b[2]) - (c[2] - b[2]) * (x - b[0]);
            const float d2 = (a[0] - c[0]) * (z - c[2]) - (a[2] - c[2]) * (x - c[0]);
            if ((d0 < 0.0f || d1 < 0.0f || d2 < 0.0f) && (d0 > 0.0f || d1 > 0.0f || d2 > 0.0f))
                continue;
            const float area = d0 + d1 + d2;
            if (std::fabs(area) > 1e-9f)
                put(static_cast<std::size_t>(j - band.j0) * static_cast<std::size_t>(f.nx) + static_cast<std::size_t>(i),
                    d1 / area, d2 / area, d0 / area);
        }
}

// ... with its height there: put(k, y)
template <class Put>
void cast(const Frame& f, const Band& band, const float* a, const float* b, const float* c, const Put& put)
{
    cover(f, band, a, b, c, [&](std::size_t k, float wa, float wb, float wc) { put(k, a[1] * wa + b[1] * wb + c[1] * wc); });
}

// The collision's triangles in the world, each with its ground (zonefloor::Floors::terrain): each(a, b, c, terrain)
template <class Each>
void collision_each(const zonefloor::Floors& c, const Each& each)
{
    for (std::size_t k = 0; k + 1 < c.pairs.size(); k += 2) {
        const float* m = &c.matrices[std::size_t{c.pairs[k]} * 12];
        const std::uint32_t mesh = c.pairs[k + 1];
        for (std::uint32_t t = c.mesh_first[mesh]; t < c.mesh_first[mesh + 1]; ++t) {
            float w[9];
            for (int v = 0; v < 3; ++v) {
                const float* p = &c.tris[std::size_t{t} * 9 + static_cast<std::size_t>(v) * 3];
                for (int n = 0; n < 3; ++n)
                    w[v * 3 + n] = p[0] * m[n] + p[1] * m[3 + n] + p[2] * m[6 + n] + m[9 + n];
            }
            each(w, w + 3, w + 6, c.terrain[t]);
        }
    }
}

struct Box {
    float lo[2] = {kNone, kNone}, hi[2] = {-kNone, -kNone};
    void add(float x, float z)
    {
        lo[0] = std::min(lo[0], x), hi[0] = std::max(hi[0], x);
        lo[1] = std::min(lo[1], z), hi[1] = std::max(hi[1], z);
    }
    bool any() const { return hi[0] > lo[0] && hi[1] > lo[1]; }
};

// Where the grid lies: over what one can walk on and kPast round it, no further than the meshes go (a zone's far hills and the
// sky's own pieces reach thousands of yalms out)
bool lay_out(const zonemesh::Mesh& mesh, const zonefloor::Floors& collision, Frame& f)
{
    Box drawn, walked;
    for (const zonemesh::Range& r : mesh.ranges)
        if (!r.rt_only && r.count != 0)
            drawn.add(r.lo[0], r.lo[2]), drawn.add(r.hi[0], r.hi[2]);
    collision_each(collision, [&](const float* a, const float* b, const float* c, std::uint8_t) {
        walked.add(a[0], a[2]), walked.add(b[0], b[2]), walked.add(c[0], c[2]);
    });
    if (!drawn.any())
        drawn = walked; // (no meshes: the collision's alone)
    else if (walked.any())
        for (int k = 0; k < 2; ++k)
            drawn.lo[k] = std::max(drawn.lo[k], walked.lo[k] - kPast), drawn.hi[k] = std::min(drawn.hi[k], walked.hi[k] + kPast);
    if (!drawn.any())
        return false;
    const float w = drawn.hi[0] - drawn.lo[0], h = drawn.hi[1] - drawn.lo[1];
    f.cell = std::max({kCell, std::sqrt(w * h / kMostCells), std::max(w, h) / 8000.0f});
    for (int k = 0; k < 2; ++k) // (two cells more all round: open, so nothing at the edge is taken for shut in)
        f.lo[k] = (std::floor(drawn.lo[k] / f.cell) - 2.0f) * f.cell;
    f.nx = static_cast<int>((drawn.hi[0] - f.lo[0]) / f.cell) + 3, f.nz = static_cast<int>((drawn.hi[1] - f.lo[1]) / f.cell) + 3;
    return true;
}

#include "shelter_slope.h"

// Every surface cast through the band's cells
void lay_band(const Frame& f, const zonemesh::Mesh& mesh, const zonefloor::Floors& collision, Band& b)
{
    const std::size_t n = static_cast<std::size_t>(b.rows) * static_cast<std::size_t>(f.nx);
    b.top.assign(n, kNone), b.ceiling.assign(n, kNone), b.leaf.assign(n, kNone), b.lowest.assign(n, -kNone);
    b.water.assign(n, kNone), b.dry.assign(n, kNone), b.face.assign(n, Facing{});
    const float z0 = f.lo[1] + static_cast<float>(b.j0) * f.cell, z1 = z0 + static_cast<float>(b.rows) * f.cell;
    const bool facing = mesh.nrm.size() == mesh.pos.size() / 3 * 4;
    for (const zonemesh::Range& r : mesh.ranges) {
        if (r.rt_only || r.hi[2] < z0 || r.lo[2] > z1) // (a door, a lift: not where the DAT has it for long)
            continue;
        const bool solid = r.texture < 0;
        const std::size_t step = solid ? 3 : 5;
        const std::vector<float>& from = solid ? mesh.pos : mesh.cut;
        for (std::size_t v = r.first; v + 2 < std::size_t{r.first} + r.count; v += 3) {
            const float* a = &from[v * step];
            // (which way it faces, by its corners' normals: y counts down, so a ceiling's are over 0. The game draws both sides)
            const bool down = solid && facing && mesh.nrm[v * 4 + 1] + mesh.nrm[v * 4 + 5] + mesh.nrm[v * 4 + 9] > 0.05f;
            const Facing face = solid ? facing_of(a, a + step, a + 2 * step) : Facing{};
            cast(f, b, a, a + step, a + 2 * step, [&](std::size_t k, float y) {
                if (solid && y < b.top[k])
                    b.face[k] = face;
                std::vector<float>& top = solid ? b.top : b.leaf;
                top[k] = std::min(top[k], y);
                if (down)
                    b.ceiling[k] = std::min(b.ceiling[k], y);
                if (solid)
                    b.lowest[k] = std::max(b.lowest[k], y);
            });
        }
    }
    // the collision: what is under a roof where the floor isn't drawn solid. No roof of its own - towns have invisible ceilings that
    // keep people in (Southern San d'Oria's kept the snow off its bridges) - but where a cut-out is drawn at it: an awning
    collision_each(collision, [&](const float* p, const float* q, const float* s, std::uint8_t terrain) {
        const bool floor = (terrain & zonefloor::kWall) == 0, wet = floor && (terrain & 0x0F) >= 8;
        cast(f, b, p, q, s, [&](std::size_t k, float y) {
            b.lowest[k] = std::max(b.lowest[k], y);
            if (wet)
                b.water[k] = std::min(b.water[k], y);
            else if (floor)
                b.dry[k] = std::min(b.dry[k], std::fabs(y - b.top[k]));
            if (mesh.ranges.empty())
                b.leaf[k] = std::min(b.leaf[k], std::max(y, b.top[k])), b.top[k] = std::min(b.top[k], y);
            else if (std::fabs(y - b.leaf[k]) < kAwning)
                b.top[k] = std::min(b.top[k], y);
        });
    });
    for (std::size_t k = 0; mesh.ranges.empty() && k < n; ++k)
        if (b.leaf[k] < kNone && b.leaf[k] - b.top[k] > kLid)
            b.top[k] = b.leaf[k];
}

// How much of what is under it a blended part covers where its texture is at (u, v): 0 to 1
float covers(const zonemesh::Paint::Sheet& s, float u, float v)
{
    const auto at = [](float t, unsigned n) { return std::min(static_cast<unsigned>((t - std::floor(t)) * static_cast<float>(n)), n - 1); };
    return static_cast<float>(s.alpha[std::size_t{at(v, s.height)} * s.width + at(u, s.width)]) / 128.0f;
}

// Which of the band's cells are painted as water
void lay_paint(const Frame& f, const zonemesh::Paint& paint, Band& b)
{
    b.paint.assign(paint.parts.empty() ? 0 : b.top.size(), 0.0f);
    for (const zonemesh::Paint::Part& part : paint.parts)
        for (std::size_t i = part.first; i + 3 <= std::size_t{part.first} + part.count; i += 3) {
            const float *p = &paint.at[i * 6], *q = p + 6, *s = p + 12;
            cover(f, b, p, q, s, [&](std::size_t k, float wp, float wq, float ws) {
                const auto mix = [&](int n) { return p[n] * wp + q[n] * wq + s[n] * ws; };
                if (std::fabs(mix(1) - b.top[k]) >= kPaintOn)
                    return;
                const float a = part.sheet < 0 ? 1.0f : mix(5) * covers(paint.sheets[static_cast<std::size_t>(part.sheet)], mix(3), mix(4));
                b.paint[k] += std::min(a, 1.0f) * ((part.water ? 1.0f : 0.0f) - b.paint[k]);
            });
        }
}

std::int16_t height(float y) { return static_cast<std::int16_t>(std::clamp(y * kUnits, -32767.0f, 32766.0f)); }

// Whether what is seen from above in the band's cell k is water: a floor of it over all that is drawn there (a sheet that lets the bed
// through), or what is drawn lies on one, nearer than on any other - a river painted on its bed, as most of the game's are. Not a rock
// that stands out of it, nor a bridge over it
bool wet(const Band& b, std::size_t k)
{
    const float over = b.water[k] - b.top[k];
    return b.water[k] < kNone && over < kWaterDeep && (over < 0.0f || over <= b.dry[k]);
}

// The cells painted as water that are over no floor that splashes, how many are over one, and the highest such floor in each square of
// kTile cells (kSky: none)
struct Painted {
    std::vector<std::uint32_t> dry;
    std::vector<std::int16_t> level;
    std::size_t wet = 0;
    int nx = 0, nz = 0; // squares

    explicit Painted(const Frame& f) : level(), nx((f.nx + kTile - 1) / kTile), nz((f.nz + kTile - 1) / kTile)
    {
        level.assign(static_cast<std::size_t>(nx) * static_cast<std::size_t>(nz), kSky);
    }
    std::size_t tile(std::size_t cell, int wide) const
    {
        const auto w = static_cast<std::size_t>(wide);
        return cell / w / kTile * static_cast<std::size_t>(nx) + cell % w / kTile;
    }
    void over(std::size_t cell, int wide, std::int16_t floor)
    {
        std::int16_t& l = level[tile(cell, wide)];
        l = l == kSky ? floor : std::min(l, floor);
        ++wet;
    }
    // the highest in the square i, j and those round it
    std::int16_t highest(const std::vector<std::int16_t>& of, int i, int j) const
    {
        std::int16_t l = kSky;
        for (int b = std::max(j - 1, 0); b <= std::min(j + 1, nz - 1); ++b)
            for (int a = std::max(i - 1, 0); a <= std::min(i + 1, nx - 1); ++a) {
                const std::int16_t o = of[static_cast<std::size_t>(b) * static_cast<std::size_t>(nx) + static_cast<std::size_t>(a)];
                l = l == kSky ? o : o == kSky ? l : std::min(l, o);
            }
        return l;
    }
    // Each square's level taken on to the squares beside it that have paint and none of their own, and on from those: a river's along
    // it. What is joined to no such floor (a pond no one walks in) keeps none
    void spread(int wide)
    {
        std::vector<std::uint8_t> has(level.size(), 0);
        for (const std::uint32_t k : dry)
            has[tile(k, wide)] = 1;
        for (bool more = true; more;) {
            more = false;
            const std::vector<std::int16_t> from = level;
            for (int j = 0; j < nz; ++j)
                for (int i = 0; i < nx; ++i) {
                    const std::size_t t = static_cast<std::size_t>(j) * static_cast<std::size_t>(nx) + static_cast<std::size_t>(i);
                    if (from[t] == kSky && has[t] && (level[t] = highest(from, i, j)) != kSky)
                        more = true;
                }
        }
        const std::vector<std::int16_t> own = level;
        for (int j = 0; j < nz; ++j)
            for (int i = 0; i < nx; ++i)
                level[static_cast<std::size_t>(j) * static_cast<std::size_t>(nx) + static_cast<std::size_t>(i)] = highest(own, i, j);
    }
};

// The band's cells into the grid: its roof's height, else its own top's (kOpen, for what follows); and the water's into `out`
void settle_band(const Frame& f, const Band& b, std::vector<std::int16_t>& y, std::vector<std::uint8_t>& kind, std::vector<std::int16_t>& out,
                 Painted& painted)
{
    const auto wide = static_cast<std::size_t>(f.nx);
    const std::size_t at = static_cast<std::size_t>(b.j0) * wide, end = static_cast<std::size_t>(b.skip + b.own) * wide;
    for (std::size_t k = static_cast<std::size_t>(b.skip) * wide; k < end; ++k) {
        const float top = b.top[k];
        if (top >= kNone) {
            y[at + k] = kSky, kind[at + k] = kEmpty;
            continue;
        }
        const bool water = wet(b, k);
        if (water)
            out[at + k] = static_cast<std::int16_t>(height(std::min(b.water[k], top) - kWaterUp) | 1);
        if (!b.paint.empty() && b.paint[k] > 0.5f) {
            if (water)
                painted.over(at + k, f.nx, height(b.water[k]));
            else
                painted.dry.push_back(static_cast<std::uint32_t>(at + k));
        }
        const bool roof = (b.lowest[k] - top >= kDeep && !water) || (b.ceiling[k] < kNone && b.lowest[k] - b.ceiling[k] >= kLow);
        const bool back = b.ceiling[k] - top < 0.02f; // (a plank, a slab has a top of its own over it)
        y[at + k] = roof || !back ? height(top) : kSky, kind[at + k] = roof ? (back ? kCeiling : kRoof) : back ? kEmpty : kOpen;
    }
}

// The collision doesn't have all of a zone's water: half of Lufaise Meadows' lagoon and long stretches of its river have a floor that is
// no water, or none, and its ponds have none at all, where no one walks. The snow lay on those beds, under the water, up to a straight
// edge (issue 114). So what is painted as water there is water too, where the same paint is over the floors that splash elsewhere in
// the zone. A bed is no roof, whatever lies under it. But a river's gravel goes on up its banks (Misareaux Coast's, half a yalm to one and a
// half over the water), and those stayed bare of snow: what stands over the water near it is dry land
void wet_painted(const Frame& f, Painted& painted, const std::vector<std::int16_t>& y, std::vector<std::uint8_t>& kind, std::vector<std::int16_t>& out)
{
    if (static_cast<float>(painted.wet) < kPaintWet * static_cast<float>(painted.wet + painted.dry.size()))
        return;
    painted.spread(f.nx);
    for (const std::uint32_t k : painted.dry) {
        const std::int16_t level = painted.level[painted.tile(k, f.nx)];
        if (y[k] == kSky || (level != kSky && y[k] < int{level} - static_cast<int>(kWaterUp * kUnits)))
            continue;
        out[k] = static_cast<std::int16_t>(std::max(int{y[k]} - static_cast<int>(kWaterUp * kUnits), -32767) | 1);
        if (kind[k] == kRoof)
            kind[k] = kOpen;
    }
}

struct Work {
    int nx, nz;
    float cell;
    std::vector<std::int16_t>& y;
    std::vector<std::uint8_t>& kind;
    std::size_t at(int i, int j) const { return static_cast<std::size_t>(j) * static_cast<std::size_t>(nx) + static_cast<std::size_t>(i); }
    bool roofed(std::size_t k) const { return kind[k] >= kRoof; }
};

// The highest roof of the four cells round (i, j) that is over `under`; kSky with none
std::int16_t beside(const Work& w, int i, int j, std::int16_t under)
{
    std::int16_t best = kSky;
    const auto look = [&](int a, int b) {
        if (a >= 0 && b >= 0 && a < w.nx && b < w.nz && w.roofed(w.at(a, b)) && w.y[w.at(a, b)] < under)
            best = std::min(best, w.y[w.at(a, b)]);
    };
    look(i - 1, j), look(i + 1, j), look(i, j - 1), look(i, j + 1);
    return best;
}

// The inside of a wall (nothing over or under it) goes on from the roof beside it, `far_` yalms in: a hall's ceiling ends at its
// walls' faces. A cell at a time all round
void fill_walls(const Work& w, float far_)
{
    std::vector<std::size_t> edge, next;
    for (int j = 0; j < w.nz; ++j)
        for (int i = 0; i < w.nx; ++i)
            if (w.kind[w.at(i, j)] == kEmpty && beside(w, i, j, kSky) != kSky)
                edge.push_back(w.at(i, j));
    for (int pass = 0; pass < static_cast<int>(far_ / w.cell + 0.5f) && !edge.empty(); ++pass) {
        std::vector<std::int16_t> given(edge.size());
        for (std::size_t e = 0; e < edge.size(); ++e)
            given[e] = beside(w, static_cast<int>(edge[e] % static_cast<std::size_t>(w.nx)), static_cast<int>(edge[e] / static_cast<std::size_t>(w.nx)), kSky);
        for (std::size_t e = 0; e < edge.size(); ++e)
            w.y[edge[e]] = given[e], w.kind[edge[e]] = kFilled;
        next.clear();
        for (const std::size_t k : edge) {
            const int i = static_cast<int>(k % static_cast<std::size_t>(w.nx)), j = static_cast<int>(k / static_cast<std::size_t>(w.nx));
            const auto add = [&](int a, int b) {
                if (a >= 0 && b >= 0 && a < w.nx && b < w.nz && w.kind[w.at(a, b)] == kEmpty)
                    next.push_back(w.at(a, b));
            };
            add(i - 1, j), add(i + 1, j), add(i, j - 1), add(i, j + 1);
        }
        std::sort(next.begin(), next.end());
        next.erase(std::unique(next.begin(), next.end()), next.end());
        edge.swap(next);
    }
}

// A gap between two roofs, or a roof and a wall's inside, no wider than 2 x kGap across: closed, where what is under the sky there
// lies lower than the roof beside it (what stands up through a roof - a chimney, a tower - stays open), or is that roof itself going on
// over a wall with nothing drawn under it: the arch by Port Jeuno's bridge had a strip of snow indoors along such a wall (2026-12-23).
// That one keeps its own height, a roof as those beside it are. Looked at along the rows and the columns
void close_gaps(const Work& w)
{
    const int most = std::max(1, static_cast<int>(2.0f * kGap / w.cell + 0.5f)), same = static_cast<int>(w.cell * kUnits);
    std::vector<std::pair<std::size_t, std::int16_t>> found;
    const auto line = [&](std::size_t from, std::size_t step, int n) {
        int last = -1; // the last cell under a roof, or inside a wall
        for (int i = 0; i < n; ++i) {
            const std::size_t k = from + static_cast<std::size_t>(i) * step;
            if (w.kind[k] == kOpen)
                continue;
            if (last >= 0 && i - last > 1 && i - last - 1 <= most) {
                const std::size_t p = from + static_cast<std::size_t>(last) * step;
                const std::int16_t roof = std::min(w.roofed(p) ? w.y[p] : kSky, w.roofed(k) ? w.y[k] : kSky);
                for (std::size_t c = p + step; roof != kSky && c < k; c += step)
                    if (w.y[c] > roof)
                        found.emplace_back(c, roof);
                    else if (w.kind[c] == kOpen && roof - w.y[c] <= same)
                        found.emplace_back(c, kSky);
            }
            last = i;
        }
    };
    for (int j = 0; j < w.nz; ++j)
        line(w.at(0, j), 1, w.nx);
    for (int i = 0; i < w.nx; ++i)
        line(w.at(i, 0), static_cast<std::size_t>(w.nx), w.nz);
    for (const auto& [k, roof] : found) {
        if (roof == kSky) { // (the roof's own)
            if (w.kind[k] == kOpen)
                w.kind[k] = kRoof;
            continue;
        }
        w.y[k] = w.kind[k] == kFilled ? std::min(w.y[k], roof) : roof;
        w.kind[k] = kFilled;
    }
}

// The small holes left: open cells (and walls' insides) joined up to less than kPocket square yalms, shut in by roofs over them
void close_pockets(const Work& w)
{
    const auto most = static_cast<std::size_t>(kPocket / (w.cell * w.cell));
    std::vector<bool> seen(w.kind.size(), false);
    std::vector<std::size_t> pocket;
    for (std::size_t s = 0; s < w.kind.size(); ++s) {
        if (seen[s] || w.roofed(s))
            continue;
        pocket.assign(1, s), seen[s] = true;
        for (std::size_t e = 0; e < pocket.size(); ++e) { // (all of it, a large one too: each cell once)
            const int i = static_cast<int>(pocket[e] % static_cast<std::size_t>(w.nx)), j = static_cast<int>(pocket[e] / static_cast<std::size_t>(w.nx));
            const auto add = [&](int a, int b) {
                if (a >= 0 && b >= 0 && a < w.nx && b < w.nz && !seen[w.at(a, b)] && !w.roofed(w.at(a, b)))
                    seen[w.at(a, b)] = true, pocket.push_back(w.at(a, b));
            };
            add(i - 1, j), add(i + 1, j), add(i, j - 1), add(i, j + 1);
        }
        if (pocket.size() > most)
            continue;
        for (bool more = true; more;) { // from its rim in
            more = false;
            for (const std::size_t k : pocket) {
                if (w.roofed(k))
                    continue;
                const std::int16_t roof = beside(w, static_cast<int>(k % static_cast<std::size_t>(w.nx)), static_cast<int>(k / static_cast<std::size_t>(w.nx)), w.y[k]);
                if (roof != kSky)
                    w.y[k] = roof, w.kind[k] = kFilled, more = true;
            }
        }
    }
}

// The water goes on over the open cells round it, kShore yalms, a cell at a time all round; and first each of its own is as high as the
// highest beside it, for a bed that slopes
void spread_water(const Work& w, std::vector<std::int16_t>& out)
{
    std::vector<std::pair<std::size_t, std::int16_t>> given;
    for (int pass = 0; pass <= static_cast<int>(kShore / w.cell + 0.5f); ++pass) {
        given.clear();
        for (int j = 1; j + 1 < w.nz; ++j)
            for (int i = 1; i + 1 < w.nx; ++i) {
                const std::size_t k = w.at(i, j);
                if ((out[k] == kSky) == (pass == 0))
                    continue;
                const auto step = static_cast<std::size_t>(w.nx);
                const std::int16_t y = std::min({out[k - 1], out[k + 1], out[k - step], out[k + step]});
                if (y < out[k])
                    given.emplace_back(k, y);
            }
        for (const auto& [k, y] : given)
            out[k] = y;
    }
}

// The highest roof within `reach` cells of (i, j), its own too
int highest(const Work& w, int i, int j, int reach)
{
    int y = w.y[w.at(i, j)];
    for (int b = std::max(j - reach, 0); b <= std::min(j + reach, w.nz - 1); ++b)
        for (int a = std::max(i - reach, 0); a <= std::min(i + reach, w.nx - 1); ++a)
            if (w.roofed(w.at(a, b)))
                y = std::min(y, int{w.y[w.at(a, b)]});
    return y;
}

// Whether a ceiling's back is the topmost within `reach` cells of (i, j)
bool ceiling_near(const Work& w, int i, int j, int reach)
{
    for (int b = std::max(j - reach, 0); b <= std::min(j + reach, w.nz - 1); ++b)
        for (int a = std::max(i - reach, 0); a <= std::min(i + reach, w.nx - 1); ++a)
            if (w.kind[w.at(a, b)] == kCeiling)
                return true;
    return false;
}

// The finished cells: the shelter begins just under the roof's own surface - its lowest over the cell and those round it, where they
// are one slope (a pitched roof, a hill over a cave), or the snow on it would go in steps - and a cell at a roof's edge is open,
// or the shelter reached out past its wall. In a sub-area (`rooms`) that goes for what has no ceiling by it too: Ru'Aun Gardens' islands
// are sub-areas, open to the sky, and taken for rooms their own ground was a ceiling, with snow on the plants alone (2026-12-24).
// `out` has the water already (settle_band): a roof over it takes its place
void finish(const Work& w, bool rooms, std::vector<std::int16_t>& out)
{
    const auto slope = static_cast<int>(2.5f * w.cell * kUnits);
    const int reach = std::max(1, static_cast<int>(kStep / w.cell + 0.5f));
    const auto shut = [](int y) { return static_cast<std::int16_t>(std::clamp(y, -32767, 32766) & ~1); }; // (even: a roof's, not the water's)
    for (int j = 1; j + 1 < w.nz; ++j)
        for (int i = 1; i + 1 < w.nx; ++i) {
            const std::size_t k = w.at(i, j);
            if (!w.roofed(k))
                continue;
            const auto step = static_cast<std::size_t>(w.nx);
            const bool inside = rooms && ceiling_near(w, i, j, reach);
            const auto under = static_cast<int>((inside ? -kRooms : kUnder) * kUnits);
            const bool edge = !w.roofed(k - 1) || !w.roofed(k + 1) || !w.roofed(k - step) || !w.roofed(k + step);
            if (edge && w.kind[k] != kFilled && !inside)
                continue;
            if (w.kind[k] != kRoof || inside) { // (inside: a sloping ceiling's upper side would stand out of the shelter)
                out[k] = shut(highest(w, i, j, reach) + under);
                continue;
            }
            int y = w.y[k];
            for (int b = -1; b <= 1; ++b)
                for (int a = -1; a <= 1; ++a) {
                    const std::size_t o = w.at(i + a, j + b);
                    if (w.roofed(o) && std::abs(int{w.y[o]} - int{w.y[k]}) <= slope)
                        y = std::max(y, int{w.y[o]});
                }
            out[k] = shut(y + under);
        }
}

// Every cell of the grid
void lay(const Frame& f, const zonemesh::Mesh& mesh, const zonefloor::Floors& collision, std::vector<std::int16_t>& y, std::vector<std::uint8_t>& kind,
         Grid& out)
{
    const std::size_t n = static_cast<std::size_t>(f.nx) * static_cast<std::size_t>(f.nz);
    y.assign(n, kSky), kind.assign(n, kEmpty), out.y.assign(n, kSky);
    out.slope.assign(static_cast<std::size_t>((f.nx + 1) / 2) * static_cast<std::size_t>((f.nz + 1) / 2), 0);
    Band band;
    Painted painted(f);
    for (int j = 0; j < f.nz; j += kBand) {
        band.j0 = std::max(j - kSlopeReach, 0), band.skip = j - band.j0, band.own = std::min(kBand, f.nz - j);
        band.rows = std::min(j + band.own + kSlopeReach, f.nz) - band.j0;
        lay_band(f, mesh, collision, band);
        lay_paint(f, mesh.paint, band);
        settle_band(f, band, y, kind, out.y, painted);
        slope_band(f, band, out.slope);
    }
    wet_painted(f, painted, y, kind, out.y);
}

} // namespace

bool build(const zonemesh::Mesh& mesh, const zonefloor::Floors& collision, bool rooms, Grid& out)
{
    out = Grid{};
    Frame f;
    if (!lay_out(mesh, collision, f))
        return false;
    std::vector<std::int16_t> y;
    std::vector<std::uint8_t> kind;
    lay(f, mesh, collision, y, kind, out);
    const Work w{f.nx, f.nz, f.cell, y, kind};
    fill_walls(w, kWall);
    close_gaps(w);
    close_pockets(w);
    spread_water(w, out.y);
    finish(w, rooms, out.y);
    out.nx = static_cast<unsigned>(f.nx), out.nz = static_cast<unsigned>(f.nz), out.cell = f.cell;
    out.lo[0] = f.lo[0], out.lo[1] = f.lo[1];
    out.roofed = static_cast<unsigned>(std::count_if(out.y.begin(), out.y.end(), [](std::int16_t v) { return (v & 1) == 0; })); // (kSky is odd)
    out.wet = static_cast<unsigned>(std::count_if(out.y.begin(), out.y.end(), [](std::int16_t v) { return v != kSky && (v & 1) != 0; }));
    return true;
}

} // namespace vanacore::shelter
