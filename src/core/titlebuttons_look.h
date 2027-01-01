// titlebuttons.cpp's, inside its unnamed namespace: a title screen button's box and its colours, VanaCore's own dark blue or
// the player's ([client] title.buttons.color, .color2, .gradient), for the title screen and /vana's preview alike.

enum class Look { Plain, Selected, Off, Picked };

struct Rgba {
    float r, g, b, a;
};
Rgba mix(const Rgba& a, const Rgba& b, float t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}
float light(const Rgba& c)
{
    return c.r * 0.299f + c.g * 0.587f + c.b * 0.114f;
}

struct Colours {
    Rgba top, bottom, edge;
};
constexpr Rgba kWhite{255, 255, 255, 1.0f}, kBlack{0, 0, 0, 1.0f}, kGold{255, 196, 104, 1.0f};
constexpr Colours kLooks[] = {{{24, 62, 92, 0.90f}, {6, 22, 38, 0.92f}, {132, 172, 204, 0.80f}},
                              {{40, 88, 124, 0.94f}, {10, 36, 60, 0.95f}, kGold},
                              {{18, 42, 64, 0.86f}, {6, 18, 32, 0.88f}, {110, 134, 164, 0.45f}},
                              {{0, 0, 0, 0}, {0, 0, 0, 0}, kGold}};
constexpr float kNearGold = 110.0f, kBright = 140.0f;

// The player's colours: each end of the box its own, VanaCore's while it isn't set; with the gradient off, the first alone
struct Paint {
    bool top_set = false, bottom_set = false, gradient = true;
    Rgba top{}, bottom{};
    bool operator==(const Paint& o) const
    {
        const auto same = [](const Rgba& a, const Rgba& b) { return a.r == b.r && a.g == b.g && a.b == b.b; };
        return top_set == o.top_set && bottom_set == o.bottom_set && gradient == o.gradient && same(top, o.top) && same(bottom, o.bottom);
    }
};
Paint g_paint;
unsigned g_paint_reads = 0; // the times it changed: a box made with another number is out of date

bool read_paint_colour(const wchar_t* ini, const wchar_t* key, Rgba& colour)
{
    wchar_t text[32] = {};
    float c[4] = {};
    GetPrivateProfileStringW(L"client", key, L"", text, 32, ini);
    if (text[0] == L'\0')
        return false;
    if (!text::parse_colour(text, c)) {
        log::write(L"Title buttons: %ls=%ls isn't #RRGGBB; kept the default", key, text);
        return false;
    }
    colour = {c[0], c[1], c[2], 1.0f};
    return true;
}

void read_paint(const wchar_t* ini)
{
    Paint paint;
    paint.top_set = read_paint_colour(ini, L"title.buttons.color", paint.top);
    paint.bottom_set = read_paint_colour(ini, L"title.buttons.color2", paint.bottom);
    paint.gradient = GetPrivateProfileIntW(L"client", L"title.buttons.gradient", 1, ini) != 0;
    if (paint == g_paint)
        return;
    g_paint = paint;
    ++g_paint_reads;
}

// A picked colour as a button of `look` has it: the selected one's lighter, a greyed one's darker and duller
Rgba toned(const Rgba& c, Look look, float alpha)
{
    Rgba out = c;
    if (look == Look::Selected) {
        out = mix(c, kWhite, 0.18f);
    } else if (look == Look::Off) {
        const float grey = light(c);
        out = mix(mix(c, {grey, grey, grey, 1.0f}, 0.5f), kBlack, 0.4f);
    }
    out.a = alpha;
    return out;
}

// The edge of a box of picked colours: the selected one's gold, or white on a box near gold; the others' the box's own colour,
// lighter, or darker on a bright one, so the selected one stands out on any
Rgba edge_of(const Colours& c, Look look)
{
    const Rgba middle = mix(c.top, c.bottom, 0.5f);
    if (look == Look::Selected || look == Look::Picked) {
        const float r = middle.r - kGold.r, g = middle.g - kGold.g, b = middle.b - kGold.b;
        return std::sqrt(r * r + g * g + b * b) < kNearGold ? kWhite : kGold;
    }
    Rgba edge = mix(middle, light(middle) > kBright ? kBlack : kWhite, 0.5f);
    edge.a = kLooks[static_cast<int>(look)].edge.a;
    return edge;
}

Colours colours_of(Look look)
{
    Colours c = kLooks[static_cast<int>(look)];
    if (g_paint.top_set)
        c.top = toned(g_paint.top, look, c.top.a);
    if (!g_paint.gradient)
        c.bottom = {c.top.r, c.top.g, c.top.b, c.bottom.a};
    else if (g_paint.bottom_set)
        c.bottom = toned(g_paint.bottom, look, c.bottom.a);
    if (look == Look::Picked) // (its edge alone, the selected one's)
        c.edge = colours_of(Look::Selected).edge;
    else if (g_paint.top_set || g_paint.bottom_set)
        c.edge = edge_of(c, look);
    return c;
}

// The box: rounded ends, its colour from top to bottom with a thin edge, gold when it's the selected one; a picked one's
// growing copies its edge alone. Each pixel by how much of it the shape covers, so it's smooth at any size
void paint_box(std::vector<std::uint32_t>& pixels, int w, int h, Look look)
{
    const Colours c = colours_of(look);
    const float wide = static_cast<float>(w) * 0.5f, high = static_cast<float>(h) * 0.5f, round = std::min(wide, high);
    const float edge = std::max(1.0f, static_cast<float>(h) / 30.0f);
    pixels.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (int y = 0; y < h; ++y) {
        const float down = (static_cast<float>(y) + 0.5f) / static_cast<float>(h);
        const Rgba fill = mix(c.top, c.bottom, down);
        for (int x = 0; x < w; ++x) {
            const float dx = std::max(0.0f, std::fabs(static_cast<float>(x) + 0.5f - wide) - (wide - round));
            const float dy = std::max(0.0f, std::fabs(static_cast<float>(y) + 0.5f - high) - (high - round));
            const float away = std::sqrt(dx * dx + dy * dy) - round; // from the shape's edge, inside below 0
            const float inside = std::clamp(0.5f - away, 0.0f, 1.0f);
            const float line = (1.0f - std::clamp(0.5f - away - edge, 0.0f, 1.0f)) * c.edge.a;
            const float alpha = line + fill.a * (1.0f - line);
            const float share = alpha > 0.0f ? line / alpha : 0.0f;
            const Rgba at = mix(fill, c.edge, share);
            const auto byte = [](float v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 255.0f))); };
            pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] =
                byte(alpha * inside * 255.0f) << 24 | byte(at.r) << 16 | byte(at.g) << 8 | byte(at.b);
        }
    }
}
