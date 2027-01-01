#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace vanacore::numbers {

// The value `share` of them are under (0.95: the 95th percentile); 0 for none
inline float percentile(std::vector<float> values, double share)
{
    if (values.empty())
        return 0.0f;
    const std::size_t at = std::min(values.size() - 1, static_cast<std::size_t>(share * static_cast<double>(values.size())));
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(at), values.end());
    return values[at];
}

// `hash` with `size` bytes more in it (FNV-1a, 64 bits)
inline std::uint64_t fnv(std::uint64_t hash, const void* data, std::size_t size)
{
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i)
        hash = (hash ^ bytes[i]) * 1099511628211ull;
    return hash;
}

// 0xRRGGBB in the game's colour scale (0x80 full)
inline std::uint32_t game_colour(std::uint32_t rgb)
{
    std::uint32_t out = 0;
    for (int shift = 0; shift < 24; shift += 8)
        out |= ((rgb >> shift & 0xFF) * 128 + 127) / 255 << shift;
    return out;
}

} // namespace vanacore::numbers
