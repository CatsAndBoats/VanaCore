// An include unit of distance.cpp (in its scope: float_at, the effects' scripts). Which of the zone's effects are its water, for how
// far they're drawn: as far as the scenery round them (drawdistance), each one's fade moved out with it.
//
// The game draws most ponds, rivers and fountains as effects: a generator places a flat model and scrolls it, and the
// generator's script stops it past a distance of its own and its copies' fades them out before that (kEffectReach,
// kEffectFade). Bastok Markets' fountain (funmiz) fades from 70 to 90 yalms from the camera, so from across the square its basin
// stood dry, with nothing for VanaCore's water, or its reflections, to be drawn on (2026-12-23). In the zones' files 1,864
// effects are level sheets of water, most seen to 40 to 300 yalms.
#pragma once

constexpr std::ptrdiff_t kMakerSetup = 0xE4;   // a generator's steps for each copy as it's made (its own are at +0xE0, a copy's each frame +0xE8)
constexpr std::ptrdiff_t kSetupModel = 0x08;   // step 0x01: what a copy is made of (a map model: the model), once loaded
constexpr std::ptrdiff_t kSetupKind = 0x21;    // ... and which kind of thing that is
constexpr std::uint8_t kKindModel = 0x0B;      // a model or a mesh (0x0E: a sprite, as flames and smoke are)
constexpr std::ptrdiff_t kModelName = 0x08, kModelNameSize = 16, kModelBox = 0x48; // its box: x from and to, y, z
constexpr float kSheetSize = 3.0f, kSheetRise = 0.5f; // a level sheet: at least this far each way over the ground, no taller

// The update of an effect's copies (FUN_1004a790, a thiscall on the generator): it keeps the generator at [esp+48h] all through,
// where kEffectFade's stubs read it from.  mov ebp,[ecx+0E8h]; mov [esp+48h],ecx; test ebp,ebp
constexpr char kEffectUpdate[] = "8B A9 E8 00 00 00 89 4C 24 48 85 ED";
constexpr std::uintptr_t kEffectUpdateReach = 0x1000; // how far before kEffectFade it is at most (0x695, 2025-12-26)

volatile float g_water_reach = 1.0f; // how many times their own distance water effects are drawn, read by the stubs (1 the game's)
bool g_water_fades = false;          // the generator can be read where the fade is: water's fade can be moved out

// Whether `model` is a map model whose box, scaled and turned as the effect places it, is a level sheet
bool level_sheet(const std::uint8_t* model, const float turn[3], const float scale[3])
{
    if (model == nullptr)
        return false;
    for (std::ptrdiff_t i = 0; i < kModelNameSize; ++i) { // (a mesh has no name there)
        const std::uint8_t c = model[kModelName + i];
        if (c < 0x20 || c > 0x7E)
            return false;
    }
    float size[3];
    for (int a = 0; a < 3; ++a) {
        const float from = float_at(model + kModelBox + a * 8), to = float_at(model + kModelBox + a * 8 + 4);
        size[a] = (to - from) * std::fabs(scale[a]);
        if (!(size[a] >= 0.0f && size[a] < 100000.0f))
            return false;
    }
    // turned about x, then y, then z: how much of each side of the box goes up
    const float sx = std::sin(turn[0]), cx = std::cos(turn[0]), sy = std::sin(turn[1]), cy = std::cos(turn[1]);
    const float sz = std::sin(turn[2]), cz = std::cos(turn[2]);
    const float up[3] = {std::fabs(cy * sz), std::fabs(sx * sy * sz + cx * cz), std::fabs(cx * sy * sz - sx * cz)};
    if (up[0] * size[0] + up[1] * size[1] + up[2] * size[2] > kSheetRise)
        return false;
    // level, so its thinnest side is the one that goes up: the other two lie over the ground
    const float thinnest = (std::min)({size[0], size[1], size[2]}), longest = (std::max)({size[0], size[1], size[2]});
    return size[0] + size[1] + size[2] - thinnest - longest >= kSheetSize;
}

// The steps that set up a generator's copies, from `step`: whether it makes water, a level sheet or (named: the generator is kept
// under one of the DAT's water directories) any model, a waterfall's say
bool water_walk(const std::uint32_t* step, bool named)
{
    const std::uint8_t* model = nullptr;
    float turn[3] = {}, scale[3] = {1.0f, 1.0f, 1.0f};
    for (int n = 0; n < 64; ++n) {
        const std::uint32_t type = *step & 0xFF, length = (*step >> 8) & 0x1F;
        if (type == 0 || length == 0)
            break;
        const auto* at = reinterpret_cast<const std::uint8_t*>(step);
        if (type == 0x01) { // what it's made of
            if (length < 9 || at[kSetupKind] != kKindModel)
                return false;
            if (named)
                return true;
            std::memcpy(&model, at + kSetupModel, sizeof model);
        } else if (type == 0x09 && length >= 4) {
            std::memcpy(turn, at + 4, sizeof turn);
        } else if (type == 0x0F && length >= 4) {
            std::memcpy(scale, at + 4, sizeof scale);
        }
        step += length;
    }
    return level_sheet(model, turn, scale);
}

// Whether what a generator makes is the zone's water
bool effect_water(const std::uint8_t* generator)
{
    const bool named = water::kept_as_water(reinterpret_cast<const char*>(generator));
    __try {
        const auto* step = *reinterpret_cast<const std::uint32_t* const*>(generator + kMakerSetup);
        return step != nullptr && water_walk(step, named);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// How many times its own distance an effect goes as the zone's water: as far as the scenery (1: not water, or the game's)
float water_scale(const std::uint8_t* generator)
{
    const float reach = g_water_reach;
    return reach > 1.0f && g_water_fades && generator != nullptr && effect_water(generator) ? reach : 1.0f;
}

// Whether kEffectFade at `site` is in the update the generator can be read in
bool water_fade_known(HMODULE game, std::uintptr_t site)
{
    const std::uintptr_t update = scan::find(game, kEffectUpdate);
    return update != 0 && update < site && site - update < kEffectUpdateReach;
}
