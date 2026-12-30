#include "titleart.hpp"

#include <windows.h>

#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <thread>
#include <utility>
#include <vector>

#include "d3d8.hpp"
#include "gui.hpp"
#include "image.hpp"
#include "log.hpp"
#include "sliders.hpp"
#include "uispace.hpp"

namespace vanacore::titleart {
namespace {

using d3d8::call;
namespace slot = d3d8::slot;

#include "titleart_scene.h" // how it moves and lights up

// A quad of a menu picture (itemslot.cpp's): its texture's name, the game's texture (its Direct3D one at +40h, else +44h),
// its corners (colour B G R A, u, v) and its own corners' x and y, shorts. The title DAT's (ROM/119/50.DAT's lobbywin): the
// key art is the "titlwin" picture's one big quad (664 x 364 on the menu, a smaller one on the terms); the copyright's
// letters and "Test Server" are others of that picture, smaller, and stay the game's.
constexpr char kPicture[] = "menu    titlwin";
constexpr std::ptrdiff_t kQuadName = 0x32, kTexture = 0x4C, kCorners = 0x50, kCorner = 0x1C, kColour = 0x10, kU = 0x14, kV = 0x18;
constexpr std::ptrdiff_t kOwnX = 0xC0, kOwnY = 0xC8, kD3d = 0x40, kD3dElse = 0x44;
constexpr int kLeastWide = 120, kLeastHigh = 80;
constexpr int kNeutral = 0x80; // a colour's 1.0 (doubled as it's drawn)

constexpr ULONGLONG kLetGo = 3000; // ms not drawn: the title screen is gone
constexpr ULONGLONG kUnused = 60000; // ... and this long after they were read ahead, if it never came up

bool g_on = false;
std::vector<Point> g_points;
std::vector<std::uint16_t> g_cells; // the mesh's triangles, those on the art first
std::size_t g_art_cells = 0;        // how many of them are

// The pictures, from VanaCore.Core.dll (assets\title), read on a thread of their own while the game goes on
enum Picture { kArt, kGlow, kShine, kPictures };
constexpr const char* kResources[kPictures] = {"TITLE_ART", "TITLE_GLOW", "TITLE_SHINE"};
enum class Stage { None, Reading, Read, Failed };
std::atomic<Stage> g_stage{Stage::None};
std::vector<image::Pixels> g_levels[kPictures]; // each at its own size, then halved down to a pixel (Reading: the thread's)

// Their textures, on g_device
void* g_device = nullptr;
void* g_textures[kPictures] = {};
void* g_spark = nullptr; // a mote on its left half, a star's glint on its right
bool g_made = false;     // made on g_device, or failed to be
const void* g_compared = nullptr; // the game's texture last compared with the art ...
bool g_same = false;              // ... and whether it's the same picture
ULONGLONG g_let_go = 0;           // when the pictures are let go, unless the title screen draws them again (0: not set)
bool g_early = false;             // they have been read ahead once, at the start
bool g_said = false;

HMODULE self()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&self), &module);
    return module;
}

// --- the pictures ---

// `in` at half its size, each pixel the four under it averaged by their alpha
image::Pixels halved(const image::Pixels& in)
{
    image::Pixels out;
    out.width = std::max(1, in.width / 2);
    out.height = std::max(1, in.height / 2);
    out.argb.resize(static_cast<std::size_t>(out.width) * out.height);
    for (int y = 0; y < out.height; ++y) {
        for (int x = 0; x < out.width; ++x) {
            unsigned alpha = 0, sum[3] = {}, plain[3] = {};
            for (int k = 0; k < 4; ++k) {
                const int sx = std::min(in.width - 1, x * 2 + (k & 1)), sy = std::min(in.height - 1, y * 2 + k / 2);
                const std::uint32_t p = in.argb[static_cast<std::size_t>(sy) * in.width + sx];
                alpha += p >> 24;
                for (int c = 0; c < 3; ++c) {
                    sum[c] += (p >> (8 * c) & 0xFF) * (p >> 24);
                    plain[c] += p >> (8 * c) & 0xFF;
                }
            }
            std::uint32_t pixel = (alpha + 2) / 4 << 24;
            for (int c = 0; c < 3; ++c)
                pixel |= (alpha > 0 ? std::min(255u, sum[c] / alpha) : plain[c] / 4) << (8 * c);
            out.argb[static_cast<std::size_t>(y) * out.width + x] = pixel;
        }
    }
    return out;
}

