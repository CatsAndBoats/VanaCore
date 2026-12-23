#pragma once

#include <cstddef>

struct ImGuiWindow;

// VanaCore's own addons ("vanacore/...") draw in VanaCore's interface pixels, vana.ui.screen()'s, as their docs say; ImGui
// works in the game's (the back buffer's, as Ashita's). The two differ once the game's window is made bigger or smaller
// than it started at. While such an addon's Lua runs in ImGui's frame, ImGui's screen is the interface's size and the mouse
// is in its pixels, so an addon that lays its windows out by vana.ui.screen() or by io.DisplaySize gets the same places; what
// it drew (its windows, their popups and tooltips, and its drawing on the foreground and background lists) is then put
// on the game's pixels, from the screen's corner. Until 2026-12-13 a window was put at the addon's place as if in the
// game's pixels and only drawn smaller: with the window twice as wide as it started, whatever an addon kept at the right
// (VanaMaps' minimap, VanaRadio's song) was off the screen.
// Nothing is done while the two sizes are the same. Game thread.
namespace vanacore::ownspace {

// The game's pixels to an interface pixel, across and down (1, 1: the same)
struct View {
    float x = 1, y = 1;
};

// From gui::begin_frame, before the mouse is put to ImGui: the interface's size and the game's.
void begin_frame(float ui_w, float ui_h, float game_w, float game_h);
bool on();
View view();
// The size of the own addons' screen (the interface's), as begin_frame had it
View screen();

// `window` is one an own addon began (last frame's, or this one's once its addon is running): its place and its drawing
// are in the interface's pixels until the frame ends.
bool has(const ImGuiWindow* window);

// From layout::end_frame: the frame's own windows known; then (their scale applied) their drawing put on the game's pixels.
void end_frame();
void apply();

// While an own addon's Lua runs (addons.cpp call): ImGui in the interface's pixels.
class Scope {
public:
    explicit Scope(bool own);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    bool entered_;
    std::size_t mouse_ = 0; // mousespace::depth() before it
};

// Inside one, while VanaCore's C++ draws in the game's pixels for the addon (the HUD Manager's boxes and grid): ImGui as
// it is outside, the font at the size it has on the screen.
class Suspend {
public:
    Suspend();
    ~Suspend();
    Suspend(const Suspend&) = delete;
    Suspend& operator=(const Suspend&) = delete;

private:
    bool left_;
    std::size_t mouse_ = 0;
};

} // namespace vanacore::ownspace
