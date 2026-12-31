#pragma once

struct lua_State;

// vana.config.set_all, and vana.config.hold and vana.config.release (ini.hpp's hold and release), put into the table on the
// top of the stack (vana.config's, lua_api.cpp's open):
//   set_all(list)              -> true if written. config.set of each { section, key, value } of `list` in one write of the
//                                 settings (value nil: taken out). A preset is some 1,400 keys: a write each took 14 to 20
//                                 seconds, the game frozen meanwhile
//   hold(section, key, value)  -> true if held. The key set in the game's copy of the settings alone (value nil: taken out,
//                                 the default), and kept there: config.set then writes it to the copy alone too, never to
//                                 the settings file, until release
//   release()                  -> how many keys were held. Each put back as the settings file has it
// vana\zonelight.lua holds a zone's own lighting with them.
namespace vanacore::lua_confighold {

void add(lua_State* L);

} // namespace vanacore::lua_confighold
