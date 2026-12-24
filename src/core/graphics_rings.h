// How far the zone and its objects are drawn, in yalms ([graphics] drawdistance and drawdistance.objects). An include unit of
// graphics.cpp (inside its namespace); distance_rings.h draws by them.

// A ring from [graphics] `key`: "600y" is 600 yalms. A plain number is a multiplier of the game's distance, as both were till
// the rings (2026-12-23) and as presets saved before them have it: `times` yalms each. Under 50 yalms, 0 (the game's)
float ring(const wchar_t* key, float fallback, float times)
{
    std::wstring text = read(L"graphics", key);
    if (text.empty())
        return fallback;
    const bool yalms = text.back() == L'y' || text.back() == L'Y';
    if (yalms)
        text.pop_back();
    wchar_t* end = nullptr;
    const float value = std::wcstof(text.c_str(), &end);
    if (end == text.c_str() || *end != L'\0' || !(value >= 0.0f && value <= (yalms ? 20000.0f : 100.0f))) {
        log::write(L"Graphics: %ls=%ls%ls isn't a distance in yalms (600y) or a multiplier from 0 to 100; ignored", key, text.c_str(),
                   yalms ? L"y" : L"");
        return fallback;
    }
    const float reach = yalms ? value : value <= 1.0f ? 0.0f : value * times;
    return reach < 50.0f ? 0.0f : reach;
}

// drawdistance (World and Scenery) and drawdistance.objects (Objects), 1250 yalms each when not set; with
// drawdistance.enabled=0 the game's own. Objects not set stay the game's with World and Scenery at the game's: out to its whole
// distance they'd be far more than the game draws, for someone who asked for less
void read_rings(bool on)
{
    constexpr float kDefault = 5.0f * distance::kRingScenery;
    g_distance.world = on ? ring(L"drawdistance", kDefault, distance::kRingScenery) : 0.0f;
    g_distance.scenery = 1.0f; // (with no ring: the game's own distance)
    g_distance.objects = on ? ring(L"drawdistance.objects", g_distance.world > 0.0f ? kDefault : 0.0f, distance::kRingObjects) : 0.0f;
}

// The zone at a multiplier of its own instead (the boats', the Throne Room): at the game's own distance or nearer, its objects
// are the game's too
void zone_at(float multiplier)
{
    g_distance.world = 0.0f;
    g_distance.scenery = multiplier;
    if (multiplier <= 1.0f)
        g_distance.objects = 0.0f;
}
