#include "texmips.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include "d3d8.hpp"
#include "log.hpp"
#include "scan.hpp"

namespace vanacore::texmips {
namespace {

// The texture fill's loop over the smaller levels: mov eax,[esp+18h] (the level above); mov ecx,[esp+14h] (this level);
// push ebp (0: no colour key); push 5 (D3DX_FILTER_BOX); push ebp, push ebp (no source rectangle, no palette); push eax;
// push ebp, push ebp (no destination rectangle, no palette); push ecx; call D3DXLoadSurfaceFromSurface
constexpr char kMipCall[] = "8B 44 24 18 8B 4C 24 14 55 6A 05 55 55 50 55 55 51 E8";
constexpr std::ptrdiff_t kCall = 17;
constexpr DWORD kDxt1 = 0x31545844; // 'DXT1'
constexpr DWORD kDxt3 = 0x33545844; // 'DXT3'
constexpr DWORD kFilterBox = 5;     // D3DX_FILTER_BOX
constexpr DWORD kLockReadOnly = 0x10;

using LoadSurface = HRESULT(__stdcall*)(void* dst, const void* dst_palette, const RECT* dst_rect, void* src,
                                        const void* src_palette, const RECT* src_rect, DWORD filter, DWORD colour_key);
LoadSurface g_d3dx = nullptr; // the game's D3DXLoadSurfaceFromSurface

struct Rgba {
    std::uint8_t r, g, b, a;
};

struct Image {
    unsigned w = 0, h = 0;
    std::vector<Rgba> px;
};

// The level made last, on the game's thread: its texels before they were encoded, and the blocks written, so the next
// level down is made from those texels while its source still holds those blocks
struct Last {
    void* surface = nullptr;
    Image image;
    std::vector<std::uint8_t> blocks;
};
thread_local Last t_last;

std::uint16_t u16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | p[1] << 8); }
std::uint32_t u32(const std::uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24; }

void put16(std::uint8_t* p, std::uint16_t v) { p[0] = static_cast<std::uint8_t>(v), p[1] = static_cast<std::uint8_t>(v >> 8); }
void put32(std::uint8_t* p, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        p[i] = static_cast<std::uint8_t>(v >> (8 * i));
}

unsigned block_bytes(DWORD format) { return format == kDxt1 ? 8u : 16u; }

Rgba from565(std::uint16_t c)
{
    const unsigned r = c >> 11 & 31, g = c >> 5 & 63, b = c & 31;
    return {static_cast<std::uint8_t>(r << 3 | r >> 2), static_cast<std::uint8_t>(g << 2 | g >> 4),
            static_cast<std::uint8_t>(b << 3 | b >> 2), 255};
}

Rgba mix(Rgba a, Rgba b, unsigned wa, unsigned wb)
{
    const unsigned d = wa + wb;
    return {static_cast<std::uint8_t>((a.r * wa + b.r * wb) / d), static_cast<std::uint8_t>((a.g * wa + b.g * wb) / d),
            static_cast<std::uint8_t>((a.b * wa + b.b * wb) / d), 255};
}

// A colour block's four colours: four-colour mode, or (DXT1 with c0 <= c1) three colours and a clear one
bool three_colour(std::uint16_t c0, std::uint16_t c1, bool dxt1) { return dxt1 && c0 <= c1; }

void palette(std::uint16_t c0, std::uint16_t c1, bool dxt1, Rgba (&p)[4])
{
    p[0] = from565(c0), p[1] = from565(c1);
    if (three_colour(c0, c1, dxt1)) {
        p[2] = mix(p[0], p[1], 1, 1);
        p[3] = {0, 0, 0, 0};
    } else {
        p[2] = mix(p[0], p[1], 2, 1);
        p[3] = mix(p[0], p[1], 1, 2);
    }
}

// --- decoding a level -----------------------------------------------------------------------------------------------

