#include "zonemesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "dat_buf.hpp"
#include "dat_textures.hpp"

namespace vanacore::zonemesh {
namespace {

constexpr std::uint32_t kZoneDef = 0x1C, kTexture = 0x20, kZoneMesh = 0x2E;
constexpr std::size_t kRecord = 0x64;     // a placement (retail's; ROM/0's prototypes have 0x54 and aren't encrypted or read)
constexpr std::size_t kTableAt = 0x30000; // where in FFXiMain.dll its key tables are looked for from
constexpr std::uint8_t kTable2Sig[4] = {0xB8, 0xC5, 0xF7, 0x84};
constexpr float kCell = 64.0f; // the meshes are split by where they're placed, cells this wide, for the maps to skip

using Buf = vanacore::dat_buf::Buf;

struct Section {
    std::size_t at, length;
    std::uint32_t type;
};

std::vector<Section> sections(const std::vector<std::uint8_t>& dat)
{
    std::vector<Section> out;
    const Buf b{dat.data(), dat.size()};
    for (std::size_t at = 0; at + 16 <= dat.size();) {
        const std::uint32_t info = b.u32(at + 4);
        const std::size_t length = static_cast<std::size_t>(info >> 7 & 0x7FFFF) * 16;
        if (length < 16 || at + length > dat.size())
            break;
        out.push_back({at, length, info & 0x7F});
        at += length;
    }
    return out;
}

// The same of a DAT that's read a piece at a time
std::vector<Section> sections(const Source& dat)
{
    std::vector<Section> out;
    std::vector<std::uint8_t> head;
    for (std::size_t at = 0; at + 16 <= dat.size && dat.get(at, 16, head);) {
        const std::uint32_t info = Buf{head.data(), head.size()}.u32(4);
        const std::size_t length = static_cast<std::size_t>(info >> 7 & 0x7FFFF) * 16;
        if (length < 16 || at + length > dat.size)
            break;
        out.push_back({at, length, info & 0x7F});
        at += length;
    }
    return out;
}

// The section, its data from 16 on; empty when it can't be read
std::vector<std::uint8_t> copy(const Source& dat, const Section& s)
{
    std::vector<std::uint8_t> out;
    if (!dat.get(s.at, s.length, out))
        out.clear();
    return out;
}

// xi_decrypt.py decrypt_zone_objects: the XOR-0xFF stream over the body (mode over 0x1A), then the names unmasked
bool decrypt_def(std::vector<std::uint8_t>& s, const std::uint8_t* table1)
{
    constexpr std::size_t ds = 16;
    const Buf b{s.data(), s.size()};
    const std::uint32_t meta = b.u32(ds), second = b.u32(ds + 4);
    if ((meta >> 24) <= 0x1A)
        return true;
    if (table1 == nullptr || s.size() < ds + 8)
        return false;
    std::size_t length = meta & 0xFFFFFF, p = ds + 8;
    length = std::min(length, s.size() - p);
    unsigned key = table1[(second >> 24 & 0xFF) ^ 0xFF];
    for (std::size_t consumed = 0, step = 1; consumed < length; ++step) { // the key grows by 1, 2, 3...
        const std::size_t run = ((key >> 4) & 7) + 16;
        if ((key & 1) != 0 && consumed + run < length)
            for (std::size_t i = 0; i < run; ++i)
                s[p + i] ^= 0xFF;
        p += run, consumed += run;
        key += static_cast<unsigned>(step);
    }
    const std::size_t nodes = second & 0xFFFFFF;
    for (std::size_t i = 0; i < nodes; ++i) {
        const std::size_t at = ds + 0x20 + i * kRecord;
        if (at + 16 > s.size())
            break;
        for (std::size_t j = 0; j < 16; ++j)
            s[at + j] ^= 0x55;
    }
    return true;
}

// xi_decrypt.py decrypt_zone_mesh: a keyed XOR stream (mode 5 and up), then 8-byte swaps between the body's halves (+6 0xFFFF)
bool decrypt_mesh(std::vector<std::uint8_t>& s, const std::uint8_t* table1, const std::uint8_t* table2)
{
    constexpr std::size_t ds = 16;
    const Buf b{s.data(), s.size()};
    const std::uint32_t meta = b.u32(ds);
    if (s.size() < ds + 8 || (meta & 0xFFFFFF) < 8)
        return false;
    const std::size_t length = std::min<std::size_t>((meta & 0xFFFFFF) - 8, s.size() - (ds + 8));
    const unsigned index = s[ds + 5];
    if ((meta >> 24) >= 5) {
        if (table1 == nullptr)
            return false;
        unsigned key = table1[index ^ 0xF0];
        for (std::size_t i = 0; i < length; ++i) { // the key grows by 1, 2, 3... twice a byte: 2i + 1, then 2i + 2
            const unsigned step = 2 * static_cast<unsigned>(i);
            const unsigned mod = ((key & 0xFF) << 8) | (key & 0xFF);
            key += step + 1;
            s[ds + 8 + i] ^= static_cast<std::uint8_t>((mod >> (key & 7)) & 0xFF);
            key += step + 2;
        }
    }
    if (b.u16(ds + 6) == 0xFFFF) {
        if (table2 == nullptr)
            return false;
        unsigned key1 = index ^ 0xF0, key2 = table2[key1 & 0xFF];
        const std::size_t half = (length & ~static_cast<std::size_t>(0xF)) / 2;
        for (std::size_t i = 0; i < half; i += 8) {
            if (key2 & 1)
                std::swap_ranges(s.begin() + static_cast<std::ptrdiff_t>(ds + 8 + i),
                                 s.begin() + static_cast<std::ptrdiff_t>(ds + 8 + i + 8),
                                 s.begin() + static_cast<std::ptrdiff_t>(ds + 8 + i + half));
            key1 += 9, key2 += key1;
        }
    }
    return true;
}

// A mesh in its own space: each part's triangles, three corners of (x, y, z, u, v) each
struct Part {
    std::string texture;
    bool blended = false;
    std::vector<float> tris;
    std::vector<float> nrm; // 4 floats a corner beside tris': the vertex's normal (the mesh's space), and its curve (curve_of)
    std::vector<std::uint32_t> col; // the corner's vertex colour, 0xAARRGGBB, beside tris'
};
struct MeshDef {
    bool cutout = false; // its name starts with '_': the game alpha-tests it
    std::vector<Part> parts;
    std::size_t vertices = 0;
};

// How far the surface at each of a mesh's vertices is curved and smoothly shaded, 0 to 1, into the corners' nrm[3]. The game
// lights a mesh by its vertices' normals; on a rounded low-polygon shape (a rock dome, a hillside) each is the mean of the faces
// round it, a few degrees to some 30 off each of them, and the light fades smoothly across polygons that each lie flat. The sun's
// shadow maps go by the polygons: there the shadow's own edge comes out a polygon at a time, where the normals say a curve. A
// wall's vertices have its faces' own normal (0 off: flat, nothing to round), and where a building's are averaged across a corner
// (45 degrees off each wall and more) the normal is no surface's: neither is curved. So by vertex (the same place and normal,
// across the mesh's parts): the largest angle between its normal and a face round it, 1 from 5 degrees to 36, 0 under 1.5 and
// from 44. Measured (Konschtat's Crag of Dem, Southern San d'Oria's walls, 2026-11-11): a mesh's share of such vertices, or of
// smooth edges, doesn't tell the crag's meshes from the walls'; the vertices themselves do.
void curve_of(MeshDef& m)
{
    struct Key {
        std::int64_t a[6];
        bool operator==(const Key& o) const { return std::memcmp(a, o.a, sizeof a) == 0; }
    };
    struct Hash {
        std::size_t operator()(const Key& k) const
        {
            std::uint64_t h = 1469598103934665603ull;
            for (const std::int64_t v : k.a)
                h = (h ^ static_cast<std::uint64_t>(v)) * 1099511628211ull;
            return static_cast<std::size_t>(h);
        }
    };
    const auto key = [](const float* p, const float* n) {
        return Key{{std::llround(p[0] * 200.0), std::llround(p[1] * 200.0), std::llround(p[2] * 200.0), std::llround(n[0] * 50.0),
                    std::llround(n[1] * 50.0), std::llround(n[2] * 50.0)}};
    };
    // by vertex: the least cosine between its normal and a face round it; its edges' lengths, and how far along its normal the
    // vertices at their other ends lie under it (a bulge: under; a hollow: over), summed
    struct At {
        float least = 1.0f, len = 0.0f, under = 0.0f;
        int edges = 0;
    };
    std::unordered_map<Key, At, Hash> least;
    std::size_t total = 0, curved = 0;          // the mesh's corners, and those curved
    std::size_t flat = 0, gentle = 0;           // ... those flat, and those a few degrees (5 to 15) off a face
    for (int pass = 0; pass < 2; ++pass)
        for (Part& part : m.parts)
            for (std::size_t t = 0; t + 15 <= part.tris.size() && (t / 5 + 3) * 4 <= part.nrm.size(); t += 15) {
                const float* p[3] = {&part.tris[t], &part.tris[t + 5], &part.tris[t + 10]};
                float* n[3] = {&part.nrm[t / 5 * 4], &part.nrm[t / 5 * 4 + 4], &part.nrm[t / 5 * 4 + 8]};
                const float e1[3] = {p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2]};
                const float e2[3] = {p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2]};
                const float f[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
                const float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
                for (int c = 0; c < 3; ++c) {
                    const float nl = std::sqrt(n[c][0] * n[c][0] + n[c][1] * n[c][1] + n[c][2] * n[c][2]);
                    if (pass == 0) {
                        if (fl < 1e-9f || nl < 1e-6f)
                            continue; // (a sliver has no facing; a vertex without a normal stays at 0)
                        // (either side: a strip's triangles turn over one after the other)
                        const float cs = std::fabs(n[c][0] * f[0] + n[c][1] * f[1] + n[c][2] * f[2]) / (nl * fl);
                        At& at = least.try_emplace(key(p[c], n[c])).first->second;
                        at.least = std::min(at.least, cs);
                        for (int o = 1; o < 3; ++o) {
                            const float* q = p[(c + o) % 3];
                            const float d[3] = {q[0] - p[c][0], q[1] - p[c][1], q[2] - p[c][2]};
                            at.len += std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                            at.under -= (d[0] * n[c][0] + d[1] * n[c][1] + d[2] * n[c][2]) / nl;
                            at.edges++;
                        }
                    } else {
                        const auto it = nl < 1e-6f ? least.end() : least.find(key(p[c], n[c]));
                        const float off = it == least.end() ? 0.0f : std::acos(std::min(it->second.least, 1.0f)) * 57.29578f;
                        const auto step = [](float lo, float hi, float x) {
                            const float k = std::clamp((x - lo) / (hi - lo), 0.0f, 1.0f);
                            return k * k * (3.0f - 2.0f * k);
                        };
                        float& curve = part.nrm[(t / 5 + static_cast<std::size_t>(c)) * 4 + 3]; // (n[c][3])
                        curve = it == least.end() ? 0.0f : step(1.5f, 5.0f, off) * (1.0f - step(36.0f, 44.0f, off));
                        total++, curved += curve > 0.5f;
                        flat += it != least.end() && off < 1.5f, gentle += it != least.end() && off >= 5.0f && off < 15.0f;
                        if (it != least.end() && off < 5.0f)
                            curve = -1.0f - curve; // (flat: settled below)
                        // the bulge's height there (Place::normal's `lift`): the mean edge's length by the mean slope its
                        // neighbours lie under it at, a fifth of the edge at most; none in a hollow. In the normal's own length
                        if (nl >= 1e-6f) {
                            float lift = 0.0f;
                            if (it != least.end() && it->second.len > 1e-6f) {
                                const At& at = it->second;
                                lift = at.len / static_cast<float>(at.edges) * std::clamp(at.under / at.len, 0.0f, 0.2f);
                            }
                            for (int k = 0; k < 3; ++k)
                                n[c][k] *= (1.0f + std::min(lift, 30.0f)) / nl;
                        }
                    }
                }
            }
    // Only a mesh that is curved nearly all over counts (the crag's dome 78% of its corners, a hillside 75 to 95; Southern San
    // d'Oria's houses 5 to 15, its main wall 38): rock and ground. Its flat vertices are among the curved ones, a facet of the
    // same rock, which the game shades with the rest (left flat they kept the maps' shadow, whole dark triangles inside the
    // ramp). A building's mesh has none: its walls lean and their normals are smoothed across the bends (curved, by the vertex,
    // over whole faces), and shaded by them a wall under a high sun went dark in bands where the maps and sun_map's edge-on fade
    // had it lit (Southern San d'Oria, 2026-11-11)
    const bool rock = total > 0 && curved * 10 >= total * 6;
    // Between the two, a mesh half rock and half not (the Crag of Holla's arm and its pillared base are one, 45% curved): its gently
    // curved corners 15% of them and its flat ones a fifth at most (San d'Oria's houses: 9 and 26). There a triangle counts only
    // where all three of its corners are curved; a wall's, between flat corners or averaged ones, stays as the maps have it
    const bool mixed = !rock && total > 0 && curved * 10 >= total * 4 && gentle * 20 >= total * 3 && flat * 5 <= total;
    if (mixed)
        for (Part& part : m.parts)
            for (std::size_t i = 0; i + 12 <= part.nrm.size(); i += 12) {
                float* n = &part.nrm[i];
                if (n[3] < 0.5f || n[7] < 0.5f || n[11] < 0.5f)
                    n[3] = n[7] = n[11] = 0.0f;
            }
    for (Part& part : m.parts)
        for (std::size_t i = 3; i < part.nrm.size(); i += 4) {
            float* n = &part.nrm[i - 3];
            if (rock) {
                if (n[3] < 0.0f)
                    n[3] = 1.0f;
                continue;
            }
            if (mixed && n[3] > 0.0f)
                continue;
            const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            for (int k = 0; k < 3; ++k)
                n[k] = l > 1e-6f ? n[k] / l : 0.0f; // (no bulge's height either)
            n[3] = 0.0f;
        }
}

// xi_export.py parse_zone_mesh_section, retail's layout (xim: the part count at +0x40, no chained groups)
bool parse_mesh(const std::vector<std::uint8_t>& s, std::string& name, MeshDef& m)
{
    constexpr std::size_t ds = 16;
    const Buf b{s.data(), s.size()};
    const unsigned config = s.size() > ds + 4 ? s[ds + 4] : 0;
    const bool strip = (config & 1) != 0;
    const std::size_t stride = (config & 2) != 0 ? 48 : 36;
    name = b.name(ds + 0x10);
    m.cutout = !name.empty() && name[0] == '_';
    if (b.u32(ds + 0x20) == 0)
        return false; // a collision model: a box, no geometry
    const std::uint32_t parts = b.u32(ds + 0x40);
    std::size_t p = ds + 0x20 + b.u32(ds + 0x3C);
    for (std::uint32_t k = 0; k < parts && k < 256; ++k) {
        if (!b.in(p, 20))
            return !m.parts.empty();
        Part part;
        part.texture = b.name(p);
        const unsigned nverts = b.u16(p + 16), flags = b.u16(p + 18);
        part.blended = (flags & 0x8000) != 0;
        const std::size_t verts = p + 20, after = verts + nverts * stride;
        if (!b.in(verts, nverts * stride + 4))
            return !m.parts.empty();
        const unsigned nidx = b.u16(after);
        const std::size_t idx = after + 4;
        if (!b.in(idx, nidx * 2u))
            return !m.parts.empty();
        auto corner = [&](unsigned i) {
            if (i >= nverts)
                return false;
            const std::size_t v = verts + i * stride, n = v + stride - 24; // (position [, a second], normal, colour, uv)
            part.tris.insert(part.tris.end(), {b.f32(v), b.f32(v + 4), b.f32(v + 8), b.f32(v + stride - 8), b.f32(v + stride - 4)});
            part.nrm.insert(part.nrm.end(), {b.f32(n), b.f32(n + 4), b.f32(n + 8), 0.0f});
            part.col.push_back(b.u32(v + stride - 12)); // (position [, a second], normal, colour, uv)
            return true;
        };
        auto triangle = [&](unsigned a, unsigned c, unsigned d) {
            const std::size_t was = part.tris.size(), was_n = part.nrm.size(), was_c = part.col.size();
            if (!(corner(a) && corner(c) && corner(d)))
                part.tris.resize(was), part.nrm.resize(was_n), part.col.resize(was_c);
        };
        if (strip) {
            // degenerate triangles restart the strip; the winding doesn't matter to a shadow (drawn both sides)
            for (unsigned t = 0; t + 2 < nidx; ++t) {
                const unsigned i0 = b.u16(idx + t * 2u), i1 = b.u16(idx + t * 2u + 2), i2 = b.u16(idx + t * 2u + 4);
                if (i0 != i1 && i1 != i2 && i0 != i2)
                    triangle(i0, i1, i2);
            }
        } else {
            for (unsigned t = 0; t + 2 < nidx; t += 3)
                triangle(b.u16(idx + t * 2u), b.u16(idx + t * 2u + 2), b.u16(idx + t * 2u + 4));
        }
        m.vertices += nverts;
        m.parts.push_back(std::move(part));
        p = (idx + nidx * 2u + 3) & ~static_cast<std::size_t>(3);
    }
    curve_of(m);
    return !m.parts.empty();
}

// A placement's matrix (xi_export.py trs_matrix, xim's rotateZYX): translate * Rz * Ry * Rx * scale, as 3 columns and the origin
struct Place {
    float c[3][3], o[3];
    void at(const float* v, float* out) const
    {
        for (int k = 0; k < 3; ++k)
            out[k] = c[0][k] * v[0] + c[1][k] * v[1] + c[2][k] * v[2] + o[k];
    }
    // a normal: through the matrix's inverse transpose (its columns over their lengths squared: a scale, mirrored or not), unit -
    // but for what its length carries past one, the bulge's height at the vertex (curve_of), which comes out in the world's
    // units (by the mean of the three scales) the same way: 1 + height long
    void normal(const float* n, float* out) const
    {
        const float lift = std::max(std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) - 1.0f, 0.0f);
        float k2[3];
        for (int i = 0; i < 3; ++i)
            k2[i] = std::max(c[i][0] * c[i][0] + c[i][1] * c[i][1] + c[i][2] * c[i][2], 1e-20f);
        for (int k = 0; k < 3; ++k)
            out[k] = c[0][k] * n[0] / k2[0] + c[1][k] * n[1] / k2[1] + c[2][k] * n[2] / k2[2];
        const float l = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
        const float to = 1.0f + lift * (std::sqrt(k2[0]) + std::sqrt(k2[1]) + std::sqrt(k2[2])) / 3.0f;
        for (int k = 0; k < 3; ++k)
            out[k] = l > 1e-12f ? out[k] / l * to : 0.0f;
    }
};

