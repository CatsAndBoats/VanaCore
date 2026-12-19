// True Sky: [graphics] sky* read into a VanaSky for the graphics (vanacore_gfx_set_sky), from apply_live.
// An include unit of graphics.cpp (its readers are in scope), as graphics_rain.h is.

// a cloud setting's least and most (sky.clouds.<what>.min and .max: the /vana panel's two-pin sliders), each low to high
static void read_sky_pins(const wchar_t* what, float lo, float hi, float low, float high, float* out)
{
    birds_pins((std::wstring(L"sky.clouds.") + what).c_str(), lo, hi, low, high, out); // (graphics_birds.h)
}

// sky.clouds.held=<amount> <size> <height> <streaks> <dusk> (this session only, ini::session_only): the clouds of a moment kept in
// VanaCam (vana.graphics.clouds), shown as they were over the pins above, while it holds a weather. dusk as VanaSky.dusk
static void hold_sky_clouds(VanaSky& sky)
{
    const std::wstring text = read(L"graphics", L"sky.clouds.held");
    float amount = 0.0f, size = 0.0f, height = 0.0f, streaks = 0.0f;
    int dusk = -1;
    if (text.empty() || swscanf_s(text.c_str(), L"%f %f %f %f %d", &amount, &size, &height, &streaks, &dusk) != 5)
        return;
    sky.amount[0] = sky.amount[1] = std::clamp(amount, 0.0f, 2.0f);
    sky.size[0] = sky.size[1] = std::clamp(size, 0.1f, 4.0f);
    sky.height[0] = sky.height[1] = std::clamp(height, 0.5f, 3.0f);
    sky.streaks[0] = sky.streaks[1] = std::clamp(streaks, 0.0f, 3.0f);
    sky.dusk = std::clamp(dusk, -1, 1);
}

static void read_sky(When when)
{
    // [graphics] sky=0|1 (off by default): VanaCore's sky in place of the game's dome (src/gfx/sky.c; Direct3D 12): the dome's own
    // colours drawn again (True Sky's first phase, research/true-sky.md), and over them, with sky.clouds (on), VanaCore's clouds,
    // moving with the wind, as many and as dark as the weather makes them. Five have a least and a most (.min, .max), each
    // zone-in's clouds picked between them (sky.c clouds_roll): sky.clouds.amount (0 to 2, times the weather's),
    // sky.clouds.speed (0 to 10), sky.clouds.size (0.1 to 4),
    // sky.clouds.height (0.5 to 3, how high they seem: higher, smaller overhead and more squeezed toward the horizon),
    // sky.clouds.streaks (0 to 3, the high curling streaks, times the weather's). (One value each till 2026-12-18, under the key
    // alone: not read, as presets and resets wrote it whether or not the player had picked it.) sky.clouds.brightness (0 to 2).
    // sky.clouds.parallax (on): three decks of clouds, the higher the slower, in place of the one. sky.gameclouds=1 keeps the game's
    // own cloud layers over them (off: left out, they cover the whole sky). sky.clouds.below (0 to 2, 1: the Sky zones only).
    // sky.log=1: a line as it takes the dome or not
    VanaSky sky{};
    sky.enabled = flag(L"sky", false) ? 1 : 0;
    sky.log = flag(L"sky.log", false) ? 1 : 0;
    sky.clouds = flag(L"sky.clouds", true) ? 1 : 0;
    read_sky_pins(L"amount", 0.4f, 1.0f, 0.0f, 2.0f, sky.amount);
    if (weather_held() >= 0) // VanaCam's weather: its own cover, not /vana's more or fewer
        sky.amount[0] = sky.amount[1] = 1.0f;
    read_sky_pins(L"speed", 0.5f, 1.5f, 0.0f, 10.0f, sky.speed);
    read_sky_pins(L"size", 0.5f, 1.0f, 0.1f, 4.0f, sky.size);
    read_sky_pins(L"height", 0.9f, 1.45f, 0.5f, 3.0f, sky.height);
    read_sky_pins(L"streaks", 0.5f, 1.25f, 0.0f, 3.0f, sky.streaks);
    sky.brightness = number(L"sky.clouds.brightness", 1.0f, 0.0f, 2.0f);
    sky.parallax = flag(L"sky.clouds.parallax", true) ? 1 : 0;
    sky.gameclouds = flag(L"sky.gameclouds", false) ? 1 : 0;
    // sky.clouds.below (1 as made): clouds under the camera too, seen looking down, in the Sky zones (Ru'Aun Gardens),
    // where the ground floats above them; 0 none, 2 in every zone (for looking at them)
    sky.below = static_cast<int>(number(L"sky.clouds.below", 1.0f, 0.0f, 2.0f));
    // sky.clouds.hide_upper=0 (on): in the Sky zones, the clouds overhead kept as well as the ones below
    sky.hide_upper = flag(L"sky.clouds.hide_upper", true) ? 1 : 0;
    // sky.clouds.below.sun (0 to 1, 0.4): how much of the sun's light the clouds below take with the sun overhead (seen
    // from above, their sunlit tops blow out white); all of it with the sun at the horizon
    sky.below_sun = number(L"sky.clouds.below.sun", 0.4f, 0.0f, 1.0f);
    // sky.clouds.below.streaks=0 (on): no high wisps and streaks over the clouds below
    sky.below_streaks = flag(L"sky.clouds.below.streaks", true) ? 1 : 0;
    // sky.clouds.cloudlets and sky.clouds.veils (0 to 3, 1: each times the weather's; 0 none): the thin sheets between the
    // clouds and the high streaks: small clouds in rows (a mackerel sky) and thin streaked sheets, each in patches, for a
    // short while at dawn and dusk only. And
    // sky.clouds.sunset (0 to 2, 1; 0 none): the low sun's colours on all the clouds, gold then orange then red
    sky.cloudlets = number(L"sky.clouds.cloudlets", 1.0f, 0.0f, 3.0f);
    sky.veils = number(L"sky.clouds.veils", 1.0f, 0.0f, 3.0f);
    sky.sunset = number(L"sky.clouds.sunset", 1.0f, 0.0f, 2.0f);
    sky.dusk = -1;
    if (weather_held() >= 0)
        hold_sky_clouds(sky);
    static int said = 0;
    if (sky.enabled != said && when != When::Quiet)
        log::write(sky.enabled ? L"Graphics: VanaCore's sky on (sky)" : L"Graphics: VanaCore's sky off (sky)");
    said = sky.enabled;
    vanacore_gfx_set_sky(&sky);
}
