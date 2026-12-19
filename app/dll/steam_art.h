#pragma once
// The App's pictures in a Steam library: a shortcut the player made there ("Add a Non-Steam Game") to VanaCoreApp.exe or
// VanaCore.exe gets its cover, wide picture, header and logo (res\steam, by res\make_steam.py). Its icon is the exe's own.

#include <string>

namespace vcapp::steam_art {

// Looks, on a thread of its own, for shortcuts to the exes in the App's folder `dir` and gives each its pictures, once: a
// picture that's there already is left alone, and one the player takes away stays away. Steam's own files are only read.
// Without Steam, or without a shortcut, nothing happens; nothing is ever said.
void start(const std::wstring& dir);

// The same at once, for Steam's folder `steam`
void give(const std::wstring& steam, const std::wstring& dir);

} // namespace vcapp::steam_art
