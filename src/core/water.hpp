#pragma once

#include <string>

// The game's water models, found as the game loads them (from XI on Anything, rubymatrix/xi-on-anything, host/host64.c): a
// map model under one of a zone DAT's water directories (mizu, umi1, sea, taki, kawa ...) is water, rivers and waterfalls
// too, and so is an effect mesh (type 0x1F) named or kept under one (Bibiki Bay's sea: umi1). The vertex buffers made or
// written while one loads are flagged in VanaCore's Direct3D 8 (vanacore_gfx_water_loading), for its
// water ([graphics] water, water.detect) and its debug view ([graphics.effects] debug=11). Each zone's count is logged
// ("Water: zone ...").
namespace vanacore::water {

// Each frame with VanaCore's Direct3D 8 (graphics::on_frame): the first time, hooks the game's map model and effect mesh
// loading; then, once
// the loading has gone quiet for two seconds, logs how many of the models and vertex buffers were water (once a zone, and
// again in it only for more water).
void on_frame();

// Whether a resource of the game's (a model, an effect's generator) is kept under one of a zone DAT's water directories. Only
// its names are read: neither hook is needed.
bool kept_as_water(const char* resource);

// [graphics] water.log=1: every map model and effect mesh the game loads logged with the directories above it, water or not (to find the
// names of more water directories).
void set_log(bool on);

// Whether anything wants the water models known ([graphics] water.detect, the debug view, water.log): the game's code is
// patched only then (from the first frame after), so a player who uses none of them runs the game's own loading.
void set_wanted(bool on);

// The zones VanaCore's water is never drawn in, the game's own left there (vanacore_gfx_set_water_zones_off), from
// addons\vanacore\vana\data\water_zones.json under `dir` (VanaCore.exe's folder), VanaCore's own, not a setting:
// { "zones": { "72": { "name": "Alzadaal Undersea Ruins", "water": false }, ... } }, and the zones whose water is seen into to a
// depth of their own ("depth": yalms, as [graphics] water.depth; vanacore_gfx_set_water_zone_depths), and the ones with a river laid by
// its level ("river": the world's y; vanacore_gfx_set_water_zone_rivers), and the ones whose sea's level is told ("sea": the same;
// vanacore_gfx_set_water_zone_seas). Read with the water's settings, again
// only once the file has changed; without it, water in every zone.
void read_zones(const std::wstring& dir);

} // namespace vanacore::water
