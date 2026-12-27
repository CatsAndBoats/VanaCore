#include "console_logging.hpp"

#include <imgui.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cwchar>
#include <exception>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "console.hpp"
#include "graphics.hpp"
#include "ini.hpp"
#include "log.hpp"
#include "overlay.hpp"
#include "settings.hpp"
#include "shellopen.hpp"
#include "support.hpp"
#include "vanaui.hpp"

namespace vanacore::console::logging {
namespace {

using namespace vanaui;

std::wstring g_dir, g_ini;
std::atomic<bool> g_packing{false};

// ---- the switches --------------------------------------------------------------------------------------------------

// What a switch needs besides Enable logs to be turned on
enum class Needs { nothing, effects, d3d12 };

struct Switch {
    const char* label;
    const wchar_t* section;
    const wchar_t* key;
    bool restart;       // from the next start (a * after its name, as in /vana)
    bool free_off;      // stays free to switch off with logs off: it costs frames
    Needs needs;
    const char* tip;
};

constexpr Switch kSwitches[] = {
    {"Frame times", L"logging", L"frametimes", true, false, Needs::nothing, "Where each frame's time goes. For finding lag. Reduces FPS."},
    {"GPU crash data", L"logging", L"gpu", true, true, Needs::d3d12, "DirectX 12: what the graphics card was doing if it crashes. Reduces FPS."},
    {"Mass Grass", L"graphics", L"grass.log", false, false, Needs::effects, "The ground textures Mass Grass grows on."},
    {"World widgets", L"graphics", L"widgets.log", false, false, Needs::nothing, "Names and markers in the world that flicker or jump."},
    {"Mouse trace", L"logging", L"mouse", true, true, Needs::nothing, "The mouse and cursor, for mouse bugs. Stops after 3000 lines."},
    {"Pivot files served", L"pivot", L"log", false, false, Needs::nothing, "Every file Pivot serves from an overlay."},
    {"Addon packets", L"logging", L"packets.addons", false, false, Needs::nothing, "Every packet an addon or plugin sends or adds, in a file of its own."},
    {"Zone loading", L"logging", L"zoneload", false, false, Needs::nothing, "A timeline of each zone change, in a file of its own. From the next zone change."},
    {"Extra logs", L"logging", L"extra", false, false, Needs::nothing, "For old bugs. Only turn it on if you're asked to."},
};

int number(const wchar_t* section, const wchar_t* key, int otherwise)
{
    return static_cast<int>(GetPrivateProfileIntW(section, key, otherwise, g_ini.c_str()));
}

void set(const wchar_t* section, const wchar_t* key, int value)
{
    ini::set(g_ini, section, key, std::to_wstring(value).c_str());
    overlay::settings_changed();
    if (std::wcscmp(section, L"graphics") == 0)
        graphics::reload();
}

// A * after the name just drawn, `w` wide from `at`: from the next start
void restart_star(const ImVec2& at, float w, float h)
{
    text_mid(ImGui::GetWindowDrawList(), at.x + w + S(5), at.y + h * 0.5f - S(1), "*", P::amber, g_fonts.semi, kSmall + 1.0f);
}

// What was drawn from `at`, dimmed: locked
void dim(const ImVec2& at, float w, float h)
{
    ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + w, at.y + h), u32(P::popup, 0.6f));
}

constexpr float kRow = 28.0f;

void draw_switch(const Switch& each, bool logs, const graphics::Info& info)
{
    bool on = number(each.section, each.key, 0) != 0;
    const bool there = each.needs == Needs::nothing || (each.needs == Needs::effects ? info.effects : info.renderer == "d3d12");
    const bool locked = (!logs || !there) && !(each.free_off && on);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float w = toggle_width(each.label);
    ImGui::BeginDisabled(locked);
    if (toggle(each.label, each.label, on, kRow))
        set(each.section, each.key, on ? 1 : 0);
    ImGui::EndDisabled();
    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    if (each.restart)
        restart_star(at, w, S(kRow));
    if (locked)
        dim(at, w + S(14), S(kRow));
    if (hovered)
        ImGui::SetTooltip("%s", each.tip);
}

