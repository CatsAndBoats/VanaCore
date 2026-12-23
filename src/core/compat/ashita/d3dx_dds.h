// d3dx.cpp's reader of uncompressed DDS files. Included by it, inside its namespace, after Image.
#pragma once

constexpr size_t kDdsHeader = 128; // "DDS ", then a DDSURFACEDESC2

// A colour channel's place in a pixel, from its mask in the header
struct DdsChannel {
    std::uint32_t mask = 0, most = 0;
    unsigned shift = 0;

    explicit DdsChannel(std::uint32_t bits) : mask(bits)
    {
        while (bits != 0 && (bits & 1) == 0)
            bits >>= 1, ++shift;
        most = bits;
    }
    // 0 to 255, `none` for a channel the file hasn't
    std::uint32_t of(std::uint32_t pixel, std::uint32_t none) const
    {
        if (most == 0)
            return none;
        return static_cast<std::uint32_t>((static_cast<std::uint64_t>((pixel & mask) >> shift) * 255 + most / 2) / most);
    }
};

// An uncompressed DDS (D3DX reads them, Windows' own decoder only the DXT ones: xihq's zone maps are 32-bit ones made in
// memory), `size` bytes at `data`: 8- to 32-bit colour, grey or alpha by the header's masks, its first level. With
// `header_only` just its size. False if it isn't one, or is cut short.
bool decode_dds(const std::uint8_t* data, size_t size, bool header_only, Image& out)
{
    if (data == nullptr || size < kDdsHeader || std::memcmp(data, "DDS ", 4) != 0)
        return false;
    std::uint32_t h[kDdsHeader / 4];
    std::memcpy(h, data, sizeof h);
    const std::uint32_t height = h[3], width = h[4], flags = h[20], bits = h[22];
    constexpr std::uint32_t kAlphaPixels = 0x1, kAlphaOnly = 0x2, kFourCc = 0x4, kRgb = 0x40, kGrey = 0x20000;
    if ((flags & kFourCc) != 0 || (flags & (kAlphaOnly | kRgb | kGrey)) == 0 || width == 0 || height == 0 || width > 4096 ||
        height > 4096 || (bits != 8 && bits != 16 && bits != 24 && bits != 32))
        return false;
    const size_t bytes = bits / 8, count = static_cast<size_t>(width) * height;
    if (size - kDdsHeader < count * bytes)
        return false;
    out.width = width;
    out.height = height;
    out.file_format = 4; // D3DXIFF_DDS
    if (header_only)
        return true;
    out.pixels.resize(count);
    const std::uint8_t* from = data + kDdsHeader;
    const bool alpha = (flags & (kAlphaPixels | kAlphaOnly)) != 0, colour = (flags & (kRgb | kGrey)) != 0;
    const DdsChannel r(colour ? h[23] : 0), g((flags & kRgb) != 0 ? h[24] : r.mask), b((flags & kRgb) != 0 ? h[25] : r.mask),
        a(alpha ? h[26] : 0);
    if (bits == 32 && r.mask == 0xFF0000 && g.mask == 0xFF00 && b.mask == 0xFF && a.mask == 0xFF000000) {
        std::memcpy(out.pixels.data(), from, count * 4);
        return true;
    }
    for (std::uint32_t& to : out.pixels) {
        std::uint32_t pixel = 0;
        std::memcpy(&pixel, from, bytes);
        from += bytes;
        to = a.of(pixel, 255) << 24 | r.of(pixel, 0) << 16 | g.of(pixel, 0) << 8 | b.of(pixel, 0);
    }
    return true;
}
