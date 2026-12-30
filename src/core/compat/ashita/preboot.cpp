#include "preboot.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cwchar>
#include <memory>
#include <string_view>
#include <vector>

#include "../../log.hpp"
#include "../../plugin_fault.hpp"
#include "backend.hpp"

namespace vanacore::ashita::preboot {
namespace {

// IPolPlugin is the same in 4.16 and 4.30, as IPlugin is (host.cpp)
using PolPlugin = sdk::v430::IPolPlugin;
using PluginFlags = sdk::Ashita::PluginFlags;
using CreatePolPlugin = PolPlugin*(__stdcall*)(const char* args);
using GetInterfaceVersion = double(__stdcall*)();
// The item table a plugin moved and the rows it gives each bag; null while it hasn't. Asked once as the plugin loads, too,
// so it knows the asker reads the table itself.
using GetItemTable = void*(__stdcall*)(uint32_t* rows);

constexpr wchar_t kFolder[] = L"\\plugins\\preboot\\";

struct Plugin {
    std::string display; // its file's name
    PolPlugin* object = nullptr;
    GetItemTable item_table = nullptr;
    uint32_t flags = 0;
    bool crashed = false; // never called again
};
std::vector<std::unique_ptr<Plugin>> g_plugins; // in [preboot]'s order

// Ashita's two, whose work VanaCore does itself
struct Refused {
    const char* name;
    const wchar_t* reason;
};
constexpr Refused kRefused[] = {
    {"sandbox", L"VanaCore finds the game's files itself ([client] ffxi, pol)"},
    {"pivot", L"VanaCore has its own Pivot ([pivot])"},
};

bool uses(const Plugin& plugin, PluginFlags flag)
{
    return !plugin.crashed && (plugin.flags & static_cast<uint32_t>(flag)) != 0;
}

// Calls into `plugin` as the plugin being called, guarded: a fault ends its calls. False at one.
template <typename Call>
bool call_plugin(Plugin& plugin, const char* what, Call call)
{
    if (plugin.crashed)
        return false;
    const std::string_view outer = set_calling(plugin.display);
    plugin_fault::Fault fault;
    const bool ok = plugin_fault::guarded(call, fault);
    set_calling(outer);
    if (!ok) {
        plugin.crashed = true;
        log::write(L"Preboot: %hs crashed in %hs: %hs; it isn't called again", plugin.display.c_str(), what,
                   plugin_fault::describe(fault).c_str());
    }
    return ok;
}

std::string narrow(const std::wstring& text)
{
    std::string out(static_cast<size_t>(WideCharToMultiByte(CP_ACP, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_ACP, 0, text.c_str(), -1, out.data(), static_cast<int>(out.size()), nullptr, nullptr);
    out.resize(out.empty() ? 0 : out.size() - 1);
    return out;
}

std::wstring trimmed(const std::wstring& text)
{
    const size_t from = text.find_first_not_of(L" \t"), to = text.find_last_not_of(L" \t");
    return from == std::wstring::npos ? std::wstring() : text.substr(from, to - from + 1);
}

// A plugin's file name, which can't lead out of the folder
bool valid(const std::wstring& name)
{
    return !name.empty() && name.size() <= 64 && name.find(L"..") == std::wstring::npos &&
           std::all_of(name.begin(), name.end(),
                       [](wchar_t c) { return c < 0x80 && (std::isalnum(c) != 0 || c == L'_' || c == L'-' || c == L'.'); });
}

// The names `ini`'s [preboot] has at 1, in its order
std::vector<std::wstring> wanted(const std::wstring& ini)
{
    std::vector<std::wstring> names;
    std::vector<wchar_t> section(8192, L'\0');
    const DWORD length = GetPrivateProfileSectionW(L"preboot", section.data(), static_cast<DWORD>(section.size()), ini.c_str());
    for (const wchar_t* at = section.data(); length != 0 && *at != L'\0'; at += std::wcslen(at) + 1) {
        const wchar_t* equals = std::wcschr(at, L'=');
        if (*at == L';' || equals == nullptr || std::wcstol(equals + 1, nullptr, 10) == 0)
            continue;
        names.push_back(trimmed(std::wstring(at, equals)));
    }
    return names;
}

// The DLL's plugin made and started, into `plugin`; false with the reason in `error`
bool start(Plugin& plugin, HMODULE module, const std::string& args, std::string& error)
{
    const auto get_version = reinterpret_cast<GetInterfaceVersion>(GetProcAddress(module, "expGetInterfaceVersion"));
    const auto create = reinterpret_cast<CreatePolPlugin>(GetProcAddress(module, "expCreatePolPlugin"));
    if (get_version == nullptr || create == nullptr) {
        error = GetProcAddress(module, "expCreatePlugin") != nullptr
                    ? "it's an ordinary plugin: it goes in plugins\\ashita, loaded with /plugin load"
                    : "it isn't a preboot plugin (no expCreatePolPlugin or expGetInterfaceVersion)";
        return false;
    }
    double version = 0;
    if (!call_plugin(plugin, "expGetInterfaceVersion", [&] { version = get_version(); })) {
        error = "it crashed starting";
        return false;
    }
    const Links* links = links_for(version);
    if (links == nullptr) {
        error = "it's built for an Ashita interface VanaCore doesn't have (it has 4.16 and 4.30)";
        return false;
    }
    bool started = false;
    std::string about;
    call_plugin(plugin, "its start", [&] {
        plugin.object = create(args.c_str());
        if (plugin.object == nullptr)
            return;
        plugin.flags = plugin.object->GetFlags();
        char text[160];
        sprintf_s(text, "%.2f by %.100s, interface %.2f", plugin.object->GetVersion(), plugin.object->GetAuthor(), version);
        about = text;
        started = plugin.object->Initialize(static_cast<sdk::v430::IAshitaCore*>(links->core),
                                            static_cast<sdk::v430::ILogManager*>(links->log),
                                            static_cast<uint32_t>(reinterpret_cast<uintptr_t>(module)));
    });
    if (!started) {
        error = plugin.crashed ? "it crashed starting" : "it said it couldn't start";
        return false;
    }
    plugin.item_table = reinterpret_cast<GetItemTable>(GetProcAddress(module, "expGetItemTable"));
    if (plugin.item_table != nullptr) {
        uint32_t rows = 0;
        call_plugin(plugin, "expGetItemTable", [&] { plugin.item_table(&rows); });
    }
    log::write(L"Preboot: loaded %hs %hs", plugin.display.c_str(), about.c_str());
    return true;
}

void load(const std::wstring& name, const std::wstring& install_dir, const std::wstring& ini)
{
    if (!valid(name)) {
        log::write(L"Preboot: \"%ls\" isn't a plugin name", name.c_str());
        return;
    }
    auto plugin = std::make_unique<Plugin>();
    plugin->display = narrow(name);
    for (const Refused& refused : kRefused) {
        if (same(plugin->display, refused.name)) {
            log::write(L"Preboot: %ls not loaded: %ls", name.c_str(), refused.reason);
            return;
        }
    }
    wchar_t args[1024] = {};
    GetPrivateProfileStringW(L"preboot.args", name.c_str(), L"", args, 1024, ini.c_str());
    const std::wstring path = install_dir + kFolder + name + L".dll";
    const HMODULE module = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (module == nullptr) {
        log::write(L"Preboot: %ls not loaded: Windows couldn't load %ls (error %lu)", name.c_str(), path.c_str(), GetLastError());
        return;
    }
    std::string error;
    // One that didn't start keeps its DLL too: it may have changed something by then
    if (start(*plugin, module, narrow(args), error))
        g_plugins.push_back(std::move(plugin));
    else
        log::write(L"Preboot: %ls not loaded: %hs", name.c_str(), error.c_str());
}

} // namespace

void load_all(const std::wstring& install_dir, const std::wstring& ini)
{
    const std::vector<std::wstring> names = wanted(ini);
    if (!names.empty() && GetModuleHandleW(L"FFXiMain.dll") != nullptr)
        log::write(L"Preboot: the game had already loaded, so these plugins may be too late to change it");
    for (const std::wstring& name : names)
        load(name, install_dir, ini);
}

bool on_command(const std::string& line, int mode, bool injected, std::string& by)
{
    for (const auto& plugin : g_plugins) {
        if (!uses(*plugin, PluginFlags::UseCommands))
            continue;
        bool handled = false;
        call_plugin(*plugin, "HandleCommand", [&] { handled = plugin->object->HandleCommand(mode, line.c_str(), injected); });
        if (handled) {
            by = plugin->display;
            return true;
        }
    }
    return false;
}

void on_present(const RECT* source, const RECT* dest, HWND window, const RGNDATA* dirty)
{
    for (const auto& plugin : g_plugins)
        if (uses(*plugin, PluginFlags::UseDirect3D))
            call_plugin(*plugin, "Direct3DPresent", [&] { plugin->object->Direct3DPresent(source, dest, window, dirty); });
}

bool wants_scenes()
{
    return std::any_of(g_plugins.begin(), g_plugins.end(),
                       [](const auto& plugin) { return uses(*plugin, PluginFlags::UseDirect3D); });
}

void on_scene(bool begin, bool on_back_buffer)
{
    for (const auto& plugin : g_plugins) {
        if (!uses(*plugin, PluginFlags::UseDirect3D))
            continue;
        if (begin)
            call_plugin(*plugin, "Direct3DBeginScene", [&] { plugin->object->Direct3DBeginScene(on_back_buffer); });
        else
            call_plugin(*plugin, "Direct3DEndScene", [&] { plugin->object->Direct3DEndScene(on_back_buffer); });
    }
}

void on_event(const char* event, const void* data, uint32_t size)
{
    for (const auto& plugin : g_plugins)
        if (uses(*plugin, PluginFlags::UsePluginEvents))
            call_plugin(*plugin, "HandleEvent", [&] { plugin->object->HandleEvent(event, data, size); });
}

void shutdown()
{
    for (const auto& plugin : g_plugins)
        call_plugin(*plugin, "Release", [&] { plugin->object->Release(); });
    for (const auto& plugin : g_plugins)
        plugin->crashed = true; // released: not called again
}

void* item_table(uint32_t& rows)
{
    for (const auto& plugin : g_plugins) {
        if (plugin->item_table == nullptr)
            continue;
        if (void* table = plugin->item_table(&rows))
            return table;
    }
    return nullptr;
}

} // namespace vanacore::ashita::preboot