Place place_of(const Buf& b, std::size_t r)
{
    const float rx = b.f32(r + 0x1C), ry = b.f32(r + 0x20), rz = b.f32(r + 0x24);
    const float sx = std::sin(rx), sy = std::sin(ry), sz = std::sin(rz), cx = std::cos(rx), cy = std::cos(ry), cz = std::cos(rz);
    const float k[3] = {b.f32(r + 0x28), b.f32(r + 0x2C), b.f32(r + 0x30)};
    const float cols[3][3] = {{cy * cz, cy * sz, -sy},
                              {sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy},
                              {cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy}};
    Place pl{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            pl.c[i][j] = cols[i][j] * k[i];
    pl.o[0] = b.f32(r + 0x10), pl.o[1] = b.f32(r + 0x14), pl.o[2] = b.f32(r + 0x18);
    return pl;
}

// a mesh's name without its level of detail
std::string base_name(const std::string& id)
{
    const bool lod = id.size() > 2 && id[id.size() - 2] == '_' && (id.back() == 'l' || id.back() == 'm' || id.back() == 'h');
    return lod ? id.substr(0, id.size() - 2) : id;
}

// a placement's mesh: a level of detail's the most detailed there is, else its own name (xi_export.py resolve_mesh_name, the
// high one first). A placement named _m or _l is drawn by the game as its _h within its high-detail distance (+0x38): Ru'Lude
// Gardens' palace hall is placed as dai_in_m (645 triangles, its roof at y -12) within 50 of which the game draws dai_in_h (2,335,
// the hall's ceiling at -19); taken as named, the hall had no ceiling in the shadows (2026-11-04)
const MeshDef* resolve(const std::unordered_map<std::string, MeshDef>& meshes, const std::string& id)
{
    const std::string base = base_name(id);
    for (const char* suffix : {"_h", "_m", "_l"}) {
        const auto it = meshes.find(base + suffix);
        if (it != meshes.end())
            return &it->second;
    }
    const auto it = meshes.find(id);
    return it != meshes.end() ? &it->second : nullptr;
}

// The triangles of a cell, solid or one cut-out texture's: their place in Mesh::pos or Mesh::cut, and how many of its corners are
// laid there so far
struct Bucket {
    std::uint32_t first = 0, corners = 0, laid = 0;
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
};

constexpr std::uint64_t kRtOnly = 1ull << 62; // (a bucket's key: the part is for the ray-traced reflections alone)

std::int32_t texture_of_key(std::uint64_t key)
{
    return static_cast<std::int32_t>((key >> 32) & 0xFFFF) - 1;
}

int stand_in_of_key(std::uint64_t key)
{
    return static_cast<int>((key >> 48) & 0x3FFF);
}

std::uint64_t bucket_key(const float* o, std::int32_t texture, bool rt_only, int stand_in)
{
    const auto cx = static_cast<std::int32_t>(std::floor(o[0] / kCell)) & 0xFFFF;
    const auto cz = static_cast<std::int32_t>(std::floor(o[2] / kCell)) & 0xFFFF;
    return static_cast<std::uint64_t>(static_cast<std::uint32_t>(stand_in) & 0x3FFFu) << 48 |
           static_cast<std::uint64_t>(static_cast<std::uint32_t>(texture + 1) & 0xFFFFu) << 32 | static_cast<std::uint32_t>(cx) << 16 |
           static_cast<std::uint32_t>(cz) | (rt_only ? kRtOnly : 0);
}

// the names resolve() looks for a placement's mesh under, of every placement in the ZoneDef `b`
std::unordered_set<std::string> placed_names(const Buf& b)
{
    std::unordered_set<std::string> out;
    const std::size_t nodes = b.u32(16 + 4) & 0xFFFFFF;
    for (std::size_t i = 0; i < nodes && b.in(16 + 0x20 + i * kRecord, kRecord); ++i) {
        const std::string id = b.name(16 + 0x20 + i * kRecord);
        if (!out.insert(id).second)
            continue;
        for (const char* suffix : {"_h", "_m", "_l"})
            out.insert(base_name(id) + suffix);
    }
    return out;
}

// the meshes' sections, decrypted and parsed, one at a time; a name had twice keeps the one with more vertices. Those the ZoneDef
// `b` doesn't place aren't kept (a ride's scenery, which its effects draw: 150 MB of the 189 above). How many names there were
std::size_t read_meshes(const Source& dat, const std::vector<Section>& all, const Buf& b, const std::uint8_t* table1,
                        const std::uint8_t* table2, std::unordered_map<std::string, MeshDef>& meshes)
{
    const std::unordered_set<std::string> wanted = placed_names(b);
    std::unordered_set<std::string> names;
    for (const Section& sec : all) {
        if (sec.type != kZoneMesh)
            continue;
        std::vector<std::uint8_t> s = copy(dat, sec);
        std::string name;
        MeshDef m;
        if (!decrypt_mesh(s, table1, table2) || !parse_mesh(s, name, m) || name.empty())
            continue;
        names.insert(name);
        if (!wanted.contains(name))
            continue;
        const auto it = meshes.find(name);
        if (it == meshes.end() || it->second.vertices < m.vertices)
            meshes[name] = std::move(m);
    }
    return names.size();
}

// The DAT's textures: the section of each, by its name without the trailing spaces (the first with it)
struct Textures {
    const Source& dat;
    std::unordered_map<std::string, Section> at;

    Textures(const Source& from, const std::vector<Section>& all) : dat(from)
    {
        constexpr std::size_t kHead = 16 + 57; // as far as dat_textures::list looks
        std::vector<std::uint8_t> head;
        for (const Section& s : all)
            if (s.type == kTexture && s.length >= kHead && dat.get(s.at, kHead, head))
                for (const dat_textures::Header& h : dat_textures::list(head))
                    at.emplace(dat_textures::trimmed(h.name), s);
    }
    bool decode(const std::string& name, dat_textures::Header& h, std::vector<std::uint32_t>& argb) const
    {
        const auto it = at.find(dat_textures::trimmed(name));
        if (it == at.end())
            return false;
        const std::vector<std::uint8_t> s = copy(dat, it->second);
        return dat_textures::find(s, name, h) && dat_textures::decode(s, h, argb);
    }
};

// the cut-out textures by name, decoded from the DAT once each: their index in out.textures, -1 when it hasn't it
std::int32_t texture_of(const Textures& dat, const std::string& name, Mesh& out, std::unordered_map<std::string, std::int32_t>& known)
{
    const auto it = known.find(name);
    if (it != known.end())
        return it->second;
    std::int32_t index = -1;
    dat_textures::Header h;
    std::vector<std::uint32_t> argb;
    if (!name.empty() && dat.decode(name, h, argb) && h.width && h.height) {
        index = static_cast<std::int32_t>(out.textures.size());
        out.textures.push_back({name, h.width, h.height, std::move(argb)});
    }
    known[name] = index;
    return index;
}

// what a placement leaves out: a collision stand-in (draw distance 1.0: the client never draws it), and what moves (a door,
// '_' block id, and a lift, '@': their shadows would stay where they first stood)
int left_out(const Buf& b, std::size_t r)
{
    if (b.f32(r + 0x40) == 1.0f)
        return 1;
    const std::uint8_t block = b.in(r + 0x34, 1) ? b.p[r + 0x34] : 0;
    return block == '_' || block == '@' ? 2 : 0;
}

// The sub-area a placement stands in for (sub_areas; 0 none; a key has 14 bits for it: the game's are under 600)
int stand_in_of(const Buf& b, std::size_t r)
{
    const std::uint32_t id = b.u32(r + 0x50);
    return id <= 0x3FFF ? static_cast<int>(id) : 0;
}

// A placement drawn: its mesh, its record in the ZoneDef, whether it moves (for the reflections alone), and what it stands in for
struct Placed {
    const MeshDef* m;
    std::size_t record;
    bool moving;
    int stand_in;
};

// A part of a placement and the textures it takes: the cut-out's (-1: solid), and with `shade` a solid one's own
struct Piece {
    const Part* part;
    std::int32_t texture, own;
    Bucket* to;
};

using Buckets = std::unordered_map<std::uint64_t, Bucket>;

// Why: laid cell by cell in vectors of their own that grew as they filled, then copied into the Mesh's, North Gustaberg's 1.17
// million triangles were held twice over, some 230 MB at the most for the 92 that are kept, and a player's 32-bit game, short of
// memory after hours of play, had no room for them: its shadows came from what the game draws instead (2026-12-23). So the
// corners are counted first, the Mesh's arrays taken once at their size, and each corner written straight to its place.

// a placement's parts, each with its bucket, its corners counted there
void count(const Placed& p, const Place& pl, const Textures& dat, Mesh& out, Buckets& buckets,
           std::unordered_map<std::string, std::int32_t>& textures, bool shade, std::vector<Piece>& pieces)
{
    for (const Part& part : p.m->parts) {
        // (a blended part is left out of the reflections' tree too: the water's sheets, light shafts and the like laid as surfaces
        // came out as panes of glass across the floor, 2026-11-25. A mover is in it where it stands at the start, for the
        // reflections alone: the sun's shadows would keep it where it first stood)
        if (part.blended) {
            out.blended++;
            continue;
        }
        const std::int32_t texture = p.m->cutout ? texture_of(dat, part.texture, out, textures) : -1;
        const std::int32_t own = shade && texture < 0 ? texture_of(dat, part.texture, out, textures) : -1;
        Bucket& bk = buckets[bucket_key(pl.o, texture, p.moving, p.stand_in)]; // (a map's values stay where they are as it grows)
        bk.corners += static_cast<std::uint32_t>(part.tris.size() / 5);
        out.triangles += part.tris.size() / 15;
        pieces.push_back({&part, texture, own, &bk});
    }
}

// the buckets one after the other in the Mesh's arrays, by their keys, and the arrays' room
void make_room(Buckets& buckets, Mesh& out, bool shade)
{
    std::vector<std::pair<std::uint64_t, Bucket*>> order;
    for (auto& [key, bk] : buckets)
        order.emplace_back(key, &bk);
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::uint32_t solid = 0, cut = 0;
    for (const auto& [key, bk] : order) {
        std::uint32_t& at = texture_of_key(key) < 0 ? solid : cut;
        bk->first = at, at += bk->corners;
    }
    out.pos.resize(std::size_t{solid} * 3), out.nrm.resize(std::size_t{solid} * 4), out.cut.resize(std::size_t{cut} * 5);
    if (shade)
        out.uv.resize(std::size_t{solid} * 2), out.col.resize(solid), out.tex.resize(solid / 3), out.cut_col.resize(cut);
}

// a piece's corners in the world, into its bucket's next places
void lay(const Piece& pc, const Place& pl, Mesh& out, bool shade)
{
    const Part& part = *pc.part;
    Bucket& bk = *pc.to;
    for (std::size_t i = 0; i + 5 <= part.tris.size(); i += 5) {
        const std::size_t c = i / 5, at = std::size_t{bk.first} + bk.laid++;
        const std::uint32_t colour = c < part.col.size() ? part.col[c] : 0xFF808080u;
        const float* uv = &part.tris[i + 3];
        float w[3];
        pl.at(&part.tris[i], w);
        for (int k = 0; k < 3; ++k)
            bk.lo[k] = std::min(bk.lo[k], w[k]), bk.hi[k] = std::max(bk.hi[k], w[k]);
        if (pc.texture >= 0) {
            float* to = &out.cut[at * 5];
            std::copy(w, w + 3, to), std::copy(uv, uv + 2, to + 3);
            if (shade)
                out.cut_col[at] = colour;
            continue;
        }
        std::copy(w, w + 3, &out.pos[at * 3]);
        if (c * 4 + 4 <= part.nrm.size()) { // (none: left 0)
            pl.normal(&part.nrm[c * 4], &out.nrm[at * 4]);
            out.nrm[at * 4 + 3] = part.nrm[c * 4 + 3];
        }
        if (shade) {
            std::copy(uv, uv + 2, &out.uv[at * 2]);
            out.col[at] = colour, out.tex[at / 3] = pc.own;
        }
    }
}

// the buckets as the Mesh's ranges, in the order they lie in
void list_ranges(const Buckets& buckets, Mesh& out)
{
    std::vector<std::pair<std::uint64_t, const Bucket*>> order;
    for (const auto& [key, bk] : buckets)
        if (bk.corners != 0)
            order.emplace_back(key, &bk);
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [key, bk] : order) {
        Range r;
        r.first = bk->first, r.count = bk->corners;
        r.texture = texture_of_key(key);
        r.rt_only = (key & kRtOnly) != 0;
        r.stand_in = stand_in_of_key(key);
        std::memcpy(r.lo, bk->lo, sizeof r.lo), std::memcpy(r.hi, bk->hi, sizeof r.hi);
        out.ranges.push_back(r);
    }
}

