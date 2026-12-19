#include "portfix.hpp"

#include <windows.h>

#include <cstdio>
#include <cwchar>
#include <string>

#include "compat/ashita/host.hpp"
#include "graphics.hpp"
#include "log.hpp"
#include "plugins.hpp"
#include "x87.hpp"

// portfix is voetre's (github.com/voetre/portfix; Copyright (c) 2026 voetre, MIT License: THIRD_PARTY_NOTICES.md). This
// loads the build of it VanaCore ships (vekien/vana-portfix) and gives it the /vana window's settings through the
// exports that build adds (portfix_set, portfix_halomax), which print nothing.

namespace vanacore::portfix {
namespace {

constexpr const char* kName = "portfix";
constexpr const char* kFile = "plugins\\mods\\portfix.dll"; // under VanaCore's folder
constexpr const char* kHeld = "VanaCore has portfix built in: /vana > Mods > Portfix";
constexpr float kHaloMax = 0.018f; // yalms: portfix's own /portfix halomax on

struct Fix {
    const char* name;   // portfix's
    const wchar_t* key; // [graphics]
    bool on;            // its default
};
constexpr Fix kFixes[] = {
    {"water", L"portfix.water", true}, {"halo", L"portfix.halo", true},     {"shine", L"portfix.shine", true},
    {"buttons", L"portfix.buttons", true}, {"disint", L"portfix.disint", true}, {"mouse", L"portfix.mouse", false},
    {"aura", L"portfix.aura", true},   {"depth", L"portfix.depth", true},   {"night", L"portfix.night", false},
};
constexpr int kCount = static_cast<int>(sizeof kFixes / sizeof kFixes[0]);
constexpr int kWater = 0, kHalo = 1, kShine = 2;

using SetFn = const char*(__cdecl*)(const char* fix, int on);
using HaloMaxFn = const char*(__cdecl*)(float yalms);

struct Wanted {
    bool on = false;       // [graphics] portfix
    bool fix[kCount] = {}; // each fix, after the stand-downs
    float halomax = 0;     // [graphics] portfix.halomax: kHaloMax, or 0 off
};

bool g_started = false; // the first frame was seen: the plugin loads then (on_frame)
bool g_loaded = false;  // ours was loaded here
bool g_failed = false;  // it couldn't be: not tried again till the setting goes off and on
Wanted g_applied;       // what it was last given
SetFn g_set = nullptr;
HaloMaxFn g_halomax = nullptr;

std::wstring read(const wchar_t* ini, const wchar_t* section, const wchar_t* key, const wchar_t* fallback)
{
    wchar_t text[64] = {};
    GetPrivateProfileStringW(section, key, fallback, text, 64, ini);
    return text;
}

bool flag(const wchar_t* ini, const wchar_t* key, bool fallback)
{
    return GetPrivateProfileIntW(L"graphics", key, fallback ? 1 : 0, ini) != 0;
}

// The settings, each fix stood down where VanaCore's own drawing does its job: the Water Shader the water's, the trust
// and avatar glow (but the game's 256) the halos', Shiny gear the shine's
Wanted wanted(const wchar_t* ini)
{
    Wanted w;
    w.on = flag(ini, L"portfix", true);
    if (!w.on)
        return w;
    for (int i = 0; i < kCount; ++i)
        w.fix[i] = flag(ini, kFixes[i].key, kFixes[i].on);
    const bool vana = graphics::active();
    if (vana && GetPrivateProfileIntW(L"graphics", L"water", 0, ini) == 1 && // (Water Style Game draws the game's water)
        GetPrivateProfileIntW(L"graphics", L"water.style", 1, ini) != 0)
        w.fix[kWater] = false;
    if (vana && read(ini, L"graphics", L"glow", L"custom") != L"256")
        w.fix[kHalo] = false;
    if (graphics::d3d12_running() && std::wcstod(read(ini, L"graphics.effects", L"gear", L"0").c_str(), nullptr) > 0 &&
        GetPrivateProfileIntW(L"graphics.effects", L"gear.enabled", 1, ini) != 0)
        w.fix[kShine] = false;
    w.halomax = flag(ini, L"portfix.halomax", false) ? kHaloMax : 0.0f;
    return w;
}

// The folder VanaCore.Core.dll is in, with a trailing backslash
std::string folder()
{
    HMODULE self = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&folder), &self);
    char path[MAX_PATH] = {};
    std::string out(path, GetModuleFileNameA(self, path, MAX_PATH));
    out.resize(out.find_last_of('\\') + 1);
    return out;
}

