#include "windowfx.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "log.hpp"
#include "scan.hpp"
#include "smoothfps.hpp"

namespace vanacore::windowfx {
namespace {

// The effects' length, in the game's ticks, is one global (CatsEyeXI 0x1036A198): a window's frame piece counts its +26h down
// from it as it opens (0x10118FA0 sets it, 0x10119276 counts it down, scale = (length - left) / length), the window draws its
// growing frame and nothing else until it's 0 (0x101176E6 jg to 0x10117812), and a closing one counts +64h down from it,
// shrinking. The game's Config setter writes it (0x10197C8B): the option's value at +30h of the settings, 0 for on, and the
// length 19h (25) for on, 0 for off:
//   mov [ecx+30h],eax; neg eax; sbb eax,eax; and al,0E7h; add eax,19h; mov [length],eax; ret 8
// Faster is a shorter length: everything that reads it scales with it. It's kept at the setting's once a frame (the setter
// writes the game's again whenever the Config changes), and only while it's the option's on.
constexpr char kSetter[] = "89 41 30 F7 D8 1B C0 24 ?? 83 C0 ?? A3 ?? ?? ?? ?? C2 08 00";
constexpr std::ptrdiff_t kAnd = 8;     // and al's byte: the add's negated (the length 0 for off)
constexpr std::ptrdiff_t kTicks = 11;  // add eax's byte: the game's length
constexpr std::ptrdiff_t kLength = 13; // mov [length],eax's address
constexpr float kSpeed[2] = {1.0f, 25.0f};

// Above 60 FPS (smooth timing) the two countdowns would still go a whole 60th at a time, so a window's frame holds each size
// for 2 or 3 frames at 144. Everything that reads the length only copies it into a countdown or divides by it, so the length
// is kept kFine times as long and each frame takes that many times its real 60ths off: the same time, a new size every frame.
// The countdowns are signed 16-bit words: 25 x 320 = 8000 fits. The two calls of the tick they're taken down by, opening
// (a window's frame piece in esi) and closing (the window in esi), both checked in CatsEyeXI's client and two of retail's:
//   call tick; call ftol; sub [esi+26h],ax; cmp [esi+26h],bp; jge +4
//   call tick; call ftol; sub [esi+64h],ax; jmp
constexpr char kOpening[] = "E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 66 29 46 26 66 39 6E 26 7D 04";
constexpr char kClosing[] = "E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 66 29 46 64 EB";
constexpr int kFine = 320;

float g_speed = 1.0f;              // [client] window.effects.speed
bool g_read = false;               // ... read from the settings
bool g_searched = false;           // FFXiMain.dll was looked through
std::int32_t* g_length = nullptr;  // the effects' length; nullptr: not found
std::int32_t g_game = 0;           // the game's own length (ticks)
std::int32_t g_said = 0;           // the length last logged

// Only touched on the game's thread. The calls stay in once they're there: with smooth timing off they pass on the game's
// own tick, and a window that was part way on the long length is brought back to the game's.
bool g_tried = false;     // the two calls were looked for
bool g_calls_in = false;  // ... and are VanaCore's
bool g_fine = false;      // the length is kFine times as long now
std::uintptr_t g_tick = 0; // what the game's calls went to
double g_carry = 0.0;     // the part of a step not taken yet
int g_steps = 0;          // the steps this frame takes, the same for every window

// A countdown longer than the effects are now (the length was just shortened) starts from their length
void __cdecl keep_within(std::int16_t* left)
{
    const std::int32_t length = std::max<std::int32_t>(1, *g_length);
    if (*left > length)
        *left = static_cast<std::int16_t>(length);
}

// This frame's steps, no more than are left (the closing countdown has no check of its own)
float __cdecl fine_steps(std::int16_t* left)
{
    keep_within(left);
    return static_cast<float>(std::min<int>(g_steps, *left));
}

// In place of the calls to the tick; the game's ftol follows. With smooth timing off it jumps on to the tick, which then
// sees the game's own return address.
__declspec(naked) void opening_tick()
{
    __asm {
        lea eax, [esi + 26h]
        push eax
        cmp g_fine, 0
        je game
        call fine_steps
        add esp, 4
        ret
    game:
        call keep_within
        add esp, 4
        jmp dword ptr [g_tick]
    }
}

__declspec(naked) void closing_tick()
{
    __asm {
        lea eax, [esi + 64h]
        push eax
        cmp g_fine, 0
        je game
        call fine_steps
        add esp, 4
        ret
    game:
        call keep_within
        add esp, 4
        jmp dword ptr [g_tick]
    }
}

std::uintptr_t call_target(std::uintptr_t call)
{
    return call + 5 + scan::operand(call, 1);
}

bool point_call(std::uintptr_t call, std::uintptr_t to)
{
    const auto at = reinterpret_cast<void*>(call + 1);
    const std::uint32_t offset = static_cast<std::uint32_t>(to - (call + 5));
    DWORD protect = 0;
    if (!VirtualProtect(at, sizeof offset, PAGE_EXECUTE_READWRITE, &protect))
        return false;
    std::memcpy(at, &offset, sizeof offset);
    VirtualProtect(at, sizeof offset, protect, &protect);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(call), 5);
    return true;
}

// Both calls or neither: they count from the same length. Left alone if they don't go to the game's own code (an addon or
// plugin has them).
void take_calls()
{
    g_tried = true;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    const std::uintptr_t opening = scan::find(game, kOpening);
    const std::uintptr_t closing = scan::find(game, kClosing);
    HMODULE owner = nullptr;
    if (opening != 0 && closing != 0) {
        g_tick = call_target(opening);
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(g_tick), &owner);
    }
    if (owner == nullptr || owner != game || call_target(closing) != g_tick) {
        log::write(L"Window effects: the game's countdowns weren't found as its own; above 60 FPS they keep to 60 steps a second");
        return;
    }
    if (!point_call(opening, reinterpret_cast<std::uintptr_t>(&opening_tick)))
        return;
    g_calls_in = point_call(closing, reinterpret_cast<std::uintptr_t>(&closing_tick));
    if (!g_calls_in) {
        point_call(opening, g_tick);
        return;
    }
    log::write(L"Window effects: above 60 FPS windows open and close in a step every frame");
}

