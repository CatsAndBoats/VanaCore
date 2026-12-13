// /freecam's roll (camera.cpp): Alt with Q leans the camera to its left, with E to its right (fly_roll_keys, fly_roll_step), and what
// that does to the view's axes and to a turn asked for on the screen (fly_roll_axes, fly_roll_turn).
// camera.cpp includes this inside its anonymous namespace, after camera_flykeys.h; it is no file of its own.
#pragma once

constexpr float kFlyRoll = 0.8f;   // radians a second
constexpr float kFlyLevel = 1e-4f; // radians from level that are level
constexpr float kFlyTurnAll = 6.2831853f;
float g_fc_roll = 0.0f;            // radians from level, the camera's top leaning to its right above 0: in [-pi, pi)
float g_fc_roll_pending = 0.0f;    // floaty: the roll asked for and not yet made
bool g_fc_roll_stopped = false;    // it came to level with the key held: it stays there till the key's let go
unsigned g_fc_roll_keys = 0;       // the keys that rolled it: they don't fly it till they're let go, the Alt let go first

void fly_roll_set(float roll)
{
    g_fc_roll = roll - kFlyTurnAll * std::floor(roll / kFlyTurnAll + 0.5f);
    g_fc_roll_pending = 0.0f;
}

// The way the keys down (`keys`, fly_keys()' bits) roll it: -1 left, 1 right, 0 not. Those that do, or did and are still held, are
// taken out of `keys`. Once a frame
float fly_roll_keys(unsigned& keys, bool alt)
{
    unsigned left = 0, right = 0;
    for (unsigned i = 0; i < std::size(kFlyKeys); ++i) {
        left |= kFlyKeys[i].vk == 'Q' ? 1u << i : 0u;
        right |= kFlyKeys[i].vk == 'E' ? 1u << i : 0u;
    }
    g_fc_roll_keys &= keys;
    if (alt)
        g_fc_roll_keys |= keys & (left | right);
    const unsigned rolling = alt ? g_fc_roll_keys : 0u;
    keys &= ~g_fc_roll_keys;
    const float way = ((rolling & right) != 0 ? 1.0f : 0.0f) - ((rolling & left) != 0 ? 1.0f : 0.0f);
    if (way == 0.0f)
        g_fc_roll_stopped = false;
    return way;
}

// Rolled `way` for `seconds`, `share` of what's asked for made now (floaty eases it in). On its way past level it stops there, so
// level is found again without a key of its own
void fly_roll_step(float way, float seconds, float share)
{
    if (way != 0.0f && !g_fc_roll_stopped) {
        const float from = g_fc_roll + g_fc_roll_pending, to = from + way * kFlyRoll * seconds;
        g_fc_roll_stopped = std::fabs(from) > kFlyLevel && (from * to < 0.0f || std::fabs(to) <= kFlyLevel); // (from level it leaves)
        g_fc_roll_pending = (g_fc_roll_stopped ? 0.0f : to) - g_fc_roll;
    }
    const float left = g_fc_roll_pending * (1.0f - share);
    const bool last = std::fabs(left) < 1e-5f;
    fly_roll_set(g_fc_roll + g_fc_roll_pending - (last ? 0.0f : left));
    g_fc_roll_pending = last ? 0.0f : left;
}

// The view's level axes (x its right, y its up) as rolled
void fly_roll_axes(float* x, float* y)
{
    const float c = std::cos(g_fc_roll), s = std::sin(g_fc_roll);
    for (int i = 0; i < 3; ++i) {
        const float right = x[i], up = y[i];
        x[i] = right * c - up * s;
        y[i] = up * c + right * s;
    }
}

// A turn asked for on the screen (`turn` to its right, `tilt` up it), as the level camera's: the picture follows the mouse, rolled too
void fly_roll_turn(float& turn, float& tilt)
{
    const float c = std::cos(g_fc_roll), s = std::sin(g_fc_roll);
    const float right = turn, up = tilt;
    turn = right * c + up * s;
    tilt = up * c - right * s;
}
