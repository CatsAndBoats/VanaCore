#pragma once

#include <limits>
#include <string>
#include <vector>

struct lua_State;

// Placed point lights (docs\reference.md, Graphics > Point lights): VanaCore's own for a zone or a Mog House room
// (addons\vanacore\vana\data\lights.json) and each addon's (vana.world.lights), handed together to the graphics layer
// (vanacore_gfx_set_placed_lights), which lights by them as by the zone's own lights, with or without shadows. Direct3D 12, with
// the lamps on ([graphics.effects] elight_lamp). Only used from the game's thread.
namespace vanacore::lights {

constexpr float kNone = std::numeric_limits<float>::quiet_NaN();

struct Light {
    float x = 0, y = 0, z = 0;  // where it is, as the game has positions (z the height, up smaller); z kNone: a copy's lamp's height
    float radius = 10;          // how far it reaches, world units (its attenuation radius); kNone: a copy's lamp's
    float r = 1, g = 1, b = 1;  // its colour, 0 to 1; r kNone: a copy's lamp's
    float intensity = 1;        // times its colour: 1 as bright as one of the zone's own lights of that colour
    float shadows = 0;          // off unless requested; see vanacore_gfx.h for true and a flame's inherited setting
    float source_radius = -1;   // its disc's radius, how soft its shadows are, world units; < 0 as the sun's (Softness)
    float character_reach = -1; // how far from it the characters' shadows reach, world units; < 0 five
    float dim = 1;              // a copy: how bright the zone's own lamp it copies is itself from now on, times this (1: as it is)
    bool copy = false;        // it takes after the zone's own light nearest it across the ground, within 12 (none: no light)
    bool flame = false;       // no light of its own: the flame VanaCore lights by (a fireplace's, a brazier's) within 3 of it across
                              // the ground is `intensity` times as bright and tinted `color` (r kNone: its own colour)
    bool lamps = false;       // no light of its own: every one of the place's own lights and flames is `intensity` times as bright
                              // and reaches `radius` times as far (lights.json's "lamps" of a zone or room)
};

// `owner`'s whole set (an addon's name), replacing what it had; empty takes them all off. The first 64 of lights.json's and every
// addon's together are what's lit.
void set(const std::string& owner, const std::vector<Light>& lights);
// `owner`'s lights gone (the addon unloaded)
void release(const std::string& owner);

// Each frame: where the player is (graphics.cpp's model: the zone, or zone_casters::kRoom + a Mog House's room; 0 not known) and
// VanaCore's folder. lights.json is read when that changes, and again when the file does (checked once a second).
void place(unsigned model, const std::wstring& dir);

// vana.world.lights(list): the addon's whole set, each { x, y, z, radius, color, intensity, shadows, source_radius,
// character_reach, copy, dim, flame } (docs\addons\18-widgets.md); nil or an empty list takes them all off
int lua_set(lua_State* L);

} // namespace vanacore::lights
