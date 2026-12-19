// What dlss.log says of the upscaler and DLSS 5 in plain lines: what was asked for with each new size or setting, whether
// DLSS 5 ran (or why it didn't) and its settings, and at the helper's end how many frames went through each. Part of
// dlss_helper.cpp, inside its namespace (g_nr, say and the rest are its).

namespace notes {

uint64_t g_frames = 0, g_nr_frames = 0; // through the upscaler, and those of them through DLSS 5 as well
double g_nr_ms = 0.0;                   // DLSS 5's own work on the graphics card, over the frames timed
uint64_t g_nr_timed = 0;
bool g_nr_said = false; // "running" said since the textures were last made

const char* quality(int q)
{
    switch (q) {
    case NVSDK_NGX_PerfQuality_Value_DLAA: return "DLAA, full size";
    case NVSDK_NGX_PerfQuality_Value_MaxQuality: return "quality";
    case NVSDK_NGX_PerfQuality_Value_Balanced: return "balanced";
    case NVSDK_NGX_PerfQuality_Value_MaxPerf: return "performance";
    case NVSDK_NGX_PerfQuality_Value_UltraPerformance: return "ultra performance";
    default: return "another quality";
    }
}

// DLSS 5's settings as the game has them now (/vana's, [graphics.effects] dlss5_*)
std::string settings(const VanaDlssShared* sh)
{
    const char* style = sh->nr_style == 1 ? "natural" : sh->nr_style == 2 ? "cinematic" : "default";
    char skin[16] = "its own", limit[16] = "none";
    if (sh->nr_skin >= 0.0f)
        snprintf(skin, sizeof skin, "%.2f", sh->nr_skin);
    if (sh->nr_brighten > 0.0f)
        snprintf(limit, sizeof limit, "%.2fx", sh->nr_brighten);
    char text[320];
    snprintf(text, sizeof text,
             "style %s, intensity %.2f, tone %.2f, structure %.2f, skin %s, mask %s, amount %.2f, colour %.2f, "
             "brightening limit %s, the game's effects %s",
             style, sh->nr_intensity, sh->nr_tone, sh->nr_structure, skin, sh->nr_auto_mask ? "on" : "off", sh->nr_mix,
             sh->nr_colour, limit, sh->nr_fx ? "kept out of it" : "through it");
    return text;
}

// New textures (take_inputs, DLSS made): whether DLSS 5 goes with them, said here where it doesn't (nr_make and nr_gone
// say the rest). The game doesn't ask where it's off, or where it can't run
void made(const VanaDlssShared* sh)
{
    g_nr_said = false;
    if (!sh->nr)
        say("DLSS helper: DLSS 5: not running: %s", !g_nr_available                ? g_nr_why.c_str()
                                                    : VANA_DLSS5_CARD(g_device_id) ? "its switch is off"
                                                                                   : "this isn't an RTX 50 card (or its switch is off)");
    else if (!VANA_DLSS5_CARD(g_device_id))
        say("DLSS helper: DLSS 5: tried on a card it isn't for (Allow on any RTX card is on)");
    else if (!g_nr_available)
        say("DLSS helper: DLSS 5: on in the settings, not running: %s", g_nr_why.c_str());
    else if (sh->color_format != DXGI_FORMAT_R16G16B16A16_FLOAT)
        say("DLSS helper: DLSS 5: on in the settings, not running: the game's colour came in format %d, not the one it takes",
            static_cast<int>(sh->color_format));
}

// A frame done, through DLSS 5 (nr) or not: its first is said with its settings, and the settings again once a change has
// held still for a second (a slider dragged changes them every frame), 200 times a run at most
void frame(const VanaDlssShared* sh, bool nr)
{
    ++g_frames;
    if (!nr)
        return;
    ++g_nr_frames;
    if (g_gpu_nr_ms > 0.0f)
        g_nr_ms += g_gpu_nr_ms, ++g_nr_timed;
    static float seen[10], said[10];
    static ULONGLONG since = 0;
    static int lines = 0;
    const float now[10] = {static_cast<float>(sh->nr_style), sh->nr_intensity, sh->nr_tone, sh->nr_structure, sh->nr_skin,
                           static_cast<float>(sh->nr_auto_mask), sh->nr_mix, sh->nr_colour, sh->nr_brighten,
                           static_cast<float>(sh->nr_fx)};
    const ULONGLONG at = GetTickCount64();
    if (memcmp(seen, now, sizeof now) != 0)
        memcpy(seen, now, sizeof now), since = at;
    const bool changed = memcmp(said, now, sizeof now) != 0 && at - since >= 1000;
    if ((g_nr_said && !changed) || lines >= 200)
        return;
    ++lines;
    say("DLSS helper: DLSS 5: %s: %s", g_nr_said ? "settings changed" : "running", settings(sh).c_str());
    g_nr_said = true;
    memcpy(said, now, sizeof now);
}

// The helper's end: what ran
void end()
{
    const auto all = static_cast<unsigned long long>(g_frames), nr = static_cast<unsigned long long>(g_nr_frames);
    if (g_fsr_mode)
        say("%s: %llu frames through FSR", g_who, all);
    else if (g_nr_frames == 0)
        say("%s: %llu frames through DLSS, none of them through DLSS 5", g_who, all);
    else
        say("%s: %llu frames through DLSS, %llu of them through DLSS 5 (%.1f ms each on the graphics card)", g_who, all, nr,
            g_nr_timed ? g_nr_ms / static_cast<double>(g_nr_timed) : 0.0);
}

} // namespace notes