// "quiet water=1 halo=0 ... halomax=0": the plugin's settings to start with (its ReadArgs)
std::string arguments(const Wanted& w)
{
    std::string out = "quiet";
    for (int i = 0; i < kCount; ++i)
        out += std::string(" ") + kFixes[i].name + (w.fix[i] ? "=1" : "=0");
    char halomax[32];
    sprintf_s(halomax, " halomax=%.3f", w.halomax);
    return out + halomax;
}

void start(const Wanted& w)
{
    const std::string path = folder() + kFile;
    g_failed = true;
    if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        log::write(L"Portfix: %hs isn't there: Mods > Portfix does nothing", path.c_str());
        return;
    }
    if (ashita::is_loaded(kName)) {
        log::write(L"Portfix: another portfix is loaded (an Ashita install's): VanaCore's isn't, Mods > Portfix does nothing");
        return;
    }
    x87::pause(); // it looks for the game's code itself, and patches it
    plugins::hold(kName, kHeld); // (before ours is loaded: with it loaded, hold unloads it)
    const std::string args = arguments(w);
    std::string error;
    if (!ashita::load(kName, path, args, error)) {
        plugins::release(kName);
        log::write(L"Portfix: %hs wasn't loaded: %hs", path.c_str(), error.c_str());
        return;
    }
    const HMODULE module = GetModuleHandleA(path.c_str());
    g_set = module != nullptr ? reinterpret_cast<SetFn>(GetProcAddress(module, "portfix_set")) : nullptr;
    g_halomax = module != nullptr ? reinterpret_cast<HaloMaxFn>(GetProcAddress(module, "portfix_halomax")) : nullptr;
    g_loaded = true;
    g_failed = false;
    g_applied = w;
    log::write(L"Portfix: loaded %hs (%hs)%hs", path.c_str(), args.c_str(),
               g_set != nullptr ? "" : "; it hasn't VanaCore's exports, so the settings apply at the next start");
}

void stop()
{
    x87::pause();
    ashita::unload(kName);
    plugins::release(kName);
    g_loaded = false;
    log::write(L"Portfix: unloaded ([graphics] portfix=0)");
}

void apply(const Wanted& w)
{
    for (int i = 0; i < kCount; ++i) {
        if (w.fix[i] == g_applied.fix[i] || g_set == nullptr)
            continue;
        const char* why = g_set(kFixes[i].name, w.fix[i] ? 1 : 0);
        log::write(L"Portfix: %hs %hs%hs%hs", kFixes[i].name, w.fix[i] ? "on" : "off", why != nullptr ? ": " : "",
                   why != nullptr ? why : "");
    }
    if (w.halomax != g_applied.halomax && g_halomax != nullptr) {
        const char* why = g_halomax(w.halomax);
        log::write(L"Portfix: halo cap %hs%hs%hs", w.halomax > 0 ? "on" : "off", why != nullptr ? ": " : "", why != nullptr ? why : "");
    }
    g_applied = w;
}

} // namespace

void reload(const wchar_t* ini)
{
    if (!g_started)
        return;
    const Wanted w = wanted(ini);
    const bool loaded = g_loaded && ashita::is_loaded(kName);
    if (!w.on) {
        if (loaded)
            stop();
        else if (g_loaded) // (unloaded with /plugin unload: the hold let go of too)
            plugins::release(kName), g_loaded = false;
        g_failed = false;
    } else if (!loaded) {
        if (!g_failed)
            start(w);
    } else {
        apply(w);
    }
}

void on_frame(const wchar_t* ini)
{
    if (g_started)
        return;
    g_started = true;
    const Wanted w = wanted(ini);
    if (w.on)
        start(w);
}

} // namespace vanacore::portfix
