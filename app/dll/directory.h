#pragma once
// The server directory (Add a server > Directory): res\server_directory.json, built into VanaCoreApp.dll as the RCDATA
// resource SERVER_DIRECTORY. What it says about a server (its host) also fills in what another launcher's install doesn't:
// whether its launcher signs in on its website, and that sign-in's button.

#include <string>
#include <vector>

namespace vcapp::directory {

// How a server is set up from its own launcher's install (setup.h, home_setup.cpp): where that is, what Pivot takes from it, and
// the addon the server's players need with VanaCore. Paths may have %APPDATA% and the like in them. `addon` "": it has none
struct Setup {
    std::wstring settings;         // the launcher's settings, a JSON file
    std::string key;               // the text in it that is the game's folder
    std::wstring folder;           // where the launcher puts the game unless it's told otherwise
    std::wstring launcher;         // the launcher itself, its .exe where its installer puts it
    std::wstring overlays;         // the Pivot overlays' folder, from the game's folder
    std::wstring overlay;          // the server's own overlay in it
    std::wstring updates;          // the launcher's list of that overlay's files (https; game_update.h), "": none to check with
    std::wstring realm;            // ... and where the server says which of its profiles it has (its meritProfile)
    std::wstring addon;            // the addon's name (its folder)
    std::wstring title;            // ... what the App calls it, after the server's name
    std::wstring package;          // ... its .vcaddon's address (https)
};

struct Listing {
    std::wstring name, host, version, link, icon; // icon: "res:NAME", or "" (initials)
    bool own = false;                             // its launcher installs its own client (else the retail install)
    std::wstring signin, button;                  // its website sign-in's origin ("" none), its button's label
    Setup setup;
};

// The listings, in the file's order (read the first time)
const std::vector<Listing>& list();
// The listing for the server at `host` (its login), else nullptr
const Listing* find(const std::wstring& host);
// The Sign In button's label for the server at `host`: its listing's, else "Sign In"
std::wstring button(const std::wstring& host);

} // namespace vcapp::directory
