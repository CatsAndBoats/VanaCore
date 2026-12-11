#include "texplain.hpp"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "log.hpp"
#include "scan.hpp"

namespace vanacore::texplain {
namespace {

// FFXiMain.dll's texture creation (retail 2026-10-05: 0x10039A80) sends a palette texture that has a palette (format byte
// +0x29 bit 0x80, palette pointer +0x20) to its compressed path before any check of texture_compression. That path has
// two ends, each storing the texture's two sizes (and 0xFFFF each) and the format, then asking D3DX whether the device
// takes them (D3DXCheckTextureRequirements) and for the texture:
//
//   24/32-bit:  mov [esp+20h],eax; xor eax,eax; mov al,[esi+2Ah]; mov [esp+14h],ecx; mov ecx,[graphics];
//               mov dword ptr [esp+1Ch],'DXT3'; mov [esp+18h],eax; lea edx,[esp+1Ch]; mov eax,[ecx+0Ch]; push 1; push edx
//   16-bit:     mov [esp+14h],eax; xor eax,eax; mov al,[esi+2Ah]; mov [esp+18h],ecx; mov ecx,[graphics];
//               mov dword ptr [esp+20h],'DXT1'; mov [esp+1Ch],eax; lea edx,[esp+20h]; mov eax,[ecx+0Ch]; push 1; push edx
//
// Each `mov dword ptr [esp+..],'DXT.'` (8 bytes) becomes a call to a routine here and three nops. The routine stores the
// format: the game's, or the uncompressed path's (D3DFMT_A8R8G8B8 0x15, D3DFMT_A1R5G5B5 0x19) for a texture over 32 a
// side while g_plain is set. edx is free there (the `lea edx` after it loads it anew); eax and ecx are the game's, kept.
// The patterns start at the `xor eax,eax`: the store of the first size is the 4 bytes before, checked on its own.
constexpr char kDxt3[] = "33 C0 8A 46 2A 89 4C 24 14 8B 0D ?? ?? ?? ?? C7 44 24 1C 44 58 54 33 89 44 24 18 8D 54 24 1C 8B "
                         "41 0C 6A 01 52";
constexpr char kDxt1[] = "33 C0 8A 46 2A 89 4C 24 18 8B 0D ?? ?? ?? ?? C7 44 24 20 44 58 54 31 89 44 24 1C 8D 54 24 20 8B "
                         "41 0C 6A 01 52";
constexpr std::ptrdiff_t kStore = 15;      // the `mov dword ptr [esp+..],imm32`, from the pattern's start
constexpr std::size_t kStoreBytes = 8;
constexpr std::ptrdiff_t kFirstSize = -4;  // the first size's store, from the pattern's start
constexpr std::uint8_t kDxt3FirstSize[4] = {0x89, 0x44, 0x24, 0x20}; // mov [esp+20h],eax
constexpr std::uint8_t kDxt1FirstSize[4] = {0x89, 0x44, 0x24, 0x14}; // mov [esp+14h],eax

bool g_read = false;      // [client] texture.uncompressed was read
bool g_on = false;        // [client] texture.uncompressed
bool g_searched = false;  // FFXiMain.dll was looked through
bool g_installed = false; // both stores call the routines below
bool g_room = true;       // enough of the address space is free
unsigned g_logged = 0;    // lines about the address space filling and emptying, this session
ULONGLONG g_checked = 0;  // when the address space was last looked at (GetTickCount64)
unsigned g_free_mb = 0, g_total_mb = 0;

// What on_frame last made of the setting and the address space
enum class State { Off, Plain, Full };
State g_state = State::Off;

// Read by the routines the game's code calls, on the game's thread, as on_frame is
int g_plain = 0;          // palette textures over 32 a side are made uncompressed
unsigned g_made = 0;      // how many were

// In place of `mov dword ptr [esp+1Ch],'DXT3'`: the call's return address is on the stack, so the sizes are at
// [esp+24h] and [esp+18h] and the format at [esp+20h]
__declspec(naked) void format_dxt3()
{
    __asm {
        mov edx, 33545844h          ; 'DXT3'
        cmp g_plain, 0
        je store
        cmp dword ptr [esp + 24h], 32
        ja plain
        cmp dword ptr [esp + 18h], 32
        jbe store
    plain:
        mov edx, 15h                ; D3DFMT_A8R8G8B8
        inc g_made
    store:
        mov [esp + 20h], edx
        ret
    }
}

// In place of `mov dword ptr [esp+20h],'DXT1'`: the sizes at [esp+18h] and [esp+1Ch], the format at [esp+24h]
__declspec(naked) void format_dxt1()
{
    __asm {
        mov edx, 31545844h          ; 'DXT1'
        cmp g_plain, 0
        je store
        cmp dword ptr [esp + 18h], 32
        ja plain
        cmp dword ptr [esp + 1Ch], 32
        jbe store
    plain:
        mov edx, 19h                ; D3DFMT_A1R5G5B5
        inc g_made
    store:
        mov [esp + 24h], edx
        ret
    }
}

// Where `pattern` is in the game's code, if it's there once and the 4 bytes before it are `before`: else 0, logged
std::uintptr_t site(HMODULE game, const char* pattern, const std::uint8_t (&before)[4], const wchar_t* name)
{
    const auto base = reinterpret_cast<std::uintptr_t>(game);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(game)->e_lfanew);
    const std::uintptr_t at = scan::find(game, pattern);
    if (at == 0) {
        log::write(L"Textures: the game's %ls texture format wasn't found in FFXiMain.dll: [client] texture.uncompressed "
                   L"does nothing",
                   name);
        return 0;
    }
    if (scan::find(base, nt->OptionalHeader.SizeOfImage, pattern, 1) != 0 ||
        std::memcmp(reinterpret_cast<const void*>(at + kFirstSize), before, sizeof(before)) != 0) {
        log::write(L"Textures: the game's %ls texture format at +0x%X isn't as expected: [client] texture.uncompressed "
                   L"does nothing",
                   name, static_cast<unsigned>(at - base));
        return 0;
    }
    return at;
}

// The 8-byte store at `store` made a call to `routine` and three nops
bool call_from(std::uintptr_t store, void (*routine)())
{
    std::uint8_t code[kStoreBytes] = {0xE8, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    const auto rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(routine) - (store + 5));
    std::memcpy(code + 1, &rel, 4);
    DWORD protect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(store), kStoreBytes, PAGE_EXECUTE_READWRITE, &protect))
        return false;
    std::memcpy(reinterpret_cast<void*>(store), code, kStoreBytes);
    VirtualProtect(reinterpret_cast<void*>(store), kStoreBytes, protect, &protect);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(store), kStoreBytes);
    return true;
}

