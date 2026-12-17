// The label that slides into the top-left corner as the game starts: "VanaCore" in a blue that runs light to deep from
// left to right, then its version in a light yellow, both in PT Serif Bold (VanaCore App's Play button's font, carried in
// VanaCore.Core.dll as LABEL_FONT and loaded for this process alone), set end to end as one line. font.size and
// font.outline size and edge it, font.background is one box behind both; font.family, font.bold, font.italic and
// font.color are the FPS counter's. overlay.cpp includes this inside its unnamed namespace, after g_style, g_label and
// background_argb, whose names it uses. It is no file of its own.
#pragma once

constexpr wchar_t kLabelName[] = L"VanaCore";
constexpr wchar_t kLabelFamily[] = L"PT Serif";
constexpr wchar_t kLabelFallback[] = L"Georgia"; // in every Windows since 98, if the DLL's own can't be loaded
constexpr float kLabelBlue[2][3] = {{130.0f, 220.0f, 255.0f}, {45.0f, 105.0f, 255.0f}}; // #82DCFF to #2D69FF
constexpr float kLabelYellow[3] = {255.0f, 241.0f, 166.0f};                            // #FFF1A6

text::Sprite g_label_version; // the version, after g_label's "VanaCore"
bool g_label_font = false;    // PT Serif Bold loaded (load_label_font)

// PT Serif Bold from VanaCore.Core.dll's resources into this process's GDI fonts (nothing is installed in Windows)
void load_label_font()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&load_label_font), &module);
    const HRSRC found = module != nullptr ? FindResourceW(module, L"LABEL_FONT", MAKEINTRESOURCEW(10)) : nullptr; // RT_RCDATA
    const HGLOBAL data = found != nullptr ? LoadResource(module, found) : nullptr;
    void* const bytes = data != nullptr ? LockResource(data) : nullptr;
    DWORD count = 0;
    g_label_font =
        bytes != nullptr && AddFontMemResourceEx(bytes, SizeofResource(module, found), nullptr, &count) != nullptr && count > 0;
    if (!g_label_font)
        log::write(L"Overlay: PT Serif couldn't be loaded from VanaCore.Core.dll; the label is in %ls", kLabelFallback);
}

// The label's look: the name's (the blue across it) or the version's (light yellow). No box of their own: draw_label
// puts font.background's behind both.
text::Style label_style(bool version)
{
    text::Style style = g_style;
    style.family = g_label_font ? kLabelFamily : kLabelFallback;
    style.weight = FW_BOLD;
    style.italic = false;
    style.color[3] = 1.0f;
    style.background[3] = 0.0f;
    if (version) {
        std::copy(std::begin(kLabelYellow), std::end(kLabelYellow), style.color);
        return style;
    }
    style.gradient = 2;
    style.gradient_across = true;
    for (int stop = 0; stop < 2; ++stop)
        std::copy(std::begin(kLabelBlue[stop]), std::end(kLabelBlue[stop]), style.gradient_colors[stop]);
    return style;
}

// Both parts rendered (again, for a new font.size or outline: unchanged ones aren't)
void set_label()
{
    g_label.set(kLabelName, label_style(false));
    g_label_version.set(std::wstring(L"v") + vanacore::kVersion, label_style(true));
}

// Where the version's image starts, from the name's left: a space after the name's last letter, as one line would have it
int label_version_x()
{
    return g_label.pen_left() + g_label.advance() + std::max(3, g_label.height() / 5) - g_label_version.pen_left();
}

// The label at (x, y), `opacity` (0-1) times as opaque, on font.background's box (none by default)
void draw_label(void* device, int x, int y, double opacity, bool version)
{
    const int width = version ? label_version_x() + g_label_version.width() : g_label.width();
    text::fill(device, x, y, width, g_label.height(), background_argb(opacity));
    g_label.draw(device, x, y, static_cast<float>(opacity));
    if (version) // on the name's baseline
        g_label_version.draw(device, x + label_version_x(), y + g_label.baseline() - g_label_version.baseline(),
                             static_cast<float>(opacity));
}