// The frame's steps, with smooth timing on: its real 60ths (at most 20, as the game's), what's left of a step carried over
void count_steps()
{
    const bool smooth = smoothfps::running();
    if (smooth && !g_tried)
        take_calls();
    g_fine = smooth && g_calls_in;
    if (!g_fine) {
        g_carry = 0.0, g_steps = 0;
        return;
    }
    g_carry += static_cast<double>(smoothfps::frame_ticks(1.0f)) * kFine;
    g_steps = static_cast<int>(g_carry);
    g_carry -= g_steps;
}

void find()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t at = scan::find(game, kSetter);
    const auto* code = reinterpret_cast<const std::uint8_t*>(at);
    if (at == 0 || code[kTicks] == 0 || static_cast<std::uint8_t>(code[kAnd] + code[kTicks]) != 0) {
        log::write(L"Window effects: the game's window effects weren't found; [client] window.effects.speed does nothing");
        return;
    }
    std::uint32_t length = 0;
    std::memcpy(&length, code + kLength, sizeof length);
    g_length = reinterpret_cast<std::int32_t*>(static_cast<std::uintptr_t>(length));
    g_game = code[kTicks];
}

} // namespace

void reload(const wchar_t* ini)
{
    wchar_t text[32] = {};
    GetPrivateProfileStringW(L"client", L"window.effects.speed", L"1", text, 32, ini);
    const float speed = std::wcstof(text, nullptr);
    g_speed = std::isfinite(speed) ? std::min(kSpeed[1], std::max(kSpeed[0], speed)) : 1.0f;
    g_read = true;
}

void on_frame(const wchar_t* ini)
{
    if (!g_read && ini != nullptr && ini[0] != L'\0')
        reload(ini);
    if (!g_searched) {
        if (!(g_speed > 1.0f) && !smoothfps::running())
            return; // the game's: nothing to change
        find();
    }
    if (g_length == nullptr)
        return;
    count_steps();
    const std::int32_t now = *g_length;
    if (now <= 0)
        return; // the game's option off: no effects
    const int unit = g_fine ? kFine : 1; // steps in one of the game's ticks
    const std::int32_t want = std::max<std::int32_t>(1, static_cast<std::int32_t>(std::lround(static_cast<float>(g_game * unit) / g_speed)));
    if (now == want)
        return;
    *g_length = want;
    if (want != g_said) {
        g_said = want;
        log::write(L"Window effects: windows open and close in %.2f of the game's ticks, %d its own ([client] window.effects.speed=%g)",
                   static_cast<double>(want) / unit, g_game, g_speed);
    }
}

} // namespace vanacore::windowfx
