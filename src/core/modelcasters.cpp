#include "modelcasters.hpp"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "../gfx/vanacore_gfx.h"
#include "crowd.hpp"
#include "decorations.hpp"
#include "imports.hpp"
#include "log.hpp"
#include "portrait.hpp"
#include "scan.hpp"
#include "weaponglow.hpp"

namespace vanacore::modelcasters {
namespace {

// The game leaves a model out in three places. The first two work on the box round it, its 8 corners in the world at kCorners:
//
// 1. Its update each frame (FUN_100C6120): with all 8 corners behind the camera it marks the model not shown (kHidden, kWhy's
//    first bit) and so never puts it in the list it draws from. The count compared, then whether the model is never to be hidden:
//      cmp [esp+14h],8; jne; mov eax,[esp+40h]; lea ecx,[esp+144h]; test eax,eax; jne +15h;
//      mov al,[esi+0B2h]; mov byte [esi+0B0h],1; or al,1; mov [esi+0B2h],al; call
constexpr char kBehind[] = "83 7C 24 14 08 0F 85 ?? ?? ?? ?? 8B 44 24 40 8D 8C 24 44 01 00 00 85 C0 75 15 "
                           "8A 86 B2 00 00 00 C6 86 B0 00 00 00 01 0C 01 88 86 B2 00 00 00 E8";
constexpr std::uintptr_t kMarks = 0x1A, kMarked = 0x2F; // the marks, and what's after them

// 2. Its draw (FUN_100CBB30, a fastcall): every fourth frame the box on the screen goes to the 16x16 visibility check (thiscall on
//    the model's kCheck, 9 arguments), which answers 0 for a box wholly off it; the answer is kept at kSeen, and with 0 the model is
//    marked as above and nothing of it is drawn until a check says otherwise. (dxvk.cpp points the same call at a stub of its own:
//    whatever the call goes to when this comes in is called on to.)
//      sub esp,12Ch; push ebx; push ebp; push esi; mov esi,ecx; push edi; xor edi,edi; mov eax,[esi+70h]
constexpr char kDraw[] = "81 EC 2C 01 00 00 53 55 56 8B F1 57 33 FF 8B 46 70";
constexpr std::size_t kDrawPrologue = 6; // sub esp,12Ch
//      lea ecx,[esi+8F0h]; call; cmp eax,ebp; mov [esi+9F4h],eax
constexpr char kCheckCall[] = "8D 8E F0 08 00 00 E8 ?? ?? ?? ?? 3B C5 89 86 F4 09 00 00";
constexpr std::uintptr_t kCheckRel = 7;
// 3. Between the two, by the model's depth (kDepth): the walk of the models by distance that draws them (10082E60 in the retail client),
//    the one after it and the call for a see-through one (100CBAE0) each mark one whose depth is behind the camera and don't draw it.
//    The depth is that of the box's foremost corner, or of the model's place with all 8 past the near plane: so it's every one of
//    1's, and one whose foremost corner is between the camera and that plane, which 1 lets by (issue #107: a tree's shadow went as
//    the tree left the view). The update has just written it here, and it's turned to the same distance in front:
//      mov eax,[esp+40h] (never to be hidden, as 1's); test eax,eax; je +29h; mov dl,[esi+0B2h]; push 0.1; and dl,0FEh; mov ecx,esi;
//      mov [esi+0B2h],dl; call <sets kDepth>; push 0.1; mov ecx,esi; call <sets kDepth2>
constexpr char kDepthSet[] = "8B 44 24 40 85 C0 74 29 8A 96 B2 00 00 00 68 CD CC CC 3D 80 E2 FE 8B CE 88 96 B2 00 00 00 E8 ?? ?? ?? ?? "
                             "68 CD CC CC 3D 8B CE E8";
constexpr std::uintptr_t kDepthTested = 6; // the je, its flags the test's

// Where the update writes the box: lea edi,[esi+918h]; fstp/mov of its first corner follows
constexpr char kBox[] = "8D BE 18 09 00 00";

// The model's entity, and that one's id. A mount or chocobo is a model of its own, made with its rider's entity
constexpr std::uintptr_t kEntity = 0x70, kIndex = 0x74, kServerId = 0x78;
constexpr std::uintptr_t kDepth = 0x8C, kHidden = 0xB0, kWhy = 0xB2, kDepth2 = 0xBC, kCheck = 0x8F0, kCorners = 0x918, kSeen = 0x9F4;
// The check's answer for a model drawn for its shadow alone (the game only asks whether it's 0)
constexpr int kForShadow = 0x53484457;

using Draw = void(__fastcall*)(std::uintptr_t model, void* edx);
struct CheckArgs { // the check's 9, passed on as they came: by value they lie on the stack as 9 of their own would
    std::uint32_t a[9];
};
using Check = int(__fastcall*)(std::uintptr_t check, void* edx, CheckArgs args);

// Only touched on the game's thread.
bool g_searched = false, g_draw_searched = false;
Draw g_draw = nullptr;
Check g_check = nullptr;
std::uintptr_t g_marked = 0, g_depth_tested = 0;
std::int32_t* g_drawn = nullptr; // the game's count of the models drawn this frame (crowd.hpp)

// The models behind the camera let through this frame, for their draw to mark as the update would have
constexpr int kMostBehind = 256;
std::uintptr_t g_behind[kMostBehind];
int g_nbehind = 0;
std::int32_t g_alone = 0; // the models drawn this frame for their shadow alone

// A model out of view that's to be drawn all the same: its shadow's in view, or an addon has a picture of it (vana.world.portrait)
bool reaches(std::uintptr_t model)
{
    return portrait::wants(model) || vanacore_gfx_shadow_reaches(reinterpret_cast<const float(*)[4]>(model + kCorners)) != 0;
}

bool is_behind(std::uintptr_t model)
{
    for (int i = 0; i < g_nbehind; ++i)
        if (g_behind[i] == model)
            return true;
    return false;
}

// The update has a model wholly behind the camera: 1 when it's to go on the list all the same
int __cdecl let_through(std::uintptr_t model)
{
    return reaches(model) ? 1 : 0;
}

// The update has set a model's depth: one behind the camera that's to be drawn all the same gets the same distance in front of it
void __cdecl depth_set(std::uintptr_t model)
{
    float& depth = *reinterpret_cast<float*>(model + kDepth);
    if (!(depth < 0.0f) || *reinterpret_cast<const std::uint16_t*>(model + kWhy) != 0 || g_nbehind >= kMostBehind || !reaches(model))
        return;
    g_behind[g_nbehind++] = model;
    depth = depth < -0.1f ? -depth : 0.1f;
    *reinterpret_cast<float*>(model + kDepth2) = depth;
}

// In place of the update's marks (kMarks)
__declspec(naked) void behind_entry()
{
    __asm {
        pushad
        push esi
        call let_through
        add esp, 4
        test eax, eax
        popad
        jz marks
        jmp dword ptr [g_marked]
    marks:
        mov byte ptr [esi + 0B0h], 1
        or byte ptr [esi + 0B2h], 1
        jmp dword ptr [g_marked]
    }
}

// In place of the update's test after the depth (kDepthSet)
__declspec(naked) void depth_entry()
{
    __asm {
        cmp dword ptr [esp + 40h], 0
        jne kept
        pushad
        push esi
        call depth_set
        add esp, 4
        popad
    kept:
        mov eax, dword ptr [esp + 40h]
        test eax, eax
        jmp dword ptr [g_depth_tested]
    }
}

int __fastcall check(std::uintptr_t at, void* edx, CheckArgs args)
{
    const int seen = g_check(at, edx, args);
    const std::uintptr_t model = at - kCheck;
    return seen != 0 || !(is_behind(model) || reaches(model)) ? seen : kForShadow;
}

// Whether a model is drawn for its shadow alone, by the last check of it
bool for_shadow(std::uintptr_t model)
{
    return *reinterpret_cast<const int*>(model + kSeen) == kForShadow || is_behind(model);
}

// Whose model is about to be drawn, for the renderer; a number no entity has for one that is nobody's
unsigned owner(std::uintptr_t model)
{
    const auto entity = *reinterpret_cast<const std::uintptr_t*>(model + kEntity);
    const unsigned id = entity != 0 ? *reinterpret_cast<const std::uint32_t*>(entity + kServerId) : 0;
    return id != 0 ? id : 0xFFFFFFFFu;
}

// Drawn for its shadow alone, a model is left marked as the game marks one it doesn't draw: no name over it, and not to be
// targeted, as without this. Nor is it one of the models the game draws a frame at most: those have a count of their own, held to
// the same limit, so none in view is left undrawn for them, nor a tree behind the camera for a crowd in front of it
void __fastcall draw(std::uintptr_t model, void* edx)
{
    portrait::stand_in(model, g_draw, g_drawn);
    // the game's check comes every fourth frame, and a shadow that has just come into view would be that late
    if (int& seen = *reinterpret_cast<int*>(model + kSeen); seen == 0 && g_check != nullptr && reaches(model))
        seen = kForShadow;
    const std::int32_t drawn = g_drawn != nullptr ? *g_drawn : 0;
    const std::int32_t from = for_shadow(model) ? g_alone : drawn;
    if (g_drawn != nullptr)
        *g_drawn = from;
    const auto entity = *reinterpret_cast<const std::uintptr_t*>(model + kEntity);
    const bool glows = entity != 0 && weaponglow::any(); // (vana.world.glow)
    if (glows)
        weaponglow::drawing(*reinterpret_cast<const std::uint32_t*>(entity + kIndex), *reinterpret_cast<const std::uint32_t*>(entity + kServerId));
    const bool named = vanacore_gfx_models_wanted() != 0;
    if (named) {
        const unsigned id = owner(model);
        vanacore_gfx_set_model(id);
        if (decorations::placed(id))
            vanacore_gfx_set_model_bare();
    }
    portrait::drawing(model);
    g_draw(model, edx);
    portrait::drawn();
    if (glows)
        weaponglow::drawing(0, 0);
    if (named)
        vanacore_gfx_set_model(0);
    const bool alone = for_shadow(model); // the draw may have checked it
    if (g_drawn != nullptr) {
        const std::int32_t more = *g_drawn - from;
        *g_drawn = alone ? drawn : drawn + more;
        g_alone += alone ? more : 0;
    }
    if (!alone)
        return;
    *reinterpret_cast<std::uint8_t*>(model + kHidden) = 1;
    *reinterpret_cast<std::uint8_t*>(model + kWhy) |= 1;
}

bool point_call(std::uintptr_t rel, const void* to)
{
    const auto by = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(to) - (rel + 4));
    DWORD protect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(rel), 4, PAGE_EXECUTE_READWRITE, &protect))
        return false;
    std::memcpy(reinterpret_cast<void*>(rel), &by, 4);
    VirtualProtect(reinterpret_cast<void*>(rel), 4, protect, &protect);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(rel), 4);
    return true;
}

