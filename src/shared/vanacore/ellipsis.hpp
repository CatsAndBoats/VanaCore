#pragma once

#include <cstddef>
#include <string>

namespace vanacore {

// `text` cut to `room` with an ellipsis: at its end, or at its start (a path: its file's name shows). `width`: how wide a text
// is drawn. For windows drawn with Direct2D: the addon package's (the game) and VanaCore App's (C++17).
template <typename Width> std::wstring fit_text(const std::wstring& text, float room, bool from_start, Width width)
{
    if (width(text) <= room)
        return text;
    auto cut = [&](std::size_t keep) {
        return from_start ? L"\x2026" + text.substr(text.size() - keep) : text.substr(0, keep) + L"\x2026";
    };
    std::size_t lo = 0, hi = text.size();
    while (lo < hi) {
        const std::size_t keep = (lo + hi + 1) / 2;
        if (width(cut(keep)) <= room)
            lo = keep;
        else
            hi = keep - 1;
    }
    return cut(lo);
}

} // namespace vanacore
