// chatfont.cpp's, at its end inside namespace vanacore::chatfont: what the texts True Font draws whole (labeltext.cpp) take from
// an area's font as built. Whether a main menu label the game squeezes is drawn at the font's full size, and the area's soft
// shadow (<area>.font.shadow) as a picture of its own, made as each letter's is for the letters laid one by one
// (chatfont_wide.h add_glyph: shadow_cut), to go under the text. And whose window each is.

bool main_menu_window(const char* layout)
{
    return layout != nullptr && area_of(layout) == kMainMenu;
}

bool action_menu_window(const char* layout)
{
    return layout != nullptr && area_of(layout) == kActionMenu;
}

bool search_window(const char* layout)
{
    return layout != nullptr && area_of(layout) == kSearch;
}

bool link_list_window(const char* layout)
{
    return layout != nullptr && link_list(layout);
}

bool labels_on()
{
    return g_want[kButtons].on || g_want[kTitles].on || g_want[kMainMenu].on || g_want[kActionMenu].on || g_want[kSearch].on;
}

bool label_fixed()
{
    return g_label_fixed;
}

bool area_shadow(int area, Shadow& shadow)
{
    if (area < 0 || area >= kAreas)
        return false;
    const Want& want = g_built[area];
    const float sx = g_built_sx[area], sy = g_built_sy[area];
    if (!want.on || want.none || !want.shadow || !(want.shadow_opacity > 0.0f) || !(sx > 0.0f) || !(sy > 0.0f))
        return false;
    shadow.blur = want.shadow_blur * sy;
    shadow.thick = want.shadow_thick * sy;
    shadow.x = static_cast<int>(std::lround(want.shadow_x * sx));
    shadow.y = static_cast<int>(std::lround(want.shadow_y * sy));
    shadow.opacity = want.shadow_opacity;
    return true;
}

namespace {
// Where a shadow's picture goes: its pixels, their size and its place (shadow_picture's)
struct Shaded {
    std::vector<std::uint32_t>& pixels;
    int& width;
    int& height;
    int& x;
    int& y;
};

// `text` in `font` as a soft shadow, `edge` (null none) drawn into it: shadow_picture's
bool shade(text::Style font, const Shadow& sh, const std::wstring& text, const text::Sprite* edge, float edge_opacity, const Shaded& out)
{
    font.stroke = static_cast<int>(std::ceil(sh.thick)), font.exact_stroke = sh.thick; // (fatter by the shadow's thickness)
    text::Sprite letters;
    letters.set(text, font);
    const Cut c = shadow_cut(letters, edge, 0.0f, sh.blur, sh.x, sh.y, sh.opacity, edge_opacity);
    if (c.w <= 0 || c.h <= 0)
        return false;
    // (the cut's ink is white with its coverage, premultiplied: the shadow is black with that coverage, straight alpha)
    out.pixels.resize(c.ink.size());
    for (std::size_t i = 0; i < c.ink.size(); ++i)
        out.pixels[i] = c.ink[i] & 0xFF000000u;
    out.width = c.w, out.height = c.h;
    out.x = static_cast<int>(std::lround(c.x)), out.y = static_cast<int>(std::lround(c.y));
    return true;
}
} // namespace

bool shadow_picture(int area, const std::wstring& text, std::vector<std::uint32_t>& pixels, int& width, int& height, int& x, int& y,
                    const ShadowOf& with)
{
    const text::Sprite* edge = with.edge;
    Shadow sh;
    if (!area_shadow(area, sh) || text.empty())
        return false;
    text::Style font = style_of(g_built[area], g_built_sy[area]); // (the letters as the area's are made)
    font.spacing = with.spacing;
    return shade(font, sh, text, edge, edge != nullptr ? g_built[area].outline_opacity : 0.0f, {pixels, width, height, x, y});
}

bool title_look(float sy, TitleLook& look)
{
    if (!g_title.on)
        return false;
    text::Style& style = look.style;
    style = style_of(g_title, sy);
    style.exact_size = g_title.size * sy;
    if (!g_title.bold)
        style.weight = FW_SEMIBOLD; // (light letters on a dark box over a bright scene)
    style.exact_stroke = g_title.outline * sy, style.stroke = static_cast<int>(std::ceil(style.exact_stroke));
    style.stroke_color[3] = style.stroke > 0 ? g_title.outline_opacity : 0.0f;
    look.upper = g_title.upper, look.none = g_title.none, look.reads = g_title_reads;
    return true;
}

bool title_shaded()
{
    return g_title.shadow && g_title.shadow_opacity > 0.0f;
}

bool title_shadow(float sy, const std::wstring& text, const text::Style& style, std::vector<std::uint32_t>& pixels, int& width,
                  int& height, int& x, int& y)
{
    Shadow sh;
    sh.blur = g_title.shadow_blur * sy, sh.thick = g_title.shadow_thick * sy, sh.opacity = g_title.shadow_opacity;
    sh.x = static_cast<int>(std::lround(g_title.shadow_x * sy)), sh.y = static_cast<int>(std::lround(g_title.shadow_y * sy));
    return !text.empty() && shade(style, sh, text, nullptr, 0.0f, {pixels, width, height, x, y});
}
