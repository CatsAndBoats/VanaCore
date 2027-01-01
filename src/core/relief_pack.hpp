#pragma once

#include <string>

// Stone Relief's own textures ([graphics] relief=1). They don't ship with VanaCore: VanaStore's Downloads page fetches
// them from R2 into textures\stone-relief\*.zip (/store downloads, which /vana opens when Stone Relief is turned on
// without them: addons\vanacore\vana\relief.lua). Unpacked into cache\stone-relief at a start with relief on, or as it's turned
// on while the game runs, and again whenever the zips change; then that folder is a texture pack ahead of any in [graphics]
// textures while relief is on, so its remade paving is the one drawn (graphics_relief.h).
namespace vanacore::relief_pack {

// The folder to add as a texture pack, its zips unpacked into it first when they changed. Empty when VanaCore has no
// zips, or they couldn't be unpacked (logged).
std::wstring folder(const std::wstring& vanacore_dir);

// The same on a thread, for a game that's running: take() is true once when it's done, with the folder (or empty). Nothing
// while one is under way.
void start(const std::wstring& vanacore_dir);
bool take(std::wstring& found);

// The zips now: "none", "unread", "reading" (start's thread), "changed" (not the ones read) or "ready".
const char* state(const std::wstring& vanacore_dir);

} // namespace vanacore::relief_pack
