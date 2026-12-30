#pragma once

// The pictures of texts drawn whole through True Font each frame (labeltext.cpp, macrotext.cpp): each made once and kept
// while it's drawn, the least lately used giving way to a new one, all let go when the device changes. What a cache keeps
// of pictures no longer drawn is held to kIdleBytes: at 3840x2160 one long chat line is 1 to 2 MB with its texture, its soft
// shadow as much again, and 512 of each kept used up the game's 4 GB of address space (crashes reported 2026-12-30).

#include <array>
#include <cstddef>
#include <cstdint>
#include <new>
#include <string>
#include <utility>
#include <vector>

#include "text.hpp"

namespace vanacore::text {

constexpr std::size_t kIdleBytes = 32u << 20; // what a cache's pictures not being drawn may hold together
constexpr unsigned kIdleDraws = 8;            // not used for this many draws: not being drawn (a frame can be two draws)

// Lets go of the pictures not being drawn, the least lately used first, until those left hold kIdleBytes or less: `kept` a
// cache's, `sprite_of` one's picture, `stamp` the draw it's at.
template <typename Kept, std::size_t N, typename SpriteOf> void trim(Kept (&kept)[N], unsigned stamp, SpriteOf sprite_of)
{
    const auto idle = [&](const Kept& k) { return k.used != 0 && stamp - k.used > kIdleDraws; };
    std::size_t bytes = 0;
    for (Kept& k : kept)
        if (idle(k))
            bytes += sprite_of(k).bytes();
    while (bytes > kIdleBytes) {
        Kept* oldest = nullptr;
        for (Kept& k : kept)
            if (idle(k) && (oldest == nullptr || k.used < oldest->used))
                oldest = &k;
        if (oldest == nullptr)
            return;
        bytes -= sprite_of(*oldest).bytes();
        sprite_of(*oldest).clear();
        oldest->used = 0;
    }
}

// A kept picture made again for another text: the texture of the one before is let go where it's far bigger than this needs
// (a power of two each way is under four times the picture), or every place in the cache grows to the longest text it had.
inline void fit_texture(Sprite& sprite)
{
    const auto area = [](unsigned w, unsigned h) { return static_cast<std::size_t>(w) * h; };
    if (area(sprite.texture_width(), sprite.texture_height()) >
        4 * area(static_cast<unsigned>(sprite.width()), static_cast<unsigned>(sprite.height())))
        sprite.release();
}

template <std::size_t N> class SpriteCache {
public:
    // The picture of `text` in `style`, made now unless one is kept.
    Sprite& get(const std::wstring& text, const Style& style)
    {
        Kept* oldest = &kept_[0];
        for (Kept& k : kept_) {
            if (k.used != 0 && k.text == text && k.style == style) {
                k.used = stamp_;
                return k.sprite;
            }
            if (k.used < oldest->used)
                oldest = &k;
        }
        oldest->sprite.set(text, style);
        fit_texture(oldest->sprite);
        oldest->text = text, oldest->style = style;
        oldest->used = oldest->sprite.made() ? stamp_ : 0; // (no memory for it: made again when it's next asked for)
        return oldest->sprite;
    }

    // A new draw on `device`: the pictures are let go when it's another device than the last draw's.
    void begin(void* device)
    {
        if (device != device_) {
            for (Kept& k : kept_)
                k.sprite.release();
            device_ = device;
        }
        ++stamp_;
        trim(kept_, stamp_, [](Kept& k) -> Sprite& { return k.sprite; });
    }

private:
    struct Kept {
        Sprite sprite;
        std::wstring text;
        Style style;
        unsigned used = 0; // the draw it was last used in, 0 never
    };
    Kept kept_[N];
    unsigned stamp_ = 0;
    void* device_ = nullptr;
};

// A picture made from a text that isn't the text itself (its soft shadow: labeltext.cpp), with where its top-left stands from
// the text's pen start and baseline (the screen's pixels); `any` false when there's none to draw
struct Made {
    Sprite sprite;
    int x = 0, y = 0;
    bool any = false;
};

// Made pictures, each made once by its maker and kept while it's drawn, as SpriteCache's: told apart by the text, its style
// and what else the maker goes by (`extra`: a shadow's blur, place...)
template <std::size_t N> class MadeCache {
public:
    using Extra = std::array<float, 6>;

    // The picture for `text` in `style` with `extra`, made now unless one is kept: `make(pixels, width, height, x, y)` fills
    // a straight-alpha ARGB picture and its place, false for none
    template <typename Make> Made& get(const std::wstring& text, const Style& style, const Extra& extra, Make make)
    {
        Kept* oldest = &kept_[0];
        for (Kept& k : kept_) {
            if (k.used != 0 && k.extra == extra && k.text == text && k.style == style) {
                k.used = stamp_;
                return k.made;
            }
            if (k.used < oldest->used)
                oldest = &k;
        }
        std::vector<std::uint32_t> pixels;
        int width = 0, height = 0;
        Made& made = oldest->made;
        try {
            made.any = make(pixels, width, height, made.x, made.y) && width > 0 && height > 0;
        } catch (const std::bad_alloc&) { // (as Sprite::set: not drawn, and made again when it's next asked for)
            made.any = false;
            made.sprite.clear();
            oldest->used = 0;
            return made;
        }
        if (made.any) {
            made.sprite.set_image(std::move(pixels), width, height);
            fit_texture(made.sprite);
        } else {
            made.sprite.clear();
        }
        oldest->text = text, oldest->style = style, oldest->extra = extra, oldest->used = stamp_;
        return made;
    }

    // A new draw on `device`: the pictures are let go when it's another device than the last draw's.
    void begin(void* device)
    {
        if (device != device_) {
            for (Kept& k : kept_)
                k.made.sprite.release();
            device_ = device;
        }
        ++stamp_;
        trim(kept_, stamp_, [](Kept& k) -> Sprite& { return k.made.sprite; });
    }

private:
    struct Kept {
        Made made;
        std::wstring text;
        Style style;
        Extra extra = {};
        unsigned used = 0; // the draw it was last used in, 0 never
    };
    Kept kept_[N];
    unsigned stamp_ = 0;
    void* device_ = nullptr;
};

} // namespace vanacore::text
