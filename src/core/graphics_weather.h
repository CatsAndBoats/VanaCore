// VanaCore's weathers other than rain: [graphics] weather* read into a VanaWeather for the graphics (vanacore_gfx_set_weather_fx,
// d3d8_weather.h), from apply_live. An include unit of graphics.cpp (its readers and globals are in scope), as graphics_rain.h is.

static bool g_weather_shelter = false; // the weathers want the zone's roofs (track_focus)
static int g_weather_preview = -1;     // weather.preview: the weather shown whatever the server's, -1 none
static bool g_weather_borrow = true;   // weather.sky: a weather the zone has no look for borrows another zone's (track_weather_look)

static void read_weather(When when)
{
    // [graphics] weather=0|1 (on by default): particles in the air in the server's weathers other than rain, in a zone whose model
    // DAT has that weather: embers in hot spells and heat waves, leaves in wind and gales (dust in dust and sand storms: switched
    // off for now, d3d8_weather.h WX_DUST), snow and blizzards, motes of light in auroras and stellar glare, ash in gloom and darkness; none under roofs (the
    // rain's shelter, rain.shelter). weather.<kind> (0 none to 3, 1 as made) how much of each.
    VanaWeather wx{};
    wx.on = flag(L"weather", true) ? 1 : 0;
    static const wchar_t* const kinds[6] = {L"weather.fire", L"weather.dust", L"weather.wind", L"weather.snow", L"weather.light", L"weather.dark"};
    for (int i = 0; i < 6; ++i)
        wx.amount[i] = number(kinds[i], 1.0f, 0.0f, 3.0f);
    // weather.preview=<0x057's id> (/vana's Weather preview, this session only: ini::session_only): that weather's particles
    // whatever the server's, -1 none. The game's own sky and light stay the zone's (/freecam weather changes those)
    wx.preview = static_cast<int>(number(L"weather.preview", -1.0f, -1.0f, 19.0f));
    // weather.wind.direction (0 to 360 degrees in the ground plane, 40 as made) the way the particles blow; weather.wind.drift=1
    // (on) lets it wander some 45 degrees either side over minutes, 0 holds it; weather.wind.strength (0 still to 3) times each
    // kind's own wind
    wx.wind_dir = number(L"weather.wind.direction", 40.0f, 0.0f, 360.0f);
    wx.wind = number(L"weather.wind.strength", 1.0f, 0.0f, 3.0f);
    wx.drift = flag(L"weather.wind.drift", true) ? 1 : 0;
    // weather.wind.fixed=1 blows every weather along weather.wind.direction; 0 (as made) each weather as it comes, and each
    // zone, picks a heading of its own
    wx.fixed = flag(L"weather.wind.fixed", false) ? 1 : 0;
    // weather.snow.settle=0|1 (on by default; Direct3D 12 with the effects on): the snow that falls settles - a coat of snow builds
    // up on the world's rocks, roofs and ledges and on players (not NPCs or monsters) where they're open to the sky, over
    // weather.snow.build seconds (the characters' three times as fast), and thaws over weather.snow.melt once it stops.
    // weather.snow.cover (0 none to 2) and weather.snow.chars (0 none to 1): how far it builds on the world and on the characters;
    // over 1 the paving's thin stretches and joints fill in
    wx.settle = flag(L"weather.snow.settle", true) ? 1 : 0;
    wx.settle_cover = number(L"weather.snow.cover", 1.0f, 0.0f, 2.0f);
    wx.settle_chars = number(L"weather.snow.chars", 1.0f, 0.0f, 1.0f);
    wx.settle_build = number(L"weather.snow.build", 90.0f, 5.0f, 3600.0f);
    wx.settle_melt = number(L"weather.snow.melt", 120.0f, 5.0f, 3600.0f);
    // weather.snow.prints (0 none to 1, 1 as made): players, NPCs and monsters leave prints in the settled snow as they walk, this
    // deep; the snow fills one in again over weather.snow.prints.fill seconds (180). weather.snow.paths (0 none to 1): where many
    // walk the snow wears thin, this far toward bare; it lies whole again weather.snow.paths.fill seconds (30) after the last step
    wx.prints = number(L"weather.snow.prints", 1.0f, 0.0f, 1.0f);
    wx.prints_fill = number(L"weather.snow.prints.fill", 180.0f, 5.0f, 3600.0f);
    wx.paths = number(L"weather.snow.paths", 1.0f, 0.0f, 1.0f);
    wx.paths_fill = number(L"weather.snow.paths.fill", 30.0f, 30.0f, 7200.0f);
    // weather.snow.relief (0 an even blanket to 1, 1 as made): on Stone Relief's paving the snow lies on the stones and thins
    // out down the joints between them, by a pattern in the world: drifted full in one stretch, the joints bare in the next
    wx.relief = number(L"weather.snow.relief", 1.0f, 0.0f, 1.0f);
    // weather.snow.relief.scale (0.25 to 4, 2.3 as made): how big those stretches are - the pattern's noise drawn this much larger
    wx.relief_scale = number(L"weather.snow.relief.scale", 2.3f, 0.25f, 4.0f);
    // weather.snow.relief.soft (0 crisp to 3, 1 as made): how gradually one stretch blends into the next, and the stones into the
    // joints. weather.snow.relief.detail (0 to 3, 0.6 as made): how much fine noise breaks up the stretches' line, 0 big smooth shapes
    wx.relief_soft = number(L"weather.snow.relief.soft", 1.0f, 0.0f, 3.0f);
    wx.relief_detail = number(L"weather.snow.relief.detail", 0.6f, 0.0f, 3.0f);
    // weather.snow.brightness.min and .max (0.5 to 1.5, 1 and 1.25 as made): the settled snow's colour, times, at night and
    // by day, blended over 05:30 to 06:40 and 18:00 to 19:00 by the game's clock (d3d8_snowfall.h sf_bright). The single
    // weather.snow.brightness of before is .max's now (registry.cpp move_old_keys)
    wx.bright_night = number(L"weather.snow.brightness.min", 1.0f, 0.5f, 1.5f);
    wx.bright_day = number(L"weather.snow.brightness.max", 1.25f, 0.5f, 1.5f);
    // weather.snow.opacity (0 unseen to 2, 2 as made): how solid the settled snow is. Under 1 what it lies on shows through, the
    // world's and the players'; over 1 less and less of the ground does where it lies thick, none at 2 (thin stretches stay thin)
    wx.snow_opacity = number(L"weather.snow.opacity", 2.0f, 0.0f, 2.0f);
    // weather.snow.patches (0 an even sheet to 1, 0.5 as made): how thin the snow lies in patches on open ground, the ground seen
    // through it there. Not on Stone Relief's paving, which has its own bare stretches (weather.snow.relief)
    wx.patches = number(L"weather.snow.patches", 0.5f, 0.0f, 1.0f);
    wx.canopy_start = number(L"weather.snow.canopy.min", 55.0f, 0.0f, 100.0f);
    wx.canopy_end = std::max(wx.canopy_start, number(L"weather.snow.canopy.max", 100.0f, 0.0f, 100.0f));
    wx.relief_start = number(L"weather.snow.relief.fade.min", 25.0f, 0.0f, 200.0f);
    wx.relief_end = std::max(wx.relief_start, number(L"weather.snow.relief.fade.max", 79.0f, 0.0f, 200.0f));
    // weather.snow.in.<weather>=0|1: the weathers the snow lies in. snow (snow and blizzards) and clouds, on as made, and off
    // as made: clear, sun, fog, wind (wind and gales), light (auroras, stellar glare), dark (gloom, darkness). In one that is
    // not snow, snow falls too and settles as in a snowfall (d3d8_weather.h wx_snow_too). weather.snow.zones=1 (off as
    // made): only in a zone whose own files have snow or blizzards, whatever the weather
    static const struct { const wchar_t* key; unsigned bits; bool as_made; } lies[8] = {
        {L"weather.snow.in.snow", 1u << 12 | 1u << 13, true}, {L"weather.snow.in.clear", 1u << 0, false},
        {L"weather.snow.in.sun", 1u << 1, false},             {L"weather.snow.in.clouds", 1u << 2, true},
        {L"weather.snow.in.fog", 1u << 3, false},             {L"weather.snow.in.wind", 1u << 10 | 1u << 11, false},
        {L"weather.snow.in.light", 1u << 16 | 1u << 17, false}, {L"weather.snow.in.dark", 1u << 18 | 1u << 19, false}};
    for (const auto& w : lies)
        wx.settle_in |= flag(w.key, w.as_made) ? w.bits : 0u;
    wx.settle_zones = flag(L"weather.snow.zones", false) ? 1 : 0;
    // weather.held=<0x057's id> (VanaCam's Weather, this session only): that weather over a Weather preview and Randomise,
    // in any zone, as it is named - its particles there even with weather=0 or that kind at 0, and no snow in one that isn't snow
    const int held = weather_held();
    if (held >= 0) {
        static const signed char kind_of[20] = {-1, -1, -1, -1, 0, 0, -1, -1, 1, 1, 2, 2, 3, 3, -1, -1, 4, 4, 5, 5};
        wx.on = 1, wx.preview = held;
        wx.settle_in &= 1u << 12 | 1u << 13, wx.settle_zones = 0;
        if (kind_of[held] >= 0 && wx.amount[kind_of[held]] <= 0.0f)
            wx.amount[kind_of[held]] = 1.0f;
    }
    // weather.snow.force=1 (0 off): snow falls whatever the weather, rain and thunder too, outdoors in any zone, over the ticks
    // above, weather.snow.zones and a weather.snow of 0 (VanaCam's Falling snow); it settles as weather.snow.settle has it.
    // -1: no snow falls, in snow and blizzards too, the game's own (gamesnow.cpp) and VanaCore's, and none of VanaCore's lies
    const int force = static_cast<int>(number(L"weather.snow.force", 0.0f, -1.0f, 1.0f));
    wx.snow_force = force > 0 ? 1 : 0;
    g_snow_kept_out = force < 0;
    // ... and none of VanaCore's falls or lies on an airship (223 to 226, g_airship), whose files have sunshine alone: it lay on the
    // deck under the roof (issue 107). Only VanaCam's snow does, its Falling snow (1) or a weather it holds
    if (force < 0 || (g_airship && held < 0 && force == 0))
        wx.settle_in = 0, wx.amount[3] = 0.0f;
    if (wx.snow_force) {
        wx.settle_in = 0xFFFFFu, wx.settle_zones = 0;
        wx.amount[3] = wx.amount[3] > 0.0f ? wx.amount[3] : 1.0f;
    }
    // weather.snow.now (this session only: ini::session_only; /vana's Demo Showcase): 1 the settled snow whole at once while it
    // lies and gone at once when it stops; -1 it starts again from bare ground as it's set and builds as it falls, a zone just
    // come into too. Either settles it in snow and blizzards whatever weather.snow.settle and its tick (d3d8_snowfall.h sf_now)
    wx.snow_now = static_cast<int>(number(L"weather.snow.now", 0.0f, -1.0f, 1.0f));
    if (wx.snow_now != 0)
        wx.settle = 1, wx.settle_in |= 1u << 12 | 1u << 13;
    // Randomise on zone in (weather.random, off; vana\weatherpreview.lua rolls at each zone-in, weather.random.chance percent
    // of the time): the roll's weather shown as a preview's is (a Weather preview picked wins), its particles times
    // weather.roll.amount, its wind times weather.roll.wind along weather.roll.dir. The weather.roll.* keys are this session's only
    const int roll = static_cast<int>(number(L"weather.roll.id", -1.0f, -1.0f, 19.0f));
    if (wx.preview < 0 && roll >= 0 && flag(L"weather.random", false)) {
        wx.preview = roll;
        const float more = number(L"weather.roll.amount", 1.0f, 0.0f, 3.0f);
        for (float& a : wx.amount)
            a = std::min(a * more, 3.0f);
        wx.wind = std::min(wx.wind * number(L"weather.roll.wind", 1.0f, 0.0f, 3.0f), 3.0f);
        wx.wind_dir = number(L"weather.roll.dir", 0.0f, 0.0f, 360.0f), wx.fixed = 1;
    }
    g_weather_shelter = wx.on != 0;
    g_weather_preview = wx.preview;
    // weather.sky=0|1 (on): a weather the zone's files have no sky, fog and light for (a Weather preview, or the server's) takes
    // another zone's that has it (zoneweather::look): its sky and fog colour, and its fog's distance and its light as they change
    // there from a clear sky
    g_weather_borrow = flag(L"weather.sky", true) || held >= 0;
    static VanaWeather was{};
    static bool said = false;
    if (!said || std::memcmp(&was, &wx, sizeof wx) != 0) {
        if (when != When::Quiet)
            log::write(L"Graphics: the weathers %ls (fire %.2f, dust %.2f, wind %.2f, snow %.2f, light %.2f, dark %.2f; the wind %.0f degrees%ls, strength %.2f; snow %ls)%ls",
                       wx.on ? L"on" : L"off", wx.amount[0], wx.amount[1], wx.amount[2], wx.amount[3], wx.amount[4], wx.amount[5],
                       wx.wind_dir, wx.fixed ? (wx.drift ? L" fixed, drifting" : L" fixed") : L" each weather's own", wx.wind, wx.settle ? L"settles" : L"doesn't settle", wx.preview >= 0 ? L", previewing one" : L"");
        was = wx, said = true;
    }
    vanacore_gfx_set_weather_fx(&wx);
}

