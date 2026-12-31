#include "titlebuttons.hpp"

#include "chatfont.hpp"
#include "compat/ashita/host.hpp"
#include "d3d8.hpp"
#include "gui.hpp"
#include "log.hpp"
#include "sliders.hpp"
#include "text.hpp"
#include "textcache.hpp"
#include "ui.hpp"
#include "uispace.hpp"

#include <imgui.h>
#include <lua.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

// The lobby's menu set ("menu    lobbywin", ROM\119\50.DAT; Japanese 91\16, German 176\74, French 178\13) read 2026-12-30. A
// button's shape is three pieces of the bar, side by side, 24 units tall, then its letters twice: a shadow copy taken away
// from what's under it (blending 2) and the letters. Greyed it's another shape, its letters blue. Under a window's buttons
// its frame has the same three pieces each in black, which VanaCore's box needs none of. The title menu draws its five
// itself, its selected one in gold, a picked one's growing copies with a blending of their own (CIwLobbyMenu's draw).
namespace vanacore::titlebuttons {
namespace {

constexpr std::ptrdiff_t kList = 4, kNodeQuad = 0x10, kCount = 0x14;                  // a shape's
constexpr std::ptrdiff_t kSize = 0x08, kPlace = 0x0C, kBlendA = 0x2E, kName = 0x32;   // a quad's
constexpr std::ptrdiff_t kTint = 0x60, kOwnX = 0xC0, kOwnY = 0xC8;
constexpr char kBar[] = "menu    b1n ", kLetters[] = "menu    keytopHD", kWords[] = "menu    titlwin ";
constexpr int kBars = 3, kPiecesMost = 64;
constexpr std::uint8_t kTakenAway = 2; // a shadow copy's blending
constexpr std::uint32_t kRgb = 0xFFFFFF;
constexpr float kNeutral = 128.0f; // a colour's 80h: as the picture is
constexpr int kSpace = 4;          // units between two letters that are two words' (2 at most inside one, 6 between)
constexpr float kLabelMost = 24.0f;  // the label's font size at most, units: its box's height
constexpr float kCapsMiddle = 0.36f; // how far above the baseline a capital's middle is, of the font's size
constexpr float kDarkest = 0.45f;    // a label's colour, of the game's full one
constexpr DWORD kRecent = 250; // as long after one was drawn its window's black pieces are left out

struct Known {
    int u, v;
    wchar_t c;
};
// The letters by their place on the sheet, and the marks over one (kMark)
constexpr wchar_t kUmlaut = 0x0308, kAcute = 0x0301;
constexpr Known kLetterAt[] = {
    {117, 385, L'A'}, {137, 385, L'B'}, {152, 385, L'C'}, {169, 385, L'D'}, {187, 385, L'E'}, {269, 385, L'K'}, {286, 385, L'L'},
    {320, 385, L'N'}, {338, 385, L'O'}, {390, 385, L'R'}, {405, 385, L'S'}, {2, 411, L'Y'},   {18, 411, L'Z'},  {255, 385, L'J'},
    {244, 364, L'a'}, {259, 359, L'b'}, {274, 364, L'c'}, {303, 364, L'e'}, {318, 359, L'f'}, {328, 364, L'g'}, {344, 359, L'h'},
    {359, 359, L'i'}, {374, 359, L'k'}, {388, 359, L'l'}, {417, 364, L'n'}, {431, 364, L'o'}, {447, 364, L'p'}, {477, 364, L'r'},
    {487, 364, L's'}, {499, 361, L't'}, {3, 390, L'u'},   {31, 390, L'w'},  {81, 390, L'z'},  {42, 427, L'.'},
    {457, 414, kUmlaut}, {423, 414, kAcute}};
struct Word {
    int u, v;
    const wchar_t* text;
};
constexpr Word kWordAt[] = {{11, 203, L"OK"},
                            {72, 203, L"\u306F\u3044"},
                            {143, 203, L"\u3044\u3044\u3048"},
                            {238, 203, L"\u623B\u308B"},
                            {308, 203, L"\u540C\u610F"},
                            {380, 203, L"\u3059\u308B"},
                            {450, 203, L"\u3057\u306A\u3044"},
                            {661, 202, L"\u306B"},
                            {9, 251, L"\u524A\u9664"},
                            {80, 251, L"\u30AD\u30E3\u30F3\u30BB\u30EB"},
                            {236, 251, L"\u30AD\u30E3\u30E9\u30AF\u30BF\u30FC"},
                            {418, 251, L"\u9078\u629E"},
                            {487, 251, L"\u65B0\u898F\u4F5C\u6210"},
                            {772, 250, L"\u30B3\u30F3\u30D5\u30A3\u30B0"}};
constexpr int kFrontU = 545, kFrontV = 203, kFrontWide = 100; // "the last screen", its first letter alone when it's narrower
constexpr wchar_t kFront[] = L"\u524D", kLastScreen[] = L"\u524D\u306E\u753B\u9762\u306B";

struct Piece {
    enum Kind : std::uint8_t { Bar, Letter, Words, Other } kind;
    bool shadow;
    short left, top, right, bottom;
    std::uint16_t u, v, wide;
    std::uint32_t tint;
};

// The shape being drawn, if it's a button
struct Button {
    bool is = false, drawn = false, left = false; // left: to the game
    bool labelled = false;                        // its label is VanaCore's
    int l = 0, t = 0, r = 0, b = 0;               // its bar's box, the shape's units
    std::uint32_t tint = 0;                       // its letters' colour
    std::wstring label;
};
Button g_now;
bool g_on = false;
DWORD g_drawn = 0; // GetTickCount as one was last drawn
bool g_ever = false;
float g_sx = 0.0f, g_sy = 0.0f; // the scale one was last drawn at, a picked one's growing copies aside

text::SpriteCache<48> g_labels;
text::MadeCache<16> g_boxes, g_shades; // ... and the labels' soft shadows

template <typename T> T at(const void* base, std::ptrdiff_t offset)
{
    T value;
    std::memcpy(&value, static_cast<const char*>(base) + offset, sizeof value);
    return value;
}

// (in any case: the menu files' "keytopHD" is "keytophd" in the shapes the game makes of them)
template <std::size_t N> bool named(const char* quad, const char (&name)[N])
{
    return _strnicmp(quad + kName, name, N - 1) == 0;
}

// A frame's piece: black, which the game keeps as 1 a colour (each one the file's and 1 more)
bool black(std::uint32_t tint)
{
    return (tint & kRgb & ~0x030303u) == 0;
}

bool near_to(int a, int b) { return std::abs(a - b) <= 1; }

// `shape`'s quads; their number, 0 when it can't be read or has more than a button has
int pieces_of(const char* shape, Piece (&out)[kPiecesMost])
{
    __try {
        const int count = at<int>(shape, kCount);
        if (count < kBars || count > kPiecesMost)
            return 0;
        const char* node = at<const char*>(shape, kList);
        int n = 0;
        for (; n < count && node != nullptr; node = at<const char*>(node, 0)) {
            const char* quad = at<const char*>(node, kNodeQuad);
            if (quad == nullptr)
                return 0;
            Piece& p = out[n++];
            p.kind = named(quad, kBar) ? Piece::Bar : named(quad, kLetters) ? Piece::Letter : named(quad, kWords) ? Piece::Words : Piece::Other;
            if (p.kind != Piece::Bar && n == 1)
                return 0; // (a button starts with its bar: most shapes are done with here)
            p.shadow = at<std::uint8_t>(quad, kBlendA) == kTakenAway;
            p.left = std::min(at<short>(quad, kOwnX), at<short>(quad, kOwnX + 2));
            p.right = std::max(at<short>(quad, kOwnX), at<short>(quad, kOwnX + 2));
            p.top = std::min(at<short>(quad, kOwnY), at<short>(quad, kOwnY + 4));
            p.bottom = std::max(at<short>(quad, kOwnY), at<short>(quad, kOwnY + 4));
            p.u = at<std::uint16_t>(quad, kPlace), p.v = at<std::uint16_t>(quad, kPlace + 2), p.wide = at<std::uint16_t>(quad, kSize);
            p.tint = at<std::uint32_t>(quad, kTint);
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

wchar_t letter_at(const Piece& p)
{
    for (const Known& k : kLetterAt)
        if (near_to(k.u, p.u) && near_to(k.v, p.v))
            return k.c;
    return 0;
}

const wchar_t* words_at(const Piece& p)
{
    if (near_to(p.u, kFrontU) && near_to(p.v, kFrontV))
        return p.wide < kFrontWide ? kFront : kLastScreen;
    for (const Word& w : kWordAt)
        if (near_to(w.u, p.u) && near_to(w.v, p.v))
            return w.text;
    return nullptr;
}

bool is_mark(wchar_t c) { return c == kUmlaut || c == kAcute; }

wchar_t marked(wchar_t c, wchar_t mark)
{
    if (mark == kAcute)
        return c == L'e' ? L'\u00E9' : wchar_t{0};
    return c == L'a' ? L'\u00E4' : c == L'o' ? L'\u00F6' : c == L'u' ? L'\u00FC' : wchar_t{0};
}

// The label `p` spells, left to right; empty when there's a part of it that isn't known
std::wstring label_of(const Piece* p, int n)
{
    struct Read {
        int left, right;
        wchar_t c;
        const wchar_t* words;
    };
    std::vector<Read> read, marks;
    for (int i = 0; i < n; ++i) {
        if (p[i].kind == Piece::Bar || p[i].shadow)
            continue;
        Read r{p[i].left, p[i].right, 0, nullptr};
        if (p[i].kind == Piece::Letter)
            r.c = letter_at(p[i]);
        else if (p[i].kind == Piece::Words)
            r.words = words_at(p[i]);
        if (r.c == 0 && r.words == nullptr)
            return {};
        (is_mark(r.c) ? marks : read).push_back(r);
    }
    for (const Read& m : marks) { // (over the letter whose middle is nearest its own)
        const auto away = [&](const Read& r) { return std::abs(r.left + r.right - m.left - m.right); };
        const auto under = std::min_element(read.begin(), read.end(), [&](const Read& a, const Read& b) { return away(a) < away(b); });
        if (under == read.end() || (under->c = marked(under->c, m.c)) == 0)
            return {};
    }
    std::sort(read.begin(), read.end(), [](const Read& a, const Read& b) { return a.left < b.left; });
    std::wstring text;
    for (std::size_t i = 0; i < read.size(); ++i) {
        if (i > 0 && read[i].c != 0 && read[i].left - read[i - 1].right >= kSpace)
            text += L' ';
        if (read[i].words != nullptr)
            text += read[i].words;
        else
            text += read[i].c;
    }
    return text;
}

bool read_button(const void* shape, Button& now)
{
    Piece pieces[kPiecesMost];
    const int n = pieces_of(static_cast<const char*>(shape), pieces);
    int bars = 0;
    for (int i = 0; i < n; ++i) {
        const Piece& p = pieces[i];
        if (p.kind == Piece::Other)
            return false;
        if (p.kind != Piece::Bar) {
            if (!p.shadow)
                now.tint = p.tint;
            continue;
        }
        if (black(p.tint))
            return false;
        now.l = bars == 0 ? p.left : std::min<int>(now.l, p.left), now.r = bars == 0 ? p.right : std::max<int>(now.r, p.right);
        now.t = bars == 0 ? p.top : std::min<int>(now.t, p.top), now.b = bars == 0 ? p.bottom : std::max<int>(now.b, p.bottom);
        ++bars;
    }
    if (bars != kBars || now.r <= now.l || now.b <= now.t)
        return false;
    now.label = label_of(pieces, n);
    return now.is = true;
}

enum class Look { Plain, Selected, Off, Picked };

struct Rgba {
    float r, g, b, a;
};
Rgba mix(const Rgba& a, const Rgba& b, float t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

// The box: rounded ends, dark blue from top to bottom with a thin edge, gold when it's the selected one; a picked one's
// growing copies its edge alone. Each pixel by how much of it the shape covers, so it's smooth at any size
void paint_box(std::vector<std::uint32_t>& pixels, int w, int h, Look look)
{
    struct Colours {
        Rgba top, bottom, edge;
    };
    static constexpr Colours kLooks[] = {{{24, 62, 92, 0.90f}, {6, 22, 38, 0.92f}, {132, 172, 204, 0.80f}},
                                         {{40, 88, 124, 0.94f}, {10, 36, 60, 0.95f}, {255, 196, 104, 1.0f}},
                                         {{18, 42, 64, 0.86f}, {6, 18, 32, 0.88f}, {110, 134, 164, 0.45f}},
                                         {{0, 0, 0, 0}, {0, 0, 0, 0}, {255, 196, 104, 1.0f}}};
    const Colours& c = kLooks[static_cast<int>(look)];
    const float wide = static_cast<float>(w) * 0.5f, high = static_cast<float>(h) * 0.5f, round = std::min(wide, high);
    const float edge = std::max(1.0f, static_cast<float>(h) / 30.0f);
    pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y) {
        const float down = (static_cast<float>(y) + 0.5f) / static_cast<float>(h);
        const Rgba fill = mix(c.top, c.bottom, down);
        for (int x = 0; x < w; ++x) {
            const float dx = std::max(0.0f, std::fabs(static_cast<float>(x) + 0.5f - wide) - (wide - round));
            const float dy = std::max(0.0f, std::fabs(static_cast<float>(y) + 0.5f - high) - (high - round));
            const float away = std::sqrt(dx * dx + dy * dy) - round; // from the shape's edge, inside below 0
            const float inside = std::clamp(0.5f - away, 0.0f, 1.0f);
            const float line = (1.0f - std::clamp(0.5f - away - edge, 0.0f, 1.0f)) * c.edge.a;
            const float alpha = line + fill.a * (1.0f - line);
            const float share = alpha > 0.0f ? line / alpha : 0.0f;
            const Rgba at = mix(fill, c.edge, share);
            const auto byte = [](float v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 255.0f))); };
            pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] =
                byte(alpha * inside * 255.0f) << 24 | byte(at.r) << 16 | byte(at.g) << 8 | byte(at.b);
        }
    }
}

// A label's room in its box, clear of the rounded ends
float label_room(int w, int h)
{
    return static_cast<float>(w) - static_cast<float>(h) * 0.7f;
}

// Where the game's draws land on the screen. It draws its menus in a picture of the menus' own size ([ffxi] resolution.ui),
// which is made at the screen's and which [ui] aspect may squeeze: a button's pictures are made in the screen's pixels and
// laid back in the menus'
struct View {
    UINT width = 0, height = 0;    // the target's size as the game knows it
    float left = 0.0f, top = 0.0f; // its corner on the screen
    float kx = 1.0f, ky = 1.0f;    // the screen's pixels to one of its own
};

bool target_size(void* device, View& v)
{
    void* target = nullptr;
    if (FAILED(d3d8::call(device, d3d8::slot::GetRenderTarget, &target)) || target == nullptr)
        return false;
    d3d8::SurfaceDesc desc{};
    const bool read = SUCCEEDED(d3d8::call(target, d3d8::slot::SurfaceGetDesc, &desc));
    d3d8::call<ULONG>(target, d3d8::slot::Release);
    v.width = desc.width, v.height = desc.height;
    return read && v.width > 0 && v.height > 0;
}

bool view_of(void* device, View& v)
{
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    if (size.x < 1.0f || size.y < 1.0f || !target_size(device, v))
        return false;
    float right = size.x, bottom = size.y;
    int l = 0, t = 0, r = 0, b = 0;
    if (uispace::find(GetModuleHandleW(L"FFXiMain.dll")) && uispace::area(l, t, r, b)) {
        const auto w = static_cast<unsigned>(size.x), h = static_cast<unsigned>(size.y);
        float unused = 0.0f;
        if (!uispace::to_pixels(static_cast<float>(l), static_cast<float>(t), w, h, v.left, v.top, unused) ||
            !uispace::to_pixels(static_cast<float>(r), static_cast<float>(b), w, h, right, bottom, unused))
            return false;
    }
    v.kx = (right - v.left) / static_cast<float>(v.width), v.ky = (bottom - v.top) / static_cast<float>(v.height);
    return v.kx > 0.0f && v.ky > 0.0f;
}

// What's drawn from here: filtered, its alpha times the vertices' (text::restore puts it all back)
void blend_on(void* device)
{
    const auto stage = [&](DWORD type, DWORD value) { d3d8::call(device, d3d8::slot::SetTextureStageState, DWORD{0}, type, value); };
    stage(d3d8::tss::AlphaOp, d3d8::kTopModulate);
    stage(d3d8::tss::AlphaArg2, d3d8::kTaDiffuse);
    stage(d3d8::tss::MagFilter, d3d8::kFilterLinear);
    stage(d3d8::tss::MinFilter, d3d8::kFilterLinear);
    d3d8::call(device, d3d8::slot::SetVertexShader, d3d8::kFvfXyzRhwDiffuseTex1);
}

// A picture `left`, `top` from the button's middle (cx, cy), all `scale` times their size, from a whole pixel of the screen
struct At {
    void* device = nullptr;
    View view;
    float cx = 0.0f, cy = 0.0f, opacity = 1.0f, scale = 1.0f;
};
void put(const At& at, const text::Sprite& s, float left, float top, float opacity)
{
    struct Vertex {
        float x, y, z, rhw;
        DWORD colour;
        float u, v;
    };
    // (-0.5: Direct3D 8's pixels have their centres on whole numbers)
    const View& view = at.view;
    const float x0 = (std::round(at.cx + left * at.scale) - view.left) / view.kx - 0.5f;
    const float y0 = (std::round(at.cy + top * at.scale) - view.top) / view.ky - 0.5f;
    const float x1 = x0 + static_cast<float>(s.width()) * at.scale / view.kx;
    const float y1 = y0 + static_cast<float>(s.height()) * at.scale / view.ky;
    const float u = static_cast<float>(s.width()) / static_cast<float>(s.texture_width());
    const float v = static_cast<float>(s.height()) / static_cast<float>(s.texture_height());
    const DWORD colour = static_cast<DWORD>(std::lround(std::clamp(at.opacity * opacity, 0.0f, 1.0f) * 255.0f)) << 24 | kRgb;
    const Vertex quad[4] = {{x0, y0, 0, 1, colour, 0, 0}, {x1, y0, 0, 1, colour, u, 0}, {x0, y1, 0, 1, colour, 0, v}, {x1, y1, 0, 1, colour, u, v}};
    d3d8::call(at.device, d3d8::slot::SetTexture, DWORD{0}, s.texture());
    d3d8::call(at.device, d3d8::slot::DrawPrimitiveUP, d3d8::kTriangleStrip, 2u, static_cast<const void*>(quad),
               static_cast<UINT>(sizeof(Vertex)));
}

// The colour the game's letters come out in: their own times the draw's (gold for the selected one), a turned off one's no
// darker than can be read
void colour_label(text::Style& style, std::uint32_t tint, std::uint32_t colour)
{
    for (int i = 0; i < 3; ++i) {
        const int shift = 16 - 8 * i;
        const float own = std::min(1.0f, static_cast<float>((tint >> shift & 0xFF) + 1) / kNeutral);
        const float drawn = std::clamp(static_cast<float>(colour >> shift & 0xFF) / kNeutral * 1.25f, kDarkest, 1.0f);
        style.color[i] = std::round(255.0f * own * drawn);
    }
    style.color[3] = 1.0f;
}

// A picture of a label's, from the button's middle to its top left, the screen's pixels
struct Part {
    text::Sprite* sprite;
    float left, top, opacity;
};
struct Label {
    const std::wstring& text;
    std::uint32_t tint, colour; // its letters' own and the draw's
    bool shadow;
};

// `label`'s pictures in the order they're drawn, no wider than `room`, at `sy` pixels to a unit; their number, 0 when its
// letters are hidden (size 0), -1 when they're the game's
int label_parts(const Label& label, float room, float sy, Part (&out)[2])
{
    text::Style style;
    chatfont::TitleLook look{style};
    if (label.text.empty() || !chatfont::title_look(sy, look))
        return -1;
    if (look.none)
        return 0;
    style.exact_size = std::min(style.exact_size, kLabelMost * sy);
    style.size = std::max(1, static_cast<int>(std::lround(style.exact_size)));
    colour_label(style, label.tint, label.colour);
    std::wstring shown = label.text;
    if (look.upper)
        CharUpperBuffW(shown.data(), static_cast<DWORD>(shown.size()));
    text::Sprite* sprite = &g_labels.get(shown, style);
    for (int tries = 0; sprite->exact_advance() > room && tries < 4; ++tries) { // (a long one smaller, to end inside the box)
        style.exact_size = std::floor(style.exact_size * room / sprite->exact_advance() * 2.0f) * 0.5f - (tries > 0 ? 0.5f : 0.0f);
        style.size = std::max(1, static_cast<int>(style.exact_size));
        sprite = &g_labels.get(shown, style);
    }
    const float pen = -sprite->exact_advance() * 0.5f, base = style.exact_size * kCapsMiddle;
    const float left = pen - static_cast<float>(sprite->pen_left()), top = base - static_cast<float>(sprite->baseline());
    int n = 0;
    text::Style dark = style; // (a shadow goes by the letters, not their colour)
    dark.color[0] = dark.color[1] = dark.color[2] = 0.0f;
    if (label.shadow && chatfont::title_shaded()) {
        text::Made& soft = g_shades.get(shown, dark, {sy, static_cast<float>(look.reads)},
                                        [&](std::vector<std::uint32_t>& pixels, int& w, int& h, int& x, int& y) {
                                            return chatfont::title_shadow(sy, shown, dark, pixels, w, h, x, y);
                                        });
        if (soft.any)
            out[n++] = {&soft.sprite, pen + static_cast<float>(soft.x), base + static_cast<float>(soft.y), 1.0f};
    } else if (label.shadow && style.stroke == 0) { // (the game's shadow; an outline stands in for it)
        const float off = std::max(1.0f, std::round(sy * 0.8f));
        out[n++] = {&g_labels.get(shown, dark), left + off, top + off, 0.7f};
        sprite = &g_labels.get(shown, style);
    }
    out[n++] = {sprite, left, top, 1.0f};
    return n;
}

bool draw_label(const At& at, float room, float sy, std::uint32_t colour, bool shadow)
{
    Part parts[2];
    const int n = label_parts({g_now.label, g_now.tint, colour, shadow}, room, sy, parts);
    if (n < 0 || (n > 0 && !parts[n - 1].sprite->upload(at.device)))
        return false;
    for (int i = 0; i < n; ++i)
        if (parts[i].sprite->upload(at.device))
            put(at, *parts[i].sprite, parts[i].left, parts[i].top, parts[i].opacity);
    return true;
}

Look look_of(std::uint32_t colour, int flags)
{
    const int red = static_cast<int>(colour >> 16 & 0xFF), blue = static_cast<int>(colour & 0xFF);
    if (flags != 0)
        return Look::Picked;
    if (red > blue + 0x10)
        return Look::Selected;
    const bool greyed = static_cast<int>(g_now.tint & 0xFF) > static_cast<int>(g_now.tint >> 16 & 0xFF) + 0x10;
    return greyed || red < 0x60 ? Look::Off : Look::Plain;
}

bool draw_button(const char* quad, int x, int y, float sx, float sy, std::uint32_t colour, int flags)
{
    void* const device = sliders::device_of(quad); // (none yet: the game loads the picture as it draws this first one)
    if (device == nullptr || gui::context() == nullptr || !(sx > 0.0f) || !(sy > 0.0f))
        return false;
    View view;
    if (!view_of(device, view))
        return false;
    const Look look = look_of(colour, flags);
    sx *= view.kx, sy *= view.ky; // (the screen's pixels to a unit)
    float scale = 1.0f;
    if (look != Look::Picked)
        g_sx = sx, g_sy = sy;
    else if (g_sy > 0.0f)
        scale = sy / g_sy; // (its pictures as the button's own, drawn larger)
    const float own_x = sx / scale, own_y = sy / scale;
    const int w = static_cast<int>(std::lround(static_cast<float>(g_now.r - g_now.l) * own_x));
    const int h = static_cast<int>(std::lround(static_cast<float>(g_now.b - g_now.t) * own_y));
    if (w < 4 || h < 4 || w > 4096 || h > 1024)
        return false;
    g_boxes.begin(device);
    g_shades.begin(device);
    g_labels.begin(device);
    text::Made& box = g_boxes.get({}, {}, {static_cast<float>(w), static_cast<float>(h), static_cast<float>(look)},
                                  [&](std::vector<std::uint32_t>& pixels, int& wide, int& high, int&, int&) {
                                      paint_box(pixels, w, h, look);
                                      wide = w, high = h;
                                      return true;
                                  });
    if (!box.any || !box.sprite.upload(device))
        return false;
    d3d8::Saved saved;
    if (!text::prepare(device, view.width, view.height, saved))
        return false;
    // (its middle by whole pixels of its box, so the box and its label stand together)
    const float cx = std::round(view.left + static_cast<float>(x) * view.kx + static_cast<float>(g_now.l) * sx) + static_cast<float>(w) * scale * 0.5f;
    const float cy = std::round(view.top + static_cast<float>(y) * view.ky + static_cast<float>(g_now.t) * sy) + static_cast<float>(h) * scale * 0.5f;
    const float opacity = std::min(1.0f, static_cast<float>(colour >> 24) / kNeutral) * (look == Look::Picked ? 0.6f : 1.0f);
    const At at{device, view, cx, cy, opacity, scale};
    blend_on(device);
    put(at, box.sprite, static_cast<float>(w) * -0.5f, static_cast<float>(h) * -0.5f, 1.0f);
    g_now.labelled = draw_label(at, label_room(w, h), own_y, colour, look != Look::Picked);
    text::restore(device, saved);
    return true;
}

#include "titlebuttons_sample.h" // vana.ui.title_button: a button as a picture, for the font's preview in /vana

} // namespace

