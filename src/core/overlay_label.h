// The label that slides into the top-left corner as the game starts: "VANACORE" in a bright blue that runs light to deep
// from left to right, a little spaced, then its version in a light yellow, both in Segoe UI Bold (Tahoma where Windows
// hasn't it: Wine), set end to end as one line. font.size and font.outline size and edge it, font.background is one box
// behind both; font.family, font.bold, font.italic and font.color are the FPS counter's. overlay.cpp includes this inside
// its unnamed namespace, after g_style and g_label, whose names it uses. It is no file of its own.
#pragma once

constexpr wchar_t kLabelName[] = L"VANACORE";
constexpr wchar_t kLabelFamily[] = L"Segoe UI"; // Windows' own since Vista
constexpr wchar_t kLabelFallback[] = L"Tahoma"; // Wine's stand-in, and every Windows'
constexpr float kLabelBlue[2][3] = {{120.0f, 240.0f, 255.0f}, {40.0f, 150.0f, 255.0f}}; // #78F0FF to #2896FF
constexpr float kLabelYellow[3] = {255.0f, 241.0f, 166.0f};                            // #FFF1A6

text::Sprite g_label_version; // the version, after g_label's "VANACORE"
bool g_label_font = false;    // Segoe UI is there (pick_label_font)

// The label's box colour (font.background), `opacity` times as opaque, as text::fill takes it.
std::uint32_t background_argb(double opacity)
{
    const auto channel = [](float value) { return static_cast<std::uint32_t>(std::lround(value < 0 ? 0 : value > 255 ? 255 : value)); };
    return channel(g_style.background[3] * 255.0f * static_cast<float>(opacity)) << 24 | channel(g_style.background[0]) << 16 |
           channel(g_style.background[1]) << 8 | channel(g_style.background[2]);
}

// Segoe UI if Windows has it (Wine hasn't, and would put a font of its own choosing in its place), else Tahoma
void pick_label_font()
{
    text::Style style;
    style.family = kLabelFamily;
    style.weight = FW_BOLD;
    g_label_font = _wcsicmp(text::installed_face(style).c_str(), kLabelFamily) == 0;
    if (!g_label_font)
        log::write(L"Overlay: %ls isn't installed; the label is in %ls", kLabelFamily, kLabelFallback);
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
    style.spacing = version ? 0.0f : std::max(1.0f, static_cast<float>(style.size) / 14.0f); // capitals read better spaced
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
