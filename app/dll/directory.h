#pragma once
// The server directory (Add a server > Directory): res\server_directory.json, built into VanaCoreApp.dll as the RCDATA
// resource SERVER_DIRECTORY. What it says about a server (its host) also fills in what another launcher's install doesn't:
// whether its launcher signs in on its website, and that sign-in's button.

#include <string>
#include <vector>

namespace vcapp::directory {

struct Listing {
    std::wstring name, host, version, link, icon; // icon: "res:NAME", or "" (initials)
    bool own = false;                             // its launcher installs its own client (else the retail install)
    std::wstring signin, button;                  // its website sign-in's origin ("" none), its button's label
};

// The listings, in the file's order (read the first time)
const std::vector<Listing>& list();
// The listing for the server at `host` (its login), else nullptr
const Listing* find(const std::wstring& host);
// The Sign In button's label for the server at `host`: its listing's, else "Sign In"
std::wstring button(const std::wstring& host);

} // namespace vcapp::directory
