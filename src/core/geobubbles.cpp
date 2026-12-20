#include "geobubbles.hpp"

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "log.hpp"
#include "scan.hpp"

namespace vanacore::geobubbles {
namespace {

// The bubble of an Indi- spell is an effect the game keeps on the character. Each frame, for a character with one
// (entity+0x134 bit 0), it asks whether the player's effects filter (game option 146) shows that character's:
//
//   shown = effect_shown(actor, actor, filter);   // __cdecl, al
//
// Shown and not made yet, it makes it; not shown and there, it deletes it. So answering "not shown" here takes the bubble
// away at once, and the game makes it again by itself the frame the answer changes back.
//
// test al,1; jz; push 92h; call <option>; mov ecx,[esi+0A0h]; push eax; push ecx; push ecx; call <effect_shown>; mov
// ecx,[esi+134h]
constexpr char kIndi[] = "A8 01 0F 84 ?? ?? ?? ?? 68 92 00 00 00 E8 ?? ?? ?? ?? 8B 8E A0 00 00 00 50 51 51 E8 ?? ?? ?? ?? "
                         "8B 8E 34 01 00 00";
constexpr std::ptrdiff_t kIndiCall = 0x1B;

// The bubble of a Geo- spell is part of its luopan, which is all effects: ROM\289\56 to 71, one for each element, for
// allies' and enemies'. In each, the generators sen1, sen2, sen4, sen8 and sen9 make the big spheres and domes, and the
// others the luopan. A generator's step (CYyGenerator::Idle in the PS2 client, __thiscall) begins by clearing its "make
// nothing this time" byte, [esp+13h], which it sets itself for an effect too far to play. VanaCore sets it for those
// generators: their clocks run on and what they made before lives out its few seconds, so nothing waits for them.
//
// sub esp,4Ch; push ebx; push ebp; push esi; mov esi,ecx; push edi; mov byte ptr [esp+13h],0; test byte ptr [esi+0DCh],1; jz
constexpr char kStep[] = "83 EC 4C 53 55 56 8B F1 57 C6 44 24 13 00 F6 86 DC 00 00 00 01 74 0C";
constexpr std::ptrdiff_t kStepClear = 9; // mov byte ptr [esp+13h],0
constexpr std::size_t kStepClearSize = 5;

// A resource's fields: its name, its type (the low 7 bits) and the handle of the one it's in
constexpr std::ptrdiff_t kName = 0x20, kType = 0x24, kParent = 0x28;
constexpr std::uint32_t kTypeMask = 0x7F, kGenerator = 5;

constexpr std::uint32_t fourcc(const char (&name)[5])
{
    return static_cast<std::uint32_t>(static_cast<std::uint8_t>(name[0])) | static_cast<std::uint32_t>(static_cast<std::uint8_t>(name[1])) << 8 |
           static_cast<std::uint32_t>(static_cast<std::uint8_t>(name[2])) << 16 | static_cast<std::uint32_t>(static_cast<std::uint8_t>(name[3])) << 24;
}

constexpr std::uint32_t kBubbles[] = {fourcc("sen1"), fourcc("sen2"), fourcc("sen4"), fourcc("sen8"), fourcc("sen9")};
constexpr std::uint32_t kClone = fourcc("clon"); // a generator's running copy can have this name, the generator as its parent
constexpr std::uint32_t kLuopans[] = {
    fourcc("gsfa"), fourcc("gsic"), fourcc("gswi"), fourcc("gsgr"), fourcc("gsel"), fourcc("gswa"), fourcc("gsli"), fourcc("gsda"),
    fourcc("gsjf"), fourcc("gsji"), fourcc("gsjw"), fourcc("gsjg"), fourcc("gsje"), fourcc("gsjl"), fourcc("gsjd")};

using EffectShown = bool(__cdecl*)(void* from, void* to, std::uint32_t filter);

std::atomic<bool> g_hidden{false};
bool g_searched = false; // FFXiMain.dll was looked through
EffectShown g_effect_shown = nullptr;

template <std::size_t N>
bool one_of(std::uint32_t name, const std::uint32_t (&names)[N])
{
    for (const std::uint32_t each : names)
        if (each == name)
            return true;
    return false;
}

std::uint32_t read(const std::uint8_t* resource, std::ptrdiff_t at) { return *reinterpret_cast<const std::uint32_t*>(resource + at); }

const std::uint8_t* parent_of(const std::uint8_t* resource)
{
    const auto* handle = *reinterpret_cast<const std::uint8_t* const* const*>(resource + kParent);
    const std::uint8_t* const parent = handle != nullptr ? *handle : nullptr;
    return parent != resource ? parent : nullptr; // the root is its own
}

// Whether a generator is a luopan's bubble, by its name (or that of the one it's a copy of) and its directory's
bool luopan_bubble(const std::uint8_t* generator)
{
    const std::uint32_t own = read(generator, kName);
    if (own != kClone && !one_of(own, kBubbles))
        return false; // nearly all of them
    __try {
        const std::uint8_t* in = parent_of(generator);
        for (int copies = 0; copies < 4 && in != nullptr && (read(in, kType) & kTypeMask) == kGenerator; ++copies) {
            generator = in;
            in = parent_of(generator);
        }
        return in != nullptr && one_of(read(generator, kName), kBubbles) && one_of(read(in, kName), kLuopans);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// From the stub: 1 for a generator that's to make nothing this time
std::uint32_t __cdecl make_nothing(const std::uint8_t* generator)
{
    return g_hidden.load(std::memory_order_relaxed) && luopan_bubble(generator) ? 1u : 0u;
}

bool __cdecl indi_shown(void* from, void* to, std::uint32_t filter)
{
    return !g_hidden.load(std::memory_order_relaxed) && g_effect_shown(from, to, filter);
}

// The rel32 of a call or jmp whose next instruction is at `next`
std::int32_t relative(std::uintptr_t to, std::uintptr_t next) { return static_cast<std::int32_t>(to - next); }

bool hook_indi(std::uintptr_t site)
{
    const std::uintptr_t call = site + kIndiCall;
    std::int32_t to_game = 0;
    std::memcpy(&to_game, reinterpret_cast<const void*>(call + 1), 4);
    g_effect_shown = reinterpret_cast<EffectShown>(call + 5 + to_game);
    const std::int32_t to_ours = relative(reinterpret_cast<std::uintptr_t>(&indi_shown), call + 5);
    return scan::write_code(call + 1, &to_ours, 4);
}

bool hook_step(std::uintptr_t site)
{
    const std::uintptr_t at = site + kStepClear;
    auto* const stub = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (stub == nullptr)
        return false;
    const auto start = reinterpret_cast<std::uintptr_t>(stub);
    // push esi (the generator); call make_nothing; add esp,4; mov [esp+13h],al; jmp back. The game sets eax, ecx and edx
    // before it reads them again
    std::uint8_t code[] = {0x56, 0xE8, 0, 0, 0, 0, 0x83, 0xC4, 0x04, 0x88, 0x44, 0x24, 0x13, 0xE9, 0, 0, 0, 0};
    const std::int32_t to_ours = relative(reinterpret_cast<std::uintptr_t>(&make_nothing), start + 6);
    const std::int32_t back = relative(at + kStepClearSize, start + sizeof code);
    std::memcpy(code + 2, &to_ours, 4);
    std::memcpy(code + 14, &back, 4);
    std::memcpy(stub, code, sizeof code);
    FlushInstructionCache(GetCurrentProcess(), stub, sizeof code);
    std::uint8_t jump[kStepClearSize] = {0xE9, 0, 0, 0, 0};
    const std::int32_t to_stub = relative(start, at + kStepClearSize);
    std::memcpy(jump + 1, &to_stub, 4);
    return scan::write_code(at, jump, sizeof jump);
}

} // namespace

void set(bool hidden) { g_hidden.store(hidden, std::memory_order_relaxed); }

void on_frame()
{
    if (g_searched || !g_hidden.load(std::memory_order_relaxed))
        return;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t indi = scan::find(game, kIndi), step = scan::find(game, kStep);
    const bool indi_hooked = indi != 0 && hook_indi(indi), step_hooked = step != 0 && hook_step(step);
    const auto base = reinterpret_cast<std::uintptr_t>(game);
    log::write(L"Graphics: Geomancers' bubbles ([graphics] hide.geobubbles): Indi- %ls (FFXiMain.dll+0x%X), Geo- %ls (+0x%X)",
               indi_hooked ? L"hooked" : L"not found, shown as ever", static_cast<unsigned>(indi != 0 ? indi - base : 0),
               step_hooked ? L"hooked" : L"not found, shown as ever", static_cast<unsigned>(step != 0 ? step - base : 0));
}

} // namespace vanacore::geobubbles