void read_pictures()
{
    bool ok = true;
    for (int i = 0; i < kPictures && ok; ++i) {
        image::Pixels pixels;
        ok = image::decode_resource(self(), kResources[i], pixels);
        while (ok) {
            const bool last = pixels.width == 1 && pixels.height == 1;
            image::Pixels next = last ? image::Pixels{} : halved(pixels);
            g_levels[i].push_back(std::move(pixels));
            if (last)
                break;
            pixels = std::move(next);
        }
    }
    g_stage = ok ? Stage::Read : Stage::Failed;
}

void start_reading()
{
    if (g_stage != Stage::None)
        return;
    g_stage = Stage::Reading;
    std::thread(read_pictures).detach();
}

// A texture of `levels` on `device`; null if it can't be made
void* make_texture(void* device, const std::vector<image::Pixels>& levels)
{
    void* texture = nullptr;
    if (levels.empty() || FAILED(call(device, slot::CreateTexture, static_cast<UINT>(levels[0].width),
                                      static_cast<UINT>(levels[0].height), static_cast<UINT>(levels.size()), DWORD{0},
                                      d3d8::kFormatA8R8G8B8, d3d8::kPoolManaged, &texture)))
        return nullptr;
    for (UINT i = 0; texture != nullptr && i < levels.size(); ++i) {
        const image::Pixels& level = levels[i];
        d3d8::LockedRect locked{};
        if (FAILED(call(texture, slot::TextureLockRect, i, &locked, static_cast<const RECT*>(nullptr), DWORD{0}))) {
            call<ULONG>(texture, slot::Release);
            return nullptr;
        }
        const std::size_t row = static_cast<std::size_t>(level.width) * 4;
        for (int y = 0; y < level.height; ++y)
            std::memcpy(static_cast<std::uint8_t*>(locked.bits) + y * locked.pitch,
                        &level.argb[static_cast<std::size_t>(y) * level.width], row);
        call(texture, slot::TextureUnlockRect, i);
    }
    return texture;
}

// The lights' picture: a soft dot, and a four-pointed star
image::Pixels sparks()
{
    constexpr int kSize = 128;
    image::Pixels out;
    out.width = kSize * 2;
    out.height = kSize;
    out.argb.resize(static_cast<std::size_t>(out.width) * kSize);
    const auto put = [&out](int x, int y, float v) {
        const auto b = static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
        out.argb[static_cast<std::size_t>(y) * out.width + x] = 0xFF000000 | b << 16 | b << 8 | b;
    };
    for (int y = 1; y < kSize - 1; ++y) { // (dark at the edges: nothing drawn past them)
        for (int x = 1; x < kSize - 1; ++x) {
            const float u = std::fabs((x + 0.5f) / kSize * 2 - 1), v = std::fabs((y + 0.5f) / kSize * 2 - 1), d = u * u + v * v;
            const float edge = std::max(0.0f, 1.0f - d);
            put(x, y, (std::exp(-d * 45) + 0.35f * std::exp(-d * 7)) * edge);
            const float across = (1 - u) * (1 - u) * std::exp(-v * v * 484), down = (1 - v) * (1 - v) * std::exp(-u * u * 484);
            put(kSize + x, y, (across + down + 0.6f * std::exp(-d * 40)) * edge);
        }
    }
    return out;
}

void release_textures()
{
    for (void*& texture : g_textures) {
        if (texture != nullptr)
            call<ULONG>(texture, slot::Release);
        texture = nullptr;
    }
    if (g_spark != nullptr)
        call<ULONG>(g_spark, slot::Release);
    g_spark = nullptr;
    g_made = false;
    g_device = nullptr;
    g_compared = nullptr;
}

bool have_textures()
{
    return g_spark != nullptr && std::all_of(g_textures, g_textures + kPictures, [](const void* t) { return t != nullptr; });
}

// The textures on `device` (g_device), made the first time
bool textures_on(void* device)
{
    if (g_made)
        return have_textures();
    g_made = true;
    for (int i = 0; i < kPictures; ++i)
        g_textures[i] = make_texture(device, g_levels[i]);
    g_spark = make_texture(device, {sparks()});
    if (!have_textures())
        log::write(L"Title art: its textures couldn't be made: the game's own is drawn ([client] title.art)");
    return have_textures();
}