void decode_block(const std::uint8_t* b, DWORD format, Rgba (&out)[16])
{
    const bool dxt1 = format == kDxt1;
    const std::uint8_t* colour = dxt1 ? b : b + 8;
    Rgba p[4];
    palette(u16(colour), u16(colour + 2), dxt1, p);
    const std::uint32_t indices = u32(colour + 4);
    for (unsigned i = 0; i < 16; ++i) {
        out[i] = p[indices >> (2 * i) & 3];
        if (!dxt1)
            out[i].a = static_cast<std::uint8_t>((b[i / 2] >> (4 * (i & 1)) & 15) * 17);
    }
}

void decode(const std::uint8_t* bits, int pitch, unsigned w, unsigned h, DWORD format, Image& image)
{
    image.w = w, image.h = h;
    image.px.assign(static_cast<std::size_t>(w) * h, Rgba{});
    for (unsigned by = 0; by < (h + 3) / 4; ++by)
        for (unsigned bx = 0; bx < (w + 3) / 4; ++bx) {
            Rgba t[16];
            decode_block(bits + static_cast<std::ptrdiff_t>(by) * pitch + bx * block_bytes(format), format, t);
            for (unsigned i = 0; i < 16; ++i) {
                const unsigned x = bx * 4 + i % 4, y = by * 4 + i / 4;
                if (x < w && y < h)
                    image.px[static_cast<std::size_t>(y) * w + x] = t[i];
            }
        }
}

// The level below `from`, w x h: each texel the average of the 2 x 2 above it (one row or column at an edge of 1)
void half(const Image& from, unsigned w, unsigned h, Image& to)
{
    to.w = w, to.h = h;
    to.px.resize(static_cast<std::size_t>(w) * h);
    for (unsigned y = 0; y < h; ++y) {
        const unsigned y0 = std::min(2 * y, from.h - 1), y1 = std::min(2 * y + 1, from.h - 1);
        for (unsigned x = 0; x < w; ++x) {
            const unsigned x0 = std::min(2 * x, from.w - 1), x1 = std::min(2 * x + 1, from.w - 1);
            const Rgba s[4] = {from.px[y0 * from.w + x0], from.px[y0 * from.w + x1], from.px[y1 * from.w + x0],
                               from.px[y1 * from.w + x1]};
            Rgba& d = to.px[static_cast<std::size_t>(y) * w + x];
            d.r = static_cast<std::uint8_t>((s[0].r + s[1].r + s[2].r + s[3].r + 2) / 4);
            d.g = static_cast<std::uint8_t>((s[0].g + s[1].g + s[2].g + s[3].g + 2) / 4);
            d.b = static_cast<std::uint8_t>((s[0].b + s[1].b + s[2].b + s[3].b + 2) / 4);
            d.a = static_cast<std::uint8_t>((s[0].a + s[1].a + s[2].a + s[3].a + 2) / 4);
        }
    }
}

// --- encoding a block -----------------------------------------------------------------------------------------------

struct Texels {
    float c[16][3] = {};
    unsigned n = 0;         // opaque texels (the ones the colours are fitted to)
    unsigned at[16] = {};   // where each is in the block
    bool clear[16] = {};    // DXT1: texels drawn clear (alpha under 128, as D3DX has it)
    bool any_clear = false;
};

std::uint16_t to565(const float (&c)[3])
{
    const auto q = [](float v, float top) {
        return static_cast<unsigned>(std::lround(std::clamp(v, 0.0f, 255.0f) * top / 255.0f));
    };
    return static_cast<std::uint16_t>(q(c[0], 31) << 11 | q(c[1], 63) << 5 | q(c[2], 31));
}

