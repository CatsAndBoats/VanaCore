/* d3d8_scene_early.h: an include unit of d3d8.c, just before scene_effect_ends (g_scene, sky_sheet). An effect drawn ahead of the
 * game's order, which mustn't end the world's scene there. It is no file of its own. */
#pragma once

/* The game draws a new effect first of all its see-through things for its first frame, before the sky's sheets and the zone's own
 * see-through pieces, and among the other effects after them from the next. Ending the scene at it left all of those out of that
 * one frame: Giddeus, 1 frame in 30, 91 draws early, the river's sheet with them - unmarked as water, so the settled snow lay on
 * its banks for that frame and they flickered (2026-12-24). So an effect that would end the scene before any of the wide sheets
 * (sky_sheet), when the frame before ended after one, is let by and the next ends it. No more than EARLY_MOST a frame, nor in
 * more than EARLY_FRAMES frames running: past those the order is the game's own now (indoors, a zone without such sheets) and the
 * scene ends at the first effect as ever; that end being before any sheet, none is let by after it either */
#define EARLY_MOST 4
#define EARLY_FRAMES 3
static struct
{
    uint32_t frame;  /* the frame `sheet` and `let` are of */
    int sheet, let;  /* a wide sheet drawn into the world this frame; effects let by */
    int after;       /* the last scene an effect ended, ended after a sheet */
    int run;         /* frames running with an effect let by, up to the last */
} g_early;

static void early_frame(void)
{
    if (g_early.frame == g_scene.frame)
        return;
    g_early.run = g_early.let && g_early.frame + 1 == g_scene.frame ? g_early.run + 1 : 0;
    g_early.frame = g_scene.frame, g_early.sheet = g_early.let = 0;
}

/* a see-through draw round the camera, into the world before its scene's end: is it one of the wide sheets */
static void early_sheet(const GfxDraw* d, uint32_t nverts)
{
    early_frame();
    if (!g_early.sheet)
        g_early.sheet = sky_sheet(d, nverts);
}

/* an effect that would end the scene: 1 to let it by */
static int early_effect(void)
{
    early_frame();
    if (!g_early.sheet && g_early.after && g_early.let < EARLY_MOST && g_early.run < EARLY_FRAMES)
        return ++g_early.let;
    g_early.after = g_early.sheet;
    return 0;
}
