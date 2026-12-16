#include "skinbuf.hpp"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "graphics.hpp"
#include "log.hpp"
#include "scan.hpp"

// Ported from xiperf (github.com/xirefined/xiperf, src/skinbuf.c; Copyright (c) 2026 xirefined, MIT License:
// THIRD_PARTY_NOTICES.md).

namespace vanacore::skinbuf {
namespace {

// The game's character drawing (CatsEyeXI build: FFXiMain.dll 0x1002DA20) locks the model's vertex buffers with
// D3DLOCK_DISCARD, each for the model's vertex count times 12 bytes, calls the skinning dispatcher (at 0x1002DC04, its only
// caller) and unlocks them. The object (ecx) has its model at +0x5E and, in bit 0 of +0x34, whether the model has vertices
// on two bones; the model has its vertex count at +0x58 and the locked pointers at +0x8E and +0x92, and with two bones also
// +0x96 and +0x9A. The skinning reads the pointers from the model and writes through them only.

// mov ecx,ebx; call <dispatcher>; mov edx,[esp+68h]; mov esi,[<Sleep>]; mov byte ptr [edx+0B8h],1
constexpr char kCall[] = "8B CB E8 ?? ?? ?? ?? 8B 54 24 68 8B 35 ?? ?? ?? ?? C6 82 B8 00 00 00 01";
constexpr std::ptrdiff_t kCallAt = 2;
// The dispatcher: push esi; mov esi,ecx; call <SSE?>; test al,al; jne; call <SSE2?>; test al,al; jne; mov ecx,esi;
// pop esi; jmp <x87 skinning>
constexpr char kDispatcher[] = "56 8B F1 E8 ?? ?? ?? ?? 84 C0 75 ?? E8 ?? ?? ?? ?? 84 C0 75 ?? 8B CE 5E E9";
constexpr std::size_t kDispatcherSize = 25;

// What the copy relies on, in the code before the call: the four locks (lea esi,[ebp+pointer]; mov ecx,[ebp+58h];
// mov eax,[ebp+buffer]; push 2000h; push esi), the two-bone check between them (test byte ptr [ebx+34h],1; je) and where
// the model comes from (mov eax,[ebx+48h]; mov ebp,[ebx+5Eh])
constexpr std::size_t kBefore = 0x200;
constexpr const char* kExpected[] = {
    "8D B5 8E 00 00 00 8B 4D 58 8B 45 44 68 00 20 00 00 56",
    "8D B5 92 00 00 00 C7 06 00 00 00 00 8B 4D 58 8B 45 48 68 00 20 00 00 56",
    "8D B5 96 00 00 00 8B 4D 58 8B 45 50 68 00 20 00 00 56",
    "8D B5 9A 00 00 00 C7 06 00 00 00 00 8B 4D 58 8B 45 54 68 00 20 00 00 56",
    "F6 43 34 01 0F 84",
    "8B 43 48 8B 6B 5E",
};

constexpr std::size_t kModel = 0x5E, kFlags = 0x34;        // the object's
constexpr std::size_t kVertexCount = 0x58, kLocked = 0x8E; // the model's
constexpr int kMaxStreams = 4;
constexpr std::size_t kVertexBytes = 12;
constexpr std::size_t kMostVertices = 65536; // the game's counts are 16-bit
constexpr std::size_t kStep = 0x10000;       // a stream's room grows by this

using Skin = void(__fastcall*)(std::uint8_t* object, void* edx);

bool g_read = false;     // [client] cpu.skin was read
bool g_on = true;        // [client] cpu.skin
bool g_searched = false; // the game's code was looked through (and patched where found)
Skin g_skin = nullptr;   // the game's dispatcher
std::uint8_t* g_room = nullptr; // kMaxStreams streams of g_stream bytes each, page-aligned
std::size_t g_stream = 0;

bool make_room(std::size_t bytes)
{
    if (bytes <= g_stream)
        return true;
    const std::size_t stream = (bytes + kStep - 1) / kStep * kStep;
    void* const room = VirtualAlloc(nullptr, stream * kMaxStreams, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (room == nullptr)
        return false;
    if (g_room != nullptr)
        VirtualFree(g_room, 0, MEM_RELEASE);
    g_room = static_cast<std::uint8_t*>(room);
    g_stream = stream;
    return true;
}

// In place of the dispatcher at the game's call
void __fastcall skin(std::uint8_t* object, void* edx)
{
    std::uint8_t* const model = *reinterpret_cast<std::uint8_t**>(object + kModel); // (unaligned)
    std::uint32_t vertices = 0;
    if (g_on && model != nullptr)
        std::memcpy(&vertices, model + kVertexCount, sizeof vertices);
    if (vertices == 0 || vertices > kMostVertices || !make_room(vertices * kVertexBytes)) {
        g_skin(object, edx);
        return;
    }
    const std::size_t streams = (object[kFlags] & 1) != 0 ? 4 : 2;
    auto** const pointers = reinterpret_cast<std::uint8_t**>(model + kLocked); // (unaligned)
    std::uint8_t* locked[kMaxStreams] = {};
    for (std::size_t i = 0; i < streams; ++i) {
        locked[i] = pointers[i];
        if (locked[i] == nullptr) { // a lock that gave nothing: the game's own way
            g_skin(object, edx);
            return;
        }
    }
    for (std::size_t i = 0; i < streams; ++i)
        pointers[i] = g_room + i * g_stream;
    g_skin(object, edx);
    for (std::size_t i = 0; i < streams; ++i) {
        pointers[i] = locked[i];
        std::memcpy(locked[i], g_room + i * g_stream, vertices * kVertexBytes);
    }
}

bool as_expected(std::uintptr_t found)
{
    for (const char* pattern : kExpected)
        if (scan::find(found - kBefore, kBefore, pattern) == 0)
            return false;
    return true;
}

// The plugin `target` is in shares the call: VanaCore's portfix (Mods > Portfix, vekien/vana-portfix), which calls on
// whatever the call held and keeps its DLL loaded once it has taken it (its SkinUse)
bool shared(std::uintptr_t target)
{
    HMODULE module = nullptr;
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(target), &module) &&
           GetProcAddress(module, "portfix_set") != nullptr;
}

void patch()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t found = scan::find(game, kCall);
    if (found == 0 || !as_expected(found)) {
        log::write(L"Skinning: the game's skinning call %ls: [client] cpu.skin does nothing",
                   found == 0 ? L"wasn't found in FFXiMain.dll" : L"isn't as expected");
        return;
    }
    const std::uintptr_t next = found + kCallAt + 5;
    auto* const rel = reinterpret_cast<std::uint8_t*>(next - 4);
    std::int32_t offset = 0;
    std::memcpy(&offset, rel, sizeof offset);
    const std::uintptr_t target = next + offset;
    const auto at = static_cast<unsigned>(found + kCallAt - reinterpret_cast<std::uintptr_t>(game));
    if (scan::find(target, kDispatcherSize, kDispatcher) != target) { // a plugin's: it may go away with the plugin
        if (!shared(target)) {
            log::write(L"Skinning: another program has the game's skinning call (+0x%X): [client] cpu.skin does nothing", at);
            return;
        }
        log::write(L"Skinning: portfix has the game's skinning call (+0x%X): cpu.skin calls it in the dispatcher's place", at);
    }
    g_skin = reinterpret_cast<Skin>(target);
    const auto mine = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(&skin) - next);
    DWORD protect = 0;
    if (!VirtualProtect(rel, sizeof mine, PAGE_EXECUTE_READWRITE, &protect))
        return;
    std::memcpy(rel, &mine, sizeof mine);
    VirtualProtect(rel, sizeof mine, protect, &protect);
    FlushInstructionCache(GetCurrentProcess(), rel, sizeof mine);
    log::write(L"Skinning: characters are skinned in ordinary memory, then copied to their vertex buffers (FFXiMain.dll+0x%X, "
               L"[client] cpu.skin=1)",
               at);
}

} // namespace

void reload(const wchar_t* ini)
{
    g_on = GetPrivateProfileIntW(L"client", L"cpu.skin", 1, ini) != 0;
}

void on_frame(const wchar_t* ini)
{
    if (!g_read) {
        g_read = true;
        reload(ini);
    }
    // VanaCore's own Direct3D 8 (d3d12, d3d11) hands the game ordinary memory at a lock: the copy would only cost
    if (g_on && !g_searched && !graphics::active())
        patch();
}

} // namespace vanacore::skinbuf
