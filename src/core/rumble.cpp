#include "rumble.hpp"

#include <hidsdi.h>
#include <lua.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "imports.hpp"
#include "input.hpp"
#include "log.hpp"
#include "scan.hpp"

#pragma comment(lib, "hid.lib")

namespace vanacore::rumble {
namespace {

struct Motors { // XINPUT_VIBRATION: the low (heavy) and the high (light) motor
    WORD low = 0;
    WORD high = 0;
};

// ---- What's to be played ----------------------------------------------------------------------------------------------

struct Pulse {
    WORD level = 0;
    ULONGLONG until = 0; // GetTickCount64()
    WORD now(ULONGLONG at) const { return at < until ? level : WORD{0}; }
};

std::mutex g_lock;
std::condition_variable g_changed;
Pulse g_ours;             // play()'s
Pulse g_games;            // the game's, for a controller it can't rumble itself
Motors g_game_xinput[4];  // the game's own through XInput, as it last sent it
bool g_started = false;

WORD level_now(ULONGLONG at)
{
    return std::max(g_ours.now(at), g_games.now(at));
}

// ---- The controllers it goes to ---------------------------------------------------------------------------------------

constexpr WORD kSony = 0x054C;

struct SonyPad {
    HANDLE file = INVALID_HANDLE_VALUE;
    std::vector<BYTE> report; // as long as the controller's output report
    bool dualsense = false;
};

struct Targets {
    std::array<bool, 4> xinput{};
    std::vector<SonyPad> sony;
};

bool is_dualsense(DWORD product)
{
    return product == 0x0CE6 || product == 0x0DF2; // DualSense, DualSense Edge
}

bool is_dualshock(DWORD product)
{
    return product == 0x05C4 || product == 0x09CC || product == 0x0BA0; // DualShock 4, its second model, Sony's USB adapter
}

WORD output_length(HANDLE file)
{
    PHIDP_PREPARSED_DATA data = nullptr;
    if (HidD_GetPreparsedData(file, &data) == FALSE)
        return 0;
    HIDP_CAPS caps{};
    const bool known = HidP_GetCaps(data, &caps) == HIDP_STATUS_SUCCESS;
    HidD_FreePreparsedData(data);
    return known ? caps.OutputReportByteLength : WORD{0};
}

// The PlayStation controllers on USB with this product id. A USB one's path has VID_054C; a Bluetooth one's has VID&0002054C.
void open_sony(DWORD product, std::vector<SonyPad>& out)
{
    UINT count = 0;
    if (GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST)) != 0 || count == 0)
        return;
    std::vector<RAWINPUTDEVICELIST> devices(count);
    count = GetRawInputDeviceList(devices.data(), &count, sizeof(RAWINPUTDEVICELIST));
    if (count == static_cast<UINT>(-1))
        return;
    wchar_t wanted[24];
    swprintf_s(wanted, L"VID_054C&PID_%04X", static_cast<unsigned>(product));
    for (UINT i = 0; i < count; ++i) {
        wchar_t path[512] = {};
        UINT size = 511;
        if (devices[i].dwType != RIM_TYPEHID ||
            GetRawInputDeviceInfoW(devices[i].hDevice, RIDI_DEVICENAME, path, &size) == static_cast<UINT>(-1))
            continue;
        CharUpperBuffW(path, static_cast<DWORD>(wcslen(path)));
        if (wcsstr(path, wanted) == nullptr)
            continue;
        SonyPad pad;
        pad.dualsense = is_dualsense(product);
        pad.file = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
                               nullptr);
        if (pad.file == INVALID_HANDLE_VALUE)
            continue;
        const WORD length = output_length(pad.file);
        if (length < 32 || length > 64) { // (USB's are 32, 48 and 64)
            CloseHandle(pad.file);
            continue;
        }
        pad.report.resize(length);
        out.push_back(std::move(pad));
    }
}

void close(Targets& targets)
{
    for (const SonyPad& pad : targets.sony)
        CloseHandle(pad.file);
    targets = Targets{};
}

