#include "objectscale.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace vanacore::objectscale {
namespace {

constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();
constexpr float kNear = 8.0f;   // pixels between two objects that are still at each other's side
constexpr float kStill = 0.01f; // a move under this is none
constexpr float kSame = 1.5f;   // moves this alike are the same one, each place rounded to a pixel on its own

Rect both(const Rect& a, const Rect& b)
{
    return {std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1)};
}

bool beside(const Rect& a, const Rect& b)
{
    return a.x0 <= b.x1 + kNear && b.x0 <= a.x1 + kNear && a.y0 <= b.y1 + kNear && b.y0 <= a.y1 + kNear;
}

Rect grown(const Rect& r, float ox, float oy, float scale)
{
    return Place{ox, oy, 0, 0, scale}.drawn(r);
}

// Two that belong together: side by side as their addon has them, or they'd be drawn over each other scaled apart
bool belong(const State::Cluster& a, const State::Cluster& b, float scale)
{
    if (a.whole || b.whole)
        return false;
    return beside(a.box, b.box) || (scale > 1 && beside(grown(a.box, a.ox, a.oy, scale), grown(b.box, b.ox, b.oy, scale)));
}

float distance(const Rect& r, float x, float y)
{
    const float dx = std::max({r.x0 - x, 0.0f, x - r.x1}), dy = std::max({r.y0 - y, 0.0f, y - r.y1});
    return dx * dx + dy * dy;
}

// What a cluster's objects did since the last frame
struct Moves {
    float sum_x = 0, sum_y = 0;
    float least_x = 0, most_x = 0, least_y = 0, most_y = 0;
    int count = 0, still = 0;
    Rect still_box; // those that didn't move

    void add(const Item& item, float dx, float dy)
    {
        const bool first = count++ == 0;
        sum_x += dx, sum_y += dy;
        least_x = first ? dx : std::min(least_x, dx), most_x = first ? dx : std::max(most_x, dx);
        least_y = first ? dy : std::min(least_y, dy), most_y = first ? dy : std::max(most_y, dy);
        if (std::fabs(dx) < kStill && std::fabs(dy) < kStill)
            still_box = still++ == 0 ? item.box : both(still_box, item.box);
    }
    bool together() const { return still == 0 && most_x - least_x <= kSame && most_y - least_y <= kSame; }
};

// Each object still in the cluster it was in, kNone for one that's new, or that its addon took out of its cluster. A
// cluster moved whole takes its corner along; one object moving about in it (a mark on a bar) leaves it where it is.
std::vector<std::size_t> keep(State& state, const std::vector<Item>& items)
{
    std::vector<std::size_t> in(items.size(), kNone);
    std::vector<Moves> moves(state.clusters.size());
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto known = state.known.find(items[i].id);
        if (known == state.known.end())
            continue;
        in[i] = known->second.cluster;
        moves[in[i]].add(items[i], items[i].at_x - known->second.at_x, items[i].at_y - known->second.at_y);
    }
    for (std::size_t c = 0; c < moves.size(); ++c)
        if (moves[c].count > 0 && moves[c].together()) {
            state.clusters[c].ox += moves[c].sum_x / static_cast<float>(moves[c].count);
            state.clusters[c].oy += moves[c].sum_y / static_cast<float>(moves[c].count);
        }
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (in[i] == kNone || moves[in[i]].together())
            continue;
        const State::Known& was = state.known.at(items[i].id);
        const bool moved = std::fabs(items[i].at_x - was.at_x) >= kStill || std::fabs(items[i].at_y - was.at_y) >= kStill;
        if (moved && (moves[in[i]].still == 0 || !beside(moves[in[i]].still_box, items[i].box)))
            in[i] = kNone;
    }
    return in;
}