// The line through the texels' colours they spread along most (the covariance's principal axis), through their mean
void principal_axis(const Texels& t, float (&mean)[3], float (&axis)[3])
{
    mean[0] = mean[1] = mean[2] = 0.0f;
    for (unsigned i = 0; i < t.n; ++i)
        for (int k = 0; k < 3; ++k)
            mean[k] += t.c[i][k] / static_cast<float>(t.n);
    float cov[3][3] = {};
    for (unsigned i = 0; i < t.n; ++i)
        for (int a = 0; a < 3; ++a)
            for (int b = 0; b < 3; ++b)
                cov[a][b] += (t.c[i][a] - mean[a]) * (t.c[i][b] - mean[b]);
    float v[3] = {1.0f, 1.0f, 1.0f};
    for (int step = 0; step < 8; ++step) {
        float next[3] = {};
        for (int a = 0; a < 3; ++a)
            next[a] = cov[a][0] * v[0] + cov[a][1] * v[1] + cov[a][2] * v[2];
        const float len = std::sqrt(next[0] * next[0] + next[1] * next[1] + next[2] * next[2]);
        if (len < 1e-6f) {
            v[0] = v[1] = v[2] = 0.0f;
            break;
        }
        for (int a = 0; a < 3; ++a)
            v[a] = next[a] / len;
    }
    std::memcpy(axis, v, sizeof v);
}

float distance2(const float (&c)[3], Rgba p)
{
    const float dr = c[0] - p.r, dg = c[1] - p.g, db = c[2] - p.b;
    return dr * dr + dg * dg + db * db;
}

struct Fit {
    std::uint16_t c0 = 0, c1 = 0;
    std::uint32_t indices = 0;
    float error = 0.0f;
};

// Indices for the endpoints (put in the order the block's mode needs first), and the colour error they leave
Fit pick(std::uint16_t c0, std::uint16_t c1, const Texels& t, bool dxt1)
{
    if (t.any_clear ? c0 > c1 : c0 < c1)
        std::swap(c0, c1);
    Fit fit{c0, c1, 0, 0.0f};
    Rgba p[4];
    palette(c0, c1, dxt1, p);
    const unsigned choices = three_colour(c0, c1, dxt1) ? 3u : 4u;
    for (unsigned i = 0; i < 16; ++i)
        if (t.clear[i])
            fit.indices |= 3u << (2 * i);
    for (unsigned i = 0; i < t.n; ++i) {
        unsigned best = 0;
        float best_d = distance2(t.c[i], p[0]);
        for (unsigned k = 1; k < choices; ++k)
            if (const float d = distance2(t.c[i], p[k]); d < best_d)
                best = k, best_d = d;
        fit.indices |= best << (2 * t.at[i]);
        fit.error += best_d;
    }
    return fit;
}

// The endpoints that best fit the texels with the indices `fit` gave them (least squares), as a fit of their own
Fit refine(const Fit& fit, const Texels& t, bool dxt1)
{
    const bool three = three_colour(fit.c0, fit.c1, dxt1);
    float aa = 0, bb = 0, ab = 0, ax[3] = {}, bx[3] = {};
    for (unsigned i = 0; i < t.n; ++i) {
        const unsigned k = fit.indices >> (2 * t.at[i]) & 3;
        const float a = k == 0 ? 1.0f : k == 1 ? 0.0f : three ? 0.5f : k == 2 ? 2.0f / 3.0f : 1.0f / 3.0f, b = 1.0f - a;
        aa += a * a, bb += b * b, ab += a * b;
        for (int c = 0; c < 3; ++c)
            ax[c] += a * t.c[i][c], bx[c] += b * t.c[i][c];
    }
    const float det = aa * bb - ab * ab;
    if (std::fabs(det) < 1e-6f)
        return fit;
    float e0[3], e1[3];
    for (int c = 0; c < 3; ++c) {
        e0[c] = (ax[c] * bb - bx[c] * ab) / det;
        e1[c] = (bx[c] * aa - ax[c] * ab) / det;
    }
    const Fit better = pick(to565(e0), to565(e1), t, dxt1);
    return better.error < fit.error ? better : fit;
}

