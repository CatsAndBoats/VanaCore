#include "buttonfit.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "../gfx/vanacore_gfx.h"
#include "buttons.hpp"
#include "log.hpp"
#include "scan.hpp"

namespace vanacore::buttonfit {
namespace {

// A game window (CTkMenuCtrlData, buttonspace.cpp's): its pieces a list at +14h (a node's next at +0, its piece at +10h), its
// rect on the screen at +3Ah (left, top, right, bottom: shorts, the interface's units). A piece's kind is the short at +0:
// 1 a part drawn from a shape at +4 (a button: a shape with bars) at its place (+2Ah, +2Ch) and size (+2Eh, +30h) at a scale
// (+1Ch, +20h) while it's shown (+3Ch), its id the short at +3Ah; 2 the cursor's, whose shape is its +10h, or its +0Ch while
// FUN_1015DAB0 says so. The window draw (FUN_101173D0) draws the cursor's shape after its pieces through the scaled shape
// draw (buttons.cpp's hook), centred, at the place of the piece the cursor stands on: the window's +8 (the button it last
// drew as the cursor's), its id the window's +4Ch. Read in the code and live 2026-12-21.
//
// The cursor's +0Ch is a frame of the hand's animation, six shapes (the list at its [+4]) the draw's own calc steps through,
// one every few frames (FUN_10119B20, from FUN_10117120 at the draw's start): the shape is read from the piece as it's
// drawn. Read once before the draw, the hand went back to the game's place each time the frame changed (seen 2026-12-21).
constexpr std::ptrdiff_t kWinOn = 8, kWinCursor = 0x4C, kWinPieces = 0x14, kWinRect = 0x3A;
constexpr std::ptrdiff_t kNodeNext = 0, kNodeItem = 0x10;
constexpr std::ptrdiff_t kKind = 0, kShape = 4, kScale = 0x1C, kPlace = 0x2A, kSize = 0x2E, kId = 0x3A, kShown = 0x3C;
constexpr std::ptrdiff_t kCursorShape = 0x10, kCursorOther = 0xC;
constexpr short kPartKind = 1, kCursorKind = 2;
constexpr int kPiecesAtMost = 256, kDepthAtMost = 8, kTitlesAtMost = 4;
// A button this near a side of its window's frame (the interface's units at a scale of 1) takes the frame out with its box:
// a menu's buttons stand 18 from its left, 6 from its right, 8 from its top and 2 from its bottom ("menu    abimenu",
// "menu    mogcont": ROM\119\51.DAT). One further in (a dialog's OK) leaves the frame where it is.
constexpr float kNear = 24.0f;
constexpr int kTitleNear = 4, kTitleTall = 16; // a part this near the frame's top, no taller than this, is its title

// The window draw's call of the frame's draw (FUN_10233040, __thiscall on a frame {width, height, kind}, ret 1Ch: x, y,
// scale across, scale down, colour, flags, the background alone; equipstats.cpp's), for the window's frame piece. The call
// alone is redirected, not the function: equipstats.cpp finds that by its first bytes. movsx eax,[esp+40h]; push ecx;
// movsx ecx,[esp+38h]; add eax,ecx; mov ecx,[esi+4]; push eax; call; mov eax,[esp+1Ch]; test eax,eax
constexpr char kFrameCall[] = "0F BF 44 24 40 51 0F BF 4C 24 38 03 C1 8B 4E 04 50 E8 ?? ?? ?? ?? 8B 44 24 1C 85 C0";
constexpr std::ptrdiff_t kFrameCallAt = 0x11;
struct Frame {
    int width, height, kind;
};
struct FrameArgs { // FUN_10233040's, as pushed
    int x, y;
    float sx, sy;
    std::uint32_t colour;
    int flags, bare;
};
using FrameDraw = void(__fastcall*)(Frame* frame, void* edx, FrameArgs args);
bool g_frame_tried = false;
FrameDraw g_frame_game = nullptr;

enum Side { kLeft, kTop, kRight, kBottom, kSides };

// A window being drawn: its look, how far its frame is drawn past its own on each side (the interface's units), its
// cursor's piece and its title's shapes, and the scale across of the flat button its cursor stands on (0: on none)
struct Window {
    Look look;
    int grow[kSides];
    const char* cursor;
    const void* titles[kTitlesAtMost];
    int title_count;
    float selected;
};
Window g_windows[kDepthAtMost] = {};
int g_depth = 0;
float g_room = 0.0f;

template <typename T>
T at(const void* base, std::ptrdiff_t offset)
{
    T value{};
    std::memcpy(&value, static_cast<const char*>(base) + offset, sizeof value);
    return value;
}

Window* now()
{
    return g_depth > 0 && g_depth <= kDepthAtMost ? &g_windows[g_depth - 1] : nullptr;
}

float scale_of(float s)
{
    return s > 0.01f && s < 100.0f ? s : 1.0f;
}

// Button `piece`'s box takes `w`'s frame out on the sides it stands near, as far as its padding takes the box past where
// kNear from the frame's own edge would be
void reach(const char* piece, const short (&rect)[4], Window& w)
{
    const float scale[2] = {scale_of(at<float>(piece, kScale)), scale_of(at<float>(piece, kScale + 4))};
    const int left = at<short>(piece, kPlace), top = at<short>(piece, kPlace + 2);
    const int gaps[kSides] = {left - rect[0], top - rect[1], rect[2] - (left + at<short>(piece, kSize)),
                              rect[3] - (top + at<short>(piece, kSize + 2))};
    for (int side = 0; side < kSides; ++side) {
        const float s = scale[side % 2];
        const float pad = static_cast<float>(side % 2 == 0 ? w.look.pad_x : w.look.pad_y) * s;
        if (pad <= 0.0f)
            continue;
        const float past = pad - std::max(0.0f, static_cast<float>(gaps[side]) - kNear * s);
        w.grow[side] = std::max(w.grow[side], static_cast<int>(std::lround(std::clamp(past, 0.0f, pad))));
    }
}

// Part `piece` of a window whose frame may grow: a button takes the frame out (reach); a part with no bars on the frame's
// top edge is its title, kept to be moved with it
void part(const char* piece, const short (&rect)[4], Window& w)
{
    const void* shape = at<const void*>(piece, kShape);
    if (shape == nullptr || at<char>(piece, kShown) == 0)
        return;
    if (buttons::has_bars(shape)) {
        reach(piece, rect, w);
        return;
    }
    const int top = at<short>(piece, kPlace + 2), tall = at<short>(piece, kSize + 2);
    if (std::abs(top - rect[1]) <= kTitleNear && tall <= kTitleTall && w.title_count < kTitlesAtMost)
        w.titles[w.title_count++] = shape;
}

// The scale across of part `piece` if it's a button (a shape with bars), else 0. Shown or not: the Action Menu's buttons
// aren't (+3Ch 0 on every one, seen 2026-12-21), its handler's draw drawing their shapes in the window draw's place, and its
// hand stayed on the label
float button_scale(const char* piece)
{
    const void* shape = at<const void*>(piece, kShape);
    if (shape == nullptr || !buttons::has_bars(shape))
        return 0.0f;
    return scale_of(at<float>(piece, kScale));
}

// `window`'s pieces read into `w`: its cursor's piece and the button it stands on, and with a padded flat look its frame's
// growth and its title
void read(const void* window, Window& w)
{
    __try {
        short rect[4];
        std::memcpy(rect, static_cast<const char*>(window) + kWinRect, sizeof rect);
        const bool grows = (w.look.pad_x > 0 || w.look.pad_y > 0) && rect[2] > rect[0] && rect[3] > rect[1];
        // (the piece the cursor stands on; a window not drawn before has none yet: the piece of its cursor's id then)
        const char* on = at<const char*>(window, kWinOn);
        const short id = at<short>(window, kWinCursor);
        bool stands = false;
        float by_id = 0.0f;
        const char* node = at<const char*>(window, kWinPieces);
        for (int i = 0; node != nullptr && i < kPiecesAtMost; ++i, node = at<const char*>(node, kNodeNext)) {
            const char* piece = at<const char*>(node, kNodeItem);
            const short kind = piece != nullptr ? at<short>(piece, kKind) : short{-1};
            if (kind == kCursorKind) {
                w.cursor = piece;
            } else if (kind == kPartKind) {
                if (piece == on)
                    w.selected = button_scale(piece), stands = true;
                else if (at<short>(piece, kId) == id)
                    by_id = button_scale(piece);
                if (grows)
                    part(piece, rect, w);
            }
        }
        if (!stands)
            w.selected = by_id;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        const Look look = w.look;
        w = {};
        w.look = look;
    }
}

// Whether `shape` is the one `w`'s cursor is drawn with now (its piece's, as the draw reads it)
bool cursor_shape(const Window& w, const void* shape)
{
    if (w.cursor == nullptr)
        return false;
    __try {
        return shape == at<const void*>(w.cursor, kCursorShape) || shape == at<const void*>(w.cursor, kCursorOther);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void __fastcall frame_hook(Frame* frame, void* edx, FrameArgs args)
{
    const Window* w = now();
    // (a frame drawn at a scale is scaled about its middle: left the game's)
    if (w == nullptr || frame == nullptr || args.sx != 1.0f || args.sy != 1.0f ||
        (w->grow[kLeft] | w->grow[kTop] | w->grow[kRight] | w->grow[kBottom]) == 0) {
        g_frame_game(frame, edx, args);
        return;
    }
    // (the window draw writes the frame's size from its piece before each draw: put back all the same)
    const Frame game = *frame;
    frame->width += w->grow[kLeft] + w->grow[kRight];
    frame->height += w->grow[kTop] + w->grow[kBottom];
    args.x -= w->grow[kLeft], args.y -= w->grow[kTop];
    g_frame_game(frame, edx, args);
    frame->width = game.width, frame->height = game.height;
}

// The window draw's call of the frame's draw sent through frame_hook, the first time a padded flat window is drawn
void hook_frame()
{
    g_frame_tried = true;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    const std::uintptr_t found = game != nullptr ? scan::find(game, kFrameCall) : 0;
    const std::uintptr_t call = found + kFrameCallAt;
    if (found == 0 || *reinterpret_cast<const std::uint8_t*>(call) != 0xE8) {
        log::write(L"Buttons: the window draw's frame wasn't found in FFXiMain.dll: a window's frame stays its own size "
                   L"round flat buttons padded past it ([client] buttons.padding.x, .y)");
        return;
    }
    std::int32_t offset = 0;
    std::memcpy(&offset, reinterpret_cast<const void*>(call + 1), sizeof offset);
    const auto target = reinterpret_cast<FrameDraw>(call + 5 + offset);
    const auto to = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&frame_hook) - (call + 5));
    g_frame_game = target; // (before the call is written: the game's thread is the one drawing)
    if (!scan::write_code(call + 1, &to, sizeof to)) {
        g_frame_game = nullptr;
        log::write(L"Buttons: the window draw's frame call couldn't be written");
        return;
    }
    log::write(L"Buttons: the window draw's frame call redirected at +0x%X",
               static_cast<unsigned>(call - reinterpret_cast<std::uintptr_t>(game)));
}

} // namespace

void enter_window(const void* window, const Look& look)
{
    if (g_depth++ >= kDepthAtMost)
        return; // (too deep: as the game draws it)
    Window& w = g_windows[g_depth - 1];
    w = {};
    w.look = look;
    if (!look.flat || window == nullptr)
        return;
    if (!g_frame_tried && (look.pad_x > 0 || look.pad_y > 0))
        hook_frame();
    read(window, w);
    if (g_frame_game == nullptr) // (the frame's draw not found: its title stays with it)
        std::fill(w.grow, w.grow + kSides, 0);
}

void leave_window()
{
    if (g_depth > 0)
        --g_depth;
}

void place(const void* shape, int& x, int& y, bool centred)
{
    const Window* w = now();
    if (w == nullptr || shape == nullptr || !w->look.flat)
        return;
    if (cursor_shape(*w, shape)) {
        // (centred: the hand. One not centred is a list's highlight, stretched from its place to the window's edge)
        if (centred && w->selected > 0.0f)
            x += static_cast<int>(std::lround(static_cast<float>(std::min({0, -w->look.pad_x, w->look.text_x})) * w->selected));
        return;
    }
    for (int i = 0; i < w->title_count; ++i)
        if (w->titles[i] == shape) {
            x += (w->grow[kRight] - w->grow[kLeft]) / 2;
            y -= w->grow[kTop];
            return;
        }
}

void set_room(float right)
{
    if (right == g_room)
        return;
    g_room = right;
    vanacore_gfx_button_room(right);
}

float room()
{
    return g_room;
}

} // namespace vanacore::buttonfit
