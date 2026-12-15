#include "gameontop.hpp"

#include <windows.h>

#include <cmath>
#include <cstring>
#include <vector>

#include "gui.hpp"
#include "log.hpp"
#include "outline.hpp"
#include "pluginapi.hpp"
#include "raise.hpp"
#include "ui.hpp"
#include "uispace.hpp"

namespace vanacore::gameontop {
namespace {

// fancychat's windows (ChatBG, ChatTabs and the second chat's, InputBar), then those of the addons that ask
// (vana.ui.game_on_top) and the plugins', as the last ImGui frame drew them, in the interface's units: a game window drawn
// over one goes on top. fancy: fancychat's. As many as there are: a HUD addon has more than 16 windows (YunaUI's bars,
// lists, chats and map), and a fixed 16 left out those made last, its minimap among them, so the main menu stayed under it
// (reported 2026-12-15).
struct Area {
    int rect[4];
    bool fancy;
};
std::vector<Area> g_over;
// VanaCore's own windows (/vana, the HUD Manager), the same way: a game window that meets one stays under it, as they're
// over every addon's window
std::vector<Area> g_own;

constexpr int kSaid = 16;
short g_said[kSaid][4] = {}; // the windows raised so far, logged (the first 16 places)
int g_said_count = 0;

// `r` (the game's pixels) in the interface's units, `width` x `height` the game's screen; false if they can't be told
bool units_of(const RECT& r, unsigned width, unsigned height, int* out)
{
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    if (!uispace::to_units(static_cast<float>(r.left), static_cast<float>(r.top), width, height, x0, y0) ||
        !uispace::to_units(static_cast<float>(r.right), static_cast<float>(r.bottom), width, height, x1, y1))
        return false;
    out[0] = static_cast<int>(std::floor(x0)), out[1] = static_cast<int>(std::floor(y0));
    out[2] = static_cast<int>(std::ceil(x1)), out[3] = static_cast<int>(std::ceil(y1));
    return true;
}

// `windows` (the game's pixels) into `out`, in the interface's units
void add(const std::vector<RECT>& windows, bool fancy, std::vector<Area>& out)
{
    unsigned width = 0, height = 0;
    ui::game_screen(width, height);
    for (const RECT& r : windows)
        if (Area area{{}, fancy}; units_of(r, width, height, area.rect))
            out.push_back(area);
}

bool meets(const short* a, const int* b) { return a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3]; }

} // namespace

void find(bool enabled)
{
    g_over.clear();
    g_own.clear();
    if (!enabled)
        return;
    // the HUD Manager's boxes are up: the game's windows stay where the game drew them. A window laid over everything went
    // over its own box too (an open HP gauge, the Spell info box beside the Magic list: the box the size of the window, so
    // none showed, reported 2026-10-31 with YunaUI's vana.ui.game_on_top)
    if (outline::showing())
        return;
    static std::vector<RECT> windows;
    windows.clear();
    gui::shown_windows("FancyChat_Chat", windows); // FancyChat_ChatBG_<name>, ChatTabs_, ChatBG2_, ChatTabs2_
    gui::shown_windows("FancyChat_InputBar", windows);
    static std::vector<RECT> plugins_plain;
    plugins_plain.clear();
    pluginapi::over(windows, plugins_plain); // plugins' (VanaCore's plugin API: game_on_top, game_on_top_areas)
    add(windows, true, g_over);
    windows.clear();
    gui::shown_windows_of(raise::game_on_top_owners(), windows);
    add(windows, false, g_over);
    add(plugins_plain, false, g_over);
    if (g_over.empty())
        return;
    windows.clear();
    gui::own_windows(windows);
    add(windows, false, g_own);
}

bool any() { return !g_over.empty(); }

void window(const short rect[4], bool chat)
{
    // VanaCore's own windows are over every addon's and over the game's: one that meets /vana or the HUD Manager stays under
    // them, where the game drew it (laid over everything, it covered the panel, its Move widget and the box it outlines)
    for (const Area& own : g_own)
        if (meets(rect, own.rect))
            return;
    for (const Area& over : g_over) {
        if ((chat && over.fancy) || !meets(rect, over.rect))
            continue;
        raise::add(rect);
        bool said = false;
        for (int j = 0; j < g_said_count && !said; ++j)
            said = std::memcmp(g_said[j], rect, sizeof g_said[j]) == 0;
        if (!said && g_said_count < kSaid) {
            std::memcpy(g_said[g_said_count++], rect, sizeof g_said[0]);
            log::write(L"Game windows on top: a game window at %d,%d-%d,%d goes over %hs ([client] menus.ontop)", rect[0],
                       rect[1], rect[2], rect[3], over.fancy ? "fancychat's chat" : "an addon's window (vana.ui.game_on_top)");
        }
        return;
    }
}

} // namespace vanacore::gameontop
