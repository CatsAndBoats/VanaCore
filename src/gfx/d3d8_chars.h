/* The characters near the player, as the front end hands them on (d3d8.c includes this inside its VANACORE part; it is no file
 * of its own): the list the core gives each frame (d3d8_set_characters), kept for the lamp lights' shadows and passed to the
 * snow's trails and the sand's prints, and what a character's draw is given to before it goes out (character_draw_hooks). */
#pragma once

/* The characters and fixtures near the player (d3d8_set_characters): where each stands (x, height, y), then a character's
 * hitbox size or -1 for a fixture (a home point, a waypoint, a streetlamp) */
static float g_chars[256][4];
static unsigned g_nchars;

void d3d8_set_characters(const float* xyzr, unsigned count)
{
    g_nchars = count < 256 ? count : 256;
    if (g_nchars)
        memcpy(g_chars, xyzr, sizeof(float) * 4 * g_nchars);
    snow_set_characters(xyzr, g_nchars); /* (the snow's footprints follow them) */
    sand_set_characters(xyzr, g_nchars); /* (and the sand's) */
    gfx_lamp_chars_set(xyzr, g_nchars); /* (and the lamp lights' shadows are cast from them: gfx_shared.h) */
}

static void snowprints_character_draw(const GfxDraw* d); /* d3d8_snowprints.h */

/* a character's draw, before it goes out (draw_packet, once scene_char has said it is one) */
static void character_draw_hooks(GfxDraw* d)
{
    if (!d->is_char)
        return;
    snow_character_draw(d); /* its feet, and lowered into the snow it stands in (snow.c) */
    sand_character_draw(d); /* its feet, for the sand's prints (sand.c) */
    snowprints_character_draw(d); /* ... and for the prints in the settling snow (d3d8_snowprints.h) */
}
