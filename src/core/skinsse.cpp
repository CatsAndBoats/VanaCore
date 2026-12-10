#include "skinsse.hpp"

#include <windows.h>
#include <intrin.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "log.hpp"
#include "scan.hpp"

namespace vanacore::skinsse {
namespace {

// FFXiMain.dll keeps what it found of the CPU in a table it allocates and fills at start-up (CatsEyeXI build: the pointer
// at 0x10454578, filled by the routine ending at 0x1000D4D7). Byte 4 is the vendor (1 GenuineIntel, 2 AuthenticAMD, 3 a
// third), byte 9 SSE, 0xA a feature of leaf 1's ECX bit 0 or the leaf-2 cache codes 0x25/0x29, 0xB 3DNow!, 0xC SSE2 (never
// set). Byte 9 is CPUID leaf 1's EDX bit 25, but only read for vendors 1 and 3: for AMD the table goes straight to the
// 3DNow! test, so byte 9 stays 0 on every AMD CPU.
//
// Byte 9 is read through one getter (FFXiMain.dll 0x1000D560): mov eax,[table pointer]; mov al,[eax+9]; ret. It has two
// callers: the character skinning dispatcher (0x1002EFE0: the getter, then byte 0xC's, either set takes the SSE path,
// else the x87 one at 0x1002F010) and another vertex routine of the same kind (0x10030FC8). With byte 9 set both take
// the game's own SSE code, as they do on an Intel CPU.
constexpr char kGetter[] = "A1 ?? ?? ?? ?? 8A 40 09 C3";
constexpr std::ptrdiff_t kTablePointer = 1; // the getter's operand: the address of the game's pointer to its table
constexpr std::size_t kSseByte = 9;
// Only these two callers are known: a build that reads byte 9 from more (or fewer) places is left alone
constexpr unsigned kExpectedCallers = 2;

bool g_read = false;           // [client] cpu.sse was read
bool g_on = true;              // [client] cpu.sse
bool g_cpu_sse = false;        // CPUID leaf 1 reports SSE
bool g_searched = false;       // FFXiMain.dll was looked through
std::uint8_t** g_table = nullptr; // the game's pointer to its table (0 until it's allocated)
std::uint8_t* g_set_in = nullptr; // the table whose byte 9 VanaCore set (nullptr: none, or put back)

// The number of `call rel32` in `module`'s executable sections that land on `target`
unsigned calls_to(HMODULE module, std::uintptr_t target)
{
    const auto base = reinterpret_cast<const std::uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    unsigned found = 0;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if ((section->Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0 || section->Misc.VirtualSize < 5)
            continue;
        const std::uint8_t* code = base + section->VirtualAddress;
        const std::size_t size = section->Misc.VirtualSize;
        for (std::size_t at = 0; at + 5 <= size; ++at) {
            if (code[at] != 0xE8)
                continue;
            std::int32_t rel = 0;
            std::memcpy(&rel, code + at + 1, 4);
            if (reinterpret_cast<std::uintptr_t>(code + at + 5) + rel == target)
                ++found;
        }
    }
    return found;
}

void find()
{
    if (g_searched)
        return;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    int regs[4] = {};
    __cpuid(regs, 1);
    g_cpu_sse = (static_cast<unsigned>(regs[3]) & (1u << 25)) != 0;
    const auto base = reinterpret_cast<std::uintptr_t>(game);
    const std::uintptr_t getter = scan::find(game, kGetter);
    if (getter == 0) {
        log::write(L"CPU SSE: the game's CPU feature getter wasn't found in FFXiMain.dll: [client] cpu.sse does nothing");
        return;
    }
    const unsigned callers = calls_to(game, getter);
    if (callers != kExpectedCallers) {
        log::write(L"CPU SSE: the game's SSE getter at +0x%X has %u callers, not %u: [client] cpu.sse does nothing",
                   static_cast<unsigned>(getter - base), callers, kExpectedCallers);
        return;
    }
    g_table = reinterpret_cast<std::uint8_t**>(scan::operand(getter, kTablePointer));
    log::write(L"CPU SSE: the game's SSE getter at +0x%X (table pointer +0x%X); the CPU %s SSE",
               static_cast<unsigned>(getter - base), static_cast<unsigned>(reinterpret_cast<std::uintptr_t>(g_table) - base),
               g_cpu_sse ? L"has" : L"hasn't");
}

} // namespace

void reload(const wchar_t* ini)
{
    g_on = GetPrivateProfileIntW(L"client", L"cpu.sse", 1, ini) != 0;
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
        find();
    }
    if (g_table == nullptr)
        return;
    std::uint8_t* const table = *g_table;
    if (table == nullptr)
        return; // the game hasn't looked at the CPU yet
    if (g_set_in != nullptr && g_set_in != table)
        g_set_in = nullptr; // a new table: the game filled it again
    if (g_on && g_cpu_sse && table[kSseByte] == 0) {
        table[kSseByte] = 1;
        g_set_in = table;
        log::write(L"CPU SSE: the game's SSE entry set; it skins characters with its own SSE code ([client] cpu.sse=1)");
    } else if (!g_on && g_set_in == table) {
        table[kSseByte] = 0;
        g_set_in = nullptr;
        log::write(L"CPU SSE: the game's SSE entry put back as it found it ([client] cpu.sse=0)");
    }
}

} // namespace vanacore::skinsse
