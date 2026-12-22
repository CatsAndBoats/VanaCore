#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

// Where an addon's text and shapes are drawn once it's scaled (Addons > Layout, the HUD Manager's Addon View and Addon Scale;
// layout::objects). An addon's objects are often several things in different places on the screen (Bars' target, pet and
// experience bars), so they're scaled in clusters: objects at each other's side are one, scaled from its own top-left
// corner, and what is somewhere else keeps its place. What's on the screen never moves because something else of its addon
// shows or goes: a cluster keeps the corner it began with for as long as any of it shows, and what shows beside it later
// joins it at that corner. A cluster its addon moves is moved with it, as far as its addon moved it.
namespace vanacore::objectscale {

struct Rect {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

// One object on the screen, where its addon put it
struct Item {
    std::uintptr_t id = 0; // the same from frame to frame, and one in its group
    Rect box;
    float at_x = 0, at_y = 0; // its place as its addon gave it: a text that only grows, whichever way, hasn't moved
    // The same object at every start (layout_saved.hpp, Ref): its key, and what its place is known by, from at_x, at_y
    std::uint32_t key = 0;
    float by_x = 0, by_y = 0;
};

// Where an object is drawn: scaled from (ox, oy), then moved by (dx, dy)
struct Place {
    float ox = 0, oy = 0, dx = 0, dy = 0, scale = 1;
    float x(float own) const { return ox + (own - ox) * scale + dx; }
    float y(float own) const { return oy + (own - oy) * scale + dy; }
    float own_x(float drawn) const { return ox + (drawn - dx - ox) / scale; }
    float own_y(float drawn) const { return oy + (drawn - dy - oy) / scale; }
    Rect drawn(const Rect& own) const { return {x(own.x0), y(own.y0), x(own.x1), y(own.y1)}; }
};

// Drawn as `first` has it, and that drawn as `then` has it
Place both(const Place& first, const Place& then);

// A group's objects as a frame has them, places[i] items[i]'s
struct Placed {
    std::vector<Item> items;
    std::vector<Place> places;
    std::unordered_map<std::uintptr_t, std::size_t> index; // items by id

    const Place* of(std::uintptr_t id) const; // nullptr: not among them
    // The place of the object nearest to (x, y), where the addon put them: for one that isn't among them
    Place nearest(float x, float y) const;
    Rect drawn_box() const; // all of them, as drawn
    // The object drawn at (x, y), the last of them; none there, the nearest. nullptr: there are none
    const Item* drawn_at(float x, float y) const;
};

// A group's clusters, kept from frame to frame
struct State {
    struct Cluster {
        float ox = 0, oy = 0; // what it's scaled from
        Rect box;             // all of it, where its addon put it
        bool whole = false;   // covers the screen: nothing joins it
    };
    struct Known {
        std::size_t cluster = 0;
        float at_x = 0, at_y = 0;
    };
    std::vector<Cluster> clusters;
    std::unordered_map<std::uintptr_t, Known> known; // the last frame's objects
};

// How a group is drawn: moved by (dx, dy), scaled by `own` times what `addon` (the addon scale) gives for something that
// big at `own`; and the screen, for what the addon scale would grow off it (0: not known).
struct Setting {
    float dx = 0, dy = 0, own = 1;
    std::function<float(float width, float height)> addon;
    float screen_w = 0, screen_h = 0;
};

// Once a frame for each group
Placed place(State& state, std::vector<Item> items, const Setting& setting);

} // namespace vanacore::objectscale