// Mesh::paint: what of the zone is painted as water. A pond's rim is both ways round by turns: its bed with the grass blended over it,
// and the grass with the bed blended over that, by the textures' alpha
constexpr const char* kPaint = "riv";

struct Painter {
    const Textures& dat;
    Paint& out;
    std::unordered_map<std::string, std::int32_t> known;

    static bool water(const Part& part) { return part.texture.find(kPaint) != std::string::npos; }

    std::int32_t sheet_of(const std::string& name)
    {
        const auto [it, fresh] = known.try_emplace(name, -1);
        dat_textures::Header h;
        std::vector<std::uint32_t> argb;
        if (fresh && dat.decode(name, h, argb) && h.width && h.height) {
            Paint::Sheet s{h.width, h.height, {}};
            s.alpha.reserve(argb.size());
            for (const std::uint32_t c : argb)
                s.alpha.push_back(static_cast<std::uint8_t>(c >> 24));
            it->second = static_cast<std::int32_t>(out.sheets.size());
            out.sheets.push_back(std::move(s));
        }
        return it->second;
    }
    void lay(const Part& part, const Place& pl)
    {
        const std::int32_t sheet = part.blended ? sheet_of(part.texture) : -1;
        if (part.blended && sheet < 0)
            return;
        out.parts.push_back({static_cast<std::uint32_t>(out.at.size() / 6), static_cast<std::uint32_t>(part.tris.size() / 5), sheet, water(part)});
        for (std::size_t i = 0; i + 5 <= part.tris.size(); i += 5) {
            const float alpha = i / 5 < part.col.size() ? static_cast<float>(part.col[i / 5] >> 24) / 128.0f : 1.0f;
            float w[3];
            pl.at(&part.tris[i], w);
            out.at.insert(out.at.end(), {w[0], w[1], w[2], part.tris[i + 3], part.tris[i + 4], alpha});
        }
    }
    void mesh(const MeshDef& m, const Place& pl, bool blended)
    {
        if (std::none_of(m.parts.begin(), m.parts.end(), water))
            return;
        for (const Part& part : m.parts)
            if (part.blended == blended && (blended || water(part)))
                lay(part, pl);
    }
};