// The game's draw of a model, for both what's here: the shadows of those off screen, and whose model each one is
bool hook_draw(HMODULE game)
{
    if (!g_draw_searched) {
        g_draw_searched = true;
        const std::uintptr_t function = scan::find(game, kDraw);
        if (function == 0 || !imports::detour(reinterpret_cast<Draw>(function), kDrawPrologue, &draw, g_draw))
            log::write(L"Graphics: the game's draw of its models wasn't found or couldn't be hooked");
    }
    return g_draw != nullptr;
}

void install()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t marks = scan::find(game, kBehind), call = scan::find(game, kCheckCall), depth = scan::find(game, kDepthSet);
    // the draw first: what the others let through, it marks
    if (marks == 0 || call == 0 || depth == 0 || scan::find(game, kBox) == 0 || !hook_draw(game)) {
        log::write(L"Graphics: the game's checks of its models weren't found: one off screen casts no shadow into view");
        return;
    }
    g_drawn = crowd::models_drawn();
    std::int32_t by = 0;
    std::memcpy(&by, reinterpret_cast<const void*>(call + kCheckRel), 4);
    g_check = reinterpret_cast<Check>(call + kCheckRel + 4 + by);
    g_marked = marks + kMarked;
    g_depth_tested = depth + kDepthTested;
    const bool in = point_call(call + kCheckRel, reinterpret_cast<const void*>(&check)) &&
                    imports::jump(reinterpret_cast<void*>(depth), reinterpret_cast<void*>(&depth_entry)) &&
                    imports::jump(reinterpret_cast<void*>(marks + kMarks), reinterpret_cast<void*>(&behind_entry));
    log::write(in ? L"Graphics: a model off screen is drawn while its shadow reaches the view"
                  : L"Graphics: a model off screen couldn't be drawn for its shadow (its code couldn't be changed)");
}

} // namespace

void update()
{
    g_nbehind = 0;
    g_alone = 0;
    if (!g_searched && (vanacore_gfx_shadow_reaches(nullptr) != 0 || portrait::any()))
        install();
    if (!g_draw_searched && (vanacore_gfx_models_wanted() != 0 || weaponglow::any() || portrait::any()))
        if (const HMODULE game = GetModuleHandleW(L"FFXiMain.dll"))
            hook_draw(game);
}

} // namespace vanacore::modelcasters
