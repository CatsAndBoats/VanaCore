#include "weaponshapes.hpp"

#include <array>

#include "weaponelements.hpp"

namespace vanacore::weaponshapes {
namespace {

using namespace weaponparts;

// Yalms from the hand: along the weapon, and across it the way its edge faces
struct At {
    float a = 0, e = 0;
};
At operator+(const At& p, const At& q) { return {p.a + q.a, p.e + q.e}; }
At operator-(const At& p, const At& q) { return {p.a - q.a, p.e - q.e}; }
At operator*(const At& p, float k) { return {p.a * k, p.e * k}; }

struct Cut { // across a blade: from its one edge to its other
    At back, front;
};
struct Edge { // a blade: its cuts from one end to the other, close enough together to draw
    std::vector<Cut> cuts;
    At root;           // what it grows from as it's lit
    float turn = 0;    // round the weapon, radians
    float thick = 0.018f, halo = 0.065f;
};
struct Metal {
    int model = VANACORE_GFX_HILT_SHAFT;
    At from, to;      // a shaft's ends; a fitting's place, and a yalm along it from there
    float wide = 1;
};
struct Form {
    float reach = 0, edge = 0.5f;
    bool hilt = true;
    std::vector<Edge> edges;
    std::vector<Metal> metal;
};

constexpr float kMouth = 0.146f; // where a hilt's mouth is, along it (d3d8_weapon_hilts.h)

void shaft(Form& form, const At& from, const At& to, float wide = 1)
{
    form.metal.push_back({VANACORE_GFX_HILT_SHAFT, from, to, wide});
}
void fitting(Form& form, int model, const At& at, const At& way, float wide)
{
    form.metal.push_back({model, at, at + way * wide, 1}); // (as long as it's wide)
}
// A mouth a blade comes out of there
void mouth(Form& form, const At& at, const At& way, float wide)
{
    fitting(form, VANACORE_GFX_HILT_MOUTH, at - way * (kMouth * wide), way, wide);
}

// The curve through those cuts, four steps to each
std::vector<Cut> smooth(const std::vector<Cut>& through)
{
    constexpr int kSteps = 4;
    const auto on = [](const At& p0, const At& p1, const At& p2, const At& p3, float t) {
        return p1 + ((p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * (t * t) + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * (t * t * t)) * 0.5f;
    };
    std::vector<Cut> all;
    for (std::size_t i = 0; i + 1 < through.size(); ++i) {
        const Cut &b = through[i], &c = through[i + 1], &a = i > 0 ? through[i - 1] : b, &d = i + 2 < through.size() ? through[i + 2] : c;
        for (int k = 0; k < kSteps; ++k) {
            const float t = static_cast<float>(k) / kSteps;
            all.push_back({on(a.back, b.back, c.back, d.back, t), on(a.front, b.front, c.front, d.front, t)});
        }
    }
    all.push_back(through.back());
    return all;
}

struct Wide { // of a blade along the weapon: how far to its edge and to its back there
    float a, front, back;
};
Edge blade(std::initializer_list<Wide> wide, float turn = 0)
{
    std::vector<Cut> cuts;
    for (const Wide& at : wide)
        cuts.push_back({{at.a, at.back}, {at.a, at.front}});
    return {smooth(cuts), (cuts.front().back + cuts.front().front) * 0.5f, turn};
}
Edge guard(float a, float out, float thick) // a short one to both sides, across the weapon
{
    Edge one{smooth({{{a, -out}, {a, -out}}, {{a - thick, -0.4f * out}, {a + thick, -0.4f * out}}, {{a - thick, 0.4f * out}, {a + thick, 0.4f * out}}, {{a, out}, {a, out}}}), {a, 0}};
    one.thick = 0.012f, one.halo = 0.045f;
    return one;
}

// An axe's head: round `at`, its edge `far_` out and its back `near_` out, that far round to each side; the horns meet it at a point.
// way: 1 where the edge faces, -1 behind
Edge crescent(const At& at, float far_, float near_, float round, float way)
{
    constexpr int kParts = 20;
    Edge one;
    one.root = at;
    for (int i = 0; i <= kParts; ++i) {
        const float t = 2.0f * static_cast<float>(i) / kParts - 1, w = round * t, horn = std::pow(std::fabs(t), 2.4f);
        const float out = far_ * (1.0f + 0.10f * t * t), in = near_ + (out - near_) * horn;
        const At to{std::sin(w), std::cos(w) * way};
        one.cuts.push_back({at + to * in, at + to * out});
    }
    return one;
}

Form dagger()
{
    Form form{0.55f, 0.24f};
    form.edges = {blade({{0.13f, 0.018f, -0.018f}, {0.20f, 0.032f, -0.030f}, {0.32f, 0.030f, -0.026f}, {0.44f, 0.020f, -0.014f}, {0.55f, 0, 0}})};
    return form;
}
Form sword()
{
    Form form{1.12f, 0.15f};
    form.edges = {blade({{0.13f, 0.030f, -0.030f}, {0.30f, 0.038f, -0.038f}, {0.60f, 0.036f, -0.036f}, {0.92f, 0.032f, -0.032f}, {1.12f, 0, 0}}), guard(0.165f, 0.15f, 0.010f)};
    return form;
}
Form great_sword()
{
    Form form{1.65f, 0.12f};
    form.edges = {blade({{0.13f, 0.040f, -0.040f}, {0.24f, 0.082f, -0.082f}, {0.42f, 0.060f, -0.060f}, {0.90f, 0.064f, -0.064f}, {1.36f, 0.060f, -0.060f}, {1.65f, 0, 0}}),
                  guard(0.165f, 0.22f, 0.014f)};
    return form;
}
Form axe()
{
    Form form{0.66f, 0.45f};
    form.edges = {crescent({0.50f, 0.02f}, 0.25f, 0.065f, 1.05f, 1)};
    form.edges.push_back({smooth({{{0.525f, -0.065f}, {0.475f, -0.065f}}, {{0.520f, -0.10f}, {0.480f, -0.10f}}, {{0.50f, -0.17f}, {0.50f, -0.17f}}}), {0.50f, 0}});
    shaft(form, {0.05f, 0}, {0.62f, 0});
    fitting(form, VANACORE_GFX_HILT_SLEEVE, {0.50f, 0}, {1, 0}, 1);
    mouth(form, {0.50f, 0.085f}, {0, 1}, 1.15f);
    mouth(form, {0.50f, -0.070f}, {0, -1}, 0.9f);
    return form;
}
Form great_axe()
{
    Form form{0.96f, 0.45f};
    form.edges = {crescent({0.62f, 0.03f}, 0.31f, 0.065f, 1.10f, 1), crescent({0.62f, -0.03f}, 0.25f, 0.065f, 1.0f, -1),
                  blade({{0.76f, 0.022f, -0.022f}, {0.82f, 0.026f, -0.026f}, {0.96f, 0, 0}})};
    shaft(form, {-0.66f, 0}, {0.74f, 0}, 1.15f);
    fitting(form, VANACORE_GFX_HILT_SLEEVE, {0.62f, 0}, {1, 0}, 1.25f);
    mouth(form, {0.62f, 0.095f}, {0, 1}, 1.4f);
    mouth(form, {0.62f, -0.095f}, {0, -1}, 1.4f);
    mouth(form, {0.785f, 0}, {1, 0}, 1);
    fitting(form, VANACORE_GFX_HILT_SLEEVE, {-0.66f, 0}, {1, 0}, 0.8f);
    return form;
}
Form scythe()
{
    Form form{0.98f, 0.55f};
    form.edges = {{smooth({{{0.80f, 0.06f}, {0.88f, 0.06f}}, {{0.805f, 0.18f}, {0.955f, 0.20f}}, {{0.79f, 0.38f}, {0.945f, 0.42f}}, {{0.73f, 0.57f}, {0.855f, 0.64f}}, {{0.63f, 0.74f}, {0.70f, 0.80f}}, {{0.52f, 0.88f}, {0.52f, 0.88f}}}), {0.84f, 0}},
                  {smooth({{{0.82f, -0.055f}, {0.86f, -0.055f}}, {{0.82f, -0.11f}, {0.855f, -0.11f}}, {{0.80f, -0.20f}, {0.80f, -0.20f}}}), {0.84f, 0}}};
    shaft(form, {-0.90f, 0}, {0.92f, 0}, 1.1f);
    fitting(form, VANACORE_GFX_HILT_SLEEVE, {0.84f, 0}, {1, 0}, 1.15f);
    mouth(form, {0.84f, 0.085f}, {0, 1}, 1.4f);
    mouth(form, {0.84f, -0.065f}, {0, -1}, 0.9f);
    fitting(form, VANACORE_GFX_HILT_SLEEVE, {-0.90f, 0}, {1, 0}, 0.8f);
    return form;
}
Form polearm()
{
    Form form{1.40f, 0.62f};
    form.edges = {blade({{0.95f, 0.022f, -0.022f}, {1.05f, 0.058f, -0.058f}, {1.17f, 0.044f, -0.044f}, {1.40f, 0, 0}}), crescent({0.93f, 0}, 0.15f, 0.03f, 0.75f, 1), crescent({0.93f, 0}, 0.15f, 0.03f, 0.75f, -1)};
    for (std::size_t i = 1; i < 3; ++i)
        form.edges[i].halo = 0.045f, form.edges[i].thick = 0.012f;
    shaft(form, {-1.05f, 0}, {0.92f, 0});
    mouth(form, {0.96f, 0}, {1, 0}, 0.9f);
    fitting(form, VANACORE_GFX_HILT_SLEEVE, {-1.05f, 0}, {1, 0}, 0.75f);
    return form;
}
Form katana()
{
    Form form{0.84f, 0.18f};
    form.edges = {blade({{0.13f, 0.022f, -0.020f}, {0.32f, 0.026f, -0.016f}, {0.55f, 0.022f, -0.020f}, {0.74f, 0.012f, -0.030f}, {0.84f, -0.040f, -0.040f}})};
    form.edges[0].thick = 0.015f;
    return form;
}
Form great_katana()
{
    Form form{1.46f, 0.12f};
    form.edges = {blade({{0.13f, 0.026f, -0.022f}, {0.40f, 0.036f, -0.012f}, {0.75f, 0.030f, -0.018f}, {1.05f, 0.008f, -0.038f}, {1.32f, -0.032f, -0.074f}, {1.46f, -0.102f, -0.102f}})};
    form.edges[0].thick = 0.015f;
    return form;
}
Form club()
{
    Form form{0.68f, 0.5f};
    for (int i = 0; i < 4; ++i) {
        form.edges.push_back(blade({{0.38f, 0.020f, 0.020f}, {0.44f, 0.085f, 0.018f}, {0.53f, 0.115f, 0.018f}, {0.60f, 0.075f, 0.018f}, {0.65f, 0.020f, 0.020f}}, 1.5707963f * static_cast<float>(i)));
        form.edges.back().halo = 0.035f, form.edges.back().thick = 0.012f, form.edges.back().root = {0.5f, 0};
    }
    shaft(form, {0.05f, 0}, {0.66f, 0}, 1.2f);
    fitting(form, VANACORE_GFX_HILT_SLEEVE, {0.36f, 0}, {1, 0}, 0.9f);
    fitting(form, VANACORE_GFX_HILT_SLEEVE, {0.66f, 0}, {1, 0}, 0.7f);
    return form;
}
Form staff()
{
    Form form{1.08f, -1};
    for (const float way : {1.0f, -1.0f}) {
        form.edges.push_back({smooth({{{0.46f * way, 0}, {0.46f * way, 0}}, {{0.77f * way, 0}, {0.77f * way, 0}}, {{1.08f * way, 0}, {1.08f * way, 0}}}), {0.46f * way, 0}});
        form.edges.back().thick = 0.024f;
        mouth(form, {0.48f * way, 0}, {way, 0}, 1);
    }
    shaft(form, {-0.40f, 0}, {0.40f, 0}, 1.25f);
    return form;
}
Form claws()
{
    Form form{0.50f, 0.25f, false};
    for (int i = -1; i < 2; ++i) {
        const float e = 0.065f * static_cast<float>(i), tip = i == 0 ? 0.50f : 0.46f;
        form.edges.push_back(blade({{0.10f, e + 0.010f, e - 0.010f}, {0.22f, e * 1.15f + 0.014f, e * 1.15f - 0.014f}, {0.36f, e * 1.15f + 0.010f, e * 1.15f - 0.010f}, {tip, e * 0.95f, e * 0.95f}}));
        form.edges.back().thick = 0.011f, form.edges.back().halo = 0.045f;
        mouth(form, {0.115f, e}, {1, 0}, 0.6f);
    }
    shaft(form, {0.045f, -0.095f}, {0.045f, 0.095f}, 1.1f);
    return form;
}

const Form& form_of(int shape)
{
    static const std::array<Form, kShapes> kForms = {Form{}, dagger(), sword(), great_sword(), axe(), great_axe(), scythe(), polearm(), katana(), great_katana(), club(), staff(), claws()};
    return kForms[static_cast<std::size_t>(shape)];
}

struct Placed { // a weapon in the world: its size, and its ways 1 long
    Vec grip, along, side, edge;
    float yalm = 1;
};
Vec at(const Placed& p, const At& on, float turn)
{
    const Vec out = turn == 0.0f ? p.edge : p.edge * std::cos(turn) + p.side * std::sin(turn);
    return p.grip + p.along * (on.a * p.yalm) + out * (on.e * p.yalm);
}

void show_metal(const Placed& p, const Metal& metal, const Look& look, float hand)
{
    const Vec from = at(p, metal.from, 0), way = at(p, metal.to, 0) - from;
    const float along = length(way), wide = metal.wide * look.width * hand;
    // a shaft is as long as `way`, and as wide as it would be were that a yalm: the renderer's widths are of `way`
    const float across = metal.model == VANACORE_GFX_HILT_SHAFT ? wide / std::max(along, 1e-4f) : look.width * hand / p.yalm;
    float one[VANACORE_GFX_HILT_FLOATS] = {from.x, from.y, from.z, way.x, way.y, way.z, p.side.x, p.side.y, p.side.z, across, static_cast<float>(metal.model), 0,
                                           metal.model == VANACORE_GFX_HILT_SHAFT ? 0.0f : look.out * look.flicker * std::min(look.strength, 1.5f) / 1.5f};
    put_ink(one[11], ink(look.colour, 1));
    vanacore_gfx_hilts(one, 1);
}

void show_edge(const Placed& p, const Edge& edge, int slot, const Look& look, float hand)
{
    static std::vector<float> across;
    across.clear();
    const std::uint32_t lit = ink(look.colour, 0.85f * look.flicker);
    const float r = edge.thick * look.width * hand, halo = edge.halo * look.width * hand;
    Vec before;
    for (std::size_t i = 0; i < edge.cuts.size(); ++i) {
        const Cut& cut = edge.cuts[i];
        const At middle = (cut.back + cut.front) * 0.5f, half = (cut.front - cut.back) * (0.5f * look.width);
        const auto grown = [&](const At& to) { return at(p, edge.root + (to - edge.root) * look.out, edge.turn); };
        const Vec back = grown(middle - half), front = grown(middle + half);
        // thinner to a pointed end
        const float pointed = i == 0 || i + 1 == edge.cuts.size() ? 0.6f : 1.0f;
        float one[VANACORE_GFX_TRAIL_FLOATS] = {back.x, back.y, back.z, front.x, front.y, front.z, 0, r * pointed, halo};
        put_ink(one[6], lit);
        across.insert(across.end(), std::begin(one), std::end(one));
        const Vec now = (back + front) * 0.5f;
        if (i == 0)
            before = now;
        else if (i % 4 == 0)
            weaponelements::rod(slot, before, now, std::clamp(0.4f * length(front - back), r, 0.05f * hand)), before = now;
    }
    vanacore_gfx_trail(across.data(), static_cast<unsigned>(across.size() / VANACORE_GFX_TRAIL_FLOATS), look.strength * look.flicker, 0, VANACORE_GFX_TRAIL_ENERGY);
}

} // namespace

float reach(int shape, float length)
{
    return form_of(shape).reach * length / kUsual;
}
float edge(int shape)
{
    return form_of(shape).edge;
}
bool hilted(int shape)
{
    return shape == kPlain || form_of(shape).hilt;
}

void show(int shape, int slot, const Frame& hand, const Look& look, Beams& beams)
{
    const Form& form = form_of(shape);
    const float bone = length(hand.along);
    const Vec along = unit(hand.along);
    const Placed p{hand.grip, along, hand.side, cross(hand.side, along), bone * look.length / kUsual};
    for (const Metal& metal : form.metal) {
        if (look.metal)
            show_metal(p, metal, look, bone);
        else if (metal.model == VANACORE_GFX_HILT_SHAFT && look.out > 0.0f) {
            const Vec middle = at(p, (metal.from + metal.to) * 0.5f, 0), half = (at(p, metal.to, 0) - middle) * look.out;
            const float w = look.width * bone;
            const std::uint32_t lit = ink(look.colour, 0.6f * look.flicker), core = ink(mix(look.colour, {}, 0.7f), 0.9f);
            beams.add({middle - half, middle + half, 0.040f * w, 0.040f * w, VANACORE_GFX_BEAM_ADDED, 0.1f, lit, lit, 0.5f * look.strength * look.flicker});
            beams.add({middle - half, middle + half, 0.011f * w, 0.011f * w, VANACORE_GFX_BEAM_OVER, 0.5f, core, core, 0});
        }
    }
    if (look.out <= 0.0f)
        return;
    for (const Edge& edge : form.edges)
        show_edge(p, edge, slot, look, bone);
}

} // namespace vanacore::weaponshapes