// the triangles of what stands still, blended parts apart
std::size_t still_triangles(const std::vector<Placed>& placed)
{
    std::size_t n = 0;
    for (const Placed& p : placed)
        for (const Part& part : p.m->parts)
            n += p.moving || part.blended ? 0 : part.tris.size() / 15;
    return n;
}

} // namespace

Source source(const std::vector<std::uint8_t>& dat)
{
    return {dat.size(), [&dat](std::size_t at, std::size_t length, std::vector<std::uint8_t>& out) {
                if (at > dat.size() || length > dat.size() - at)
                    return false;
                const auto from = dat.begin() + static_cast<std::ptrdiff_t>(at);
                out.assign(from, from + static_cast<std::ptrdiff_t>(length));
                return true;
            }};
}

bool drawn_with(const std::vector<std::uint8_t>& dat, const std::uint8_t* table1, const std::uint8_t* table2,
                const std::vector<std::string>& textures, std::vector<float>& tris)
{
    const std::vector<Section> all = sections(dat);
    const auto def = std::find_if(all.begin(), all.end(), [](const Section& s) { return s.type == kZoneDef; });
    if (def == all.end())
        return false;
    const Source from = source(dat);
    std::vector<std::uint8_t> zd = copy(from, *def);
    if (!decrypt_def(zd, table1))
        return false;
    const Buf b{zd.data(), zd.size()};
    std::unordered_map<std::string, MeshDef> meshes;
    read_meshes(from, all, b, table1, table2, meshes);
    const auto wanted = [&](const Part& part) {
        return !part.blended && std::any_of(textures.begin(), textures.end(),
                                            [&](const std::string& t) { return part.texture.find(t) != std::string::npos; });
    };
    const std::size_t nodes = b.u32(16 + 4) & 0xFFFFFF;
    for (std::size_t i = 0; i < nodes && b.in(16 + 0x20 + i * kRecord, kRecord); ++i) {
        const std::size_t r = 16 + 0x20 + i * kRecord;
        const MeshDef* m = left_out(b, r) == 0 ? resolve(meshes, b.name(r)) : nullptr;
        if (m == nullptr)
            continue;
        const Place pl = place_of(b, r);
        for (const Part& part : m->parts) {
            if (!wanted(part))
                continue;
            for (std::size_t c = 0; c + 5 <= part.tris.size(); c += 5) {
                float w[3];
                pl.at(&part.tris[c], w);
                tris.insert(tris.end(), w, w + 3);
            }
        }
    }
    return true;
}