// --- whether the game's picture is the one VanaCore has ---

constexpr int kGridX = 16, kGridY = 9, kPerCell = 4;
constexpr DWORD kFourCc = 0x00545844; // 'DXT' and the digit over it
constexpr DWORD kLockReadOnly = 0x10; // D3DLOCK_READONLY

struct Sample {
    float a = 0, c[3] = {}; // 0 to 1, the colour B, G, R times its alpha
};

void add_argb(std::uint32_t p, Sample& to)
{
    const float a = static_cast<float>(p >> 24) / 255.0f;
    to.a += a;
    for (int c = 0; c < 3; ++c)
        to.c[c] += static_cast<float>(p >> (8 * c) & 0xFF) / 255.0f * a;
}

// A DXT2 to DXT5 block's colour (its two ends' middle) and, for DXT2 and 3, its alpha
void add_block(const std::uint8_t* block, bool explicit_alpha, Sample& to)
{
    float a = 0.0f;
    if (explicit_alpha) {
        for (int i = 0; i < 8; ++i)
            a += static_cast<float>((block[i] & 15) + (block[i] >> 4)) / (15.0f * 16.0f);
    } else {
        a = static_cast<float>(std::max(block[0], block[1])) / 255.0f;
    }
    std::uint16_t ends[2] = {};
    std::memcpy(ends, block + 8, sizeof ends);
    to.a += a;
    for (const std::uint16_t end : ends) {
        to.c[0] += static_cast<float>(end & 31) / 62.0f * a;
        to.c[1] += static_cast<float>(end >> 5 & 63) / 126.0f * a;
        to.c[2] += static_cast<float>(end >> 11) / 62.0f * a;
    }
}

// The game's texture `d3d` over the quad's part of it, a sample a cell; false for one that can't be read
bool sample_game(void* d3d, const char* quad, Sample (&cells)[kGridY][kGridX])
{
    float u0 = 1, v0 = 1, u1 = 0, v1 = 0;
    for (int c = 0; c < 4; ++c) {
        float u = 0, v = 0;
        std::memcpy(&u, quad + kCorners + c * kCorner + kU, sizeof u);
        std::memcpy(&v, quad + kCorners + c * kCorner + kV, sizeof v);
        u0 = std::min(u0, u), u1 = std::max(u1, u), v0 = std::min(v0, v), v1 = std::max(v1, v);
    }
    d3d8::SurfaceDesc desc{};
    if (!(u0 >= 0 && v0 >= 0 && u1 <= 1 && v1 <= 1 && u1 > u0 && v1 > v0) ||
        FAILED(call(d3d, slot::TextureGetLevelDesc, 0u, &desc)) || desc.width < 256 || desc.height < 256)
        return false;
    const DWORD digit = desc.format >> 24;
    const bool dxt = (desc.format & 0xFFFFFF) == kFourCc && digit >= '2' && digit <= '5';
    if (!dxt && desc.format != d3d8::kFormatA8R8G8B8)
        return false;
    d3d8::LockedRect locked{};
    if (FAILED(call(d3d, slot::TextureLockRect, 0u, &locked, static_cast<const RECT*>(nullptr), kLockReadOnly)))
        return false;
    const auto* bits = static_cast<const std::uint8_t*>(locked.bits);
    for (int y = 0; y < kGridY * kPerCell; ++y) {
        for (int x = 0; x < kGridX * kPerCell; ++x) {
            const float u = u0 + (u1 - u0) * (static_cast<float>(x) + 0.5f) / (kGridX * kPerCell);
            const float v = v0 + (v1 - v0) * (static_cast<float>(y) + 0.5f) / (kGridY * kPerCell);
            const UINT tx = std::min(desc.width - 1, static_cast<UINT>(u * static_cast<float>(desc.width)));
            const UINT ty = std::min(desc.height - 1, static_cast<UINT>(v * static_cast<float>(desc.height)));
            Sample& cell = cells[y / kPerCell][x / kPerCell];
            if (dxt) {
                add_block(bits + ty / 4 * locked.pitch + tx / 4 * 16, digit <= '3', cell);
            } else {
                std::uint32_t p = 0;
                std::memcpy(&p, bits + ty * locked.pitch + tx * 4, sizeof p);
                add_argb(p, cell);
            }
        }
    }
    call(d3d, slot::TextureUnlockRect, 0u);
    return true;
}

