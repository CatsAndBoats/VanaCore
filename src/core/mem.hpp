#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

// Values in the game's memory, and bits in its packets. (Its code: scan.hpp.)
namespace vanacore::mem {

// The T at `base + offset`, to read or write in place
template <typename T> T& ref_at(void* base, std::ptrdiff_t offset)
{
    return *static_cast<T*>(static_cast<void*>(static_cast<char*>(base) + offset));
}

// A copy of it
template <typename T> T value_at(const void* base, std::ptrdiff_t offset = 0)
{
    T value{};
    std::memcpy(&value, static_cast<const char*>(base) + offset, sizeof value);
    return value;
}

// `size` bytes at `from`, where they might not be there: false, and nothing raised
inline bool read(void* out, std::uintptr_t from, std::size_t size)
{
    SIZE_T got = 0;
    return from != 0 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(from), out, size, &got) && got == size;
}

// The same, quicker where they nearly always are (no call into Windows): what was read before a fault stays in `out`
inline bool try_copy(void* out, std::uintptr_t from, std::size_t size)
{
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(from), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The left, top, right and bottom of a window of the game's (the interface's units); false when it has no size, or isn't there
inline bool window_rect(const void* window, short (&rect)[4])
{
    constexpr std::ptrdiff_t kRect = 0x3A;
    return try_copy(rect, reinterpret_cast<std::uintptr_t>(window) + kRect, sizeof rect) && rect[2] > rect[0] && rect[3] > rect[1];
}

// `count` bits of a packet from bit `at`, the lowest first
inline std::uint32_t bits(const std::uint8_t* packet, std::size_t at, unsigned count)
{
    std::uint32_t value = 0;
    for (unsigned i = 0; i < count; ++i)
        value |= static_cast<std::uint32_t>((packet[(at + i) / 8] >> ((at + i) % 8)) & 1) << i;
    return value;
}

} // namespace vanacore::mem
