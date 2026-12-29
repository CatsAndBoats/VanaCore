#pragma once

// [client] retail.steam: Steam's overlay (Shift+Tab) in the game, and Steam counting the game as played, for retail started
// through Steam. Steam puts its overlay in the program it starts (VanaCore.exe, a console program it follows no further) and
// counts playtime while that runs, so without this the overlay never reaches the game and Steam's count stops as soon as
// VanaCore.exe exits. Both have to be in the game's process before its Direct3D device exists: Steam's own
// GameOverlayRenderer.dll, which hooks devices and swap chains as they're made, and a connection to Steam through its
// steamclient.dll, which is what makes Steam count the process. Nothing of Steam's ships with VanaCore: both come from
// Steam's folder (HKCU\Software\Valve\Steam, SteamPath).
namespace vanacore::steam {

// At the game's Direct3DCreate8 (overlay.cpp, direct3d_create), once, on the game's thread and outside the loader lock.
// Retail only. [client] retail.steam in `ini` (the game's copy of the settings file): unset, when Steam started the game
// (SteamGameId in the environment, which VanaCore.exe hands on, through its administrator start too); 1 always (a game
// started outside Steam, counted as FINAL FANTASY XI's Steam edition, 230330, where Steam gave no id); 0 never. Anything
// missing (Steam not installed, not running, nobody signed in) is one line in the log, and the game carries on.
// Under Proton nothing is done, whatever the setting: the Linux Steam started the game and follows it already.
void start(const wchar_t* ini);

} // namespace vanacore::steam