// How dark a weather (0x057's id) makes the day, 0 to 1: how far the lamps come on under it ([graphics.effects] elight_lamp_weather)
static float weather_dark(int weather)
{
    switch (weather) {
    case 3: case 8: case 12: return 0.5f;            // fog, a dust storm, snow
    case 6: return 0.6f;                             // rain
    case 9: case 13: case 14: case 18: return 0.8f;  // a sandstorm, a blizzard, thunder, gloom
    case 7: case 15: case 19: return 1.0f;           // a squall, a thunderstorm, darkness
    default: return 0.0f;
    }
}

// The look of a weather the zone has none of (a Weather preview, or a server's weather its files lack), borrowed from a zone
// that has it (zoneweather::look, read in the background) and handed over each frame (vanacore_gfx_set_weather_look,
// d3d8_weather_look.h); none in the meantime or where it isn't wanted, the last one fading out. From track_rain_weathers.
static void track_weather_look(unsigned zone)
{
    std::uint32_t server = 0, weather = 0;
    windower::state_world(server, weather);
    const int shown = g_weather_preview >= 0 ? g_weather_preview : server != 0 ? static_cast<int>(weather) : -1;
    // the sky's clouds as this weather has them ([graphics] sky.clouds); quickly while one is picked (VanaCam's, a Weather preview),
    // and for the few seconds the zone's takes to come back after it
    static ULONGLONG picked_at = 0;
    const ULONGLONG tick = GetTickCount64();
    if (g_weather_preview >= 0)
        picked_at = tick;
    vanacore_gfx_sky_weather(shown, picked_at != 0 && tick - picked_at < 5000 ? 1 : 0);
    vanacore_gfx_set_lamp_weather(weather_dark(shown));
    double minute = vanaclock::server_minute(server);
    vanaclock::held_minute(minute);
    zoneweather::Look look;
    VanaWeatherLook out{};
    if (g_weather_borrow && shown >= 0 && zoneweather::look(static_cast<int>(zone), shown, minute, look)) {
        out.active = 1;
        std::memcpy(out.fog, look.fog, sizeof out.fog);
        out.fog_ratio = look.fog_ratio;
        std::memcpy(out.amb_t, look.amb_t, sizeof out.amb_t), std::memcpy(out.sun_t, look.sun_t, sizeof out.sun_t);
        std::memcpy(out.amb_m, look.amb_m, sizeof out.amb_m), std::memcpy(out.sun_m, look.sun_m, sizeof out.sun_m);
        out.sky = look.sky ? 1 : 0;
        std::memcpy(out.slice, look.slice, sizeof out.slice), std::memcpy(out.elev, look.elev, sizeof out.elev);
    }
    static int said = -2;
    const int now = out.active ? shown : -1;
    if (now != said) {
        said = now;
        if (now >= 0)
            log::write(L"Graphics: weather %d has no look in zone %u's files: its sky, fog and light borrowed from zone %d's", now, zone,
                       zoneweather::look_donor(now));
    }
    vanacore_gfx_set_weather_look(&out);
}
