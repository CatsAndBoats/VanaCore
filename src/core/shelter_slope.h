// How level the zone's own surface is round each place under the sky, for the settling snow (gfx_d3d12_snow_hlsl.h snow_slope): laid
// with the roofs, from the same triangles. The snow lies by the vertices' normals, which on a cliff lean to the sky, and no more
// than the slope round it allows; that slope was read off the picture, from the pixels a yalm or so round each one, so it was one
// thing from afar and another near by, and another again from each side: a cliff's snow changed as one walked up to it (Lufaise
// Meadows' lagoon, issue 114). shelter.cpp includes this; it is no file of its own.
#pragma once

constexpr int kSlopeReach = 3;       // cells looked at each way round one
constexpr float kSlopeNear = 1.2f;   // yalms: the nearest count the most, those this far a seventh of that
constexpr float kSlopePast = 1.75f;  // ... and none from here on

// The triangle (a, b, c)'s, whichever way round it is
Facing facing_of(const float* a, const float* b, const float* c)
{
    const float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
    const float px = uy * vz - uz * vy, py = uz * vx - ux * vz, pz = ux * vy - uy * vx, l = std::sqrt(px * px + py * py + pz * pz);
    if (!(l > 1e-9f))
        return {};
    const float s = (py > 0.0f ? -1.0f : 1.0f) / l, up = std::fabs(py) / l; // (the world's y counts down)
    return {px * s, up, pz * s, 1.0f / std::max(up, 0.1f)};
}

float ramp(float lo, float hi, float v)
{
    const float t = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The mean of how far the surface round cell (i, j) of the band faces up, by its area: the nearer the more, and not what is turned far
// from the cell's own (the ground at a spire's foot, a wall beside a ledge)
float slope_at(const Frame& f, const Band& b, int i, int j)
{
    const auto at = [&](int a, int c) { return static_cast<std::size_t>(c) * static_cast<std::size_t>(f.nx) + static_cast<std::size_t>(a); };
    const Facing& own = b.face[at(i, j)];
    const float y = b.top[at(i, j)];
    float sum = 0.0f, all = 0.0f;
    for (int c = std::max(j - kSlopeReach, 0); c <= std::min(j + kSlopeReach, b.rows - 1); ++c)
        for (int a = std::max(i - kSlopeReach, 0); a <= std::min(i + kSlopeReach, f.nx - 1); ++a) {
            const Facing& o = b.face[at(a, c)];
            const float dx = static_cast<float>(a - i) * f.cell, dz = static_cast<float>(c - j) * f.cell, dy = b.top[at(a, c)] - y;
            const float d2 = dx * dx + dz * dz + dy * dy;
            if (!(o.cover > 0.0f) || d2 >= kSlopePast * kSlopePast)
                continue;
            const float near2 = kSlopeNear * kSlopeNear, fade = d2 > near2 ? 1.0f - ramp(kSlopeNear, kSlopePast, std::sqrt(d2)) : 1.0f;
            const float w = o.cover * (1.0f - 0.85f * std::min(d2 / near2, 1.0f)) * fade * ramp(0.15f, 0.4f, own.x * o.x + own.up * o.up + own.z * o.z);
            sum += w * o.up, all += w;
        }
    return all > 0.0f ? sum / all : own.up;
}

// The band's own rows into the grid's slopes, a cell of theirs for each two by two of its (kBand is even, so a band ends on one)
void slope_band(const Frame& f, const Band& b, std::vector<std::uint8_t>& out)
{
    const int wide = (f.nx + 1) / 2;
    for (int j = b.skip; j < b.skip + b.own; j += 2)
        for (int i = 0; i < f.nx; i += 2) {
            float up[2] = {-1.0f, -1.0f};
            for (int k = 0; k < 2; ++k) { // (two of the four, corner to corner)
                const int a = i + k, c = j + k;
                if (a < f.nx && c < b.skip + b.own && b.face[static_cast<std::size_t>(c) * static_cast<std::size_t>(f.nx) + static_cast<std::size_t>(a)].cover > 0.0f)
                    up[k] = slope_at(f, b, a, c);
            }
            const float most = std::max(up[0], up[1]), least = std::min(up[0], up[1]);
            if (most < 0.0f)
                continue;
            // (a tree's trunk on the ground, a cliff's foot: the ground's, as what stands up goes by its own facing there)
            const float apart = most * least + std::sqrt(std::max((1.0f - most * most) * (1.0f - least * least), 0.0f));
            const float v = least < 0.0f || apart < 0.4f ? most : 0.5f * (most + least);
            out[static_cast<std::size_t>((b.j0 + j) / 2) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(i / 2)] =
                static_cast<std::uint8_t>(std::clamp(v * 254.0f + 1.5f, 1.0f, 255.0f));
        }
}
