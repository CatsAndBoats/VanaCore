#pragma once

#include "occlusion.hpp"

// [graphics] drawdistance, drawdistance.mobs and fog: how far the game draws the zone and the
// characters in it, and where its fog lies (what the VanaView and drawdistance plugins did for Ashita).

namespace vanacore::distance {

enum class Fog {
    Distance, // the game's fog, pushed out with a farther draw distance as the game does it (the default)
    Game,     // the fog where the game's own draw distance puts it, while ours draws farther
    Custom,   // fog.start to fog.end, everywhere
};

// What a multiplier from before the rings comes to in yalms, times each: about how far the game draws most zones (252; 302 in
// Tahrongi Canyon), and the pieces with their own distance (50 or 200 for most)
constexpr float kRingScenery = 250.0f, kRingObjects = 100.0f;

struct Settings {
    float world = 0.0f;   // drawdistance: how far the zone is drawn, in yalms (distance_rings.h); 0 goes by scenery
    float scenery = 0.0f; // the zone's draw distance multiplier (the boats', 1x); 0 the game's own
    float mobs = 0.0f;    // drawdistance.mobs: the characters' (players, NPCs, monsters); 0 the game's own
    float objects = 0.0f; // drawdistance.objects: how far the pieces with their own distance (trees, rocks, props) are
                          // drawn, in yalms, up to the zone's; 0 the game's own (each one's, by the square root of scenery)
    float effects = 0.0f; // drawdistance.effects: how far the zone's effects (fountains, smoke) play, times each one's own
                          // distance; 0 (or 1) the game's own
    float lamps = 0.0f;   // drawdistance.lamps: how far the effects that fade by their distance (lamps' flames) show and
                          // play, in yalms; 0 (or under their own) the game's own
    bool target_drawn = false; // drawdistance.target=drawn: characters targeted as far as they're drawn, not the game's own
    bool full = false;    // drawdistance.full: with scenery above 1, the zone drawn past the game's view lists too
    bool fill = false;    // drawdistance.fill: with scenery above 1, the lists and the big pieces they leave out
    bool large_off = true; // drawdistance.large_off: Al'Taieu (no view lists; distance.cpp kLargeZones) drawn at the game's
                           // own scenery distance, its fog left as drawdistance puts it
    Fog fog = Fog::Distance;
    float fog_start = 0.0f; // fog=custom: where the fog starts and where it's whole
    float fog_end = 0.0f;
    occlusion::Settings occl; // occl, occl.near, occl.frames, occl.margin: pieces hidden behind what's drawn left out
};

// On the game's thread, each frame: finds the game's draw distance and fog the first time they're
// wanted (once FFXiMain.dll is there), and keeps them as `settings` says.
void apply(const Settings& settings);

// The zone's pieces from above, for the Debug window's Draw distance tab (distance_view.h)
struct RingView {
    static constexpr int kSquares = 72; // the map's, each way
    enum Piece : char { None, Outside, LeftOut, World, Object }; // (where several share a square, the last of them shows)
    bool ready = false;
    float own = 0.0f, world = 0.0f, objects = 0.0f; // yalms: the zone's own distance, the two rings (objects 0: each one's own)
    float eye[3] = {};      // the camera, as the game draws (x, height, z)
    float farthest = 0.0f;  // the farthest piece
    int count[2][3] = {};   // the zone's and its objects': drawn as far as the rings go, left out inside them, outside
    char map[kSquares * kSquares] = {}; // a Piece each, north up, `range` yalms from the middle to an edge
};

// The last look, taken as the game draws while this is asked for; nullptr with none in the last second
const RingView* ring_view(float range);

} // namespace vanacore::distance
