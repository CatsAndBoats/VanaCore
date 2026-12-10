#include "bumpgen.hpp"

#include <emmintrin.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "imports.hpp"
#include "log.hpp"
#include "scan.hpp"

namespace vanacore::bumpgen {
namespace {

// The generator, a thiscall with two arguments (ret 8). this+0x34 and +0x36: the width and height (shorts); the first
// argument +0x20: the 8-bit heights; the second +4: the locked texture's bits, written as 32-bit texels without the
// pitch. Rows and columns wrap (masks width * height - 1 and width - 1, as the game's sizes are powers of two). Per
// texel, from its eight neighbours:
//   gy = 2 (up - down) + up-left + up-right - down-left - down-right
//   gx = 2 (left - right) + up-left + down-left - up-right - down-right
//   s  = 127 / sqrt(gx^2 + gy^2 + 255^2)
//   texel = (trunc(gy s) + 128) << 16 | (trunc(gx s) + 128) << 8 | (128 - trunc(-255 s))
//   sub esp,44h; movsx eax,word [ecx+34h]; mov edx,[esp+4Ch]; push ebp; push edi; mov [esp+38h],eax;
//   movsx edi,word [ecx+36h]; mov ecx,[esp+50h] ...
constexpr char kStart[] = "83 EC 44 0F BF 41 34 8B 54 24 4C 55 57 89 44 24 38 0F BF 79 36 8B 4C 24";
// ... lea eax,[edx+ecx+0FE01h] (the sum, 255^2 added) ...
constexpr char kSum[] = "8D 84 0A 01 FE 00 00";
// ... fdivr dword [127]; fild dword [esp+3Ch]; fmul st,st(1); call __ftol ...
constexpr char kDivide[] = "D8 3D ?? ?? ?? ?? DB 44 24 3C D8 C9 E8";
// ... fmul dword [-255]; mov edi,eax; add edi,80h ...
constexpr char kMultiply[] = "D8 0D ?? ?? ?? ?? 8B F8 81 C7 80 00 00 00";
// ... add esp,44h; ret 8
constexpr char kEnd[] = "83 C4 44 C2 08 00";
constexpr std::size_t kSpan = 0x200; // the function's length, with room (0x1EA in CatsEyeXI's)

// The game's thiscall taken as a fastcall: `this` in ecx, edx unused, the two arguments on the stack, popped here
void __fastcall generate(const std::uint8_t* self, void*, const std::uint8_t* heights, const std::uint32_t* locked)
{
    const auto width = static_cast<std::uint32_t>(static_cast<std::int32_t>(*reinterpret_cast<const std::int16_t*>(self + 0x34)));
    const auto height = static_cast<std::uint32_t>(static_cast<std::int32_t>(*reinterpret_cast<const std::int16_t*>(self + 0x36)));
    const auto* src = *reinterpret_cast<const std::uint8_t* const*>(heights + 0x20);
    auto* dst = reinterpret_cast<std::uint32_t*>(static_cast<std::uintptr_t>(locked[1]));
    const std::uint32_t mask = width * height - 1;
    const std::uint32_t column_mask = width - 1;
    const __m128 k127 = _mm_set_ss(127.0f);
    const __m128 kMinus255 = _mm_set_ss(-255.0f);
    std::uint32_t row = 0;
    for (std::uint32_t y = 0; y < height; ++y, row += width) {
        const std::uint8_t* up = src + ((row - width) & mask);
        const std::uint8_t* down = src + ((row + width) & mask);
        const std::uint8_t* here = src + row;
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::uint32_t left = (x - 1) & column_mask;
            const std::uint32_t right = (x + 1) & column_mask;
            const std::int32_t gy = 2 * (up[x] - down[x]) - down[right] - down[left] + up[right] + up[left];
            const std::int32_t gx = 2 * (here[left] - here[right]) - up[right] - down[right] + up[left] + down[left];
            // At most 2 * 1020^2 + 255^2, under 2^24: exact as a float, as the game's fild is
            const auto sum = static_cast<std::uint32_t>(gx * gx + gy * gy) + 0xFE01u;
            const __m128 s = _mm_div_ss(k127, _mm_sqrt_ss(_mm_set_ss(static_cast<float>(sum))));
            const auto red = static_cast<std::uint32_t>(_mm_cvttss_si32(_mm_mul_ss(_mm_set_ss(static_cast<float>(gy)), s)) + 0x80);
            const auto green = static_cast<std::uint32_t>(_mm_cvttss_si32(_mm_mul_ss(_mm_set_ss(static_cast<float>(gx)), s)) + 0x80);
            const auto blue = static_cast<std::uint32_t>(0x80 - _mm_cvttss_si32(_mm_mul_ss(s, kMinus255)));
            *dst++ = (((red << 8) | green) << 8) | blue;
        }
    }
}

std::size_t image_size(HMODULE module)
{
    const auto* base = reinterpret_cast<const std::uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    return nt->OptionalHeader.SizeOfImage;
}

// The float an instruction at `site` reads (its address at +2), if it's in the game's image and is `want`
bool constant(HMODULE game, std::uintptr_t site, float want)
{
    if (site == 0)
        return false;
    const std::uintptr_t at = scan::operand(site, 2);
    const auto begin = reinterpret_cast<std::uintptr_t>(game);
    if (at < begin || at + sizeof(float) > begin + image_size(game))
        return false;
    float value = 0.0f;
    std::memcpy(&value, reinterpret_cast<const void*>(at), sizeof value);
    return value == want;
}

} // namespace

void install(HMODULE game)
{
    const std::uintptr_t start = scan::find(game, kStart);
    if (start == 0)
        return; // (logged by the scan)
    const std::uintptr_t sum = scan::find(start, kSpan, kSum);
    const std::uintptr_t divide = scan::find(start, kSpan, kDivide);
    const std::uintptr_t multiply = scan::find(start, kSpan, kMultiply);
    const std::uintptr_t end = scan::find(start, kSpan, kEnd);
    const auto offset = static_cast<unsigned>(start - reinterpret_cast<std::uintptr_t>(game));
    if (sum == 0 || end == 0 || !constant(game, divide, 127.0f) || !constant(game, multiply, -255.0f)) {
        log::write(L"Graphics: the game's bump map generator at FFXiMain.dll+0x%X isn't as expected; the game's own makes them",
                   offset);
        return;
    }
    if (!imports::jump(reinterpret_cast<void*>(start), reinterpret_cast<void*>(&generate))) {
        log::write(L"Graphics: the game's bump map generator at FFXiMain.dll+0x%X couldn't be patched; the game's own makes them",
                   offset);
        return;
    }
    log::write(L"Graphics: bump maps are made by VanaCore's generator (the game's at FFXiMain.dll+0x%X)", offset);
}

} // namespace vanacore::bumpgen
