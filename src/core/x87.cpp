#include "x87.hpp"

#include <windows.h>
#include <float.h>

#include <algorithm>
#include <atomic>
#include <mutex>

#include "../../third_party/x87sse/x87sse.h"
#include "imports.hpp"
#include "log.hpp"

namespace vanacore::x87 {
namespace {

constexpr unsigned kFirstFrame = 240; // VanaCore's own patches are in by then
constexpr unsigned kSecond = 60;      // frames, about
constexpr ULONGLONG kPauseMs = 500;
constexpr std::size_t kPatchMost = 512; // a longer range made writable isn't one patch: a page, or the whole section at once

// The game's thread only
int g_want = -1;         // [client] cpu.x87, -1 not read
int g_mode = 0;          // the mode g_converter was made for
bool g_changed = false;  // g_want isn't applied yet
bool g_start = false;    // the copies are to be put to use at the next frame
bool g_bad_state = false; // the FPU's or SSE's mode was wrong when last looked at
ULONGLONG g_resume = 0;  // paused until then, 0 not paused
unsigned g_frames = 0;
unsigned g_said = 0;     // how many functions the log last said run

// The converter isn't made for two threads: every call of it is made with this held. Never the loader's lock taken inside it
// (GetModuleHandle): a plugin being loaded has that one, and may come here for a patch.
std::recursive_mutex g_lock;
std::atomic<DWORD> g_inside{0}; // the thread in the converter: its own writes aren't a patch (protect)
struct Inside {
    std::lock_guard<std::recursive_mutex> lock{g_lock};
    DWORD was = g_inside;
    Inside() { g_inside = GetCurrentThreadId(); }
    ~Inside() { g_inside = was; }
};
x87sse* g_converter = nullptr;
std::atomic<bool> g_running{false}; // some copy is in use
std::atomic<bool> g_asked{false};   // another thread took them all off (off_for_patches): on_frame's to wait

struct Place {
    std::uintptr_t address;
    std::size_t size;
};
std::vector<Place> g_found; // what scan::find found, for a converter made after it

// For other threads without the lock: g_converter once its copies are made, taken out before it's closed, and the game's
// module, whose code it converts
std::atomic<x87sse*> g_lookup{nullptr};
std::atomic<std::uintptr_t> g_game{0}, g_game_end{0};
SRWLOCK g_lookup_lock = SRWLOCK_INIT;

void publish(x87sse* converter)
{
    AcquireSRWLockExclusive(&g_lookup_lock); // nobody is in the old one after this
    g_lookup.store(converter, std::memory_order_release);
    ReleaseSRWLockExclusive(&g_lookup_lock);
}

bool in_game(std::uintptr_t address, std::size_t size)
{
    return address < g_game_end.load(std::memory_order_relaxed) && address + size > g_game.load(std::memory_order_relaxed);
}

void __cdecl line(const char* text, void*)
{
    log::write(L"x87: %hs", text);
}

// VirtualProtect, of VanaCore and the programs loaded with it: what makes a few bytes of the game's code writable is about to
// patch them. What they were is read before that by most, so scan::find and imports::detour see to the first bytes themselves.
using VirtualProtect_t = BOOL(WINAPI*)(LPVOID, SIZE_T, DWORD, PDWORD);
VirtualProtect_t g_protect = nullptr;

void off_for_patches(const void* address, std::size_t size);

BOOL WINAPI protect(LPVOID address, SIZE_T size, DWORD access, PDWORD old)
{
    constexpr DWORD kWritable = PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if ((access & kWritable) != 0 && size <= kPatchMost)
        release(address, size);
    else if ((access & kWritable) != 0)
        off_for_patches(address, size);
    return g_protect(address, size, access, old);
}

void on_module(HMODULE module)
{
    VirtualProtect_t original = nullptr; // (Windows' own: g_protect)
    if (!imports::is_windows_module(module))
        imports::hook(module, "KERNEL32.dll", "VirtualProtect", &protect, original);
}

// Everything off. False when a thread couldn't be stopped, or was in the jumps: to be tried again.
bool stop()
{
    const Inside inside;
    x87sse_enable_list(g_converter, nullptr, 0, 0);
    bool on = false;
    for (std::uint32_t i = 0; i < x87sse_count(g_converter) && !on; ++i)
        on = x87sse_get(g_converter, i)->on != 0;
    g_running = on;
    return !on;
}

// A page of the game's code, or all of it, is about to be made writable: where it's patched isn't known, so all of it is the
// game's own at once, and the copies wait as in pause. What was patched by then stays the game's (x87sse_check). Any thread.
void off_for_patches(const void* address, std::size_t size)
{
    const auto from = reinterpret_cast<std::uintptr_t>(address);
    if (g_lookup.load(std::memory_order_acquire) == nullptr || !in_game(from, size) || g_inside == GetCurrentThreadId())
        return;
    for (int i = 0; i < 100; ++i) { // (as in release)
        {
            const Inside inside;
            bool converted = false; // (not the game's data, whose pages are nobody's business here)
            for (std::uint32_t k = 0; g_converter != nullptr && k < x87sse_count(g_converter) && !converted; ++k) {
                const auto* const f = x87sse_get(g_converter, k);
                const auto entry = reinterpret_cast<std::uintptr_t>(f->entry);
                converted = f->code != nullptr && entry < from + size && entry + 5 > from;
            }
            if (!converted)
                return;
            g_asked = true; // (first: a start waiting for the lock sees it)
            if (!g_running)
                return;
            if (stop()) {
                log::write(L"x87: off for a moment: %u bytes of the game's code are made writable, at FFXiMain.dll+0x%X",
                           static_cast<unsigned>(size), static_cast<unsigned>(from - g_game));
                return;
            }
        }
        Sleep(i < 50 ? 0 : 1);
    }
    log::write(L"x87: the converted code couldn't all be taken back before the game's is made writable");
}

// The copies in use, if the thread is set as they need
void start()
{
    const Inside inside;
    if (g_asked)
        return; // (taken off since this frame's look: at the next one it waits)
    g_start = false;
    if (!x87sse_state_ok(g_converter)) {
        if (!g_bad_state)
            log::write(L"x87: off: the FPU or SSE on the game's thread isn't set as the converted code needs");
        g_bad_state = true;
        return;
    }
    g_bad_state = false;
    const unsigned on = x87sse_enable_list(g_converter, nullptr, 0, 1);
    g_running = on != 0;
    if (on != g_said)
        log::write(L"x87: %u functions run as SSE2 ([client] cpu.x87=%d)", on, g_mode);
    g_said = on;
}

// Once a second while they run: a function that something else patched goes back to the game's own code, and all do if the
// FPU's or SSE's mode changed (start looks again each second).
void check()
{
    {
        const Inside inside;
        if (x87sse_state_ok(g_converter)) {
            if (const unsigned off = x87sse_check(g_converter))
                log::write(L"x87: %u functions back to the game's own code: something else patched them", off);
            return;
        }
    }
    log::write(L"x87: off: the FPU's or SSE's mode on the game's thread isn't what it was");
    g_bad_state = true;
    stop();
}

// Reads the game's code and makes the copies; none is in use yet. False when the game's code isn't there yet.
bool open(int mode)
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return false;
    if (g_protect == nullptr) {
        g_protect = reinterpret_cast<VirtualProtect_t>(GetProcAddress(GetModuleHandleW(L"KERNEL32.dll"), "VirtualProtect"));
        imports::for_each_module(&on_module);
    }
    const auto base = reinterpret_cast<std::uintptr_t>(game);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    unsigned control = 0;
    _controlfp_s(&control, 0, 0);
    LARGE_INTEGER hz, started, ended;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&started);
    x87sse_options options{};
    options.pc24 = (control & _MCW_PC) == _PC_24; // Direct3D 8's setting
    options.float_range = mode == 2 && options.pc24;
    options.thread_check = 2; // another thread runs the x87 code, whatever way it gets there: its FPU has Windows' setting
    options.own = reinterpret_cast<const void*>(&line); // a function VanaCore patched is converted with its patch:
                                                        // VanaCore isn't unloaded, a plugin may be
    options.log = &line;
    // (without the lock: nobody else has this one yet, and reading the module asks for the loader's)
    x87sse* const converter = x87sse_open(reinterpret_cast<std::uint8_t*>(game), &options);
    if (converter == nullptr) {
        log::write(L"x87: the game's code couldn't be read: [client] cpu.x87 does nothing");
        g_want = 0;
        return true;
    }
    const std::uint32_t converted = x87sse_convert_all(converter, 1);
    const Inside inside;
    g_converter = converter;
    for (const Place& place : g_found) // known places, hooked or patched now or when a setting says so
        x87sse_release(g_converter, reinterpret_cast<const void*>(place.address), place.size, 1);
    g_mode = mode;
    g_game.store(base);
    g_game_end.store(base + nt->OptionalHeader.SizeOfImage);
    publish(g_converter);
    QueryPerformanceCounter(&ended);
    log::write(L"x87: %u of the game's %u functions with x87 code converted in %lld ms, the FPU in %ls precision", converted,
               x87sse_count(g_converter), (ended.QuadPart - started.QuadPart) * 1000 / hz.QuadPart,
               options.pc24 ? L"single" : L"double");
    return true;
}

