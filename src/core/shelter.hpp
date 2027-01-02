#pragma once

#include <cstdint>
#include <vector>

#include "zonefloor.hpp"
#include "zonemesh.hpp"

// Where a zone is open to the sky, and where something is over it: the roofs that keep the settling snow, the falling snow and the
// rain out (gfx: d3d8_rain.h, gfx_d3d12_snow_hlsl.h snow_open). One grid over the whole zone, laid once on the reading thread from
// all of its geometry, so the answer is the same from wherever it is looked at. Until 2026-12-23 the renderer cast each cell
// itself, on a map that went about with the camera: past the map everything was open sky, a zone of over 400 thousand triangles
// (76 of them) lost the roofs past those, a ceiling less than two yalms over what is under it was none, and a gap between a
// ceiling's edge and its wall let the snow in along it - in caves, halls and doorways, coming and going as one walked.
//
// The zone's water is in it too, for the settling snow alone, which lies on none: most of the game's rivers and ponds are painted on
// the ground (West Ronfaure's, its ron_riv texture on a bed the player wades on), which no draw of the game's tells from its banks, so
// with VanaCore's own water off the snow lay over the whole of a river. The collision tells it: the floors that splash.
// Where it has none under a river or a pond, as no one walks there, the ground's own paint does (zonemesh::Paint).
// No Windows calls: it can be tested apart from the game.
namespace vanacore::shelter {

constexpr std::int16_t kSky = INT16_MAX; // a cell with nothing over it
constexpr float kUnits = 32.0f;          // a height's steps to the yalm

struct Grid {
    // each cell's height (the world's y, down, in 1 / kUnits yalms) from which on down everything is sheltered - just under the
    // topmost surface there - or kSky; nx by nz, from the corner lo (x, z), `cell` yalms a side. Off the grid is open sky. An odd
    // height is water's under the open sky: from it on down no snow lies, and the rain falls as anywhere
    std::vector<std::int16_t> y;
    // how level the drawn surface is round each two by two of those cells (shelter_slope.h), for the settling snow: 1 upright to 255
    // level, 0 nothing drawn; (nx + 1) / 2 by (nz + 1) / 2
    std::vector<std::uint8_t> slope;
    unsigned nx = 0, nz = 0;
    float lo[2] = {0, 0}, cell = 0;
    unsigned roofed = 0, wet = 0; // how many have a roof, and how many water (for the log)
};

// The zone's grid from its meshes and its collision (read_floors with its walls); from the collision alone where the meshes
// couldn't be read, from the meshes alone with no collision. `rooms`: the meshes are a house's or a shop's rooms
// (zonemesh::sub_areas), where no snow lies on anything, the rafters and the ceiling itself included. False with nothing to lay it
// from.
bool build(const zonemesh::Mesh& mesh, const zonefloor::Floors& collision, bool rooms, Grid& out);

} // namespace vanacore::shelter