// A colour block (8 bytes) for the block's texels: DXT1's clear ones as index 3 of a three-colour block
void encode_colour(const Rgba (&px)[16], const bool (&in)[16], bool dxt1, std::uint8_t* out)
{
    Texels t;
    for (unsigned i = 0; i < 16; ++i) {
        if (!in[i])
            continue;
        if (dxt1 && px[i].a < 128) {
            t.clear[i] = t.any_clear = true;
            continue;
        }
        t.c[t.n][0] = px[i].r, t.c[t.n][1] = px[i].g, t.c[t.n][2] = px[i].b;
        t.at[t.n++] = i;
    }
    if (t.n == 0) { // nothing opaque: a three-colour block (c0 == c1) all index 3, or black
        put16(out, 0), put16(out + 2, 0), put32(out + 4, t.any_clear ? 0xFFFFFFFFu : 0u);
        return;
    }
    float mean[3], axis[3];
    principal_axis(t, mean, axis);
    float lo = 0.0f, hi = 0.0f;
    for (unsigned i = 0; i < t.n; ++i) {
        const float d = (t.c[i][0] - mean[0]) * axis[0] + (t.c[i][1] - mean[1]) * axis[1] + (t.c[i][2] - mean[2]) * axis[2];
        lo = std::min(lo, d), hi = std::max(hi, d);
    }
    float e0[3], e1[3];
    for (int c = 0; c < 3; ++c)
        e0[c] = mean[c] + axis[c] * hi, e1[c] = mean[c] + axis[c] * lo;
    const Fit fit = refine(pick(to565(e0), to565(e1), t, dxt1), t, dxt1);
    put16(out, fit.c0), put16(out + 2, fit.c1), put32(out + 4, fit.indices);
}

void encode_block(const Rgba (&px)[16], const bool (&in)[16], DWORD format, std::uint8_t* out)
{
    if (format == kDxt1) {
        encode_colour(px, in, true, out);
        return;
    }
    for (unsigned i = 0; i < 8; ++i) { // DXT3: four bits of alpha a texel, rounded
        const auto a = [&](unsigned k) { return in[k] ? (px[k].a * 15u + 127u) / 255u : 0u; };
        out[i] = static_cast<std::uint8_t>(a(2 * i) | a(2 * i + 1) << 4);
    }
    encode_colour(px, in, false, out + 8);
}

void encode(const Image& image, DWORD format, std::uint8_t* bits, int pitch)
{
    for (unsigned by = 0; by < (image.h + 3) / 4; ++by)
        for (unsigned bx = 0; bx < (image.w + 3) / 4; ++bx) {
            Rgba px[16] = {};
            bool in[16] = {};
            for (unsigned i = 0; i < 16; ++i) {
                const unsigned x = bx * 4 + i % 4, y = by * 4 + i / 4;
                if (x < image.w && y < image.h)
                    px[i] = image.px[static_cast<std::size_t>(y) * image.w + x], in[i] = true;
            }
            encode_block(px, in, format, bits + static_cast<std::ptrdiff_t>(by) * pitch + bx * block_bytes(format));
        }
}

// --- the call -------------------------------------------------------------------------------------------------------

// A level's blocks, row after row, as `bits` (pitch apart) hold them
void packed(const std::uint8_t* bits, int pitch, unsigned w, unsigned h, DWORD format, std::vector<std::uint8_t>& out)
{
    const std::size_t row = static_cast<std::size_t>((w + 3) / 4) * block_bytes(format);
    const unsigned rows = (h + 3) / 4;
    out.resize(row * rows);
    for (unsigned y = 0; y < rows; ++y)
        std::memcpy(&out[y * row], bits + static_cast<std::ptrdiff_t>(y) * pitch, row);
}

// `src` (the level above) as texels: the level made last, if `src` is it and still holds the blocks written to it
bool source(void* src, const d3d8::SurfaceDesc& desc, Image& decoded, const Image*& from)
{
    d3d8::LockedRect locked{};
    if (FAILED(d3d8::call(src, d3d8::slot::SurfaceLockRect, &locked, static_cast<const RECT*>(nullptr), kLockReadOnly)))
        return false;
    const auto* bits = static_cast<const std::uint8_t*>(locked.bits);
    if (t_last.surface == src && t_last.image.w == desc.width && t_last.image.h == desc.height) {
        std::vector<std::uint8_t> now;
        packed(bits, locked.pitch, desc.width, desc.height, desc.format, now);
        if (now == t_last.blocks) {
            from = &t_last.image;
            d3d8::call(src, d3d8::slot::SurfaceUnlockRect);
            return true;
        }
    }
    decode(bits, locked.pitch, desc.width, desc.height, desc.format, decoded);
    from = &decoded;
    d3d8::call(src, d3d8::slot::SurfaceUnlockRect);
    return true;
}

