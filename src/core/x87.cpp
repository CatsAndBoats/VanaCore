#include "x87.hpp"

#include <windows.h>
#include <float.h>

#include <algorithm>
#include <atomic>

#include "../../third_party/x87sse/x87sse.h"
#include "log.hpp"

namespace vanacore::x87 {
namespace {

constexpr unsigned kFirstFrame = 240; // VanaCore's own patches are in by then
constexpr unsigned kCheckFrames = 60;
constexpr ULONGLONG kPauseMs = 500;

int g_want = -1;              // [client] cpu.x87, -1 not read
int g_mode = 0;               // the mode g_converter was made for
bool g_changed = false;       // g_want isn't applied yet
bool g_running = false;       // the copies are in use
ULONGLONG g_resume = 0;       // paused until then, 0 not paused
HMODULE g_game = nullptr;     // the FFXiMain.dll g_converter was made for
unsigned g_frames = 0;
x87sse* g_converter = nullptr; // the game's thread only

// g_converter for caller(), which other threads call too: set once its copies are made, taken out before it's closed
std::atomic<x87sse*> g_lookup{nullptr};
SRWLOCK g_lookup_lock = SRWLOCK_INIT;

void publish(x87sse* converter)
{
    AcquireSRWLockExclusive(&g_lookup_lock); // nobody is in the old one after this
    g_lookup.store(converter, std::memory_order_release);
    ReleaseSRWLockExclusive(&g_lookup_lock);
}

void __cdecl line(const char* text, void*)
{
    log::write(L"x87: %hs", text);
}

void stop()
{
    x87sse_enable_list(g_converter, nullptr, 0, 0);
    g_running = false;
}

// Reads the game's code and makes the copies; none is in use yet.
void open(int mode)
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return; // not loaded yet: again next frame
    unsigned control = 0;
    _controlfp_s(&control, 0, 0);
    LARGE_INTEGER hz, start, end;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&start);
    x87sse_options options{};
    options.pc24 = (control & _MCW_PC) == _PC_24; // Direct3D 8's setting
    options.float_range = mode == 2 && options.pc24;
    options.thread_check = 1; // other threads run the x87 code: their FPU has Windows' setting, not Direct3D's
    options.own = reinterpret_cast<const void*>(&line); // a function VanaCore patched is converted with its patch:
                                                        // VanaCore isn't unloaded, a plugin may be
    options.log = &line;
    g_converter = x87sse_open(reinterpret_cast<std::uint8_t*>(game), &options);
    if (g_converter == nullptr) {
        log::write(L"x87: the game's code couldn't be read: [client] cpu.x87 does nothing");
        g_want = 0;
        return;
    }
    const std::uint32_t converted = x87sse_convert_all(g_converter, 1);
    g_mode = mode;
    g_game = game;
    publish(g_converter);
    QueryPerformanceCounter(&end);
    log::write(L"x87: %u of the game's %u functions with x87 code converted in %lld ms, the FPU in %ls precision", converted,
               x87sse_count(g_converter), (end.QuadPart - start.QuadPart) * 1000 / hz.QuadPart,
               options.pc24 ? L"single" : L"double");
}

void close()
{
    publish(nullptr);
    x87sse_close(g_converter);
    g_converter = nullptr;
    g_running = false;
}

// The copies in use, or the game's own code back, as [client] cpu.x87 says.
void apply()
{
    if (g_want == 0) {
        stop();
        log::write(L"x87: off, the game's own code");
        return;
    }
    const unsigned on = x87sse_enable_list(g_converter, nullptr, 0, 1);
    g_running = on != 0;
    log::write(L"x87: %u functions run as SSE2 ([client] cpu.x87=%d)", on, g_mode);
}

void apply_change()
{
    if (g_converter != nullptr && g_want != 0 && g_want != g_mode)
        close();
    if (g_converter == nullptr && g_want != 0) {
        open(g_want);
        if (g_converter == nullptr)
            return;
    }
    g_changed = false;
    g_resume = 0;
    if (g_converter != nullptr)
        apply();
}

// Once a second: a function that something else patched goes back to the game's own code, and all do if the FPU's or
// SSE's mode changed.
void check()
{
    if (!x87sse_state_ok(g_converter)) {
        stop();
        log::write(L"x87: off: the FPU's or SSE's mode on the game's thread isn't what it was");
        return;
    }
    if (const unsigned off = x87sse_check(g_converter))
        log::write(L"x87: %u functions back to the game's own code: something else patched them", off);
}

} // namespace

void reload(const wchar_t* ini)
{
    const int want = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"client", L"cpu.x87", 0, ini)), 0, 2);
    if (want != g_want)
        g_changed = want != 0 || g_converter != nullptr;
    g_want = want;
}

void on_frame(const wchar_t* ini)
{
    ++g_frames;
    if (g_want < 0)
        reload(ini);
    if (g_frames < kFirstFrame)
        return;
    if (g_converter != nullptr && GetModuleHandleW(L"FFXiMain.dll") != g_game) {
        publish(nullptr);
        g_converter = nullptr; // the game's DLL is gone, and its code with it: nothing of it is touched any more
        g_running = false;
        g_changed = g_want != 0;
    }
    if (g_changed) {
        apply_change();
        return;
    }
    if (g_converter == nullptr || g_want == 0)
        return;
    if (g_resume != 0) {
        if (GetTickCount64() < g_resume)
            return;
        g_resume = 0;
        x87sse_check(g_converter); // what was patched meanwhile stays the game's own
        apply();
    } else if (g_running && g_frames % kCheckFrames == 0) {
        check();
    }
}

void pause()
{
    if (g_converter == nullptr || g_want == 0)
        return;
    if (g_running)
        stop();
    g_resume = GetTickCount64() + kPauseMs;
}

std::uintptr_t caller(const void* return_address)
{
    const auto as_it_is = reinterpret_cast<std::uintptr_t>(return_address);
    if (g_lookup.load(std::memory_order_acquire) == nullptr)
        return as_it_is;
    AcquireSRWLockShared(&g_lookup_lock);
    x87sse* const converter = g_lookup.load(std::memory_order_relaxed);
    const std::uintptr_t original =
        converter != nullptr ? reinterpret_cast<std::uintptr_t>(x87sse_original_address(converter, return_address)) : as_it_is;
    ReleaseSRWLockShared(&g_lookup_lock);
    return original;
}

} // namespace vanacore::x87
