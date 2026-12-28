#include "weaponelements.hpp"

#include <algorithm>
#include <map>
#include <random>

#include "game.hpp"
#include "lua_api.hpp"
#include "weaponbody.hpp"
#include "weaponmotes.hpp"

namespace vanacore::weaponelements {
namespace {

using namespace weaponparts;
using namespace weaponmotes;

struct Look {
    int element = kFire;
    bool own = false;     // in its own colour, not the element's
    Colour colour;
    float amount = 1, size = 1, strength = 1, speed = 1;
    float start = 0, finish = 1; // the part of what's held that has it: 0 the end by the hand, 1 its tip
};
constexpr float kShortest = 0.05f; // the least of a weapon that has it
struct Worn {
    std::uint32_t id = 0; // whose: the server id the character had when it was asked for
    unsigned slots = 0;   // a bit each
    Look looks[kSlots];   // those slots'
};
std::map<std::string, std::map<unsigned, Worn>> g_asked; // each addon's, by target index

struct Mote {
    const Sort* sort = nullptr;
    float life = 1, age = 0, wide = 0;
    unsigned triangle = 0; // where on the piece it was born, and is while it's stuck
    float u = 0, v = 0;
    Vec at, velocity, born; // at: from its place on the piece while it's stuck, else in the world
    float turn = 0, spin = 0, seed = 0;
    float along = 0, angle = 0, far_ = 0; // one that goes round: where from one end to the other, the angle, how far out
    bool loose = false;    // a drop let go
};
struct Bolt {
    Vec at[9];
    int points = 0;
    double from = 0, till = 0, again = 0;
};
struct Piece { // of one character
    weaponbody::Body body;
    std::uint32_t id = 0;
    int element = -1;
    unsigned drawn = 0;       // the frame it was
    double at = -1;
    double clock = 0;         // its own time, which goes at its look's speed
    std::vector<float> areas; // each triangle's, added up
    unsigned ends[2] = {};    // the corners farthest apart, the one by the hand first: the way the piece lies
    float start = 0, finish = 1; // the part of that which has the element
    Vec from, to, side;       // ... which is where, and a way across it that turns with it
    float around = 0.05f;     // how far it goes from that line
    Vec middle, velocity;
    std::vector<Mote> motes;
    std::vector<Bolt> bolts;
    bool full = false;        // read this frame
    double next = 0;          // where on it the next mote's born, 0 to 1 of its area: spread evenly, no bare places
};
std::map<unsigned, Piece> g_pieces; // by target index times kSlots and the slot
unsigned g_frame = 0, g_index = 0;
std::uint32_t g_id = 0;
const Look* g_looks[kSlots] = {}; // of the character being drawn
Beams g_beams;
std::vector<float> g_motes;
std::minstd_rand g_random{20250};

float chance() { return static_cast<float>(g_random() % 65536u) / 65535.0f; }
float between(float a, float b) { return a + (b - a) * chance(); }
Vec anyway() { return {chance() * 2 - 1, chance() * 2 - 1, chance() * 2 - 1}; }

// ---- the piece ----

struct Spot {
    Vec at, normal;
};
Spot spot(const Piece& piece, unsigned triangle, float u, float v)
{
    Vec c[3];
    piece.body.triangle(triangle, c);
    const Vec a = c[1] - c[0], b = c[2] - c[0];
    return {c[0] + a * u + b * v, unit(cross(a, b))};
}

bool whole(const Piece& piece) { return piece.start <= 0 && piece.finish >= 1; }

// How far along the part that has the element: 0 where it starts, 1 where it ends
float part_along(const Piece& piece, const Vec& at)
{
    const Vec axis = piece.to - piece.from;
    return dot(at - piece.from, axis) / std::max(dot(axis, axis), 1e-9f);
}

struct Span { // a triangle's, of part_along()
    float at[3], least, most;
    float share() const { return std::clamp((std::min(most, 1.0f) - std::max(least, 0.0f) + 1e-6f) / (most - least + 1e-6f), 0.0f, 1.0f); }
};
Span span(const Piece& piece, unsigned triangle)
{
    Vec c[3];
    piece.body.triangle(triangle, c);
    Span out{};
    for (int i = 0; i < 3; ++i)
        out.at[i] = part_along(piece, c[i]);
    out.least = std::min({out.at[0], out.at[1], out.at[2]}), out.most = std::max({out.at[0], out.at[1], out.at[2]});
    return out;
}

// Where the part that has the element starts and ends
void part(Piece& piece)
{
    const Vec hand = piece.body.corner(piece.ends[0]), axis = piece.body.corner(piece.ends[1]) - hand;
    piece.from = hand + axis * piece.start, piece.to = hand + axis * piece.finish;
}

// How much of it there is, and which way it lies: worked out anew when it's another shape, or another part of it
void survey(Piece& piece, const Look& look, bool held)
{
    const std::size_t n = piece.body.triangles();
    const float start = held ? look.start : 0, finish = held ? look.finish : 1;
    if (piece.areas.size() != n || piece.start != start || piece.finish != finish) {
        const auto farthest = [&](const Vec& from) {
            unsigned best = 0;
            float most = -1;
            for (std::size_t i = 0; i < n * 3; ++i)
                if (const float d = length(piece.body.corner(i) - from); d > most)
                    most = d, best = static_cast<unsigned>(i);
            return best;
        };
        piece.ends[0] = farthest(piece.body.middle());
        piece.ends[1] = farthest(piece.body.corner(piece.ends[0]));
        const Vec& hand = piece.body.root();
        if (length(piece.body.corner(piece.ends[1]) - hand) < length(piece.body.corner(piece.ends[0]) - hand))
            std::swap(piece.ends[0], piece.ends[1]);
        piece.start = start, piece.finish = finish;
        part(piece);
        piece.areas.resize(n);
        float all = 0;
        for (std::size_t i = 0; i < n; ++i) {
            Vec c[3];
            piece.body.triangle(i, c);
            piece.areas[i] = all += 0.5f * length(cross(c[1] - c[0], c[2] - c[0])) * (whole(piece) ? 1.0f : span(piece, static_cast<unsigned>(i)).share());
        }
        piece.motes.clear(), piece.bolts.clear();
        piece.side = {0.3f, 0.2f, 1};
    }
    part(piece);
    const Vec way = unit(piece.to - piece.from);
    float sum = 0, all = 0;
    for (std::size_t i = 0; i < n * 3; ++i) {
        const Vec to = piece.body.corner(i) - piece.from, off = to - way * dot(to, way);
        const float t = whole(piece) ? 0.5f : part_along(piece, piece.body.corner(i)), counts = t > -0.05f && t < 1.05f ? 1.0f : 0.001f; // (a guard that's not in it hardly does)
        sum += dot(off, off) * counts, all += counts;
    }
    piece.around = std::clamp(1.3f * std::sqrt(sum / all) + 0.03f, 0.05f, 0.6f);
    Vec side = piece.side - way * dot(piece.side, way);
    if (length(side) < 0.05f)
        side = cross(way, std::fabs(way.y) < 0.8f ? Vec{0, 1, 0} : Vec{1, 0, 0});
    piece.side = unit(side);
}

// ---- motes ----

// A place on the mote's triangle that's in the part with the element, for one too long to find it by chance
void within(const Piece& piece, Mote& mote)
{
    const Span all = span(piece, mote.triangle);
    const float at = between(std::max(all.least, 0.0f), std::min(all.most, 1.0f));
    float edges[2][3] = {}; // where that's met on two of its sides, as shares of its corners
    int n = 0;
    for (int i = 0; i < 3 && n < 2; ++i) {
        const int j = (i + 1) % 3;
        const float a = all.at[i] - at, b = all.at[j] - at;
        if (a * b <= 0 && a != b)
            edges[n][i] = b / (b - a), edges[n][j] = -a / (b - a), ++n;
    }
    if (n < 2)
        return;
    const float c = chance();
    mote.u = edges[0][1] + (edges[1][1] - edges[0][1]) * c, mote.v = edges[0][2] + (edges[1][2] - edges[0][2]) * c;
}

// Any place on the piece, the next each time
void anywhere(Piece& piece, Mote& mote)
{
    piece.next = std::fmod(piece.next + 0.6180339887, 1.0);
    mote.triangle = static_cast<unsigned>(std::lower_bound(piece.areas.begin(), piece.areas.end() - 1, static_cast<float>(piece.next) * piece.areas.back()) - piece.areas.begin());
    for (int i = 0; i < 4; ++i) {
        mote.u = chance(), mote.v = chance();
        if (mote.u + mote.v > 1)
            mote.u = 1 - mote.u, mote.v = 1 - mote.v;
        if (whole(piece))
            return;
        if (const float t = part_along(piece, spot(piece, mote.triangle, mote.u, mote.v).at); t >= 0 && t <= 1)
            return;
    }
    within(piece, mote);
}

bool veil(const Sort& sort)
{
    return sort.picture == VANACORE_GFX_MOTE_FLAME || sort.picture >= VANACORE_GFX_MOTES;
}

// ... and a veil's: of a few, the one farthest from the rest, so they're one body with no bare places
void settle(Piece& piece, Mote& mote)
{
    anywhere(piece, mote);
    if (!veil(*mote.sort))
        return;
    Mote best = mote;
    float most = -1;
    for (int i = 0; i < 12; ++i, anywhere(piece, mote)) {
        const Vec at = spot(piece, mote.triangle, mote.u, mote.v).at;
        float near_ = 1e9f;
        for (const Mote& other : piece.motes)
            if (&other != &mote && other.sort == mote.sort && other.age < 0.7f * other.life) { // (not one that's going)
                const Vec off = other.born - at;
                near_ = std::min(near_, dot(off, off));
            }
        if (near_ > most)
            most = near_, best = mote;
    }
    mote = best;
}

void birth(Piece& piece, Mote& mote, const Look& look, bool first)
{
    const Sort& sort = *mote.sort;
    settle(piece, mote);
    mote.life = between(sort.life0, sort.life1);
    mote.age = first ? chance() * mote.life : 0;
    mote.wide = between(sort.wide0, sort.wide1) * look.size;
    mote.turn = chance() * 6.2831853f, mote.spin = (chance() - 0.5f) * 3.0f, mote.seed = chance() * 100;
    mote.loose = false;
    const Spot place = spot(piece, mote.triangle, mote.u, mote.v);
    mote.velocity = anyway() * sort.scatter + place.normal * sort.out + Vec{0, -sort.rise, 0} * between(0.7f, 1.3f);
    mote.at = sort.way == kFree ? place.at : Vec{};
    mote.born = place.at;
    if (sort.way == kFree)
        mote.at = mote.at + mote.velocity * mote.age;
    mote.along = chance(), mote.angle = chance() * 6.2831853f;
    mote.far_ = piece.around * between(0.9f, 1.7f);
}

// Moved on by dt: where it is now, and which way it's going
struct Seen {
    Vec at, way;
};
Seen move(const Piece& piece, Mote& mote, float dt)
{
    const Sort& sort = *mote.sort;
    const bool hangs = sort.way == kDrip && !mote.loose;
    if (hangs && mote.age > mote.life * sort.opens) { // (a drop's heavy enough now)
        mote.loose = true;
        mote.at = spot(piece, mote.triangle, mote.u, mote.v).at;
        mote.velocity = piece.velocity * 0.6f;
    }
    if (sort.way == kStuck || (sort.way == kDrip && !mote.loose)) {
        const Spot place = spot(piece, mote.triangle, mote.u, mote.v);
        mote.at = mote.at + mote.velocity * dt;
        mote.born = place.at;
        // what's light is left behind by a piece that moves
        const Vec lag = sort.stand == kUp && sort.rise > 0 ? piece.velocity * (-0.05f * mote.age / mote.life) : Vec{};
        // (what grows out of it leans, each its own way)
        const Vec lean = Vec{std::sin(mote.seed), std::cos(mote.seed * 1.7f), std::sin(mote.seed * 2.3f)} * 0.55f + unit(piece.to - piece.from) * 0.35f;
        const Vec drag = piece.velocity * (sort.rise > 0 || veil(sort) ? -0.16f : 0.0f);
        return {place.at + mote.at + lag, sort.stand == kOut ? place.normal + lean + drag : Vec{0, sort.stand == kDown ? 1.0f : -1.0f, 0} + drag};
    }
    if (sort.way == kRound) {
        mote.angle += dt * (sort.over ? 0.6f : 1.5f) * (0.7f + 0.006f * mote.seed);
        mote.along += dt * 0.05f * (mote.spin > 0 ? 1.0f : -1.0f);
        const Vec way = piece.to - piece.from, up = cross(unit(way), piece.side);
        const Vec at = piece.from + way * std::clamp(mote.along, 0.0f, 1.0f) + (piece.side * std::cos(mote.angle) + up * std::sin(mote.angle)) * mote.far_;
        return {at, {0, -1, 0}};
    }
    mote.velocity.y += sort.weight * dt;
    const float sway = sort.weight == 0 ? 0.09f : 0.0f;
    mote.at = mote.at + (mote.velocity + Vec{std::sin(mote.age * 5 + mote.seed), 0, std::cos(mote.age * 4.3f + mote.seed)} * sway) * dt;
    return {mote.at, mote.velocity};
}

void show(const Mote& mote, const Seen& seen, const Look& look, const Colour (&tone)[3])
{
    const Sort& sort = *mote.sort;
    const float t = mote.age / mote.life, open = std::min(1.0f, t / std::max(sort.opens, 0.01f)), left = std::min(1.0f, (1 - t) / 0.25f);
    const bool strip = veil(sort); // (it comes and goes in height, and by how much of it there is)
    float wide = mote.wide * (1 + sort.swells * t), bright = sort.bright, worn = sort.worn0 + (sort.worn1 - sort.worn0) * t;
    if (strip)
        worn = 1 - std::min(std::min(1.0f, t / sort.opens), (1 - t) / sort.opens), bright *= sort.over ? 1 : look.strength;
    else if (sort.over && sort.worn1 == 0.0f) // what's solid grows, and is gone by growing small
        wide *= open * (2 - open) * std::min(1.0f, left * 1.6f);
    else if (sort.over)
        worn = std::max(worn, 0.26f * (1 - open));
    else
        bright *= open * left * look.strength;
    const float tall = wide * sort.tall * (strip ? 1.0f - 0.45f * worn : 1.0f);
    const Vec way = unit(seen.way) * tall;
    const bool turned = sort.stand == kTurned;
    // (one that stands has its foot where it is; a veil's is just inside the piece)
    const Vec middle = turned || sort.stand == kAlong ? seen.at : strip ? seen.at - way * 0.03f : seen.at + way * 0.85f;
    const float runs = 1 + mote.seed * 0.37f + mote.age * sort.weight * (1 + 0.004f * mote.seed);
    const float turn = turned ? mote.turn + (sort.way == kStuck && sort.over ? 0.0f : 0.5f * mote.spin * mote.age) : !strip ? 0.0f : mote.spin > 0 ? runs : -runs;
    float one[VANACORE_GFX_MOTE_FLOATS] = {middle.x, middle.y, middle.z, turned ? 0 : way.x, turned ? 0 : way.y, turned ? 0 : way.z, wide, turned ? sort.tall : 0.0f, turn,
                                           static_cast<float>(sort.picture), static_cast<float>(sort.over ? VANACORE_GFX_BEAM_OVER : VANACORE_GFX_BEAM_ADDED), worn, 0,
                                           sort.over ? 0.0f : sort.glow * look.strength};
    const Colour colour = mix(tone[sort.from], tone[sort.to], t);
    put_ink(one[12], ink({colour.r * bright, colour.g * bright, colour.b * bright}, 1));
    g_motes.insert(g_motes.end(), std::begin(one), std::end(one));
}

void motes(Piece& piece, const Look& look, const Make& make, const Colour (&tone)[3], float dt)
{
    const float area = piece.areas.back();
    if (piece.motes.empty())
        for (int s = 0; s < make.count; ++s) {
            const Sort& sort = make.sorts[s];
            const int count = static_cast<int>(std::clamp(sort.dense * area, sort.most * 0.35f, sort.most) * look.amount + 0.5f);
            for (int i = 0; i < count; ++i) {
                piece.motes.push_back({&sort});
                birth(piece, piece.motes.back(), look, true);
            }
        }
    for (Mote& mote : piece.motes) {
        mote.age += dt;
        if (mote.age >= mote.life)
            birth(piece, mote, look, false);
        const Seen seen = move(piece, mote, dt);
        show(mote, seen, look, tone);
    }
}

// ---- bands and bolts ----

void bands(const Piece& piece, const Look& look, const Bands& all, const Colour (&tone)[3], double now)
{
    constexpr int kParts = 28;
    const Vec axis = piece.to - piece.from, way = unit(axis), up = cross(way, piece.side);
    const int count = static_cast<int>(static_cast<float>(all.count) * std::max(1.0f, look.amount) + 0.5f);
    for (int i = 0; i < count; ++i) {
        const double turns = std::fmod(now * all.speed * (1 + 0.13 * i) + i * 0.37, 1000.0);
        const float along = static_cast<float>(std::fmod(now * 0.11 + static_cast<double>(i) / count, 1.0)); // from one end to the other
        const float shows = std::sin(along * 3.14159f), far_ = piece.around * (1.10f + 0.20f * static_cast<float>(i % 3)) * (0.75f + 0.5f * shows);
        const Vec half = way * (0.5f * all.wide * look.size);
        float across[(kParts + 1) * VANACORE_GFX_TRAIL_FLOATS];
        for (int k = 0; k <= kParts; ++k) {
            const float t = static_cast<float>(k) / kParts, back = all.turns * t, angle = (static_cast<float>(std::fmod(turns, 1.0)) - back) * 6.2831853f;
            const Vec at = piece.from + axis * std::clamp(along - 0.16f * back, 0.0f, 1.0f) + (piece.side * std::cos(angle) + up * std::sin(angle)) * far_;
            const Vec wide = half * (0.45f + 0.55f * std::sin(3.14159f * std::pow(t, 0.7f)));
            const Vec from = at - wide, to = at + wide;
            // (its picture goes round with it, at its own pace)
            const float one[VANACORE_GFX_TRAIL_FLOATS] = {from.x, from.y, from.z, to.x, to.y, to.z, 0, static_cast<float>(i) * 1.7f + 20 - back * 6.2831853f * far_ * 1.5f, t * 0.9f};
            float* const put = across + k * VANACORE_GFX_TRAIL_FLOATS;
            std::copy(std::begin(one), std::end(one), put);
            put_ink(put[6], ink(mix(tone[kHot], tone[kMid], std::min(1.0f, 2 * t)), std::min(1.0f, all.bright * shows * std::pow(std::sin(3.14159f * std::pow(t, 0.7f)), 1.5f) * look.strength))); // (clear at both its ends)
        }
        vanacore_gfx_trail(across, kParts + 1, all.glow * look.strength, 0, all.style);
    }
}

// A jagged line between two places on the piece, a little out from it, there a moment and gone
void strike(Piece& piece, Bolt& bolt, double now)
{
    Mote ends[2];
    Spot spots[2];
    static constexpr Sort kAny{.picture = VANACORE_GFX_MOTE_GLINT};
    for (int i = 0; i < 2; ++i) {
        ends[i].sort = &kAny;
        birth(piece, ends[i], {}, false);
        spots[i] = spot(piece, ends[i].triangle, ends[i].u, ends[i].v);
    }
    Vec whole = spots[1].at - spots[0].at;
    if (const float l = length(whole); l > 0.65f)
        spots[1].at = spots[0].at + whole * (0.65f / l), whole = whole * (0.65f / l);
    const float far_ = length(whole);
    bolt.points = std::clamp(static_cast<int>(far_ / 0.07f) + 2, 3, 9);
    for (int i = 0; i < bolt.points; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(bolt.points - 1), bow = std::sin(t * 3.14159f);
        const Vec out = spots[0].normal * (1 - t) + spots[1].normal * t;
        bolt.at[i] = spots[0].at + whole * t + out * (0.004f + bow * (0.018f + 0.09f * far_)) + anyway() * (bow * std::min(0.055f, 0.03f + 0.10f * far_)) - piece.middle;
    }
    bolt.from = now, bolt.till = now + between(0.14f, 0.34f), bolt.again = bolt.till + between(0.0f, 0.18f);
}

void bolts(Piece& piece, const Look& look, int count, const Colour (&tone)[3], double now)
{
    piece.bolts.resize(static_cast<std::size_t>(static_cast<float>(count) * std::sqrt(look.amount) + 0.5f));
    for (Bolt& bolt : piece.bolts) {
        if (now >= bolt.again)
            strike(piece, bolt, now);
        if (now >= bolt.till)
            continue;
        const float t = static_cast<float>((now - bolt.from) / (bolt.till - bolt.from)), w = look.size; // (there at once, and slow to go)
        const float flash = std::min(1.0f, t * 8) * (1 - t) * (1.15f - 0.3f * chance()) * look.strength;
        const auto left = [&](int i) { return flash * (i == 0 || i + 1 == bolt.points ? 0.15f : 1.0f); }; // (clear where it's on the piece)
        for (int i = 0; i + 1 < bolt.points; ++i) {
            const Vec a = piece.middle + bolt.at[i], b = piece.middle + bolt.at[i + 1];
            const float l0 = left(i), l1 = left(i + 1);
            g_beams.add({a, b, 0.030f * w, 0.030f * w, VANACORE_GFX_BEAM_ADDED, 0, ink(tone[kMid], 0.24f * l0), ink(tone[kMid], 0.24f * l1), 0.7f * flash});
            g_beams.add({a, b, 0.006f * w, 0.006f * w, VANACORE_GFX_BEAM_ADDED, 0.4f, ink(tone[kHot], l0), ink(tone[kHot], l1), 0});
        }
    }
}

// ---- asked for ----

void show(Piece& piece, const Look& look, bool held, double now)
{
    if (piece.body.empty())
        return;
    piece.body.done();
    if (piece.body.empty())
        return;
    const float dt = static_cast<float>(now - piece.at);
    const bool fresh = piece.id != g_id || piece.element != look.element || dt > 0.5f || length(piece.body.middle() - piece.middle) > 4.0f;
    if (fresh)
        piece.motes.clear(), piece.bolts.clear(), piece.velocity = {};
    else if (dt > 1e-4f) {
        const Vec velocity = (piece.body.middle() - piece.middle) * (1 / dt);
        piece.velocity = piece.velocity + (velocity - piece.velocity) * std::min(1.0f, dt * 18);
        if (const float speed = length(piece.velocity); speed > 8.0f)
            piece.velocity = piece.velocity * (8.0f / speed);
    }
    piece.id = g_id, piece.element = look.element, piece.at = now, piece.middle = piece.body.middle();
    survey(piece, look, held);
    if (!(piece.areas.back() > 1e-5f))
        return;
    const Make& make = kMakes[look.element];
    Colour tone[3] = {make.tone[0], make.tone[1], make.tone[2]};
    if (look.own)
        recolour(tone, look.colour, look.element == kDark);
    const float step = fresh ? 0 : std::min(dt, 0.1f) * look.speed;
    piece.clock += step;
    motes(piece, look, make, tone, step);
    if (make.bands.count > 0)
        bands(piece, look, make.bands, tone, piece.clock);
    if (make.bolts > 0)
        bolts(piece, look, make.bolts, tone, piece.clock);
}

// The options table's element and how it looks; what's wrong with it, else NULL
const char* read_look(lua_State* L, int options, Look& look)
{
    const char* wrong = nullptr;
    lua_getfield(L, options, "element");
    const char* const asked = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
    look.element = static_cast<int>(std::find_if(std::begin(kNames), std::end(kNames), [&](const char* one) { return std::strcmp(one, asked) == 0; }) - kNames);
    lua_pop(L, 1);
    if (look.element == kElements)
        wrong = "element isn't 'fire', 'ice', 'wind', 'earth', 'lightning', 'water', 'light' or 'dark'";
    lua_getfield(L, options, "color");
    look.own = !lua_isnil(L, -1);
    lua_pop(L, 1);
    if (!read_colour(L, options, "color", look.colour))
        wrong = "color isn't '#RRGGBB'";
    read_number(L, options, "amount", 0.25f, 3, look.amount);
    read_number(L, options, "size", 0.5f, 2.5f, look.size);
    read_number(L, options, "strength", 0, 2, look.strength);
    read_number(L, options, "speed", 0.1f, 3, look.speed);
    read_number(L, options, "start", 0, 1 - kShortest, look.start);
    read_number(L, options, "finish", kShortest, 1, look.finish);
    if (look.finish < look.start + kShortest)
        look.finish = look.start + kShortest;
    return wrong;
}

// The whole options table: an element of its own for each of its `pieces`, or one for its slots
const char* read(lua_State* L, int options, Worn& worn)
{
    const char* wrong = nullptr;
    if (read_pieces(L, options, worn.slots, wrong, [&](int its, int slot) { return read_look(L, its, worn.looks[slot]); }))
        return wrong;
    worn.slots = read_slots(L, options, wrong);
    Look look;
    if (wrong == nullptr)
        wrong = read_look(L, options, look);
    std::fill(std::begin(worn.looks), std::end(worn.looks), look);
    return wrong;
}

bool there(unsigned index, std::uint32_t& id)
{
    game::Entity entity;
    if (!game::entity(index, entity))
        return false;
    id = entity.id;
    return true;
}

} // namespace

int lua_element(lua_State* L)
{
    const std::string& owner = lua_api::context(L).name;
    if (lua_isnoneornil(L, 1) && lua_isnoneornil(L, 2)) {
        g_asked.erase(owner);
        return 0;
    }
    const auto number = luaL_checkinteger(L, 1);
    const unsigned index = number >= 0 ? static_cast<unsigned>(number) : ~0u;
    Worn worn;
    if (!lua_isnoneornil(L, 2)) {
        luaL_checktype(L, 2, LUA_TTABLE);
        if (const char* const wrong = read(L, 2, worn))
            return luaL_error(L, "vana.world.element: %s", wrong);
    }
    const bool is = there(index, worn.id);
    if (is && worn.slots != 0) {
        Worn& before = g_asked[owner][index];
        for (int slot = 0; slot < kSlots; ++slot)
            if (before.looks[slot].amount != worn.looks[slot].amount) // (as many as are asked for now)
                g_pieces.erase(index * kSlots + static_cast<unsigned>(slot));
        before = worn;
    } else if (const auto one = g_asked.find(owner); one != g_asked.end()) {
        one->second.erase(index);
        if (one->second.empty())
            g_asked.erase(one);
    }
    lua_pushboolean(L, is);
    return 1;
}

void release(const std::string& owner)
{
    g_asked.erase(owner);
}

bool any()
{
    return !g_asked.empty();
}

void drawing(unsigned index, std::uint32_t id)
{
    g_index = index, g_id = id;
    std::fill(std::begin(g_looks), std::end(g_looks), nullptr);
    for (const auto& [owner, all] : g_asked) // (two addons on one piece: the first)
        if (const auto one = all.find(index); one != all.end() && one->second.id == id)
            for (int slot = 0; slot < kSlots; ++slot)
                if ((one->second.slots >> slot & 1) != 0 && g_looks[slot] == nullptr)
                    g_looks[slot] = &one->second.looks[slot];
}

// The piece that's gathered, NULL when it's done with for the frame (a model drawn again in it)
static Piece* gathering(int slot)
{
    if (!wants(slot))
        return nullptr;
    Piece& piece = g_pieces[g_index * kSlots + static_cast<unsigned>(slot)];
    if (piece.drawn == g_frame && !piece.full)
        return nullptr;
    if (!piece.full)
        piece.body.clear();
    piece.full = true, piece.drawn = g_frame;
    return &piece;
}

bool wants(int slot)
{
    return g_id != 0 && slot < kSlots && g_looks[slot] != nullptr;
}

void piece(std::uintptr_t mesh, int slot, const float (*matrices)[16])
{
    if (Piece* const one = gathering(slot))
        one->body.add(mesh, matrices);
}

void rod(int slot, const Vec& from, const Vec& to, float radius)
{
    if (Piece* const one = gathering(slot))
        one->body.rod(from, to, radius);
}

void drawn(double now)
{
    for (int slot = 0; g_id != 0 && slot < kSlots; ++slot) {
        if (!wants(slot))
            continue;
        const auto one = g_pieces.find(g_index * kSlots + static_cast<unsigned>(slot));
        if (one == g_pieces.end() || !one->second.full)
            continue;
        one->second.full = false;
        show(one->second, *g_looks[slot], slot < kHeld, now);
    }
    g_beams.send();
    if (!g_motes.empty())
        vanacore_gfx_motes(g_motes.data(), static_cast<unsigned>(g_motes.size() / VANACORE_GFX_MOTE_FLOATS));
    g_motes.clear();
    g_id = 0;
}

void on_frame(double now)
{
    ++g_frame;
    for (auto addon = g_asked.begin(); addon != g_asked.end();) {
        for (auto one = addon->second.begin(); one != addon->second.end();) {
            std::uint32_t id = 0;
            one = there(one->first, id) && id == one->second.id ? std::next(one) : addon->second.erase(one);
        }
        addon = addon->second.empty() ? g_asked.erase(addon) : std::next(addon);
    }
    for (auto piece = g_pieces.begin(); piece != g_pieces.end();)
        piece = now - piece->second.at > 2.0 ? g_pieces.erase(piece) : std::next(piece);
}

} // namespace vanacore::weaponelements
