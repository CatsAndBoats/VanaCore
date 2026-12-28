#pragma once

#include "weaponparts.hpp"

// What each element on a weapon is made of (weaponelements.cpp): motes, small pictures the renderer has (VANACORE_GFX_MOTE_*), each
// sort with how many, how large, and how it moves from its birth on the piece to its end, among them the veils (its fire, mist, water,
// light), which are the body of it; ribbons that go round the piece; and bolts between two places on it.
namespace vanacore::weaponmotes {

using weaponparts::Colour;

enum Element { kFire, kIce, kWind, kEarth, kLightning, kWater, kLight, kDark, kElements };
constexpr const char* kNames[kElements] = {"fire", "ice", "wind", "earth", "lightning", "water", "light", "dark"};

// How a sort stays: on its place on the piece till it ends, let go of it, going round it, or hung there and then dropped
enum Way { kStuck, kFree, kRound, kDrip };
// Which way up it's drawn: turned at random, away from the ground, towards it, out from the piece's surface, or the way it goes
enum Stand { kTurned, kUp, kDown, kOut, kAlong };
enum Tone { kHot, kMid, kCool }; // an element's three colours

struct Sort {
    int picture;
    bool over;            // laid over what's behind it, lit as the world is; else light added to it
    Way way;
    Stand stand;
    float dense, most;    // how many to a square yalm of the piece, and never more
    float life0, life1;   // seconds
    float wide0, wide1;   // half as wide, yalms
    float tall;           // so many times as long
    float opens, swells;  // the part of its life it takes to open; how much larger it is at its end
    float rise, scatter;  // yalms a second: away from the ground, and any way at all
    float out;            // ... and out from the surface
    float weight;         // how it falls, yalms a second a second; how fast a veil's picture runs along it, pictures a second
    Tone from, to;        // its colour, and what that turns into
    float worn0, worn1;   // how far it's worn away, at first and at its end (0 whole, 1 gone)
    float bright, glow;
};
struct Bands { // the ribbons that go round the piece from its one end to the other
    int count = 0, style = 0;       // the renderer's, of a trail
    float speed = 0, wide = 0, turns = 0; // turns a second; as wide, yalms; how much of a turn one is
    float bright = 0, glow = 0;
};
struct Make {
    Colour tone[3];
    const Sort* sorts = nullptr;
    int count = 0;
    Bands bands = {};
    int bolts = 0;
};

constexpr Sort kFires[] = {
    {VANACORE_GFX_MOTE_PUFF, false, kStuck, kTurned, 60, 20, 0.35f, 0.7f, 0.070f, 0.120f, 1, 0.4f, 0.3f, 0.10f, 0, 0.02f, 0, kMid, kCool, 0.02f, 0.14f, 0.30f, 0.35f},
    {VANACORE_GFX_MOTE_FLAME, false, kStuck, kUp, 460, 84, 1.5f, 2.8f, 0.070f, 0.122f, 4.7f, 0.25f, 0, 0, 0, 0, 0.46f, kMid, kMid, 0, 0, 0.60f, 0.40f},
    {VANACORE_GFX_MOTE_GLINT, false, kFree, kTurned, 44, 18, 0.9f, 1.9f, 0.018f, 0.034f, 1, 0.1f, -0.5f, 0.42f, 0.16f, 0.1f, -0.2f, kHot, kMid, 0, 0.12f, 1.0f, 0.6f},
};
constexpr Sort kIces[] = {
    {VANACORE_GFX_MOTE_MIST, false, kStuck, kDown, 260, 42, 2.4f, 4.2f, 0.065f, 0.110f, 3.4f, 0.3f, 0, 0, 0, 0, 0.17f, kHot, kMid, 0, 0, 0.42f, 0.16f},
    {VANACORE_GFX_MOTE_SHARD, true, kStuck, kOut, 190, 54, 4.0f, 7.5f, 0.009f, 0.024f, 3.2f, 0.30f, 0.05f, 0, 0, 0, 0, kHot, kMid, 0, 0.0f, 1.0f, 0},
    {VANACORE_GFX_MOTE_FLAKE, false, kFree, kTurned, 26, 12, 1.8f, 3.2f, 0.014f, 0.024f, 1, 0.2f, 0, -0.11f, 0.05f, 0.05f, 0, kHot, kMid, 0, 0.5f, 0.9f, 0.3f},
    {VANACORE_GFX_MOTE_GLINT, false, kStuck, kUp, 22, 9, 0.5f, 1.0f, 0.040f, 0.080f, 1, 0.45f, 0, 0, 0, 0, 0, kHot, kHot, 0, 0.2f, 1.0f, 0.6f},
};
constexpr Sort kWinds[] = {
    {VANACORE_GFX_MOTE_MIST, false, kStuck, kUp, 150, 24, 1.8f, 3.2f, 0.045f, 0.080f, 5.0f, 0.3f, 0, 0, 0, 0, 0.42f, kHot, kMid, 0, 0, 0.30f, 0.12f},
    {VANACORE_GFX_MOTE_LEAF, true, kRound, kTurned, 14, 6, 2.4f, 4.2f, 0.016f, 0.026f, 1.7f, 0.15f, 0, 0, 0, 0, 0, kMid, kCool, 0, 0, 0.9f, 0},
    {VANACORE_GFX_MOTE_GLINT, false, kRound, kTurned, 24, 9, 1.0f, 2.0f, 0.012f, 0.022f, 1, 0.3f, 0, 0, 0, 0, 0, kHot, kMid, 0, 0.3f, 0.9f, 0.4f},
};
constexpr Sort kEarths[] = {
    {VANACORE_GFX_MOTE_MIST, true, kStuck, kDown, 250, 40, 2.4f, 4.2f, 0.065f, 0.110f, 3.6f, 0.3f, 0, 0, 0, 0, 0.20f, kHot, kMid, 0, 0, 0.44f, 0},
    {VANACORE_GFX_MOTE_ROCK, true, kStuck, kTurned, 190, 46, 4.0f, 8.0f, 0.010f, 0.027f, 1, 0.12f, 0, 0, 0, 0, 0, kMid, kMid, 0, 0, 1.0f, 0},
    {VANACORE_GFX_MOTE_ROCK, true, kRound, kTurned, 24, 7, 4.0f, 7.0f, 0.012f, 0.030f, 1, 0.12f, 0, 0, 0, 0, 0, kMid, kMid, 0, 0, 1.0f, 0},
    {VANACORE_GFX_MOTE_ROCK, true, kFree, kTurned, 34, 14, 0.7f, 1.2f, 0.005f, 0.011f, 1, 0.1f, 0, 0, 0.08f, 0.06f, 2.2f, kMid, kCool, 0, 0, 1.0f, 0},
    {VANACORE_GFX_MOTE_GLINT, false, kStuck, kUp, 16, 7, 0.8f, 1.6f, 0.026f, 0.046f, 1, 0.45f, 0, 0, 0, 0, 0, kHot, kMid, 0, 0.3f, 0.7f, 0.5f},
};
constexpr Sort kLightnings[] = {
    {VANACORE_GFX_MOTE_ARC, false, kStuck, kOut, 320, 50, 0.7f, 1.5f, 0.045f, 0.080f, 2.6f, 0.3f, 0, 0, 0, 0, 0.75f, kMid, kMid, 0, 0, 0.50f, 0.5f},
    {VANACORE_GFX_MOTE_GLINT, false, kStuck, kTurned, 34, 10, 0.16f, 0.40f, 0.045f, 0.095f, 1, 0.25f, 0.3f, 0, 0, 0, 0, kHot, kMid, 0, 0.4f, 1.0f, 0.8f},
    {VANACORE_GFX_MOTE_GLINT, false, kFree, kAlong, 40, 12, 0.30f, 0.70f, 0.009f, 0.016f, 3, 0.05f, -0.4f, 0, 0.45f, 0.35f, 1.6f, kHot, kMid, 0, 0.3f, 1.0f, 0.5f},
};
constexpr Sort kWaters[] = {
    {VANACORE_GFX_MOTE_FLOW, false, kStuck, kDown, 420, 70, 1.8f, 3.2f, 0.042f, 0.075f, 4.2f, 0.25f, 0, 0, 0, 0, 0.52f, kHot, kMid, 0, 0, 0.46f, 0.12f},
    {VANACORE_GFX_MOTE_DROP, true, kDrip, kAlong, 70, 20, 1.2f, 2.2f, 0.011f, 0.021f, 1.7f, 0.55f, 0, 0, 0, 0, 5.0f, kHot, kMid, 0, 0, 1.0f, 0},
    {VANACORE_GFX_MOTE_DROP, true, kStuck, kUp, 160, 26, 1.6f, 3.4f, 0.007f, 0.016f, 1.15f, 0.3f, 0, -0.03f, 0, 0, 0, kHot, kMid, 0, 0, 0.95f, 0},
    {VANACORE_GFX_MOTE_GLINT, false, kStuck, kUp, 18, 7, 0.6f, 1.2f, 0.028f, 0.055f, 1, 0.45f, 0, 0, 0, 0, 0, kHot, kHot, 0, 0.3f, 0.9f, 0.3f},
};
constexpr Sort kLights[] = {
    {VANACORE_GFX_MOTE_RAY, false, kStuck, kUp, 340, 62, 2.2f, 4.0f, 0.050f, 0.090f, 6.2f, 0.3f, 0, 0, 0, 0, 0.12f, kMid, kMid, 0, 0, 0.56f, 0.45f},
    {VANACORE_GFX_MOTE_GLINT, false, kFree, kTurned, 110, 38, 1.6f, 3.2f, 0.012f, 0.028f, 1, 0.25f, -0.3f, 0.12f, 0.04f, 0.05f, 0, kHot, kMid, 0, 0.3f, 1.0f, 0.5f},
    {VANACORE_GFX_MOTE_GLINT, false, kStuck, kTurned, 24, 8, 0.7f, 1.4f, 0.060f, 0.110f, 1, 0.45f, 0, 0, 0, 0, 0, kHot, kHot, 0, 0.2f, 0.9f, 0.7f},
};
constexpr Sort kDarks[] = {
    {VANACORE_GFX_MOTE_PUFF, true, kFree, kTurned, 130, 44, 0.6f, 1.2f, 0.050f, 0.085f, 1, 0.2f, 0.7f, 0.26f, 0.08f, 0.04f, 0, kCool, kCool, 0.0f, 0.26f, 1.0f, 0},
    {VANACORE_GFX_MOTE_FLAME, true, kStuck, kUp, 340, 52, 1.5f, 2.8f, 0.065f, 0.110f, 4.4f, 0.25f, 0, 0, 0, 0, 0.46f, kCool, kCool, 0, 0, 0.5f, 0},
    {VANACORE_GFX_MOTE_FLAME, false, kStuck, kUp, 200, 34, 1.3f, 2.5f, 0.050f, 0.090f, 4.4f, 0.25f, 0, 0, 0, 0, 0.46f, kMid, kMid, 0, 0, 0.45f, 0.5f},
    {VANACORE_GFX_MOTE_GLINT, false, kFree, kTurned, 30, 12, 0.6f, 1.2f, 0.013f, 0.026f, 1, 0.2f, -0.4f, 0.30f, 0.14f, 0.08f, 0, kHot, kMid, 0, 0.3f, 1.0f, 0.5f},
};

template <int N>
constexpr Make make(Colour hot, Colour mid, Colour cool, const Sort (&sorts)[N], const Bands& bands = {}, int bolts = 0)
{
    return {{hot, mid, cool}, sorts, N, bands, bolts};
}
constexpr Make kMakes[kElements] = {
    make({1.0f, 0.86f, 0.45f}, {1.0f, 0.50f, 0.12f}, {0.90f, 0.13f, 0.03f}, kFires),
    make({0.88f, 0.97f, 1.0f}, {0.50f, 0.80f, 1.0f}, {0.22f, 0.50f, 0.95f}, kIces),
    make({0.88f, 1.0f, 0.86f}, {0.42f, 0.92f, 0.52f}, {0.14f, 0.62f, 0.38f}, kWinds, {6, VANACORE_GFX_TRAIL_BREEZE, 0.42f, 0.150f, 0.90f, 0.62f, 0.3f}),
    make({0.78f, 0.62f, 0.38f}, {0.47f, 0.38f, 0.28f}, {0.33f, 0.26f, 0.19f}, kEarths),
    make({0.95f, 0.92f, 1.0f}, {0.62f, 0.50f, 1.0f}, {0.34f, 0.20f, 0.95f}, kLightnings, {}, 16),
    make({0.80f, 0.94f, 1.0f}, {0.26f, 0.60f, 0.98f}, {0.08f, 0.30f, 0.85f}, kWaters, {3, VANACORE_GFX_TRAIL_STREAM, 0.27f, 0.060f, 0.90f, 0.62f, 0.2f}),
    make({1.0f, 0.98f, 0.88f}, {1.0f, 0.86f, 0.48f}, {0.95f, 0.62f, 0.22f}, kLights),
    make({0.86f, 0.56f, 1.0f}, {0.52f, 0.16f, 0.95f}, {0.06f, 0.02f, 0.10f}, kDarks),
};

// An element in a colour of the player's own
inline void recolour(Colour (&tone)[3], const Colour& own, bool dark)
{
    tone[kHot] = weaponparts::mix(own, {}, 0.62f), tone[kMid] = own;
    tone[kCool] = weaponparts::mix({0, 0, 0}, own, dark ? 0.08f : 0.55f);
}

} // namespace vanacore::weaponmotes
