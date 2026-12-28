#pragma once

#include <vector>

#include "weaponparts.hpp"

// The ground under a footprint (footprints.cpp): the zone's own collision, read on a thread the first time prints are asked for in it.
namespace vanacore::footground {

using weaponparts::Vec;

// Each frame: the zone whose ground is wanted, 0 none
void update(int zone);

// A piece of a print: a triangle of the ground it lies on, cut to it, with its places on the print's picture
struct Cut {
    Vec at[3];
    float u[3] = {}, v[3] = {};
};
// A square on the ground: its middle, the way its picture's top points and its right (both level and 1 long), and half its side
struct Square {
    Vec middle, ahead, right;
    float half = 0;
};
// The square laid on the ground under it, near where its middle is: over slopes and steps, and cut off at an edge. Level, at its middle,
// where no ground is known. Its middle's height becomes the ground's
void lay(Square& square, std::vector<Cut>& out);

} // namespace vanacore::footground