// The controllers the game reads now (in the last 2 seconds). Asks Windows for the list again after a device came or went,
// which takes a while: on the worker's thread only.
Targets find_targets()
{
    Targets out;
    const input::Gamepads pads = input::gamepads(false);
    bool any = false;
    for (std::size_t slot = 0; slot < out.xinput.size(); ++slot) {
        out.xinput[slot] = pads.xinput_reading[slot];
        any = any || out.xinput[slot];
    }
    for (const input::Controller& pad : pads.controllers) {
        if (!pad.reading)
            continue;
        const DWORD product = HIWORD(pad.usb);
        if (LOWORD(pad.usb) == kSony && (is_dualsense(product) || is_dualshock(product))) {
            open_sony(product, out.sony);
        } else if (pad.xinput && !any) {
            // read through DirectInput, which doesn't say its XInput slot: the first one connected
            const auto* slot = std::find(std::begin(pads.xinput), std::end(pads.xinput), true);
            if (slot != std::end(pads.xinput))
                out.xinput[static_cast<std::size_t>(slot - std::begin(pads.xinput))] = any = true;
        }
    }
    static std::atomic<bool> logged{false};
    if (!logged.exchange(true))
        log::write(L"Rumble: the first one goes to XInput slots %d%d%d%d and %u PlayStation controller(s) on USB", out.xinput[0],
                   out.xinput[1], out.xinput[2], out.xinput[3], static_cast<unsigned>(out.sony.size()));
    return out;
}

using SetStateFn = DWORD(WINAPI*)(DWORD, Motors*);

SetStateFn xinput_set_state()
{
    static const SetStateFn found = []() -> SetStateFn {
        for (const wchar_t* name : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"})
            if (const HMODULE module = LoadLibraryW(name); module != nullptr)
                if (const FARPROC proc = GetProcAddress(module, "XInputSetState"); proc != nullptr)
                    return reinterpret_cast<SetStateFn>(proc);
        return nullptr;
    }();
    return found;
}

void send_sony(SonyPad& pad, WORD level)
{
    const BYTE motor = HIBYTE(level);
    std::fill(pad.report.begin(), pad.report.end(), BYTE{0});
    if (pad.dualsense) {
        pad.report[0] = 0x02;
        pad.report[1] = 0x03; // the two motors only: its lights and triggers stay as they are
        pad.report[3] = motor;
        pad.report[4] = motor;
    } else {
        pad.report[0] = 0x05;
        pad.report[1] = 0x01; // the motors only
        pad.report[4] = motor;
        pad.report[5] = motor;
    }
    DWORD written = 0;
    WriteFile(pad.file, pad.report.data(), static_cast<DWORD>(pad.report.size()), &written, nullptr);
}

void send(Targets& targets, WORD level, const Motors (&games)[4])
{
    for (DWORD slot = 0; slot < 4; ++slot) {
        if (!targets.xinput[slot] || xinput_set_state() == nullptr)
            continue;
        Motors motors{std::max(level, games[slot].low), std::max(level, games[slot].high)};
        xinput_set_state()(slot, &motors);
    }
    for (SonyPad& pad : targets.sony)
        send_sony(pad, level);
}

// ---- The worker -------------------------------------------------------------------------------------------------------
// A thread of its own sends it, so a slow controller costs no frame, and a rumble ends on time while the game loads.

[[noreturn]] void run()
{
    Targets targets;
    WORD sent = 0;
    std::unique_lock lock(g_lock);
    for (;;) {
        const ULONGLONG now = GetTickCount64();
        const WORD level = level_now(now);
        if (level != sent) {
            Motors games[4];
            std::copy(std::begin(g_game_xinput), std::end(g_game_xinput), std::begin(games));
            lock.unlock();
            if (sent == 0)
                targets = find_targets();
            send(targets, level, games);
            if (level == 0)
                close(targets);
            sent = level;
            lock.lock();
            continue; // (it may have changed meanwhile)
        }
        if (level == 0) {
            g_changed.wait(lock);
            continue;
        }
        ULONGLONG next = ~0ULL; // the first of the two to end
        for (const Pulse* pulse : {&g_ours, &g_games})
            if (now < pulse->until)
                next = std::min(next, pulse->until);
        g_changed.wait_for(lock, std::chrono::milliseconds(next - now + 1));
    }
}

// (g_lock held)
void wake()
{
    if (!g_started) {
        g_started = true;
        std::thread(run).detach();
    }
    g_changed.notify_one();
}

// ---- The game's own ---------------------------------------------------------------------------------------------------
// Its pad's rumble step (FUN_100079C0 in the 2025-12-26 client, __thiscall on the pad object, each frame): the strength the
// effects added up this frame (+0xDB4, a tenth of +0xDB0, wanted at all: +0xDBC), doubled, 0 to 0x100, to XInput where the
// pad is read through it (+0xC9A), else to the DirectInput device's force feedback effect, if it has one; then cleared.
//   mov al,[ecx+0C9Ah]; test al,al; jz; mov al,[ecx+0C99h]; test al,al; jz; jmp <XInput's>
constexpr char kStep[] = "8A 81 9A 0C 00 00 84 C0 74 12 8A 81 99 0C 00 00 84 C0 74 05 E9";
constexpr std::size_t kStepPrologue = 6;
constexpr std::ptrdiff_t kByXInput = 0xC9A, kLight = 0xDB0, kHeavy = 0xDB4, kWanted = 0xDBC;
constexpr ULONGLONG kGameHoldMs = 100; // the game sends its own every 5 ticks (83 ms)

using StepFn = int(__fastcall*)(BYTE* pad);
StepFn g_step = nullptr;

int number_at(const BYTE* at)
{
    int value = 0;
    std::memcpy(&value, at, sizeof value);
    return value;
}

int __fastcall step(BYTE* pad)
{
    if (pad[kByXInput] == 0 && pad[kWanted] != 0) {
        const int strength = std::min(2 * (std::max(number_at(pad + kHeavy), 0) + std::max(number_at(pad + kLight), 0) / 10), 0x100);
        if (strength >= 10 && input::game_gamepad().rumble && !input::gamepads_quiet()) {
            const std::lock_guard lock(g_lock);
            g_games = {static_cast<WORD>(strength * 40000 / 0x100), GetTickCount64() + kGameHoldMs}; // (as it scales XInput's)
            wake();
        }
    }
    return g_step(pad);
}

using GameSetStateFn = DWORD(__cdecl*)(DWORD, Motors*);
GameSetStateFn g_game_set_state = nullptr;

DWORD __cdecl set_state(DWORD user, Motors* motors)
{
    if (motors == nullptr || user >= 4)
        return g_game_set_state(user, motors);
    Motors both = *motors;
    {
        const std::lock_guard lock(g_lock);
        g_game_xinput[user] = both;
        const WORD ours = level_now(GetTickCount64());
        both.low = std::max(both.low, ours);
        both.high = std::max(both.high, ours);
    }
    return g_game_set_state(user, &both);
}

// vana.gamepad.rumble(strength[, seconds]) -> true, or false when no controller may be used now
int lua_rumble(lua_State* L)
{
    const auto strength = static_cast<float>(luaL_checknumber(L, 1));
    const auto seconds = static_cast<float>(luaL_optnumber(L, 2, 0.3));
    lua_pushboolean(L, play(strength, seconds));
    return 1;
}

} // namespace

