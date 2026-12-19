#include "cutscene.hpp"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <unordered_map>

#include "gui.hpp"
#include "imgui.h"
#include "log.hpp"
#include "scan.hpp"

namespace vanacore::cutscene {
namespace {

// The client's event flag (CatsEyeXI 0x10485CD8): 1 from an event's start to its clean-up, a talk with any NPC included. Its
// reader (0x10086E80): mov al,[flag]; test al,al; jz +3; mov al,1; ret; cmp word ptr [...],0
constexpr char kEvent[] = "A0 ?? ?? ?? ?? 84 C0 74 03 B0 01 C3 66 83 3D ?? ?? ?? ?? 00";
// Whether the player has the camera (0x1034F230, enable_user_control_camera in the PS2 client): 0 from an event's opcode
// 46 01, which also stops the game's menus drawing, to its 46 00. The Mog House's furniture view clears it too, with no event
// up. Read by the opcode's query, 46 02 (in 0x100B6240): mov al,[flag]; xor ecx,ecx; cmp al,1; setz cl; push ecx; push 2;
// mov ecx,esi; call
constexpr char kCamera[] = "A0 ?? ?? ?? ?? 33 C9 3C 01 0F 94 C1 51 6A 02 8B CE E8";

// A script that gives the camera back and takes it again at once, or an event that follows another, doesn't flash the addons
constexpr ULONGLONG kHoldMs = 500;

// Addons by name, whatever folder they're from: never hidden, and left up unless their own setting says otherwise (a
// cutscene's words are read in them; fancychat keeps the game's chat closed)
constexpr std::string_view kAlways[] = {"vana", "loadscreen"};
constexpr std::string_view kKept[] = {"fancychat", "balloon"};

bool g_read = false;     // the setting was read
bool g_wanted = false;   // [addons] hide.cutscenes
bool g_searched = false; // FFXiMain.dll was looked through
const volatile std::uint8_t* g_event = nullptr;
const volatile std::uint8_t* g_camera = nullptr;
bool g_hiding = false;
ULONGLONG g_until = 0; // hidden until then once the cutscene is over
bool g_muted = false;
std::wstring g_ini;
std::unordered_map<std::string, bool> g_kept; // an owner -> whether it's left up, as read since the last reload

// The byte the mov al at `pattern`'s match reads, in FFXiMain's own data; nullptr if it isn't there
const volatile std::uint8_t* flag_of(HMODULE module, const char* pattern)
{
    MODULEINFO info{};
    const std::uintptr_t at = scan::operand(scan::find(module, pattern), 1);
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    if (!GetModuleInformation(GetCurrentProcess(), module, &info, sizeof info) || at < base || at >= base + info.SizeOfImage)
        return nullptr;
    return reinterpret_cast<const volatile std::uint8_t*>(at);
}

bool found()
{
    if (!g_searched) {
        const HMODULE module = GetModuleHandleW(L"FFXiMain.dll");
        if (module == nullptr)
            return false;
        g_searched = true;
        g_event = flag_of(module, kEvent);
        g_camera = flag_of(module, kCamera);
        if (g_event == nullptr || g_camera == nullptr)
            log::write(L"Addons: the game's %ls flag wasn't found: [addons] hide.cutscenes does nothing",
                       g_event == nullptr ? L"event" : L"camera");
    }
    return g_event != nullptr && g_camera != nullptr;
}

ImDrawList* list_of(int which)
{
    return which == 0 ? ImGui::GetBackgroundDrawList() : ImGui::GetForegroundDrawList();
}

bool among(const std::string& name, const std::string_view* begin, const std::string_view* end)
{
    return std::any_of(begin, end, [&](std::string_view one) { return _stricmp(name.c_str(), one.data()) == 0; });
}

// [addons] cutscene.addon.<name>, cutscene.plugin.<name>: 1 leaves it up in a cutscene, 0 hides it
bool read_kept(const std::string& owner)
{
    const std::string name = owner.substr(owner.rfind('/') + 1); // (all of it with no /)
    const bool plugin = owner.rfind("plugin/", 0) == 0;
    if (!plugin && among(name, std::begin(kAlways), std::end(kAlways)))
        return true;
    const int unset = !plugin && among(name, std::begin(kKept), std::end(kKept)) ? 1 : 0;
    const std::wstring key = (plugin ? L"cutscene.plugin." : L"cutscene.addon.") + std::wstring(name.begin(), name.end());
    return GetPrivateProfileIntW(L"addons", key.c_str(), unset, g_ini.c_str()) != 0;
}

// A command of no effect, put on each side of what a hidden addon draws, so ImGui joins neither end to another's drawing
void nothing(const ImDrawList* /*list*/, const ImDrawCmd* /*command*/) {}

} // namespace

void reload(const wchar_t* ini)
{
    g_read = true;
    g_ini = ini;
    g_kept.clear();
    g_wanted = GetPrivateProfileIntW(L"addons", L"hide.cutscenes", 0, ini) != 0;
}

void on_frame(const wchar_t* ini)
{
    if (!g_read)
        reload(ini);
    const bool playing = g_wanted && found() && *g_event != 0 && *g_camera == 0;
    const ULONGLONG now = GetTickCount64();
    if (playing)
        g_until = now + kHoldMs;
    const bool hide = g_wanted && (playing || now < g_until);
    if (hide == g_hiding)
        return;
    g_hiding = hide;
    log::write(hide ? L"Addons: hidden, a cutscene has the camera ([addons] hide.cutscenes)" : L"Addons: shown again");
}

bool hiding()
{
    return g_hiding;
}

bool hides(const std::string& owner)
{
    if (!g_hiding)
        return false;
    const auto known = g_kept.find(owner);
    return !(known != g_kept.end() ? known->second : g_kept.emplace(owner, read_kept(owner)).first->second);
}

Muted::Muted(const std::string& owner)
{
    if (g_muted || !hides(owner))
        return;
    on_ = g_muted = true;
    lists_ = gui::in_frame();
    for (int i = 0; lists_ && i < 2; ++i) {
        ImDrawList* const list = list_of(i);
        list->AddCallback(nothing, nullptr);
        first_[i] = list->CmdBuffer.Size - 1;
    }
}

Muted::~Muted()
{
    if (!on_)
        return;
    g_muted = false;
    for (int i = 0; lists_ && i < 2; ++i) {
        ImDrawList* const list = list_of(i);
        for (int n = first_[i]; n < list->CmdBuffer.Size; ++n) {
            ImDrawCmd& command = list->CmdBuffer[n];
            command.ClipRect = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
            command.UserCallback = nullptr;
        }
        list->AddDrawCmd();
        list->AddCallback(nothing, nullptr);
    }
}

bool drops(void* device, bool (*on_screen)(void* device))
{
    return g_muted && on_screen(device);
}

} // namespace vanacore::cutscene