// Whether the game's picture is the art: their cells' colours close, on average, and as see-through
bool same_art(void* d3d, const char* quad)
{
    Sample game[kGridY][kGridX], art[kGridY][kGridX];
    if (!sample_game(d3d, quad, game))
        return false;
    const image::Pixels& mine = g_levels[kArt][3]; // an eighth of its size: about the game's blocks
    for (int y = 0; y < kGridY * kPerCell; ++y)
        for (int x = 0; x < kGridX * kPerCell; ++x)
            add_argb(mine.argb[static_cast<std::size_t>((2 * y + 1) * mine.height / (2 * kGridY * kPerCell)) * mine.width +
                               (2 * x + 1) * mine.width / (2 * kGridX * kPerCell)],
                     art[y / kPerCell][x / kPerCell]);
    float off = 0.0f;
    for (int y = 0; y < kGridY; ++y)
        for (int x = 0; x < kGridX; ++x) {
            off += std::fabs(game[y][x].a - art[y][x].a);
            for (int c = 0; c < 3; ++c)
                off += std::fabs(game[y][x].c[c] - art[y][x].c[c]);
        }
    off /= static_cast<float>(kGridX * kGridY * 4 * kPerCell * kPerCell);
    constexpr float kClose = 0.07f; // (the art against its own DXT3 copy: about 0.02; another season's: over 0.15)
    log::write(L"Title art: the game's picture is %ls (%.3f apart) ([client] title.art)",
               off <= kClose ? L"the one VanaCore has: drawn moving" : L"another: left as it is", off);
    return off <= kClose;
}

// --- drawing ---

struct Vertex { // D3DFVF_XYZRHW | DIFFUSE | TEX1
    float x, y, z, rhw;
    DWORD colour;
    float u, v;
};
std::vector<Vertex> g_mesh;

// Where the art goes, in the interface's units, and how the game would have it: its fade and tint
struct Place {
    float left, top, across, down; // `across` and `down` a unit of the art's
    float tint[3], alpha;          // 0 to 1; B, G, R
};

struct State {
    DWORD type, value;
};

void set_states(void* device)
{
    namespace rs = d3d8::rs;
    namespace tss = d3d8::tss;
    constexpr State kRender[] = {{rs::ZEnable, 0},        {rs::ZWriteEnable, 0},  {rs::AlphaTestEnable, 0},
                                 {rs::CullMode, d3d8::kCullNone}, {rs::FogEnable, 0}, {rs::SpecularEnable, 0},
                                 {rs::StencilEnable, 0},  {rs::Lighting, 0},      {rs::FillMode, d3d8::kFillSolid},
                                 {rs::VertexBlend, 0},    {rs::Wrap0, 0},         {rs::AlphaBlendEnable, 1},
                                 {rs::BlendOp, d3d8::kBlendOpAdd}};
    constexpr State kStage[] = {{tss::ColorArg1, d3d8::kTaTexture}, {tss::ColorArg2, d3d8::kTaDiffuse},
                                {tss::AlphaOp, d3d8::kTopModulate}, {tss::AlphaArg1, d3d8::kTaTexture},
                                {tss::AlphaArg2, d3d8::kTaDiffuse}, {tss::TexCoordIndex, 0},
                                {tss::TextureTransformFlags, 0},    {tss::AddressU, d3d8::kAddressClamp},
                                {tss::AddressV, d3d8::kAddressClamp}, {tss::MagFilter, d3d8::kFilterLinear},
                                {tss::MinFilter, d3d8::kFilterLinear}, {tss::MipFilter, d3d8::kFilterLinear}};
    for (const State& s : kRender)
        call(device, slot::SetRenderState, s.type, s.value);
    for (const State& s : kStage)
        call(device, slot::SetTextureStageState, DWORD{0}, s.type, s.value);
    call(device, slot::SetTextureStageState, DWORD{1}, tss::ColorOp, d3d8::kTopDisable);
    call(device, slot::SetTextureStageState, DWORD{1}, tss::AlphaOp, d3d8::kTopDisable);
    call(device, slot::SetPixelShader, DWORD{0});
    call(device, slot::SetVertexShader, d3d8::kFvfXyzRhwDiffuseTex1);
}