bool read(const Source& dat, const std::uint8_t* table1, const std::uint8_t* table2, Mesh& out, std::string& why,
          bool shade, std::size_t shade_most)
{
    out = Mesh{};
    const std::vector<Section> all = sections(dat);
    const auto def = std::find_if(all.begin(), all.end(), [](const Section& s) { return s.type == kZoneDef; });
    if (def == all.end()) {
        why = "no ZoneDef section";
        return false;
    }
    std::vector<std::uint8_t> zd = copy(dat, *def);
    if (!decrypt_def(zd, table1)) {
        why = "its ZoneDef is encrypted and FFXiMain.dll's key table wasn't found";
        return false;
    }
    const Buf b{zd.data(), zd.size()};
    std::unordered_map<std::string, MeshDef> meshes;
    out.meshes = static_cast<unsigned>(read_meshes(dat, all, b, table1, table2, meshes));
    const std::size_t nodes = b.u32(16 + 4) & 0xFFFFFF;
    std::vector<Placed> placed;
    for (std::size_t i = 0; i < nodes; ++i) {
        const std::size_t r = 16 + 0x20 + i * kRecord;
        if (!b.in(r, kRecord))
            break;
        out.placements++;
        const int why_out = left_out(b, r);
        if (why_out != 0)
            (why_out == 1 ? out.stand_ins : out.moving)++;
        if (why_out == 1 || (why_out == 2 && !shade))
            continue;
        const MeshDef* m = resolve(meshes, b.name(r));
        if (m == nullptr) {
            if (out.unfound++ < 8)
                out.unfound_names.push_back(b.name(r));
            continue;
        }
        out.placed++;
        placed.push_back({m, r, why_out == 2, stand_in_of(b, r)});
    }
    shade = shade && still_triangles(placed) <= shade_most;
    Buckets buckets;
    const Textures sheets(dat, all);
    std::unordered_map<std::string, std::int32_t> textures;
    std::vector<Piece> pieces;
    std::vector<std::size_t> ends; // (each placement's pieces end here)
    for (const Placed& p : placed) {
        if (shade || !p.moving)
            count(p, place_of(b, p.record), sheets, out, buckets, textures, shade, pieces);
        ends.push_back(pieces.size());
    }
    make_room(buckets, out, shade);
    for (std::size_t i = 0, k = 0; i < placed.size(); ++i)
        for (const Place pl = place_of(b, placed[i].record); k < ends[i]; ++k)
            lay(pieces[k], pl, out, shade);
    Painter painter{sheets, out.paint, {}};
    for (const bool blended : {false, true})
        for (const Placed& p : placed)
            if (!p.moving)
                painter.mesh(*p.m, place_of(b, p.record), blended);
    list_ranges(buckets, out);
    if (out.ranges.empty()) {
        why = "nothing placed";
        return false;
    }
    return true;
}

