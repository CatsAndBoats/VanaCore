#pragma once

#include <string>

// [addons] hide.cutscenes=1: addons' and plugins' drawing (their ImGui windows, text, pictures, what they draw on the device
// themselves) left out while a cutscene plays. A cutscene is an event whose script has taken the camera from the player (the
// game's event opcode 0x46), not any talk with an NPC, which is an event too but leaves the camera and the interface alone.
// The addons run on meanwhile. Game thread.
namespace vanacore::cutscene {

void reload(const wchar_t* ini);

// Once a frame, before the addons draw: whether a cutscene plays now. `ini` is read the first time.
void on_frame(const wchar_t* ini);

// Addons are left out now: the setting is on and a cutscene plays, or ended under half a second ago
bool hiding();

// ... and `owner` ("ashita/xiui", "plugin/minimap", or an addon's name alone) is one of them: not /vana and the loading
// screen, nor one whose Keep visible during cutscene is on ([addons] cutscene.addon.<name>, cutscene.plugin.<name>; on for
// fancychat and Balloon while unset, off for the others).
bool hides(const std::string& owner);

// Around a call in which `owner` may draw: while it's hidden, what it draws on ImGui's background and foreground lists isn't
// shown, and its draws on the game's screen are dropped (overlay.cpp asks drops()).
class Muted {
public:
    explicit Muted(const std::string& owner);
    ~Muted();
    Muted(const Muted&) = delete;
    Muted& operator=(const Muted&) = delete;

private:
    bool on_ = false;
    bool lists_ = false;   // ImGui's frame was open: the two lists are marked
    int first_[2] = {};    // each list's first draw command since
};

// Whether the draw being made on `device` is a hidden addon's on the game's screen, as `on_screen` tells: it isn't made. One
// into a texture of the addon's own is, so what it keeps there is right when it's shown again.
bool drops(void* device, bool (*on_screen)(void* device));

} // namespace vanacore::cutscene