// Over what's there by the picture's alpha, or added onto it (at twice its vertices' colour)
void set_blend(void* device, bool added)
{
    constexpr DWORD kBlendOne = 2; // D3DBLEND_ONE
    call(device, slot::SetRenderState, d3d8::rs::SrcBlend, added ? kBlendOne : d3d8::kBlendSrcAlpha);
    call(device, slot::SetRenderState, d3d8::rs::DestBlend, added ? kBlendOne : d3d8::kBlendInvSrcAlpha);
    call(device, slot::SetTextureStageState, DWORD{0}, d3d8::tss::ColorOp, added ? d3d8::kTopModulate2x : d3d8::kTopModulate);
}

DWORD channel(float v) { return static_cast<DWORD>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); }

// `bright` of white, tinted and faded as the game's: a colour to add
DWORD added_colour(const Place& at, float bright, const float (&bgr)[3])
{
    DWORD out = 0xFF000000;
    for (int c = 0; c < 3; ++c)
        out |= channel(bright * bgr[c] * at.tint[c] * at.alpha) << (8 * c);
    return out;
}

// The first `cells` of the mesh's triangles. The art and its letters go on the art's own alone: in the room round it their
// edge pixels would be drawn out into streaks, which showed where the art is small (its small copies' edges aren't clear)
void draw_mesh(void* device, void* texture, std::size_t cells)
{
    call(device, slot::SetTexture, DWORD{0}, texture);
    call(device, slot::DrawIndexedPrimitiveUP, d3d8::kTriangleList, 0u, static_cast<UINT>(g_mesh.size()),
         static_cast<UINT>(cells / 3), static_cast<const void*>(g_cells.data()), d3d8::kFormatIndex16,
         static_cast<const void*>(g_mesh.data()), static_cast<UINT>(sizeof(Vertex)));
}

void draw_lights(void* device, const Place& at, float t, const Sway& sway)
{
    constexpr float kMoteColour[3] = {1.0f, 0.95f, 0.45f}, kStarColour[3] = {1.0f, 1.0f, 0.85f};
    std::vector<Vertex> corners;
    corners.reserve((kMotes + 2) * 6);
    const auto add = [&](const Light& l) {
        if (l.bright <= 0.0f || l.size <= 0.0f)
            return;
        const DWORD colour = added_colour(at, l.bright * 0.5f, l.star ? kStarColour : kMoteColour);
        const float c = std::cos(l.turn) * l.size, s = std::sin(l.turn) * l.size, u0 = l.star ? 0.5f : 0.0f;
        const auto corner = [&](float a, float b) {
            const float x = l.x + a * c - b * s, y = l.y + a * s + b * c;
            return Vertex{at.left + x * at.across - 0.5f, at.top + y * at.down - 0.5f, 0, 1, colour,
                          u0 + (a + 1) * 0.25f, (b + 1) * 0.5f};
        };
        const Vertex quad[4] = {corner(-1, -1), corner(1, -1), corner(-1, 1), corner(1, 1)};
        for (const int i : {0, 1, 2, 2, 1, 3})
            corners.push_back(quad[i]);
    };
    for (int i = 0; i < kMotes; ++i)
        add(mote(i, t));
    add(tip(t, sway));
    add(gem(t));
    if (corners.empty())
        return;
    call(device, slot::SetTexture, DWORD{0}, g_spark);
    call(device, slot::DrawPrimitiveUP, d3d8::kTriangleList, static_cast<UINT>(corners.size() / 3),
         static_cast<const void*>(corners.data()), static_cast<UINT>(sizeof(Vertex)));
}

