#pragma once

#include <vector>

#include "footground.hpp"
#include "weaponparts.hpp"

// What rises from a footprint (footprints.cpp): flames, ice, lightning, splashes, flowers, stars, smoke. Each is worked out afresh from the
// print's age and its own number, so nothing of it is kept but the pieces laid on the ground: water's rings, and the flowers.
namespace vanacore::footmotes {

enum Effect { kNone, kFire, kIce, kLightning, kWater, kFlowers, kStars, kSmoke, kEffects };
constexpr const char* kNames[kEffects] = {"none", "fire", "ice", "lightning", "water", "flowers", "stars", "smoke"};

struct Laid { // a ring or a flower on the ground, as large as it gets
    std::vector<footground::Cut> cuts;
    double after = 0; // seconds after the step
    float shade = 1;
};
struct Print {
    footground::Square square;
    std::vector<footground::Cut> cuts;
    std::vector<Laid> laid;
    weaponparts::Colour colour;
    double born = 0, stepped = 0, ends = 0; // stepped: when it was last trodden on, for what a step throws up
    float strength = 1;
    int side = 0, picture = 0, effect = kNone;
    unsigned seed = 0;
    bool paint = false;
};

// One triangle of a picture on the ground, onto the renderer's list
void triangle(const footground::Cut& cut, std::uint32_t ink, int picture, float glow, std::vector<float>& out);
// What there is of the print's effect now, `much` of it (0 to 1), given `sofar` motes this frame; how many more. What's laid on the
// ground goes onto the list, the rest waits for send()
int show(Print& print, double now, float much, int sofar, std::vector<float>& out);
void send();

} // namespace vanacore::footmotes
