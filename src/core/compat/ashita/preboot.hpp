#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

// [preboot]: plugins loaded before the game's own code (FFXiMain.dll) is, for those that change it before any of it runs.
// They're what Ashita calls POL plugins ([ashita.polplugins], polplugins\<name>.dll: an IPolPlugin from
// expCreatePolPlugin), and the same DLL works in both. Loaded once at start, from plugins\preboot, and never unloaded: the
// game may be running code of theirs. Game thread only, but for load_all.
namespace vanacore::ashita::preboot {

// Every plugin `ini`'s [preboot] has switched on (name=1), given [preboot.args]'s name=<args>, from `install_dir` (VanaCore's
// folder, no trailing backslash). Before the game starts.
void load_all(const std::wstring& install_dir, const std::wstring& ini);

// As host.hpp's of the same names, for these plugins. on_scene is asked for only while wants_scenes.
bool on_command(const std::string& line, int mode, bool injected, std::string& by);
void on_present(const RECT* source, const RECT* dest, HWND window, const RGNDATA* dirty);
bool wants_scenes();
void on_scene(bool begin, bool on_back_buffer);
void on_event(const char* event, const void* data, uint32_t size);
// The game is closing: each one's Release. Their DLLs stay loaded.
void shutdown();

// The game's item table where a plugin has moved it to make the bags bigger (its export expGetItemTable), with the rows it
// gives each bag, row 0 included; null while none has, and the game's own table is the one in use.
void* item_table(uint32_t& rows);

} // namespace vanacore::ashita::preboot