// The objects in no cluster put into one: each a cluster of its own first, then those that belong together made one. One
// that was there before keeps its corner, and two that were are never made one: nothing on the screen moves.
void gather(State& state, const std::vector<Item>& items, std::vector<std::size_t>& in, float scale, const Setting& setting)
{
    const std::size_t before = state.clusters.size();
    std::vector<bool> used(before, false);
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (in[i] == kNone)
            continue;
        State::Cluster& c = state.clusters[in[i]];
        c.box = used[in[i]] ? both(c.box, items[i].box) : items[i].box;
        used[in[i]] = true;
    }
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (in[i] != kNone)
            continue;
        const Rect& r = items[i].box;
        const bool whole = setting.screen_w > 0 && setting.screen_h > 0 && r.x1 - r.x0 >= setting.screen_w * 0.95f &&
                           r.y1 - r.y0 >= setting.screen_h * 0.95f;
        in[i] = state.clusters.size();
        state.clusters.push_back({r.x0, r.y0, r, whole});
        used.push_back(true);
    }
    std::vector<std::size_t> into(state.clusters.size()); // the cluster each was made part of
    for (std::size_t c = 0; c < into.size(); ++c)
        into[c] = c;
    for (bool again = true; again;) {
        again = false;
        for (std::size_t b = before; b < state.clusters.size(); ++b)
            for (std::size_t a = 0; a < b && used[b]; ++a) {
                if (!used[a] || !belong(state.clusters[a], state.clusters[b], scale))
                    continue;
                State::Cluster& to = state.clusters[a];
                to.box = both(to.box, state.clusters[b].box);
                if (a >= before)
                    to.ox = to.box.x0, to.oy = to.box.y0;
                used[b] = false;
                into[b] = a;
                again = true;
            }
    }
    // those left, in the same order, and each object's
    std::vector<std::size_t> now(state.clusters.size(), kNone);
    std::vector<State::Cluster> left;
    for (std::size_t c = 0; c < state.clusters.size(); ++c)
        if (used[c]) {
            now[c] = left.size();
            left.push_back(state.clusters[c]);
        }
    for (std::size_t& c : in) {
        while (into[c] != c)
            c = into[c];
        c = now[c];
    }
    state.clusters = std::move(left);
}

// One way across or down: how far what the addon scale made bigger (`now0` to `now1`, `was0` to `was1` without it) is moved
// so that growing doesn't take it off the screen (no further off than it was)
float edge_shift(float was0, float was1, float now0, float now1, float screen)
{
    if (screen <= 0)
        return 0;
    const float shift = std::min(0.0f, screen + std::max(0.0f, was1 - screen) - now1);
    return shift + std::max(0.0f, std::min(0.0f, was0) - (now0 + shift));
}

Place place_of(const State::Cluster& c, const Setting& s)
{
    const Place was{c.ox, c.oy, s.dx, s.dy, s.own};
    Place now = was;
    now.scale *= s.addon((c.box.x1 - c.box.x0) * s.own, (c.box.y1 - c.box.y0) * s.own);
    const Rect a = was.drawn(c.box), b = now.drawn(c.box);
    now.dx += edge_shift(a.x0, a.x1, b.x0, b.x1, s.screen_w);
    now.dy += edge_shift(a.y0, a.y1, b.y0, b.y1, s.screen_h);
    return now;
}

} // namespace

Place both(const Place& first, const Place& then)
{
    // (its corner stays the first's, which moves only when the addon moves what it's on)
    return {first.ox, first.oy, then.x(first.x(first.ox)) - first.ox, then.y(first.y(first.oy)) - first.oy, first.scale * then.scale};
}

const Place* Placed::of(std::uintptr_t id) const
{
    const auto found = index.find(id);
    return found != index.end() ? &places[found->second] : nullptr;
}

Place Placed::nearest(float x, float y) const
{
    Place best;
    float least = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < items.size(); ++i) {
        const float d = distance(items[i].box, x, y);
        if (d < least)
            least = d, best = places[i];
    }
    return best;
}

Rect Placed::drawn_box() const
{
    Rect all;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const Rect r = places[i].drawn(items[i].box);
        all = i == 0 ? r : both(all, r);
    }
    return all;
}

const Item* Placed::drawn_at(float x, float y) const
{
    const Item* best = nullptr;
    float least = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < items.size(); ++i) {
        const float d = distance(places[i].drawn(items[i].box), x, y);
        if (d <= least)
            least = d, best = &items[i];
    }
    return best;
}

Placed place(State& state, std::vector<Item> items, const Setting& setting)
{
    Placed out;
    out.places.reserve(items.size());
    for (std::size_t i = 0; i < items.size(); ++i)
        out.index.emplace(items[i].id, i);
    const float scale = setting.own * setting.addon(0, 0);
    if (scale == 1 && setting.own == 1) { // nothing scaled: no clusters to know
        state = State{};
        out.places.assign(items.size(), Place{0, 0, setting.dx, setting.dy, 1});
        out.items = std::move(items);
        return out;
    }
    std::vector<std::size_t> in = keep(state, items);
    gather(state, items, in, scale, setting);
    std::vector<Place> places;
    places.reserve(state.clusters.size());
    for (const State::Cluster& c : state.clusters)
        places.push_back(place_of(c, setting));
    state.known.clear();
    for (std::size_t i = 0; i < items.size(); ++i) {
        out.places.push_back(places[in[i]]);
        state.known[items[i].id] = {in[i], items[i].at_x, items[i].at_y};
    }
    out.items = std::move(items);
    return out;
}

} // namespace vanacore::objectscale
