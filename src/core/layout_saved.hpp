#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

// Where an addon's or plugin's window, or its text and shapes, is on the screen, as the account's settings file keeps it
// ([addons] layout.account=1; layout_account.h). One key each in [addons.layout]:
//   3=1200,80,300,42,2560,1440,1,0,0,0,0,t|0:1204:84 65536:1200:80|windower/bars|HP##objects/windower/bars/hp
// The numbers: its corner and size as drawn, the screen those are for, its scale, how far from its addon's own place it is,
// an ImGui window's own size (0: its addon's or ImGui's to choose), and its flags (t text and shapes, l locked, n no pointer
// events, f it goes about by itself). Then the pieces it's known by (Ref), who draws it, and its name.
namespace vanacore::layout::saved {

// One piece of an addon's text and shapes, and where it is on the screen: the group's outline changes as pieces of it show
// and hide, so the group is put back by its pieces. `key` is the same at every start: its kind, and which one it is of those
// its addon made, in the order it made them.
struct Ref {
    std::uint32_t key = 0;
    float x = 0, y = 0;
};
constexpr std::size_t kRefs = 16; // the most kept of a group

struct Place {
    std::string owner;
    float x = 0, y = 0, w = 0, h = 0;    // as drawn, in the game's pixels
    float screen_w = 0, screen_h = 0;    // ... of a screen this big
    float scale = 1;
    float dx = 0, dy = 0;                // from where its addon has it
    float size_w = 0, size_h = 0;        // an ImGui window's own size, one the player can change
    bool objects = false, locked = false, no_pointer = false;
    bool follows = false;                // its addon moves it about (a window at the target): kept by dx, dy, not x, y
    std::vector<Ref> refs;
    int id = 0;                          // its key in the file (0: none yet)
};
using Places = std::map<std::string, Place>; // by name

std::string encode(const std::string& name, const Place& place); // plain ASCII, with nothing an ini file reads as its own
bool decode(const std::string& text, std::string& name, Place& place);

// The same place on a screen of another size: a share of the room it has there, so one at the right edge stays at it
Place fit(const Place& place, float screen_w, float screen_h);

// How far the pieces in both went from `from` to `to`: what most of them did (one its addon moves about by itself doesn't
// count). False: none is in both.
bool moved(const std::vector<Ref>& from, const std::vector<Ref>& to, float& dx, float& dy);

// [addons.layout] of the settings file, and the places `names` of it written (one `places` hasn't: its key taken out),
// each given a key if it has none
void load(const std::wstring& ini, Places& places);
bool store(const std::wstring& ini, Places& places, const std::map<std::string, int>& names);

} // namespace vanacore::layout::saved
