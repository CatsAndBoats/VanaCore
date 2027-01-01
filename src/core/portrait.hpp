#pragma once

#include <cstdint>
#include <string>

#include "idlepose.hpp"

struct lua_State;

// A character alone in a picture, for an addon to draw in a window of its own (vana.world.portrait, docs\addons\18-widgets.md):
// what they wear and hold, seen from an angle of the addon's, nothing behind them, redrawn as the game draws them. The game's own
// draws of the model are told to the renderer (vanacore_gfx_portrait, src\gfx\d3d8_portrait.h), which makes them again into a
// texture. One of them idle is of a drawing of its own, standing whatever they do (idlepose.hpp), that goes nowhere else.
// modelcasters.cpp says whose model is being drawn and draws one that's out of view for it, weaponglow.cpp which piece of it.
// Direct3D 12 and 11. Nothing is hooked or drawn until one is asked for. Game thread.
namespace vanacore::portrait {

// vana.world.portrait(index, width, height, options) -> the texture, or nil and why there's none (yet)
int lua_portrait(lua_State* L);
// `owner`'s pictures gone (the addon unloaded)
void release(const std::string& owner);

// Any picture asked for
bool any();
// A model that a picture is to be drawn of now, in view or not
bool wants(std::uintptr_t model);
// Before the model is drawn, or anything is told of it: it's drawn idle for the pictures of it so (idlepose::Pose::draw's)
void stand_in(std::uintptr_t model, idlepose::Draw draw, std::int32_t* drawn);
// The model is about to be drawn, and has been
void drawing(std::uintptr_t model);
void drawn();
// Between the two: the mesh about to be drawn is of this piece (weaponparts.hpp's slots)
bool is_drawing();
void part(int slot);
// Each frame: the pictures no longer asked for, and those of characters that have gone, are let go
void on_frame();

} // namespace vanacore::portrait
