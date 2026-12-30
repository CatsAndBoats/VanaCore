/* d3d8_ride_view.h: an include unit of d3d8.c. The game's camera on a ride (d3d8_ride_sky.h), from the view the game sets.
 *
 * The game draws an effect with no view at all, its world matrix placing it in the camera's space, the camera's turn in it: where
 * the effect is in the world takes the camera to say. The scene's (scene_view) comes from the zone's own draws, and on a ride
 * nearly all there is to see is effects: with the train out of the picture (the free camera) there's none. The view itself is
 * set each frame before the world is drawn, whatever is in the picture. */
#pragma once

static float g_ride_view[16]; /* the last view set that is a camera's in the world: a turn and a place; [15] 0 none yet */

/* a view matrix's upper three rows are a turn alone: nothing of a projection's, each a unit long */
static int ride_rigid(const float* m)
{
    if (m[3] != 0.0f || m[7] != 0.0f || m[11] != 0.0f || m[15] != 1.0f)
        return 0;
    for (int r = 0; r < 3; ++r)
    {
        const float* v = m + 4 * r;
        if (!(fabsf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] - 1.0f) < 0.002f))
            return 0;
    }
    return 1;
}

/* SetTransform's, a view set */
static void ride_view_note(const float* v)
{
    if ((v[12] != 0.0f || v[13] != 0.0f || v[14] != 0.0f) && ride_rigid(v))
        memcpy(g_ride_view, v, sizeof g_ride_view);
}

/* no view: the identity, as the game draws its effects */
static int view_none(const float* v)
{
    static const float I[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    return !memcmp(v, I, sizeof I);
}