// `dst`, the level below `src`, made by VanaCore: false (nothing written) if they aren't two DXT1 or DXT3 levels of one
// texture, one under the other
bool make_level(void* dst, void* src)
{
    d3d8::SurfaceDesc sd{}, dd{};
    if (FAILED(d3d8::call(src, d3d8::slot::SurfaceGetDesc, &sd)) || FAILED(d3d8::call(dst, d3d8::slot::SurfaceGetDesc, &dd)))
        return false;
    if (sd.format != dd.format || (sd.format != kDxt1 && sd.format != kDxt3) || sd.width == 0 || sd.height == 0 ||
        dd.width != std::max(1u, sd.width / 2) || dd.height != std::max(1u, sd.height / 2))
        return false;
    Image decoded;
    const Image* from = nullptr;
    if (!source(src, sd, decoded, from))
        return false;
    Image level;
    half(*from, dd.width, dd.height, level);
    d3d8::LockedRect locked{};
    if (FAILED(d3d8::call(dst, d3d8::slot::SurfaceLockRect, &locked, static_cast<const RECT*>(nullptr), 0ul)))
        return false;
    auto* bits = static_cast<std::uint8_t*>(locked.bits);
    encode(level, dd.format, bits, locked.pitch);
    packed(bits, locked.pitch, dd.width, dd.height, dd.format, t_last.blocks);
    d3d8::call(dst, d3d8::slot::SurfaceUnlockRect);
    t_last.surface = dst;
    t_last.image = std::move(level);
    return true;
}

HRESULT __stdcall load_surface(void* dst, const void* dst_palette, const RECT* dst_rect, void* src, const void* src_palette,
                               const RECT* src_rect, DWORD filter, DWORD colour_key)
{
    const bool plain = dst_palette == nullptr && dst_rect == nullptr && src_palette == nullptr && src_rect == nullptr &&
                       filter == kFilterBox && colour_key == 0 && dst != nullptr && src != nullptr;
    if (plain && make_level(dst, src))
        return S_OK;
    return g_d3dx(dst, dst_palette, dst_rect, src, src_palette, src_rect, filter, colour_key);
}

} // namespace

void install(HMODULE game)
{
    if (g_d3dx != nullptr || game == nullptr)
        return;
    const std::uintptr_t at = scan::find(game, kMipCall);
    if (at == 0) {
        log::write(L"Texture levels: the game's texture fill wasn't found in FFXiMain.dll: D3DX makes its DXT levels");
        return;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(game);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(game)->e_lfanew);
    const std::uintptr_t call = at + kCall;
    const std::uintptr_t target = call + 5 + static_cast<std::int32_t>(scan::operand(at, kCall + 1));
    if (target <= base || target >= base + nt->OptionalHeader.SizeOfImage) {
        log::write(L"Texture levels: the game's texture fill at +0x%X isn't as expected: D3DX makes its DXT levels",
                   static_cast<unsigned>(at - base));
        return;
    }
    DWORD protect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(call + 1), 4, PAGE_EXECUTE_READWRITE, &protect)) {
        log::write(L"Texture levels: the game's code couldn't be written (error %lu): D3DX makes its DXT levels", GetLastError());
        return;
    }
    g_d3dx = reinterpret_cast<LoadSurface>(target);
    const auto rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&load_surface) - (call + 5));
    *reinterpret_cast<volatile std::int32_t*>(call + 1) = rel;
    VirtualProtect(reinterpret_cast<void*>(call + 1), 4, protect, &protect);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(call), 5);
    log::write(L"Texture levels: the game's DXT mipmaps made by VanaCore (FFXiMain.dll+0x%X; D3DX +0x%X)",
               static_cast<unsigned>(call - base), static_cast<unsigned>(target - base));
}

} // namespace vanacore::texmips
