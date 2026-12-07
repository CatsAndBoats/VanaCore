// Living Sand: [graphics] sand* read into a VanaSand for the graphics (vanacore_gfx_set_sand), from apply_live. An include unit of
// graphics.cpp (its readers and globals are in scope), kept out of it for its length.

bool g_sand_floors = false; // sand: the zone's floors are read for the sand ground too (track_focus)
bool g_sand_said = false;   // ... and whether the log has said it's on

// [graphics] sand=0|1 (Living Sand, off by default): the ground the zone's collision calls sand (terrain 3: the deserts, the
// beaches, the caves' sand floors) drawn again over the game's, alive (src/gfx/sand.c): sand.ripples (0 to 2, the wind's ripples),
// sand.depth (0 to 2, how deep they and the footprints are carved), sand.glints (0 to 2, the grains' sparkle in the sun),
// sand.prints (footprints where players, NPCs and monsters walk), sand.fade (seconds a print takes to fill in, 5 to 3600; the wind
// fills it faster), sand.kick (0 to 2, grains thrown up at each step), sand.drift (0 to 2, sand blowing along the ground and off
// the dunes' crests), sand.shimmer (0 to 2, the heat's over the far sand by day), sand.wet (0 to 2, the shore's and the rain's
// darker sand), sand.haze (0 to 2, the far dunes in a warm haze of dust glowing toward the sun), sand.glow (0 to 2, the sun's
// sheen along the ripples, the crests lit against it, the gold shimmer and the motes in its path), sand.twisters (the storms'
// whirlwinds drawn again as churning funnels of dust in place of the game's flat ones; on by default), sand.grain (0 to 2, the sand's own fine grain
// over the game's blurred sand, near you), sand.quality (0 without the parallax and the fine glints, 1 all), sand.view (debug: 1 the sand found, 2 its normal, 3 the
// prints, 4 where the ripples stand). Both renderers. Snow Trails' snow.sand stands down while it's on (no prints twice)
void apply_sand(When when)
{
    VanaSand sand{};
    sand.enabled = flag(L"sand", false) ? 1 : 0;
    sand.ripples = number(L"sand.ripples", 1.0f, 0.0f, 2.0f);
    sand.depth = number(L"sand.depth", 1.0f, 0.0f, 2.0f);
    sand.glints = number(L"sand.glints", 1.0f, 0.0f, 2.0f);
    sand.prints = flag(L"sand.prints", true) ? 1 : 0;
    sand.fade = number(L"sand.fade", 240.0f, 5.0f, 3600.0f);
    sand.kick = number(L"sand.kick", 1.0f, 0.0f, 2.0f);
    sand.drift = number(L"sand.drift", 1.0f, 0.0f, 2.0f);
    sand.shimmer = number(L"sand.shimmer", 1.0f, 0.0f, 2.0f);
    sand.wet = number(L"sand.wet", 1.0f, 0.0f, 2.0f);
    sand.haze = number(L"sand.haze", 1.0f, 0.0f, 2.0f);
    sand.glow = number(L"sand.glow", 1.0f, 0.0f, 2.0f);
    sand.twisters = flag(L"sand.twisters", true) ? 1 : 0;
    sand.grain = number(L"sand.grain", 1.0f, 0.0f, 2.0f);
    sand.quality = static_cast<int>(number(L"sand.quality", 1.0f, 0.0f, 1.0f) + 0.5f);
    sand.view = static_cast<int>(number(L"sand.view", 0.0f, 0.0f, 4.0f) + 0.5f);
    g_sand_floors = sand.enabled != 0;
    if ((sand.enabled != 0) != g_sand_said && when != When::Quiet)
        log::write(sand.enabled ? L"Graphics: Living Sand on (sand)" : L"Graphics: Living Sand off (sand)");
    g_sand_said = sand.enabled != 0;
    vanacore_gfx_set_sand(&sand);
}