void install()
{
    if (g_searched)
        return;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t dxt3 = site(game, kDxt3, kDxt3FirstSize, L"DXT3");
    const std::uintptr_t dxt1 = site(game, kDxt1, kDxt1FirstSize, L"DXT1");
    if (dxt3 == 0 || dxt1 == 0)
        return;
    // g_plain is 0 here: a routine in before the other still asks for the game's own format
    if (!call_from(dxt3 + kStore, &format_dxt3) || !call_from(dxt1 + kStore, &format_dxt1)) {
        log::write(L"Textures: the game's code couldn't be written (error %lu): [client] texture.uncompressed does nothing",
                   GetLastError());
        return;
    }
    g_installed = true;
    const auto base = reinterpret_cast<std::uintptr_t>(game);
    log::write(L"Textures: the game's palette texture formats are chosen by VanaCore (FFXiMain.dll+0x%X, +0x%X)",
               static_cast<unsigned>(dxt3 + kStore - base), static_cast<unsigned>(dxt1 + kStore - base));
}

// Whether enough of the game's address space is free for uncompressed textures: looked at once a second. Under a fifth
// free it isn't, until a quarter is free again.
bool room()
{
    const ULONGLONG now = GetTickCount64();
    if (g_checked != 0 && now - g_checked < 1000)
        return g_room;
    g_checked = now;
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (!GlobalMemoryStatusEx(&memory) || memory.ullTotalVirtual == 0)
        return g_room;
    g_free_mb = static_cast<unsigned>(memory.ullAvailVirtual >> 20);
    g_total_mb = static_cast<unsigned>(memory.ullTotalVirtual >> 20);
    if (g_room && memory.ullAvailVirtual * 5 < memory.ullTotalVirtual)
        g_room = false;
    else if (!g_room && memory.ullAvailVirtual * 4 >= memory.ullTotalVirtual)
        g_room = true;
    return g_room;
}

} // namespace

void reload(const wchar_t* ini)
{
    g_on = GetPrivateProfileIntW(L"client", L"texture.uncompressed", 0, ini) != 0;
}

void on_frame(const wchar_t* ini)
{
    if (!g_read) {
        g_read = true;
        reload(ini);
    }
    if (!g_searched) {
        if (!g_on)
            return;
        install();
    }
    if (!g_installed)
        return;
    const State state = !g_on ? State::Off : room() ? State::Plain : State::Full;
    if (state == g_state)
        return;
    const bool by_setting = state == State::Off || g_state == State::Off;
    g_state = state;
    g_plain = state == State::Plain ? 1 : 0;
    if (state == State::Off) {
        log::write(L"Textures: palette textures are made compressed, as the game makes them, from now on ([client] "
                   L"texture.uncompressed=0; %u were made uncompressed)",
                   g_made);
        return;
    }
    constexpr unsigned kMostLines = 20; // the address space can cross the line many times in a long session
    if (!by_setting && g_logged++ >= kMostLines)
        return;
    if (state == State::Plain) {
        log::write(L"Textures: palette textures over 32x32 are made uncompressed from now on ([client] "
                   L"texture.uncompressed=1; %u of %u MB of address space free)",
                   g_free_mb, g_total_mb);
    } else {
        log::write(L"Textures: %u of %u MB of address space free: palette textures are made compressed until a quarter "
                   L"of it is free ([client] texture.uncompressed=1; %u were made uncompressed)",
                   g_free_mb, g_total_mb, g_made);
    }
}

} // namespace vanacore::texplain