void crash_dumps(bool logs)
{
    static constexpr const char* kLabel = "Crash dumps";
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float w = text_width(kLabel, g_fonts.text, kSmall + 0.5f);
    text_mid(ImGui::GetWindowDrawList(), at.x, at.y + S(kRow) * 0.5f, kLabel, P::text2, g_fonts.text, kSmall + 0.5f);
    restart_star(at, w, S(kRow));
    ImGui::SetCursorScreenPos(ImVec2(at.x + w + S(20), at.y + (S(kRow) - ImGui::GetFrameHeight()) * 0.5f));
    int kept = std::clamp(number(L"logging", L"crashdumps", 1), 0, 2);
    ImGui::BeginDisabled(!logs);
    ImGui::SetNextItemWidth(S(130));
    if (ImGui::Combo("##crashdumps", &kept, "Off\0Normal\0Full memory\0"))
        set(L"logging", L"crashdumps", kept);
    ImGui::EndDisabled();
    if (!logs)
        dim(at, w + S(14), S(kRow));
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("What a crash leaves behind.\nNormal: a report in the log and a 15-40 MB .dmp file.\n"
                          "Full memory: all of the game's memory too (hundreds of MB).");
    ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + S(kRow)));
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
}

void menu()
{
    if (!ImGui::BeginPopup("##logs_logging"))
        return;
    push_font(g_fonts.text, kSmall);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(S(8), S(2)));
    bool logs = number(L"logging", L"enabled", 1) != 0;
    if (toggle("enabled", "Enable logs", logs, kRow))
        set(L"logging", L"enabled", logs ? 1 : 0);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Writes VanaCore's log file. Useful when reporting a bug.");
    crash_dumps(logs);
    const graphics::Info info = graphics::info();
    for (const Switch& each : kSwitches)
        draw_switch(each, logs, info);
    ImGui::TextColored(vec4(P::dim), "* Needs a restart");
    ImGui::PopStyleVar();
    ImGui::PopFont();
    ImGui::EndPopup();
}

// ---- the support files -----------------------------------------------------------------------------------------------

std::string utf8(const std::wstring& text)
{
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

// On a thread of its own, so the game doesn't wait for it
void make(const std::wstring& dir, const std::wstring& own)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    const std::wstring zip = dir + L"\\support\\support-files.zip";
    std::wstring error;
    bool made = false;
    try {
        std::vector<std::wstring> settings = support::settings_in(dir);
        settings.push_back(own); // (the file this game started with, wherever it is)
        // (vanacore.ini's too: the App's switch, for an account's file made since; both as saved, so it counts at once)
        const bool events = support::events_wanted(own) && support::events_wanted(dir + L"\\vanacore.ini");
        made = support::package(dir, settings, events, zip, error);
    } catch (const std::exception&) {
        error = L"Couldn't make the support files: there wasn't enough memory";
    }
    if (made) {
        console::add(console::Kind::Info, "VanaCore", "Made support\\support-files.zip: send it to whoever's helping you on Discord");
        shellopen::open(L"explorer.exe", L"/select,\"" + zip + L"\"");
    } else {
        console::add(console::Kind::Error, "VanaCore", utf8(error));
    }
    log::write(L"Support files: %ls", made ? zip.c_str() : error.c_str());
    g_packing = false;
}

void package()
{
    if (g_dir.empty() || g_packing.exchange(true))
        return;
    ini::save(true); // (what was changed in the last 3 seconds too)
    try {
        std::thread(make, g_dir, settings::file()).detach();
    } catch (const std::system_error&) {
        g_packing = false;
        console::add(console::Kind::Error, "VanaCore", "Couldn't make the support files: Windows had no thread for it");
    }
}

constexpr const char* kLogging = "Logging";
constexpr const char* kPackage = "Package Support Files";

} // namespace

void install(const wchar_t* install_dir, const wchar_t* settings_ini)
{
    g_dir = install_dir != nullptr ? install_dir : L"";
    g_ini = settings_ini != nullptr ? settings_ini : L"";
}

float buttons_width(float gap)
{
    return button_width(kLogging, kIconDown, 30.0f) + gap + button_width(kPackage, kIconSave, 30.0f);
}

void buttons(float gap)
{
    if (button("logs_logging", kLogging, kIconDown, vanaui::Kind::ghost, 30.0f))
        ImGui::OpenPopup("##logs_logging");
    menu();
    ImGui::SameLine(0.0f, gap);
    const bool packing = g_packing;
    if (button("logs_package", packing ? "Packaging..." : kPackage, kIconSave, vanaui::Kind::ghost, 30.0f, 0, 1.0f,
               button_width(kPackage, kIconSave, 30.0f)))
        package();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Your logs, settings and recent Windows errors in one zip to send for help.\nNo passwords, chat logs or crash dumps.");
}

} // namespace vanacore::console::logging
