#include "resmem.hpp"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "asm_text.hpp"
#include "imports.hpp"
#include "log.hpp"
#include "scan.hpp"

namespace vanacore::resmem {
namespace {

// The game's allocator (FUN_10028de0, __cdecl: size, heap, 0): mov eax,[esp+4]; mov edx,[extra]; add edx,eax;
// mov eax,[esp+8]; cmp eax,6; mov [extra],edx; ja default; jmp [eax*4+cases]; case 0: mov ecx,[last]; mov edx,[first];
// push 0; push ecx; push edx; push 20h; call. Heaps 0 and 1 are the two ends of the same memory, the resources'.
constexpr char kAllocate[] = "8B 44 24 04 8B 15 ?? ?? ?? ?? 03 D0 8B 44 24 08 83 F8 06 89 15 ?? ?? ?? ?? 0F 87 ?? ?? ?? ?? "
                             "FF 24 85 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 8B 15 ?? ?? ?? ?? 6A 00 51 52 6A 20 E8";
constexpr std::size_t kAllocatePrologue = 10; // mov eax,[esp+4]; mov edx,[extra]
constexpr std::ptrdiff_t kLastAt = 0x28, kFirstAt = 0x2E;
constexpr int kResourceHeaps = 2; // 0 and 1
// Where it found no room, for every heap but 2 and 3: push 7D2h; call <error>. That's "FFXI-2002" on the screen, and the game
// closes, whatever the caller does with no memory: not to be said while there's more to give.
constexpr std::ptrdiff_t kFullAt = 0x14A, kFullCallAt = kFullAt + 5;
constexpr std::uint8_t kFull[] = {0x68, 0xD2, 0x07, 0x00, 0x00, 0xE8};

// A resource made from its part of a DAT (FUN_10071080). With little room left it frees 4 old ones, then allocates by kind;
// no room: back to kRetry (push ebx; call <largest free block>; lea ecx,[edi*2]; add esp,4; cmp eax,ecx; jl), for every
// kind but the two of textures, which set the kind of the one they didn't get: xor esi,esi; mov eax,[esi+24h]; and al,80h;
// xor eax,1Bh; mov [esi+24h],eax; jmp (and the same with edx and 5Dh).
constexpr char kRetry[] = "53 E8 ?? ?? ?? ?? 8D 0C 3F 83 C4 04 3B C1 7C 1A";
constexpr char kTexture[] = "33 F6 8B 46 24 24 80 83 F0 1B 89 46 24 E9";
constexpr char kTexture2[] = "33 F6 8B 56 24 83 E2 80 83 F2 5D 89 56 24 E9";
constexpr std::size_t kWithin = 0x200; // both are this near after kRetry

// A block's header; its memory follows. `next` and `previous` go through every block in order, `next_free` and
// `previous_free` through the free ones, from the first block (in that list even while it's used) to the last one, an
// empty one that's always used. The game walks the used ones to tell what's in them that the device is lost or back,
// calling it through its table, unless kNoObject is set.
struct Block {
    const void* table;
    std::uint32_t used;
    Block* next;
    Block* previous;
    Block* next_free;
    Block* previous_free;
    std::uint32_t flags;
    std::uint32_t tag;
};
static_assert(sizeof(Block) == 0x20);
constexpr std::uint32_t kNoObject = 2;

constexpr std::uint32_t kStep = 64u << 20;
constexpr int kMostSteps = 4;
constexpr std::uint64_t kLeave = 256ull << 20; // address space left to everything else

using Allocate = void*(__cdecl*)(std::uint32_t size, int heap, int zero);
using Error = void(__cdecl*)(int code);

bool g_tried = false;
Allocate g_allocate = nullptr;
Error g_error = nullptr;
thread_local bool t_first_try = false; // VanaCore can still give more
Block** g_first = nullptr; // the game's globals
Block** g_last = nullptr;
int g_steps = 0;
bool g_refused = false; // said once

void refuse(const wchar_t* why)
{
    if (!g_refused)
        log::write(L"Resource memory: full, and not grown: %ls", why);
    g_refused = true;
}

// `size` bytes at `memory` (zeroed) joined on after the last block: that one stays, used for good, with nothing in it,
// so the free blocks either side of it are never made one; then one free block, and a new last one
void join(std::uint8_t* memory, std::uint32_t size)
{
    Block* const old = *g_last;
    Block* const before = old->previous_free;
    auto* const fresh = reinterpret_cast<Block*>(memory);
    auto* const last = reinterpret_cast<Block*>(memory + size - sizeof(Block));
    last->used = 1;
    last->previous = fresh;
    last->previous_free = fresh;
    fresh->next = last;
    fresh->next_free = last;
    fresh->previous = old;
    fresh->previous_free = before;
    before->next_free = fresh;
    old->next = fresh;
    old->next_free = old->previous_free = nullptr;
    old->flags |= kNoObject;
    *g_last = last;
}

bool as_known()
{
    const Block* const first = *g_first;
    const Block* const last = *g_last;
    return first != nullptr && last != nullptr && last->used == 1 && last->next == nullptr && last->next_free == nullptr &&
           last->previous_free != nullptr && last->previous_free->next_free == last;
}

bool grow(std::uint32_t wanted)
{
    if (g_steps >= kMostSteps || wanted > kStep - 0x1000) {
        refuse(L"it has all VanaCore gives it");
        return false;
    }
    if (!as_known()) {
        refuse(L"it isn't as VanaCore knows it");
        return false;
    }
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof memory;
    if (!GlobalMemoryStatusEx(&memory) || memory.ullAvailVirtual < kLeave + kStep) {
        refuse(L"the game is near the end of its address space");
        return false;
    }
    void* const more = VirtualAlloc(nullptr, kStep, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (more == nullptr) {
        refuse(L"Windows has no 64 MB for it");
        return false;
    }
    join(static_cast<std::uint8_t*>(more), kStep);
    ++g_steps;
    log::write(L"Resource memory: the game's own for models and textures was full: %u MB more (%u of %u)", kStep >> 20,
               g_steps, kMostSteps);
    return true;
}

void __cdecl full_hook(int code)
{
    if (!t_first_try)
        g_error(code);
}

void* __cdecl allocate_hook(std::uint32_t size, int heap, int zero)
{
    if (heap < 0 || heap >= kResourceHeaps)
        return g_allocate(size, heap, zero);
    t_first_try = true;
    void* const memory = g_allocate(size, heap, zero);
    t_first_try = false;
    if (memory != nullptr)
        return memory;
    grow(size);
    return g_allocate(size, heap, zero); // with nothing more to give, the game's error is said now
}

// The error the allocator says when it's full goes by full_hook
bool hold_error(std::uintptr_t allocate)
{
    const auto* const full = reinterpret_cast<const std::uint8_t*>(allocate + kFullAt);
    if (std::memcmp(full, kFull, sizeof kFull) != 0)
        return false;
    const std::uintptr_t call = allocate + kFullCallAt;
    std::int32_t distance = 0;
    std::memcpy(&distance, reinterpret_cast<const void*>(call + 1), sizeof distance);
    g_error = reinterpret_cast<Error>(call + 5 + distance);
    asm_text::branch(call, 0xE8, reinterpret_cast<std::uintptr_t>(&full_hook), 0);
    return true;
}

// The two kinds of texture sent back to free old resources and try again, where they'd write to the one they didn't get
bool retry_textures(HMODULE game)
{
    const std::uintptr_t retry = scan::find(game, kRetry);
    const std::uintptr_t one = retry != 0 ? scan::find(retry, kWithin, kTexture) : 0;
    const std::uintptr_t two = retry != 0 ? scan::find(retry, kWithin, kTexture2) : 0;
    if (one == 0 || two == 0)
        return false;
    return imports::jump(reinterpret_cast<void*>(one), reinterpret_cast<void*>(retry)) &&
           imports::jump(reinterpret_cast<void*>(two), reinterpret_cast<void*>(retry));
}

void install(HMODULE game)
{
    const std::uintptr_t allocate = scan::find(game, kAllocate);
    if (allocate == 0) {
        log::write(L"Resource memory: the game's allocator wasn't found in FFXiMain.dll: many characters in HD textures can "
                   L"fill the game's memory for them and crash it");
        return;
    }
    g_last = reinterpret_cast<Block**>(scan::operand(allocate, kLastAt));
    g_first = reinterpret_cast<Block**>(scan::operand(allocate, kFirstAt));
    const bool hooked =
        hold_error(allocate) &&
        imports::detour(reinterpret_cast<Allocate>(allocate), kAllocatePrologue, &allocate_hook, g_allocate);
    const bool retried = retry_textures(game);
    log::write(L"Resource memory: the game's own for models and textures %ls when it's full (allocator +0x%X); a texture with "
               L"no room %ls",
               hooked ? L"grows" : L"can't be grown",
               static_cast<unsigned>(allocate - reinterpret_cast<std::uintptr_t>(game)),
               retried ? L"frees old ones and tries again" : L"is left as the game has it");
}

} // namespace

void on_frame()
{
    if (g_tried)
        return;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_tried = true;
    install(game);
}

} // namespace vanacore::resmem
