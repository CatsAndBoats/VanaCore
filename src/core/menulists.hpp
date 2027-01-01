#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "mem.hpp"

// The game's lists of menus: the layouts loaded (the window manager's), the sheets of labels, and the windows open. For the
// menus VanaCore puts in the lists itself (configmenu.cpp, singlemenu.cpp).
namespace vanacore::menulists {

constexpr std::ptrdiff_t kWindows = 0, kLayouts = 0x1C; // in the window manager
constexpr std::ptrdiff_t kNodeNext = 0, kNodeItem = 0x10, kNodeSkip = 0x14;
constexpr std::ptrdiff_t kLayoutParse = 8, kLayoutName = 0x46;
constexpr std::ptrdiff_t kWindowLayout = 4;
constexpr int kMaxNodes = 65536;
constexpr std::size_t kHeader = 0x20; // before a layout's window block, in its payload

// The first item on a list of the game's (at `list` in `owner`) whose 16-character name (at `name_at` in the item) is
// `name`, as the game's own lookups go: nodes set to skip passed over
inline char* find(std::ptrdiff_t list, std::ptrdiff_t name_at, const char* name, char* owner)
{
    int count = 0;
    for (char* node = mem::ref_at<char*>(owner, list); node != nullptr && count < kMaxNodes; node = mem::ref_at<char*>(node, kNodeNext), ++count) {
        char* item = mem::ref_at<std::uint8_t>(node, kNodeSkip) == 0 ? mem::ref_at<char*>(node, kNodeItem) : nullptr;
        if (item != nullptr && std::memcmp(item + name_at, name, 16) == 0)
            return item;
    }
    return nullptr;
}

// The payload a layout was parsed from (its window block's place, less the header)
inline const std::uint8_t* payload_of(char* layout)
{
    char* parse = mem::ref_at<char*>(layout, kLayoutParse);
    const auto* block = parse != nullptr ? mem::ref_at<const std::uint8_t*>(parse, 0) : nullptr;
    return block != nullptr ? block - kHeader : nullptr;
}

// The layouts of a name: the first (the one the game opens, and the one taken off by name), ours (made from the payload
// asked about), and how many there are
struct Look {
    char* first = nullptr;
    char* ours = nullptr;
    int named = 0;
};

inline Look look(char* manager, const char* name, const std::uint8_t* payload)
{
    Look found;
    int count = 0;
    for (char* node = mem::ref_at<char*>(manager, kLayouts); node != nullptr && count < kMaxNodes; node = mem::ref_at<char*>(node, kNodeNext), ++count) {
        char* layout = mem::ref_at<std::uint8_t>(node, kNodeSkip) == 0 ? mem::ref_at<char*>(node, kNodeItem) : nullptr;
        if (layout == nullptr || std::memcmp(layout + kLayoutName, name, 16) != 0)
            continue;
        if (found.first == nullptr)
            found.first = layout;
        ++found.named;
        if (payload_of(layout) == payload)
            found.ours = layout;
    }
    return found;
}

// A window (open, or closing) made from the layout: every node, skipped or not
inline bool in_use(char* manager, const char* layout)
{
    int count = 0;
    for (char* node = mem::ref_at<char*>(manager, kWindows); node != nullptr && count < kMaxNodes; node = mem::ref_at<char*>(node, kNodeNext), ++count) {
        char* window = mem::ref_at<char*>(node, kNodeItem);
        if (window != nullptr && mem::ref_at<char*>(window, kWindowLayout) == layout)
            return true;
    }
    return false;
}

} // namespace vanacore::menulists
