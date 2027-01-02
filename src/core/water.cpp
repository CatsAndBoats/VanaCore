#include "water.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "../gfx/vanacore_gfx.h"
#include "game.hpp"
#include "imports.hpp"
#include "json.hpp"
#include "log.hpp"
#include "packets.hpp"
#include "scan.hpp"

namespace vanacore::water {
namespace {

// A map model (a DAT chunk of type 0x2E) has loaded: its type's handler (FUN_10175990, 2025-12-26: slot 8 of the vtable at
// 0x10334550), __thiscall (resource), nothing on the stack. The resource: +0x20 its name (a FourCC), +0x24 its type (the low 7
// bits) and size, +0x28 a handle to its parent (*handle: the directory it's in; the root is its own), +0x30 its data. It makes
// the model, its vertex buffers among it, in one call: the model maker (FUN_10177db0, thiscall on the models' global: parent
// handle, data, name, size, an offset) at +0x7D, its result stored over the data and left in eax. XI on Anything's
// 2026-09-03 hooks "water_model_load" (0x10176ed0) and "water_model_loaded" (0x10176f52) are this function's start and the
// instruction after that call; hooking the whole function brackets the same.
// sub esp,10h; push ebx; mov ebx,[ecx+28h]; push ebp; mov ebp,[models]; mov dword ptr [esp+8..14h],0; mov eax,[ebp+3Ch];
// push esi; mov esi,[ecx+20h]; push edi
constexpr char kModelLoad[] = "83 EC 10 53 8B 59 28 55 8B 2D ?? ?? ?? ?? C7 44 24 08 00 00 00 00 C7 44 24 0C 00 00 00 00 "
                              "C7 44 24 10 00 00 00 00 C7 44 24 14 00 00 00 00 8B 45 3C 56 8B 71 20 57";
constexpr std::size_t kPrologue = 7;        // sub esp,10h; push ebx; mov ebx,[ecx+28h]
constexpr std::ptrdiff_t kMakeCall = 0x7D;  // call <the model maker>
constexpr std::ptrdiff_t kName = 0x20, kParent = 0x28;
// An effect mesh (a DAT chunk of type 0x1F, "D3M": a plain triangle list the zone's effect generators place) has loaded: its
// type's open (2026-12-17: slot 8 of the vtable at 0x1032A74C, 0x1003FCF0), __thiscall (resource), nothing on the stack, its
// resource laid out as a map model's. It makes the mesh's vertex buffer (FVF 0x152, dynamic) and copies the vertices in, in one
// call. Bibiki Bay's sea is such meshes (umi1, under f_pa/effe): their own name says water, not the directory.
// sub esp,2Ch; push ebx; mov ebx,ecx; test word ptr [ebx+32h],8080h; jne
constexpr char kMeshOpen[] = "83 EC 2C 53 8B D9 66 F7 43 32 80 80 0F 85";
constexpr std::size_t kMeshPrologue = 6; // sub esp,2Ch; push ebx; mov ebx,ecx
constexpr int kLevels = 4; // the directories looked at above a model
// The directories the zone DATs keep their water models under (XI on Anything's), and the names of their water effect meshes:
// mizu and miz1 (water), umi1 (the sea), sea, taki (waterfalls), kawa (rivers), wat...
constexpr const char* kWaterNames[] = {"miz", "umi", "sea", "taki", "kawa", "wat"};
// ... and water by its name to the settling snow alone, which lies on none of it nor on what is seen through it, where it is drawn as
// a level sheet (gfx: d3d8_water.h water_named): ike (ponds: Rabao, Ru'Aun), iks (Lufaise Meadows' lagoon), riv (Giddeus, Yhoator), lak (lakes), kaw, nam (waves),
// num (swamps), mz (Pashhow's), muz, izu (springs), fun (fountains), sui (basins, water wheels), poo, nmi. VanaCore's water isn't
// drawn in their place: many are glitter, splashes and wheels
constexpr const char* kWetNames[] = {"ike", "iks", "riv", "lak", "kaw", "nam", "num", "mz", "muz", "izu", "fun", "sui", "poo", "nmi"};
constexpr ULONGLONG kQuiet = 2000; // ms without a model loading before the count is logged
constexpr int kNames = 8;          // the water directories named in the log line

using ModelLoad = void*(__fastcall*)(char* resource, void* edx); // returns the model (left in eax)

bool g_tried = false;
bool g_wanted = false; // set_wanted: water.detect, the debug view or water.log
ModelLoad g_model_load = nullptr; // the game's, through the trampoline
ModelLoad g_mesh_open = nullptr;  // the game's effect mesh open, through the trampoline
std::atomic<bool> g_log{false};
// Any thread (the game may load on another): the map models and effect meshes loaded so far, the water ones, and when the last one loaded
std::atomic<unsigned> g_models{0};
std::atomic<unsigned> g_water{0};
std::atomic<ULONGLONG> g_last_load{0};
std::mutex g_names_lock;
std::uint32_t g_names[kNames] = {}; // the water directories seen since the last count logged

// The game's thread: what the last count logged had
ULONGLONG g_next = 0;
ULONGLONG g_counted_load = 0;
unsigned g_seen_models = 0, g_seen_water = 0, g_seen_buffers = 0;
int g_logged_zone = -1;

template <std::size_t N>
bool named(std::uint32_t name, const char* const (&prefixes)[N])
{
    char text[5] = {};
    std::memcpy(text, &name, 4);
    for (const char* prefix : prefixes)
        if (std::strncmp(text, prefix, std::strlen(prefix)) == 0)
            return true;
    return false;
}

bool water_name(std::uint32_t name)
{
    return named(name, kWaterNames);
}

std::wstring name_text(std::uint32_t name)
{
    std::wstring out;
    for (int i = 0; i < 4; ++i) {
        const auto c = static_cast<unsigned char>(name >> (i * 8));
        if (c == 0)
            break;
        out += c >= 0x20 && c < 0x7F ? static_cast<wchar_t>(c) : L'?';
    }
    while (!out.empty() && out.back() == L' ')
        out.pop_back();
    return out.empty() ? L"-" : out;
}

// The model's name, and the names of the directories above it, nearest first (0 past the root). False if they can't be read.
bool read_names(const char* resource, std::uint32_t* name, std::uint32_t* up)
{
    __try {
        *name = *reinterpret_cast<const std::uint32_t*>(resource + kName);
        const char* at = resource;
        for (int n = 0; n < kLevels; ++n) {
            const char* const* handle = *reinterpret_cast<const char* const* const*>(at + kParent);
            const char* parent = handle != nullptr ? *handle : nullptr;
            if (parent == nullptr || parent == at)
                break; // the root
            up[n] = *reinterpret_cast<const std::uint32_t*>(parent + kName);
            at = parent;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void remember(std::uint32_t name)
{
    const std::lock_guard lock(g_names_lock);
    for (std::uint32_t& slot : g_names) {
        if (slot == name)
            return;
        if (slot == 0) {
            slot = name;
            return;
        }
    }
}

// A model or mesh loading: its name (an effect mesh's own name: `own`) or a directory above it is water's. Counted, logged with
// water.log, and loaded with VanaCore's Direct3D 8 told which (1 water, 2 not, 3 water to the settling snow alone), so the vertex buffers it makes or writes are
// flagged as water or not (on this thread only; a buffer the game takes back from its pool of released ones is written, not
// made, and keeps no other model's flag)
void* model_loading(char* resource, void* edx, ModelLoad original, bool own, const wchar_t* kind)
{
    std::uint32_t name = 0, up[kLevels] = {};
    std::uint32_t found = 0;
    bool wet = false;
    if (resource != nullptr && read_names(resource, &name, up)) {
        if (own && name != 0 && water_name(name))
            found = name;
        for (const std::uint32_t dir : up)
            if (found == 0 && dir != 0 && water_name(dir))
                found = dir;
        wet = found == 0 && (named(name, kWetNames) || std::any_of(up, up + kLevels, [](std::uint32_t dir) { return named(dir, kWetNames); }));
    }
    ++g_models;
    g_last_load = GetTickCount64();
    if (found != 0) {
        ++g_water;
        remember(found);
    }
    if (g_log)
        log::write(L"Water: %ls %ls in %ls/%ls/%ls/%ls%ls", kind, name_text(name).c_str(), name_text(up[3]).c_str(),
                   name_text(up[2]).c_str(), name_text(up[1]).c_str(), name_text(up[0]).c_str(), found != 0 ? L": water" : wet ? L": water to the snow" : L"");
    // set for this load and put back after it, not cleared: a load inside another (none known) keeps the outer one's
    const int was = vanacore_gfx_water_loading(found != 0 ? 1 : wet ? 3 : 2);
    void* const model = original(resource, edx);
    vanacore_gfx_water_loading(was);
    return model;
}

// The game's map model loading: water by a directory above the model
void* __fastcall model_load_hook(char* resource, void* edx)
{
    return model_loading(resource, edx, g_model_load, false, L"model");
}

// The game's effect mesh open: water by its own name or a directory above it
void* __fastcall mesh_open_hook(char* resource, void* edx)
{
    return model_loading(resource, edx, g_mesh_open, true, L"effect mesh");
}

void install_meshes(HMODULE game)
{
    const std::uintptr_t at = scan::find(game, kMeshOpen);
    if (at == 0) {
        log::write(L"Water: the game's effect mesh loading wasn't found in FFXiMain.dll: water drawn as effect meshes (Bibiki "
                   L"Bay's sea) isn't known");
        return;
    }
    if (!imports::detour(reinterpret_cast<ModelLoad>(at), kMeshPrologue, &mesh_open_hook, g_mesh_open)) {
        log::write(L"Water: the game's effect mesh loading couldn't be hooked: water drawn as effect meshes isn't known");
        return;
    }
    log::write(L"Water: the game's water effect meshes are known as they load (hooked at FFXiMain.dll+0x%X)",
               static_cast<unsigned>(at - reinterpret_cast<std::uintptr_t>(game)));
}

void install()
{
    g_tried = true;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game != nullptr)
        install_meshes(game);
    const std::uintptr_t at = game != nullptr ? scan::find(game, kModelLoad) : 0;
    if (at == 0 || *reinterpret_cast<const std::uint8_t*>(at + kMakeCall) != 0xE8) {
        log::write(L"Water: the game's map model loading wasn't found in FFXiMain.dll: its water models aren't known "
                   L"([graphics] water.detect=1 finds no water; the shape test is as before)");
        return;
    }
    if (!imports::detour(reinterpret_cast<ModelLoad>(at), kPrologue, &model_load_hook, g_model_load)) {
        log::write(L"Water: the game's map model loading couldn't be hooked: its water models aren't known");
        return;
    }
    log::write(L"Water: the game's water models are known as they load (map model loading hooked at FFXiMain.dll+0x%X)",
               static_cast<unsigned>(at - reinterpret_cast<std::uintptr_t>(game)));
}

int zone_now()
{
    game::PartyMember me;
    const std::uint16_t listed = game::local_member(me) && me.active ? me.zone : 0;
    return packets::player_zone(listed);
}

// Once the loading has gone quiet: how many of the models loaded since the last count were water, and the vertex buffers
// flagged for them. Once a zone, and again in the same zone only for more water.
void log_count()
{
    const ULONGLONG now = GetTickCount64();
    if (now < g_next)
        return;
    g_next = now + 500;
    const ULONGLONG last = g_last_load;
    if (last == 0 || last == g_counted_load || now - last < kQuiet)
        return;
    g_counted_load = last;
    const unsigned models = g_models, water = g_water, buffers = vanacore_gfx_water_buffers();
    const unsigned new_models = models - g_seen_models, new_water = water - g_seen_water, new_buffers = buffers - g_seen_buffers;
    g_seen_models = models, g_seen_water = water, g_seen_buffers = buffers;
    std::wstring names;
    {
        const std::lock_guard lock(g_names_lock);
        for (std::uint32_t& name : g_names) {
            if (name != 0)
                names += (names.empty() ? L"" : L", ") + name_text(name);
            name = 0;
        }
    }
    const int zone = zone_now();
    if (zone == g_logged_zone && new_water == 0)
        return;
    const bool again = zone == g_logged_zone;
    g_logged_zone = zone;
    if (new_water == 0)
        log::write(L"Water: zone %d: none of the %u map models and effect meshes loaded were water", zone, new_models);
    else
        log::write(L"Water: zone %d: %u of the %u map models and effect meshes loaded%ls were water (under %ls), %u vertex buffers flagged", zone,
                   new_water, new_models, again ? L" since" : L"", names.c_str(), new_buffers);
}

} // namespace

void on_frame()
{
    if (!g_tried && g_wanted)
        install();
    if ((g_model_load != nullptr || g_mesh_open != nullptr) && g_wanted)
        log_count();
}

bool kept_as_water(const char* resource)
{
    std::uint32_t name = 0, up[kLevels] = {};
    if (!read_names(resource, &name, up))
        return false;
    for (const std::uint32_t dir : up)
        if (dir != 0 && water_name(dir))
            return true;
    return false;
}

void set_log(bool on)
{
    g_log = on;
}

void set_wanted(bool on)
{
    g_wanted = on;
}

void read_zones(const std::wstring& dir)
{
    // read again only when the file has changed (a settings apply, a zone change); none: water in every zone
    static bool read = false;
    static FILETIME read_time = {};
    const std::wstring path = dir + L"\\addons\\vanacore\\vana\\data\\water_zones.json";
    WIN32_FILE_ATTRIBUTE_DATA at = {};
    const bool there = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &at) != 0;
    const FILETIME time = there ? at.ftLastWriteTime : FILETIME{};
    if (read && CompareFileTime(&time, &read_time) == 0)
        return;
    read = true, read_time = time;
    std::vector<std::uint16_t> off, deep, rivers, seas;
    std::vector<float> depths, levels, sea_levels;
    std::ifstream f(path, std::ios::binary);
    std::ostringstream text;
    json::Value v;
    std::string error;
    if (!there || !f || !(text << f.rdbuf()))
        log::write(L"Water: no %ls: VanaCore's water in every zone", path.c_str());
    else if (!json::parse(text.str(), v, error) || !v.is_object())
        log::write(L"Water: %ls isn't a JSON object (%hs): VanaCore's water in every zone", path.c_str(), error.c_str());
    else if (const json::Value* zones = v.find("zones"); zones != nullptr && zones->is_object())
        for (const auto& [key, z] : zones->object) {
            const int id = std::atoi(key.c_str());
            const json::Value* water = z.is_object() ? z.find("water") : nullptr;
            if (id > 0 && id < 0x10000 && water != nullptr && water->is_bool() && !water->boolean)
                off.push_back(static_cast<std::uint16_t>(id));
            // how deep the water is seen into there (yalms, as water.depth): a bed the game's own water hid
            const json::Value* depth = z.is_object() ? z.find("depth") : nullptr;
            if (id > 0 && id < 0x10000 && depth != nullptr && depth->is_number() && depth->number >= 0.5 && depth->number <= 20.0)
                deep.push_back(static_cast<std::uint16_t>(id)), depths.push_back(static_cast<float>(depth->number));
            // the level of a river nothing in the game's files tells as water (the world's y, which points down)
            const json::Value* river = z.is_object() ? z.find("river") : nullptr;
            if (id > 0 && id < 0x10000 && river != nullptr && river->is_number())
                rivers.push_back(static_cast<std::uint16_t>(id)), levels.push_back(static_cast<float>(river->number));
            // the level of a sea the game draws in sheets nothing tells as water
            const json::Value* sea = z.is_object() ? z.find("sea") : nullptr;
            if (id > 0 && id < 0x10000 && sea != nullptr && sea->is_number())
                seas.push_back(static_cast<std::uint16_t>(id)), sea_levels.push_back(static_cast<float>(sea->number));
        }
    vanacore_gfx_set_water_zones_off(off.empty() ? nullptr : off.data(), static_cast<unsigned>(off.size()));
    vanacore_gfx_set_water_zone_depths(deep.empty() ? nullptr : deep.data(), depths.empty() ? nullptr : depths.data(),
                                       static_cast<unsigned>(deep.size()));
    vanacore_gfx_set_water_zone_rivers(rivers.empty() ? nullptr : rivers.data(), levels.empty() ? nullptr : levels.data(),
                                       static_cast<unsigned>(rivers.size()));
    vanacore_gfx_set_water_zone_seas(seas.empty() ? nullptr : seas.data(), sea_levels.empty() ? nullptr : sea_levels.data(),
                                     static_cast<unsigned>(seas.size()));
    if (there)
        log::write(L"Water: VanaCore's water off in %u zones, the game's own there, seen into to a depth of their own in %u, "
                   L"a river laid by its level in %u, a sea in %u (data\\water_zones.json)",
                   static_cast<unsigned>(off.size()), static_cast<unsigned>(deep.size()), static_cast<unsigned>(rivers.size()),
                   static_cast<unsigned>(seas.size()));
}

} // namespace vanacore::water