void on_frame()
{
    static bool looked = false;
    const HMODULE game = looked ? nullptr : GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    looked = true;
    const std::uintptr_t at = scan::find(game, kStep);
    if (at == 0 || !imports::detour(reinterpret_cast<StepFn>(at), kStepPrologue, &step, g_step))
        log::write(L"Rumble: the game's rumble step wasn't found in FFXiMain.dll: its own rumble reaches only the controllers it "
                   L"can send it to itself");
}

bool play(float strength, float seconds)
{
    if (!(strength > 0.0f) || !(seconds > 0.0f) || input::gamepads_disabled() || input::gamepads_quiet())
        return false;
    const auto level = static_cast<WORD>(std::min(strength, 1.0f) * 65535.0f);
    const ULONGLONG now = GetTickCount64();
    const ULONGLONG until = now + static_cast<ULONGLONG>(std::min(seconds, 2.0f) * 1000.0f);
    const std::lock_guard lock(g_lock);
    if (level < g_ours.now(now))
        return true; // a stronger one is playing
    g_ours = {level, level == g_ours.now(now) ? std::max(until, g_ours.until) : until};
    wake();
    return true;
}

FARPROC wrap_set_state(FARPROC game)
{
    g_game_set_state = reinterpret_cast<GameSetStateFn>(game);
    return reinterpret_cast<FARPROC>(static_cast<GameSetStateFn>(&set_state));
}

void add_lua(lua_State* L)
{
    lua_pushcfunction(L, &lua_rumble);
    lua_setfield(L, -2, "rumble");
}

} // namespace vanacore::rumble