void add(lua_State* L)
{
    lua_pushcfunction(L, &ui_title_button);
    lua_setfield(L, -2, "title_button");
}

void reload(const wchar_t* ini)
{
    g_on = GetPrivateProfileIntW(L"client", L"title.buttons", 1, ini) != 0;
}

bool active()
{
    return g_on;
}

Shape::Shape(const void* shape)
{
    if (!g_on || shape == nullptr || g_now.is) // (a scaled draw's own plain one at a scale of 1: read already)
        return;
    Button now;
    if (!read_button(shape, now))
        return;
    g_now = std::move(now);
    read_ = true;
}

Shape::~Shape()
{
    if (read_)
        g_now = {};
}

bool on_quad(const char* quad, int x, int y, float sx, float sy, std::uint32_t colour, int flags)
{
    if (!g_on)
        return false;
    if (!g_now.is) // the black pieces under a window's buttons: left out while the buttons are VanaCore's
        return g_ever && named(quad, kBar) && black(at<std::uint32_t>(quad, kTint)) && GetTickCount() - g_drawn < kRecent;
    if (!g_now.drawn && !g_now.left) {
        g_now.drawn = draw_button(quad, x, y, sx, sy, colour, flags);
        g_now.left = !g_now.drawn;
        if (g_now.drawn) {
            g_drawn = GetTickCount();
            if (!std::exchange(g_ever, true))
                log::write(L"Title buttons: drawn by VanaCore ([client] title.buttons)");
        }
    }
    return g_now.drawn && (named(quad, kBar) || g_now.labelled);
}

} // namespace vanacore::titlebuttons