// The 0x36 section: from 16, "RID", the table's offset (from 16) at +0x10; there, a count, 12 bytes and the volumes, 0x40 bytes
// each: what it is at +0x24 ('m' a sub-area, 'z' a zone line, '_' a door...), its parameter at +0x2C (a sub-area's id; 0 out of
// every sub-area)
std::vector<int> sub_areas(const std::vector<std::uint8_t>& dat)
{
    constexpr std::uint32_t kInteraction = 0x36;
    constexpr std::size_t ds = 16, kVolume = 0x40;
    std::vector<int> out;
    for (const Section& s : sections(dat)) {
        const Buf b{dat.data() + s.at, s.length};
        if (s.type != kInteraction || !b.in(ds, 0x14) || std::memcmp(b.p + ds, "RID", 3) != 0)
            continue;
        const std::size_t table = ds + b.u32(ds + 0x10), n = b.u32(table);
        for (std::size_t i = 0; i < n && b.in(table + 16 + i * kVolume, kVolume); ++i) {
            const std::size_t v = table + 16 + i * kVolume;
            const auto id = static_cast<int>(b.u32(v + 0x2C));
            if (b.p[v + 0x24] == 'm' && id > 0 && std::find(out.begin(), out.end(), id) == out.end())
                out.push_back(id);
        }
    }
    return out;
}

bool key_table2(const std::vector<std::uint8_t>& dll, std::uint8_t out[256])
{
    if (dll.size() < kTableAt + 4)
        return false;
    const auto from = dll.begin() + static_cast<std::ptrdiff_t>(kTableAt);
    const auto at = std::search(from, dll.end(), kTable2Sig, kTable2Sig + 4);
    if (at == dll.end() || static_cast<std::size_t>(dll.end() - at) < 256)
        return false;
    std::memcpy(out, &*at, 256);
    return true;
}

} // namespace vanacore::zonemesh
