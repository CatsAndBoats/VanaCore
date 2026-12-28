#include "footmotes.hpp"

namespace vanacore::footmotes {
namespace {

using namespace weaponparts;

constexpr int kMost = 1400; // motes a frame: the elements on weapons have the rest of the renderer's

std::vector<float> g_motes;

// 0 to 1, the same each time for that print, mote and use
float chance(unsigned print, unsigned mote, unsigned which)
{
    unsigned h = print * 2654435761u ^ mote * 2246822519u ^ (which + 1) * 1597334677u;
    h = (h ^ h >> 15) * 2246822519u, h = (h ^ h >> 13) * 3266489917u;
    return static_cast<float>((h ^ h >> 16) & 0xFFFFFF) / 16777215.0f;
}

enum Stand { kTurned, kUp, kLean, kThrown };
struct Sort {
    int picture = 0;
    bool over = false;
    Stand stand = kTurned;
    int count = 0;
    float lasts = 0;         // seconds after the step that they're born in; 0: all as it lands, 99: as long as the print's there
    float life0 = 0, life1 = 0;  // seconds
    float wide = 0, tall = 0;    // half as wide, yalms, and so many times as long
    float rise = 0, scatter = 0; // yalms a second
    float weight = 0;        // how it falls; a veil's: how fast its picture runs
    float spread = 0;        // how much of the print they're over
    float opens = 1, swells = 0;
    float worn0 = 0, worn1 = 0, bright = 1, glow = 0;
    Colour from, to;
    bool own = false;            // in the print's own colour
};

constexpr Sort kFires[] = {
    {VANACORE_GFX_MOTE_FLAME, false, kUp, 9, 99, 1.1f, 2.0f, 0.075f, 4.2f, 0, 0, 0.46f, 0.75f, 0.25f, 0, 0, 0, 0.62f, 0.42f, {1.0f, 0.50f, 0.12f}, {1.0f, 0.42f, 0.10f}, false},
    {VANACORE_GFX_MOTE_GLINT, false, kTurned, 5, 99, 0.8f, 1.6f, 0.017f, 1, 0.50f, 0.10f, 0, 0.8f, 0.1f, -0.5f, 0, 0.15f, 1.0f, 0.6f, {1.0f, 0.86f, 0.45f}, {1.0f, 0.45f, 0.10f}, false},
};
constexpr Sort kIces[] = {
    {VANACORE_GFX_MOTE_SHARD, true, kLean, 13, 0, 99, 99, 0.024f, 4.2f, 0, 0, 0, 1.15f, 0.03f, 0, 0, 0, 1.0f, 0, {0.88f, 0.97f, 1.0f}, {0.70f, 0.88f, 1.0f}, false},
    {VANACORE_GFX_MOTE_MIST, false, kUp, 4, 99, 2.4f, 4.0f, 0.110f, 1.5f, 0, 0, 0.12f, 1.0f, 0.3f, 0, 0, 0, 0.34f, 0.12f, {0.88f, 0.97f, 1.0f}, {0.50f, 0.80f, 1.0f}, false},
    {VANACORE_GFX_MOTE_FLAKE, false, kTurned, 3, 99, 1.6f, 2.8f, 0.018f, 1, 0.14f, 0.05f, 0, 1.1f, 0.2f, 0, 0, 0.5f, 0.9f, 0.3f, {0.9f, 0.98f, 1.0f}, {0.50f, 0.80f, 1.0f}, false},
};
constexpr Sort kLightnings[] = {
    {VANACORE_GFX_MOTE_ARC, false, kLean, 7, 1.6f, 0.35f, 0.8f, 0.060f, 3.4f, 0, 0, 0.9f, 1.0f, 0.2f, 0, 0, 0, 0.62f, 0.6f, {0.72f, 0.62f, 1.0f}, {0.42f, 0.28f, 1.0f}, false},
    {VANACORE_GFX_MOTE_GLINT, false, kTurned, 5, 1.8f, 0.14f, 0.36f, 0.075f, 1, 0.10f, 0, 0, 1.0f, 0.25f, 0.3f, 0, 0.4f, 1.0f, 0.8f, {0.95f, 0.92f, 1.0f}, {0.62f, 0.50f, 1.0f}, false},
    {VANACORE_GFX_MOTE_GLINT, false, kThrown, 7, 0, 0.35f, 0.7f, 0.011f, 3, 1.5f, 1.0f, 5.5f, 0.6f, 0.05f, -0.4f, 0, 0.3f, 1.0f, 0.5f, {0.95f, 0.92f, 1.0f}, {0.62f, 0.50f, 1.0f}, false},
};
constexpr Sort kWaters[] = {
    {VANACORE_GFX_MOTE_DROP, true, kThrown, 12, 0, 0.42f, 0.62f, 0.017f, 1.6f, 1.75f, 0.85f, 7.0f, 0.6f, 0.05f, 0, 0, 0, 1.0f, 0, {0.80f, 0.94f, 1.0f}, {0.45f, 0.75f, 1.0f}, false},
    {VANACORE_GFX_MOTE_PUFF, false, kTurned, 3, 0, 0.35f, 0.55f, 0.10f, 1, 0.25f, 0.15f, 0, 0.7f, 0.1f, 0.9f, 0.05f, 0.24f, 0.45f, 0.1f, {0.80f, 0.94f, 1.0f}, {0.30f, 0.62f, 0.98f}, false},
};
constexpr Sort kPetals[] = {
    {VANACORE_GFX_MOTE_LEAF, true, kTurned, 4, 2.5f, 1.8f, 3.0f, 0.020f, 1.5f, 0.24f, 0.10f, 0, 1.2f, 0.15f, 0, 0, 0, 0.95f, 0, {1, 1, 1}, {1, 1, 1}, true},
    {VANACORE_GFX_MOTE_GLINT, false, kTurned, 4, 99, 1.0f, 2.0f, 0.022f, 1, 0.16f, 0.06f, 0, 1.3f, 0.3f, 0, 0, 0.25f, 0.9f, 0.4f, {1, 1, 1}, {1, 1, 1}, true},
};
constexpr Sort kStarry[] = {
    {VANACORE_GFX_MOTE_GLINT, false, kTurned, 14, 99, 1.4f, 2.8f, 0.030f, 1, 0.26f, 0.07f, 0, 1.0f, 0.25f, -0.4f, 0, 0.25f, 1.0f, 0.6f, {1, 1, 1}, {1, 1, 1}, true},
    {VANACORE_GFX_MOTE_GLINT, false, kTurned, 3, 99, 0.6f, 1.2f, 0.085f, 1, 0.03f, 0, 0, 0.9f, 0.45f, 0, 0, 0.2f, 0.9f, 0.7f, {1, 1, 1}, {1, 1, 1}, true},
};
constexpr Sort kSmokes[] = {
    {VANACORE_GFX_MOTE_PUFF, true, kTurned, 11, 99, 1.1f, 2.1f, 0.115f, 1, 0.24f, 0.06f, 0, 0.8f, 0.25f, 0.9f, 0, 0.26f, 1.0f, 0, {0.05f, 0.02f, 0.09f}, {0.08f, 0.04f, 0.13f}, false},
    {VANACORE_GFX_MOTE_FLAME, true, kUp, 7, 99, 1.2f, 2.2f, 0.080f, 3.2f, 0, 0, 0.40f, 0.8f, 0.25f, 0, 0, 0, 0.5f, 0, {0.05f, 0.02f, 0.09f}, {0.05f, 0.02f, 0.09f}, false},
    {VANACORE_GFX_MOTE_GLINT, false, kTurned, 4, 99, 0.7f, 1.4f, 0.018f, 1, 0.32f, 0.08f, 0, 0.8f, 0.2f, -0.4f, 0, 0.3f, 1.0f, 0.5f, {0.86f, 0.56f, 1.0f}, {0.52f, 0.16f, 0.95f}, false},
};

struct Made {
    const Sort* sorts = nullptr;
    int count = 0;
};
template <int N>
constexpr Made made(const Sort (&sorts)[N])
{
    return {sorts, N};
}
constexpr Made kMade[kEffects] = {{}, made(kFires), made(kIces), made(kLightnings), made(kWaters), made(kPetals), made(kStarry), made(kSmokes)};

bool veil(int picture)
{
    return picture == VANACORE_GFX_MOTE_FLAME || picture >= VANACORE_GFX_MOTES;
}

// The place on the print at u across and v along it, -1 to 1 each, on the ground
Vec spot(const Print& print, float u, float v)
{
    const float x = 0.5f + 0.5f * u, y = 0.5f - 0.5f * v;
    for (const footground::Cut& cut : print.cuts) {
        const float ex = cut.u[1] - cut.u[0], ey = cut.v[1] - cut.v[0], fx = cut.u[2] - cut.u[0], fy = cut.v[2] - cut.v[0], all = ex * fy - ey * fx;
        const float px = x - cut.u[0], py = y - cut.v[0], a = (px * fy - py * fx) / all, b = (ex * py - ey * px) / all;
        if (a >= -1e-3f && b >= -1e-3f && a + b <= 1.002f)
            return cut.at[0] + (cut.at[1] - cut.at[0]) * a + (cut.at[2] - cut.at[0]) * b;
    }
    return print.square.middle + print.square.right * (u * print.square.half) + print.square.ahead * (v * print.square.half);
}

struct Now { // a mote as it is now
    Vec at, way;
    float age = 0, life = 1;
};
// Where one is, and how old: born over and over while its sort is, each time somewhere else. False when there's none of it now
bool alive(const Print& print, const Sort& sort, unsigned which, double now, float big, unsigned& seed, Now& out)
{
    const float since = static_cast<float>(now - (sort.lasts > 50 ? print.born : print.stepped)), whole = static_cast<float>(print.ends - print.born);
    const bool stays = sort.life0 > 50;
    out.life = stays ? whole : sort.life0 + (sort.life1 - sort.life0) * chance(print.seed, which, 0);
    const float first = stays || sort.lasts <= 0 ? 0.0f : out.life * chance(print.seed, which, 1) * (sort.lasts > 50 ? 0.7f : 1.0f);
    const float turns = std::floor((since - first) / out.life), born = first + turns * out.life;
    if (since < first || (!stays && turns > 0 && born > sort.lasts) || (sort.lasts <= 0 && turns > 0))
        return false;
    out.age = since - born;
    seed = which * 64 + static_cast<unsigned>(std::min(turns, 60.0f));
    const float narrow = print.picture == VANACORE_GFX_PRINT_BOOT || print.picture == VANACORE_GFX_PRINT_FOOT ? 0.42f : 0.8f;
    const float u = (chance(print.seed, seed, 2) * 2 - 1) * narrow * sort.spread, v = (chance(print.seed, seed, 3) * 2 - 1) * 0.9f * sort.spread;
    const float round = chance(print.seed, seed, 4) * 6.2831853f, out_ = sort.scatter * (0.4f + 0.6f * chance(print.seed, seed, 5));
    const Vec go = Vec{std::cos(round) * out_, -sort.rise * (0.7f + 0.6f * chance(print.seed, seed, 6)), std::sin(round) * out_} * std::sqrt(big);
    const float falls = veil(sort.picture) ? 0.0f : sort.weight;
    out.at = spot(print, u, v) + go * out.age + Vec{0, 0.5f * falls * out.age * out.age, 0};
    if (sort.stand == kTurned && sort.rise > 0) // (what's light sways)
        out.at = out.at + Vec{std::sin(out.age * 3 + round), 0, std::cos(out.age * 2.6f + round)} * (0.03f * std::min(out.age, 1.0f));
    out.way = sort.stand == kThrown ? go + Vec{0, falls * out.age, 0} : Vec{0, -1, 0};
    if (sort.stand == kLean) // (out from the middle, the more the farther off it is)
        out.way = Vec{0, -1, 0} + print.square.right * (u * 0.9f) + print.square.ahead * (v * 0.6f) + Vec{std::cos(round), 0, std::sin(round)} * 0.18f;
    return true;
}

bool mote(const Print& print, const Sort& sort, unsigned which, double now, float much, float big)
{
    Now it;
    unsigned seed = 0;
    if (!alive(print, sort, which, now, big, seed, it))
        return false;
    const float t = it.age / it.life, open = std::min(1.0f, t / sort.opens), left = std::min(1.0f, (1 - t) / 0.25f);
    float wide = sort.wide * big * (0.7f + 0.6f * chance(print.seed, seed, 7)) * (1 + sort.swells * t), bright = sort.bright, worn = sort.worn0 + (sort.worn1 - sort.worn0) * t;
    const bool strip = veil(sort.picture), solid = sort.over && !strip && sort.worn1 == 0.0f;
    if (strip)
        worn = 1 - std::min(open, std::min(1.0f, (1 - t) / sort.opens)) * much, bright *= sort.over ? 1.0f : print.strength;
    else if (solid) // what's solid grows, and is gone by growing small
        wide *= open * (2 - open) * std::min(std::min(1.0f, left * 1.6f), much);
    else if (sort.over)
        worn = std::max(worn, 0.26f * (1 - open * much));
    else
        bright *= open * left * much * print.strength;
    if (wide < 1e-4f)
        return false;
    const float tall = wide * sort.tall * (strip ? 1.0f - 0.45f * worn : 1.0f);
    const bool turned = sort.stand == kTurned;
    const Vec way = unit(it.way) * tall, middle = turned || sort.stand == kThrown ? it.at : strip ? it.at + Vec{0, 0.02f, 0} : it.at + way * 0.8f;
    const float spin = (chance(print.seed, seed, 8) - 0.5f) * 2, runs = 1 + 30 * chance(print.seed, seed, 9) + it.age * sort.weight;
    const float turn = turned ? spin * (3.1415927f + 1.5f * it.age) : !strip ? 0.0f : spin > 0 ? runs : -runs;
    float one[VANACORE_GFX_MOTE_FLOATS] = {middle.x, middle.y, middle.z, turned ? 0 : way.x, turned ? 0 : way.y, turned ? 0 : way.z, wide, turned ? sort.tall : 0.0f, turn,
                                           static_cast<float>(sort.picture), static_cast<float>(sort.over ? VANACORE_GFX_BEAM_OVER : VANACORE_GFX_BEAM_ADDED), worn, 0,
                                           sort.over ? 0.0f : sort.glow * print.strength * much};
    Colour colour = mix(sort.from, sort.to, t);
    if (sort.own)
        colour = mix(print.colour, {}, sort.over ? 0.25f : 0.5f * (1 - t));
    put_ink(one[12], ink({colour.r * bright, colour.g * bright, colour.b * bright}, 1));
    g_motes.insert(g_motes.end(), std::begin(one), std::end(one));
    return true;
}

// ---- what's laid on the ground ----

constexpr int kRings = 3, kBlooms = 4;

void lay(Print& print)
{
    const bool rings = print.effect == kWater;
    const footground::Square& s = print.square;
    for (int i = 0; i < (rings ? kRings : kBlooms); ++i) {
        const auto which = static_cast<unsigned>(i);
        footground::Square one = s;
        Laid laid;
        if (rings) {
            if (i > 0) { // (the same ground for each)
                laid.cuts = print.laid[0].cuts, laid.after = 0.22 * i, laid.shade = 1 - 0.25f * static_cast<float>(i);
                print.laid.push_back(std::move(laid));
                continue;
            }
            one.half = s.half * 3.0f;
        } else {
            const float turn = chance(print.seed, which, 20) * 6.2831853f;
            const float aside = (i % 2 == 0 ? 1.0f : -1.0f) * (0.75f + 0.45f * chance(print.seed, which, 21)), along = (i < 2 ? 0.65f : -0.55f) + 0.5f * (chance(print.seed, which, 22) - 0.5f);
            one.middle = s.middle + s.right * (aside * s.half) + s.ahead * (along * s.half);
            one.ahead = s.ahead * std::cos(turn) + s.right * std::sin(turn), one.right = s.right * std::cos(turn) - s.ahead * std::sin(turn);
            one.half = s.half * (0.26f + 0.20f * chance(print.seed, which, 23));
            laid.after = 0.12 + 0.13 * i, laid.shade = 0.75f + 0.25f * chance(print.seed, which, 24);
        }
        footground::lay(one, laid.cuts);
        print.laid.push_back(std::move(laid));
    }
}

void show_laid(const Print& print, double now, float much, std::vector<float>& out)
{
    const bool rings = print.effect == kWater;
    for (const Laid& laid : print.laid) {
        const float t = static_cast<float>(now - (rings ? print.stepped : print.born) - laid.after);
        const float part = rings ? t / 1.1f : t / 0.45f;
        if (part <= 0 || (rings && part >= 1))
            continue;
        const float open = std::min(part, 1.0f), size = rings ? 0.12f + 0.88f * std::sqrt(open) : 1 - (1 - open) * (1 - open) * (1 + 1.6f * open); // (a flower opens a little past its size, and back)
        const Colour own = mix(print.colour, {}, 0.35f), water = {0.62f, 0.86f, 1.0f};
        const Colour colour = rings ? water : Colour{own.r * laid.shade, own.g * laid.shade, own.b * laid.shade};
        const float share = rings ? (1 - open) * (1 - open) * 0.9f * laid.shade * much : much;
        for (footground::Cut cut : laid.cuts) {
            for (int k = 0; k < 3; ++k)
                cut.u[k] = 0.5f + (cut.u[k] - 0.5f) / std::max(size, 0.02f), cut.v[k] = 0.5f + (cut.v[k] - 0.5f) / std::max(size, 0.02f);
            triangle(cut, ink(colour, share), rings ? VANACORE_GFX_PRINT_RING : VANACORE_GFX_PRINT_FLOWER, rings ? 0.35f * share : -1.0f, out);
        }
    }
}

} // namespace

void triangle(const footground::Cut& cut, std::uint32_t colour, int picture, float glow, std::vector<float>& out)
{
    float one[VANACORE_GFX_PRINT_FLOATS];
    for (int k = 0; k < 3; ++k) {
        const float corner[5] = {cut.at[k].x, cut.at[k].y, cut.at[k].z, cut.u[k], cut.v[k]};
        std::copy(std::begin(corner), std::end(corner), one + k * 5);
    }
    put_ink(one[15], colour);
    one[16] = static_cast<float>(picture), one[17] = glow;
    out.insert(out.end(), std::begin(one), std::end(one));
}

int show(Print& print, double now, float much, int sofar, std::vector<float>& out)
{
    if (print.effect == kNone || much <= 0)
        return 0;
    if (print.effect == kWater || print.effect == kFlowers) {
        if (print.laid.empty() && now - print.born > 0.1)
            lay(print);
        show_laid(print, now, much, out);
    }
    int n = 0;
    const Made& all = kMade[print.effect];
    const float big = std::clamp(print.square.half / 0.17f, 0.5f, 3.0f);
    unsigned which = 1;
    for (int s = 0; s < all.count; ++s)
        for (int i = 0; i < all.sorts[s].count; ++i, ++which)
            if (sofar + n < kMost && mote(print, all.sorts[s], which, now, much, big))
                ++n;
    return n;
}

void send()
{
    if (!g_motes.empty())
        vanacore_gfx_motes(g_motes.data(), static_cast<unsigned>(g_motes.size() / VANACORE_GFX_MOTE_FLOATS));
    g_motes.clear();
}

} // namespace vanacore::footmotes
