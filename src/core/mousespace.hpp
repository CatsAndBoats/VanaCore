#pragma once

#include <cstddef>

#include <imgui.h>

// ImGui's mouse, in the pixels of whoever is asking. ImGui has one mouse for the whole frame, but a window drawn at a scale
// (layout.cpp), and one of VanaCore's own addons' (ownspace.hpp), is laid out in pixels of its own. ImGui is given the mouse in
// those of the window it's over, for its own search and drags; then, as the frame is made, each window has it in its own
// between its Begin and End, and what runs outside any window has it where it is on the screen.
// Until 2026-12-23 the whole frame had it in the pixels of the scaled window under it: an addon that draws its own pointer
// (XIHQ) drew it off to the side of where it was, over a window scaled down.
// Game thread, in ImGui's frame.
namespace vanacore::mousespace {

// From the game's pixels to a window's own: p * scale + shift
struct Space {
    ImVec2 scale{1, 1};
    ImVec2 shift{0, 0};
    bool given = false; // the ones ImGui was given it in at NewFrame: as it has it, whatever has moved since
};

// After ImGui::NewFrame. `split`: some window has pixels of its own, else nothing here does anything this frame. `at`: where
// the mouse ImGui has is on the screen (the game's pixels).
void begin_frame(bool split, ImVec2 at);
// Before ImGui::EndFrame: the mouse as it had it at NewFrame.
void end_frame();

// The mouse in `space` until leave_to(what depth() was before).
void enter(const Space& space);
std::size_t depth();
void leave_to(std::size_t depth);

// Where the mouse is on the screen, as begin_frame had it
ImVec2 on_screen();

} // namespace vanacore::mousespace
