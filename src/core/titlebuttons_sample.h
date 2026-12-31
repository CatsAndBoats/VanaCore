// titlebuttons.cpp's, inside its unnamed namespace: two of the title screen's buttons as pictures, box and label made as they're
// drawn there, for the preview on /vana's Title Screen page (vana.ui.title_button).

struct SampleOf {
    const wchar_t* label;
    std::uint32_t tint, colour; // its letters' own and the draw's
    Look look;
};
constexpr SampleOf kSamples[] = {{L"Select Character", 0x808080, 0x80805020, Look::Selected},
                                 {L"Create Character", 0x808080, 0x80808080, Look::Plain}};
constexpr float kSampleWide = 143.0f, kSampleHigh = 24.0f; // their box, units
constexpr float kUnitsWide = 1024.0f, kUnitsHigh = 768.0f; // the title screen's

struct Sample {
    text::Sprite sprite;
    void* device = nullptr;
    int w = 0, h = 0;       // its box
    int left = 0, top = 0;  // where the picture starts from the box's corner (a shadow or an outline past it: below 0)
    unsigned reads = 0;     // the font's settings it was made with (TitleLook::reads), 0 with none (the letters the game's)
    unsigned paint = 0;     // ... and the box's colours (g_paint_reads)
};
Sample g_samples[std::size(kSamples)];

// A picture's pixels, w x h, straight alpha
struct Pixels {
    const std::vector<std::uint32_t>& argb;
    int w, h;
};

// `s` laid over `under` (w x h, straight alpha) with its corner at (x, y)
void lay(std::vector<std::uint32_t>& under, int w, int h, const Pixels& s, int x, int y, float opacity)
{
    for (int r = std::max(0, -y); r < s.h && y + r < h; ++r)
        for (int c = std::max(0, -x); c < s.w && x + c < w; ++c) {
            const std::uint32_t over = s.argb[static_cast<std::size_t>(r) * static_cast<std::size_t>(s.w) + static_cast<std::size_t>(c)];
            std::uint32_t& at = under[static_cast<std::size_t>(y + r) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x + c)];
            const float a = static_cast<float>(over >> 24) / 255.0f * opacity, b = static_cast<float>(at >> 24) / 255.0f;
            const float all = a + b * (1.0f - a);
            if (!(a > 0.0f))
                continue;
            std::uint32_t made = static_cast<std::uint32_t>(std::lround(all * 255.0f)) << 24;
            for (int shift = 0; shift <= 16; shift += 8) {
                const float top = static_cast<float>(over >> shift & 0xFF), below = static_cast<float>(at >> shift & 0xFF);
                made |= static_cast<std::uint32_t>(std::lround((top * a + below * b * (1.0f - a)) / all)) << shift;
            }
            at = made;
        }
}

void make_sample(Sample& kept, const SampleOf& of, int w, int h, float sy)
{
    const std::wstring label = of.label;
    Part parts[2];
    const int n = label_parts({label, of.tint, of.colour, true}, label_room(w, h), sy, parts);
    RECT all{0, 0, w, h};
    POINT at[2] = {};
    for (int i = 0; i < n; ++i) {
        at[i] = {std::lround(static_cast<float>(w) * 0.5f + parts[i].left), std::lround(static_cast<float>(h) * 0.5f + parts[i].top)};
        all.left = std::min(all.left, at[i].x), all.top = std::min(all.top, at[i].y);
        all.right = std::max(all.right, at[i].x + parts[i].sprite->width());
        all.bottom = std::max(all.bottom, at[i].y + parts[i].sprite->height());
    }
    const int wide = all.right - all.left, high = all.bottom - all.top;
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(wide) * static_cast<std::size_t>(high)), box;
    paint_box(box, w, h, of.look);
    lay(pixels, wide, high, {box, w, h}, -all.left, -all.top, 1.0f);
    for (int i = 0; i < n; ++i)
        lay(pixels, wide, high, {parts[i].sprite->pixels(), parts[i].sprite->width(), parts[i].sprite->height()}, at[i].x - all.left,
            at[i].y - all.top, parts[i].opacity);
    kept.sprite.set_image(std::move(pixels), wide, high);
    kept.w = w, kept.h = h, kept.left = all.left, kept.top = all.top;
}

// The sample `which` as large as on the title screen (the scale one was last drawn there at, else the screen's), or smaller for its
// box to be `room` pixels wide at most; the box alone while its letters are the game's. Null with no device yet
const Sample* sample(int which, float room, void* device)
{
    text::Style style;
    chatfont::TitleLook look{style};
    unsigned width = 0, height = 0;
    ui::screen(width, height);
    if (device == nullptr || width == 0 || height == 0)
        return nullptr;
    const unsigned reads = chatfont::title_look(1.0f, look) ? look.reads : 0;
    const float sx = g_sx > 0.0f ? g_sx : static_cast<float>(width) / kUnitsWide;
    const float sy = g_sy > 0.0f ? g_sy : static_cast<float>(height) / kUnitsHigh;
    const float fit = std::min(1.0f, room / (kSampleWide * sx));
    const int w = static_cast<int>(std::lround(kSampleWide * sx * fit)), h = static_cast<int>(std::lround(kSampleHigh * sy * fit));
    if (w < 4 || h < 4 || w > 4096 || h > 1024)
        return nullptr;
    Sample& kept = g_samples[which];
    if (kept.w != w || kept.h != h || kept.reads != reads || kept.paint != g_paint_reads) {
        g_labels.begin(device);
        g_shades.begin(device);
        make_sample(kept, kSamples[which], w, h, sy * fit);
        kept.reads = reads, kept.paint = g_paint_reads;
    }
    if (std::exchange(kept.device, device) != device)
        kept.sprite.release();
    return kept.sprite.upload(device) ? &kept : nullptr;
}

// vana.ui.title_button(which, room) -> texture, w, h, box_w, box_h, x, y, u, v
int ui_title_button(lua_State* L)
{
    const lua_Integer which = luaL_checkinteger(L, 1);
    luaL_argcheck(L, which >= 1 && which <= static_cast<lua_Integer>(std::size(kSamples)), 1, "1 or 2");
    const Sample* s = sample(static_cast<int>(which) - 1, static_cast<float>(luaL_checknumber(L, 2)), ashita::addon_object("device", false));
    if (s == nullptr) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushlightuserdata(L, s->sprite.texture());
    for (const int v : {s->sprite.width(), s->sprite.height(), s->w, s->h, s->left, s->top})
        lua_pushinteger(L, v);
    lua_pushnumber(L, static_cast<double>(s->sprite.width()) / s->sprite.texture_width());
    lua_pushnumber(L, static_cast<double>(s->sprite.height()) / s->sprite.texture_height());
    return 9;
}