void draw_scene(void* device, const Place& at, float t, const Sway& sway)
{
    constexpr float kWhite[3] = {1.0f, 1.0f, 1.0f}, kShineColour[3] = {0.92f, 1.0f, 0.9f};
    const Beat beat = beat_at(t, sway);
    g_mesh.resize(g_points.size());
    const DWORD plain = channel(at.alpha) << 24 | channel(at.tint[2]) << 16 | channel(at.tint[1]) << 8 | channel(at.tint[0]);
    for (std::size_t i = 0; i < g_points.size(); ++i) {
        const Point& p = g_points[i];
        float dx = 0, dy = 0;
        moved(p, beat, dx, dy);
        g_mesh[i] = {at.left + (p.x + dx) * at.across - 0.5f, at.top + (p.y + dy) * at.down - 0.5f, 0, 1, plain, p.x / kArtW, p.y / kArtH};
    }
    set_states(device);
    set_blend(device, false);
    draw_mesh(device, g_textures[kArt], g_art_cells);
    set_blend(device, true);
    if (std::fmod(t, kShineEvery) < kShineTakes) {
        for (std::size_t i = 0; i < g_points.size(); ++i)
            g_mesh[i].colour = added_colour(at, shine(g_points[i], t) * 0.5f, kShineColour);
        draw_mesh(device, g_textures[kShine], g_art_cells);
    }
    for (std::size_t i = 0; i < g_points.size(); ++i) { // (its picture has the room round the art)
        const Point& p = g_points[i];
        g_mesh[i].colour = added_colour(at, lit(p, beat) * 0.5f, kWhite);
        g_mesh[i].u = (p.x + kRoom) / (kArtW + 2 * kRoom);
        g_mesh[i].v = (p.y + kRoom) / (kArtH + 2 * kRoom);
    }
    draw_mesh(device, g_textures[kGlow], g_cells.size());
    draw_lights(device, at, t, sway);
}

float seconds()
{
    static LARGE_INTEGER frequency{};
    if (frequency.QuadPart == 0)
        QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<float>(std::fmod(static_cast<double>(now.QuadPart) / static_cast<double>(frequency.QuadPart), kLoop));
}

// The sway: its own, slow, and with the mouse, following it a moment behind
Sway sway_at(float t, float width, float height)
{
    static float mouse_x = 0.0f, mouse_y = 0.0f;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    if (mouse.x >= 0 && mouse.y >= 0 && mouse.x <= width && mouse.y <= height) {
        constexpr float kFollow = 0.05f;
        mouse_x += ((mouse.x / width * 2 - 1) - mouse_x) * kFollow;
        mouse_y += ((mouse.y / height * 2 - 1) - mouse_y) * kFollow;
    }
    return {3.0f * wave(t, 12) - 6.0f * mouse_x, 1.5f * wave(t, 8, 0.2f) - 3.0f * mouse_y};
}

struct Box {
    int left, top, right, bottom;
};

Box box_of(const char* quad)
{
    short xs[4], ys[4];
    std::memcpy(xs, quad + kOwnX, sizeof xs);
    std::memcpy(ys, quad + kOwnY, sizeof ys);
    return {*std::min_element(xs, xs + 4), *std::min_element(ys, ys + 4), *std::max_element(xs, xs + 4), *std::max_element(ys, ys + 4)};
}

// The art in its own shape, in the middle of the game's place for it: as high as that, or as wide if that's less
bool place_in(const Box& b, int x, int y, float sx, float sy, float width, float height, Place& at)
{
    if (!uispace::find(GetModuleHandleW(L"FFXiMain.dll")))
        return false;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0, scale = 0;
    const auto w = static_cast<unsigned>(width), h = static_cast<unsigned>(height);
    if (!uispace::to_pixels(0, 0, w, h, x0, y0, scale) || !uispace::to_pixels(100, 100, w, h, x1, y1, scale) || x1 <= x0 || y1 <= y0)
        return false;
    const float shape = (y1 - y0) / (x1 - x0); // a unit's height over its width on the screen
    const float left = static_cast<float>(x) + static_cast<float>(b.left) * sx, wide = static_cast<float>(b.right - b.left) * sx;
    const float top = static_cast<float>(y) + static_cast<float>(b.top) * sy, high = static_cast<float>(b.bottom - b.top) * sy;
    if (wide <= 0 || high <= 0)
        return false;
    at.down = std::min(high / kArtH, wide / kArtW / shape);
    at.across = at.down * shape;
    at.left = left + (wide - kArtW * at.across) * 0.5f;
    at.top = top + (high - kArtH * at.down) * 0.5f;
    return true;
}

