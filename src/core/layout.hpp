#pragma once

#include <set>
#include <string>
#include <vector>

#include "objectscale.hpp"

struct ImGuiWindow;

// Addons' and plugins' ImGui windows moved and scaled from outside them (the vana window's Addons > Layout, vana.layout). Every
// addon and plugin draws in VanaCore's one ImGui context, and each top-level Begin and End goes through VanaCore (lua_imgui.cpp
// for addons, compat/ashita/gui.cpp for plugins), so a window's place and scale can be changed without its addon knowing.
//
// A window is known by its ImGui name ("Party Finder", "##pf_mini"). What's set for it is kept in config\layout.json:
//   - a window ImGui places (its addon at most gives a first place): put where it was set each time it appears, and where
//     it's dragged to after that is kept
//   - a window its addon places itself every frame: moved by an offset from where its addon puts it (it still follows what
//     it's anchored to). An addon that reads back where its window went and keeps that has taken the move as its own: the
//     offset goes.
//   - its scale: the window drawn bigger or smaller from its top-left corner, everything in it (text, pictures, what its
//     addon draws itself), with its child windows, its popups and a tooltip over it, and what it draws on ImGui's
//     foreground and background lists between its Begin and End. The addon lays it out at its own size; only the drawing
//     is scaled, and the mouse over it is taken back into its own pixels, so clicks and drags land where they're drawn.
//   - a window its addon puts beside another of its windows, or opens from it, is drawn beside that one as it's drawn, at its
//     scale (layout_attach.h).
//   - a list or menu of one of VanaCore's own addons opens where its addon puts it: a place set for it isn't used
// Game thread.
namespace vanacore::layout {

// Once, from VanaCoreInstall, before gui::install: the layout file read, config\layout.json or, for a game started with an
// account's `settings` file (vanacore.<id>.ini), the account's own copy of it, config\layout.<id>.json (layout_own.h).
void install(const wchar_t* install_dir, const wchar_t* settings);
// That file, and ImGui's (config\imgui.ini or config\imgui.<id>.ini), full paths; "" before install.
const std::wstring& file();
const std::wstring& imgui_file();

// [addons] windows.scale, 0.25 to 4 (the HUD Manager's Addon Scale): every addon's and plugin's windows and on-screen
// objects drawn that much bigger or smaller, on top of each one's own scale (Window::scale stays its own). Not the vana
// addon's, which have their Window scale. Made bigger, a window grows no bigger than the screen, and one at the right or
// bottom edge grows in from it: only as it's drawn, so at 1 everything is where it was. What covers the screen stays as it is.
// reload: from the settings file, at the start and when it changes; set_addon_scale: for now (its slider as it's dragged).
void reload(const wchar_t* ini);
float addon_scale();
void set_addon_scale(float scale);

// [addons] layout.account=1 (reload): what's set for the windows and the text and shapes, and where the player moves them, is
// the account's own, in its settings file, not in config\layout.json (layout_account.h).
bool account();
// The player ran a command of an addon's or plugin's: what moves in the next few seconds, they moved.
void player_moves();
// Addon or plugin `owner` ("windower/bars") has unloaded, and the game is ending (from its thread): what the player moved
// last is kept.
void unloaded(const std::string& owner);
void shutdown();

// Around ImGui::NewFrame (gui.cpp): the mouse at (x, y), over a scaled window as the last frame drew it, put into that
// window's own pixels for ImGui; then the window ImGui takes as under the mouse made the one drawn there.
void before_new_frame(float& x, float& y);
void after_new_frame();
// A mouse message's point (gui::on_mouse, between frames), put into a scaled window's own pixels as before_new_frame
// puts the frame's: a press there is ImGui's at the place it's drawn, not where it would be unscaled.
void mouse_at(float& x, float& y);

// A press's point (the game's pixels) as Ashita addon `owner` is told of it: over a menu or list of its that's drawn with the
// scaled window it was opened from (layout_attach.h), put into that menu's own pixels. XIHQ takes the clicks in its menus so.
void mouse_for(const std::string& owner, int& x, int& y);

// Around a call into an addon: how much is on ImGui's foreground list (-1: nothing to note), and after it, whose what came on
// is. What it draws there for a gamepad, over a window of its own drawn scaled, is put where that is drawn (layout_pad.h).
int drawn_over_all();
void drew_over_all(const std::string& owner, int from);

// Around ImGui::Begin(name) for an addon or plugin, `owner` who it is ("ashita/partyfinder", "vanacore/keybinds",
// "plugin/minimap"): its place before; after, what it draws from there on noted (for its scale). And before its End.
// before_begin returns ImGui window flags to add to its addon's for this Begin: a locked window's NoMove and NoResize, one
// with no pointer events' NoInputs (set_flags).
int before_begin(const char* name, const std::string& owner);
void after_begin();
// Around the ImGui::Begin of one of VanaCore's own windows its C++ draws ("VanaCore stats"): the display's pixels it shows
// are what ImGui clips it to, the same as for an addon's (a window drawn smaller than it is laid out would be cut off).
// clip_begin also has the mouse in its pixels (mousespace.hpp), until own_end, before its End.
void clip_begin(const char* name);
void clip_end();
void own_end();
void before_end();
// An addon's SetWindowPos for window `name` (nullptr: the one it's in) with ImGui's `cond`: where to put it instead (moved
// by the window's offset).
void window_pos(const char* name, float& x, float& y, int cond);

// Each frame, from gui::end_frame before ImGui ends it: scaled windows' drawing scaled, what was drawn noted, a window
// dragged kept, the Layout tab's outline drawn, layout.json written a second after a change.
void end_frame();

// The rectangle (x0, y0)-(x1, y1) of `window`, in its own pixels, as it's drawn (scaled with the window it's part of).
void visual_rect(const ImGuiWindow* window, float& x0, float& y0, float& x1, float& y1);

// The second screen (gui.cpp, [client] imgui.viewports=1): its viewport's id, and the addon windows assigned to it. An
// assigned window lives on the second screen, free of its addon's per-frame placement and of the layout layer; every other
// window is pinned to the game's viewport always, so dragging never detaches one.
bool detached_window(const ImGuiWindow* window);
bool viewports_before_begin(const char* name, ImGuiWindow* first);
void screen_viewport(unsigned int id);
unsigned int screen_viewport();
void screen_set(const char* name, bool on);
bool screen_is(const char* name);
const std::set<std::string>& screen_names();
// The bottom of the second screen's bar (units): panels are kept below it.
void screen_bar(float height);
// A panel's place on the second screen (global ImGui units): where it was last at home there.
void screen_remember_pos(const char* name, float x, float y);
bool screen_pos_of(const std::string& name, float& x, float& y);
// False: `name` is a second screen panel and (x, y) is off the screen (an addon pinning its window over the game).
bool screen_allows_pos(const char* name, float x, float y);
// Where a window of the game's viewport last rested (not counting a drag in progress): moving it back puts it there.
bool last_main_pos(const std::string& name, float& x, float& y);
void main_remember_pos(const char* name, float x, float y);
// The viewport of the window being drawn (ImGuiViewport*), or nullptr outside one: an addon's foreground/background
// draw lists go to it, so what it draws over its window stays in the window's viewport (Ashita's own default is the game's).
void* current_viewport();

// What `owner` ("ashita/fancychat") draws outside ImGui at (x, y), in its windows' own pixels (its D3DX sprites:
// gdifonts' text and rectangles, laid over its window): when that's inside one of its windows drawn scaled (the smallest,
// if more), it's drawn scaled with it, at offset + place * scale, as all the window's ImGui drawing is. False: as it is.
bool drawing_scale(const std::string& owner, float x, float y, float& offset_x, float& offset_y, float& scale);

// ---- On-screen objects ----------------------------------------------------------------------------------
// What an addon or plugin draws without an ImGui window (Ashita's fonts and primitives: equipmon's ammo text, a bar's
// rectangles) is one "window" here for each addon: "Text and shapes##objects/ashita/equipmon", its place the top-left corner
// of everything it has on the screen. Its X and Y move all of it by an offset; its scale draws each thing it has on the
// screen bigger or smaller where it is (objectscale.hpp). Kept in config\layout.json like the others.
struct ObjectGroup {
    std::string name;  // as above; the key in layout.json
    std::string owner; // "ashita/equipmon", "plugin/minimap"
    std::vector<objectscale::Item> items; // what the owner has on the screen, where it put it
    bool rest = false; // what a plugin with parts of its own drew in none of them (XIUI+'s cursor): no addon scale
    // All of a Windower addon's that is in parts (Bars: "Text and shapes##objects/windower/bars"), each part a group of its
    // own besides ("HP##objects/windower/bars/hp") with its objects as this one has them drawn: its place and scale are
    // all the parts' together, and a part's are on top.
    bool whole = false;
};
// Once a frame, with every owner's objects drawn in it: where each is to be drawn (in the same order), and the
// windows() list has them as shown. `source` says whose objects they are (0 Ashita's fonts and primitives with plugins'
// drawing, 1 Windower addons' text and shapes, 2 the parts of those that have them: ui.cpp's): a call replaces only that source's.
std::vector<objectscale::Placed> objects(std::vector<ObjectGroup> groups, int source = 0);

struct Window {
    std::string name;   // ImGui's, with any ## part
    std::string owner;  // as before_begin had it ("" if it hasn't been seen since the game started)
    float x = 0, y = 0; // its top-left corner, in the game's pixels, ImGui's (where it was last, if it isn't shown)
    float w = 0, h = 0; // as it's drawn (its scale with it)
    float scale = 1;     // set here (the addon scale isn't in it, but is in w and h)
    float shift_x = 0, shift_y = 0; // text and shapes: how far x, y is from its corner where its addon and its offset have it (at the screen's edge)
    bool shown = false;  // drawn in the last frame
    bool pinned = false; // its addon places it every frame
    bool saved = false;  // layout.json has it
    bool locked = false;     // set_flags: it can't be dragged or resized
    bool no_pointer = false; // set_flags: the mouse goes through it
    bool whole = false;      // ObjectGroup::whole: it has no box of its own, its parts do
};

// Every window drawn in the last frame, then each layout.json has that isn't.
std::vector<Window> windows();
// Window `name` moved to (x, y), in the game's pixels, and/or scaled (a null pointer: that one as it is). The move happens at its next Begin.
void set(const std::string& name, const float* x, const float* y, const float* scale);
// Window `name` locked (the mouse can't drag or resize it; its addon, Addons > Layout and the HUD Manager still move it)
// and/or with no pointer events (the mouse goes through it and its child windows, to what's under it: the game, another
// window), a null pointer: that one as it is. Kept in config\layout.json; ImGui windows only (not text and shapes).
void set_flags(const std::string& name, const bool* locked, const bool* no_pointer);
// Forgets what's set for window `name`: its scale goes back to 1; a window its addon places goes back there, another
// stays where it is. Its lock and no pointer events stay.
void reset(const std::string& name);
// Window `name` outlined on the screen for this frame and the next (call it each frame).
void highlight(const std::string& name);

// Each frame, from gui::begin_frame: ImGui works in the game's pixels, and the windows VanaCore's C++ draws (/vana stats'
// and graph's) are drawn at `scale` (the game's pixels to an interface pixel), so they keep their size in the
// interface's pixels. Its addons' ("vanacore/...") are laid out in the interface's pixels whole (ownspace.hpp).
void set_own_scale(float scale);
// ... and the interface's size, which is the own addons' screen, with the game's, from ownspace::begin_frame. When it isn't
// what it was (the game's window made bigger or smaller) their windows go where they were on the old one: one at the right
// edge stays there. Not while the window is too small to be in use (minimized).
void own_screen(float w, float h, float game_w, float game_h);

// Who begins window `name` (ImGui's, with any ## part), as before_begin had it ("ashita/fancychat"): "" for one no addon
// or plugin has begun (VanaCore's own its C++ draws, "VanaCore stats").
std::string owner_of(const std::string& name);

} // namespace vanacore::layout