// [client] cpu.x87 as it is now. False: not done yet, again next frame.
bool apply_change()
{
    if (g_converter != nullptr && g_want != 0 && g_want != g_mode) {
        if (!stop())
            return false;
        publish(nullptr);
        const Inside inside;
        x87sse_close(g_converter);
        g_converter = nullptr;
    }
    if (g_converter == nullptr && g_want != 0 && !open(g_want))
        return false;
    g_resume = 0;
    g_said = 0;
    g_start = g_want != 0;
    if (g_want == 0 && g_converter != nullptr)
        log::write(L"x87: off, the game's own code");
    return true;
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
    const bool second = g_frames % kSecond == 0;
    if (second && g_converter != nullptr && reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"FFXiMain.dll")) != g_game) {
        publish(nullptr);
        const Inside inside;
        g_converter = nullptr; // the game's DLL is gone, and its code with it: nothing of it is touched any more
        g_running = false;
        g_changed = g_want != 0;
        g_found.clear();
    }
    if (g_changed && apply_change())
        g_changed = false;
    if (g_converter == nullptr)
        return;
    if (g_asked.exchange(false))
        g_resume = GetTickCount64() + kPauseMs;
    if (g_resume != 0 && GetTickCount64() >= g_resume) {
        g_resume = 0;
        g_start = g_want != 0;
        const Inside inside;
        x87sse_check(g_converter); // what was patched meanwhile stays the game's own
    }
    if (g_changed || g_want == 0 || g_resume != 0) {
        if (g_running)
            stop(); // (again, when it couldn't be done at once)
    } else if (g_start || (second && !g_running)) {
        start();
    } else if (second) {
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

void release(const void* address, std::size_t size)
{
    if (g_lookup.load(std::memory_order_acquire) == nullptr || !in_game(reinterpret_cast<std::uintptr_t>(address), size) ||
        g_inside == GetCurrentThreadId())
        return;
    for (int i = 0; i < 100; ++i) { // (a thread that can't be stopped, or is in the jump: a moment later it isn't)
        {
            const Inside inside;
            if (g_converter == nullptr || x87sse_release(g_converter, address, size, 0))
                return;
        }
        Sleep(i < 50 ? 0 : 1);
    }
    log::write(L"x87: the converted code at FFXiMain.dll+0x%X couldn't be taken back before it's patched",
               static_cast<unsigned>(reinterpret_cast<std::uintptr_t>(address) - g_game));
}

const std::uint8_t* as_it_was(const std::uint8_t* begin, std::size_t size, std::vector<std::uint8_t>& copy)
{
    if (g_lookup.load(std::memory_order_acquire) == nullptr || !in_game(reinterpret_cast<std::uintptr_t>(begin), size))
        return begin;
    const Inside inside;
    if (g_converter == nullptr || !g_running)
        return begin;
    copy.resize(size);
    x87sse_original_bytes(g_converter, begin, copy.data(), size);
    return copy.data();
}

void found(std::uintptr_t address, std::size_t size)
{
    const Inside inside;
    if (g_converter != nullptr)
        x87sse_release(g_converter, reinterpret_cast<const void*>(address), size, 1);
    const auto same = [&](const Place& place) { return place.address == address && place.size >= size; };
    if (g_found.size() < 4096 && std::none_of(g_found.begin(), g_found.end(), same))
        g_found.push_back({address, size});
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