void fade_of(const char* quad, std::uint32_t colour, Place& at)
{
    std::uint8_t corner[4] = {};
    std::memcpy(corner, quad + kCorners + kColour, sizeof corner);
    const auto share = [&](int c) {
        // (the DAT's 7Fh is the picture as it is, as 80h is)
        const float own = static_cast<float>(corner[c] >= kNeutral - 1 ? kNeutral : corner[c]) / kNeutral;
        return std::min(1.0f, own * static_cast<float>(colour >> (8 * c) & 0xFF) / kNeutral);
    };
    for (int c = 0; c < 3; ++c)
        at.tint[c] = share(c);
    at.alpha = share(3);
}

void* d3d_of(const char* quad)
{
    const char* texture = *reinterpret_cast<char* const*>(quad + kTexture);
    if (texture == nullptr)
        return nullptr;
    void* d3d = *reinterpret_cast<void* const*>(texture + kD3d);
    return d3d != nullptr ? d3d : *reinterpret_cast<void* const*>(texture + kD3dElse);
}

// The game's texture on this quad compared with the art, once each time the title screen comes up
bool same_as_last(void* d3d, const char* quad)
{
    if (d3d != g_compared) {
        g_compared = d3d;
        g_same = same_art(d3d, quad);
    }
    return g_same;
}

void lay_mesh()
{
    if (!g_points.empty())
        return;
    lay(g_points);
    const auto add = [](bool on_art) {
        for (int j = 0; j < kDown; ++j)
            for (int i = 0; i < kAcross; ++i) {
                if (on_art != (i >= kRoomCells && i < kAcross - kRoomCells && j >= kRoomCells && j < kDown - kRoomCells))
                    continue;
                const int a = j * (kAcross + 1) + i, b = a + kAcross + 1;
                for (const int k : {a, a + 1, b, b, a + 1, b + 1})
                    g_cells.push_back(static_cast<std::uint16_t>(k));
            }
    };
    add(true);
    g_art_cells = g_cells.size();
    add(false);
}

} // namespace

void reload(const wchar_t* ini)
{
    g_on = GetPrivateProfileIntW(L"client", L"title.art", 1, ini) != 0;
    if (g_on && !std::exchange(g_early, true))
        start_reading(); // (so it's there as the title screen comes up; a setting changed in the world needs none of it)
}

bool active()
{
    return g_on;
}

bool on_quad(const char* quad, int x, int y, float sx, float sy, std::uint32_t colour)
{
    if (!g_on || std::memcmp(quad + kQuadName, kPicture, sizeof kPicture - 1) != 0)
        return false;
    const Box b = box_of(quad);
    if (b.right - b.left < kLeastWide || b.bottom - b.top < kLeastHigh)
        return false;
    g_let_go = GetTickCount64() + kLetGo;
    start_reading();
    if (g_stage != Stage::Read) {
        if (g_stage == Stage::Failed && !std::exchange(g_said, true))
            log::write(L"Title art: its pictures couldn't be read from VanaCore.Core.dll: the game's own is drawn ([client] title.art)");
        return false;
    }
    void* const d3d = d3d_of(quad); // (none yet: the game loads it as it draws this first one)
    void* const device = d3d != nullptr ? sliders::device_of(quad) : nullptr;
    if (device == nullptr || gui::context() == nullptr)
        return false;
    if (device != g_device) {
        release_textures();
        g_device = device;
    }
    if (!same_as_last(d3d, quad) || !textures_on(device))
        return false;
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    Place at{};
    if (size.x < 1.0f || size.y < 1.0f || !place_in(b, x, y, sx, sy, size.x, size.y, at))
        return false;
    fade_of(quad, colour, at);
    d3d8::Saved saved;
    if (!d3d8::save_state(device, saved))
        return false;
    lay_mesh();
    const float t = seconds();
    draw_scene(device, at, t, sway_at(t, size.x, size.y));
    d3d8::restore_state(device, saved);
    return true;
}

void on_frame()
{
    const ULONGLONG now = GetTickCount64();
    if (g_let_go == 0) {
        if (g_stage == Stage::Read)
            g_let_go = now + kUnused; // read ahead, and no title screen yet
        return;
    }
    if (now < g_let_go)
        return;
    g_let_go = 0;
    release_textures();
    if (g_stage == Stage::Read) { // read again the next time it's wanted (a logout)
        for (auto& levels : g_levels)
            std::vector<image::Pixels>().swap(levels);
        g_stage = Stage::None;
    }
}

} // namespace vanacore::titleart
