#pragma once

struct lua_State;

// vana.sort (docs/addons/19-sorting.md): the order of the game's own lists, set by an addon (sortorder.hpp).
namespace vanacore::lua_sort {

// vana.sort put into the vana table at the top of the stack
void open(lua_State* L);

} // namespace vanacore::lua_sort
