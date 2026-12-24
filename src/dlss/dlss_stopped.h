// The upscaler (or frame generation) no longer making its pictures, found on this side. A frame that fails leaves its output as
// the last good one left it, and the game went on showing that for good: the 3D scene stood still on one picture while the names
// and the interface, which the game draws over it itself, moved on (an AMD card with driver trouble, 2026-12-24). It happens
// where the graphics driver resets this process's device alone, the game's own going on, or where the upscaler refuses every
// frame. The game is told (the state FAILED; frame generation, that it isn't here), and draws as when the helper gives up for
// any other reason: FSR 1 in FSR's place, the scene at its own size in DLSS's. Part of dlss_helper.cpp, inside its namespace.

namespace stopped {

constexpr int kMost = 30; // frames failed running before it's given up: one alone (a resize) isn't the end of it

int g_scene_failed = 0; // the upscaler's, running
int g_made_failed = 0;  // frame generation's

// A frame through the upscaler: NGX's answer, or FSR's. The first to fail is said
void scene(NVSDK_NGX_Result ngx, ffxReturnCode_t fsr)
{
    static bool said = false;
    const bool failed = NVSDK_NGX_FAILED(ngx) || fsr != FFX_API_RETURN_OK;
    g_scene_failed = failed ? g_scene_failed + 1 : 0;
    if (!failed || said)
        return;
    said = true;
    if (NVSDK_NGX_FAILED(ngx))
        say("DLSS helper: DLSS failed on a frame (0x%08X)", ngx);
    else
        say("FSR helper: FSR failed on a frame (FSR API error %u)", static_cast<unsigned>(fsr));
}

// ... and one through frame generation, NVIDIA's or AMD's
void made(NVSDK_NGX_Result ngx, ffxReturnCode_t amd)
{
    static bool said = false;
    const bool failed = NVSDK_NGX_FAILED(ngx) || amd != FFX_API_RETURN_OK;
    g_made_failed = failed ? g_made_failed + 1 : 0;
    if (!failed || said)
        return;
    said = true;
    if (NVSDK_NGX_FAILED(ngx))
        say("DLSS helper: frame generation failed on a frame (0x%08X)", ngx);
    else
        say("%s: AMD's frame generation failed on a frame (FSR API error %u)", g_who, static_cast<unsigned>(amd));
}

// Before each frame: whether the upscaler is through, and why
bool upscaler(std::string& why)
{
    char text[120];
    const HRESULT removed = crash::device_removed();
    if (removed != S_OK)
        snprintf(text, sizeof text, "the graphics driver reset it (0x%08X)", static_cast<unsigned>(removed));
    else if (g_scene_failed >= kMost)
        snprintf(text, sizeof text, "%d frames running failed", g_scene_failed);
    else
        return false;
    why = text;
    return true;
}

// ... and whether frame generation alone is (once: counted afresh when it's asked for again)
bool framegen(std::string& why)
{
    if (g_made_failed < kMost)
        return false;
    why = "frame generation failed on " + std::to_string(g_made_failed) + " frames running";
    g_made_failed = 0;
    return true;
}

} // namespace stopped
