// [camera] behind (camera.cpp): as the character moves, the camera swings round behind it (swing_behind, from lock_follow), behind
// the way the player asked it to go (walk_by_camera, find_walk, walk_frame). camera.cpp includes this inside its anonymous
// namespace, after wrap(); it is no file of its own.
#pragma once

// behind: the swing comes from lock_follow(), so the lock's at-once follow comes with it: the game's leash would turn the camera
// as it drags it, which reads as the player's turn. Behind the way it's going (not its facing: the game moves the character the way
// the keys say from the camera), unless that's toward the camera (walking backward, down the screen). It holds off for behind.delay
// seconds after the camera was turned other than by the swing (the mouse, the stick, the keys, a wall it slid along) and while
// locked on, where the game turns it to keep the target in view. Not with free look on (/freelook), where the camera's yours to turn
// as the character walks.
constexpr float kBehindRate = 2.0f;    // the swing at full speed: 1 - e^-2 of the way a second, times behind.speed
constexpr float kBehindMoving = 0.5f;  // units a second: slower is standing
constexpr float kBehindFull = 4.0f;    // units a second: the swing's full rate from here (a walk swings it slower)
constexpr float kBehindAhead = -0.2f;  // the way it's going against the camera's (cos): less is toward the camera
constexpr float kBehindTurned = 0.002f; // radians since the last frame that weren't the swing's: the camera was turned
constexpr float kBehindSlack = 0.0873f; // radians (5 degrees) off straight ahead that's still straight ahead: a stick held up by hand
constexpr ULONGLONG kBehindStill = 300; // ms not moving: moving again is setting off, and behind.delay counts from it
constexpr float kBehindSpeed[2] = {0.1f, 10.0f};
constexpr float kBehindDelay[2] = {0.0f, 10.0f};

// The way it's going is the way the player asked for, not the way it went. The game's walk (FUN_100A77A0, XiControlActor::FreeMove
// in the PS2 client) turns the keys' way by the camera's angle, or gives auto-run's or /follow's, and only then does its caller
// (FUN_100A6040, StepControl) lay that along the ground (the ground's normal crossed with it, twice) and the collision slide it
// along a wall. Laid along ground that slopes to one side it comes out a little to that side: 2 degrees on a 15 degree slope
// crossed at 45 (walkline.cpp now keeps it straight; a wall still turns it). Swung toward that, the camera turned, the walk with it, and forward held alone curved round until it ran along the
// slope (issue 95). So the caller's one call of the walk goes through walk_by_camera(), which keeps the way the walk gave.
//   sub esp,70h; push ebx; push esi; push edi; mov esi,ecx; then kFreeLook's second match
constexpr std::uint8_t kWalkStart[] = {0x83, 0xEC, 0x70, 0x53, 0x56, 0x57, 0x8B, 0xF1};
constexpr std::uintptr_t kWalkReach = 0x1000; // the call is this far at most before the turn on the spot (kFreeLook's first; 353h)
constexpr ULONGLONG kWalkKept = 250;          // ms: older is no longer the way it's asked to go (an event moves it)

using WalkFn = void(__thiscall*)(void* actor, float* way);
WalkFn g_walk = nullptr;          // the game's walk (nullptr: not found, the swing goes by the way the character went)
std::uintptr_t g_walk_site = 0;   // StepControl's call of it
bool g_walk_searched = false;
bool g_walk_patched = false;
float g_walk_way[2] = {};         // the way it last gave (x, z), any length
ULONGLONG g_walk_time = 0;        // ... and when (0: none)

void find_free();

void __fastcall walk_by_camera(void* actor, void*, float* way)
{
    g_walk(actor, way);
    const bool some = way[0] * way[0] + way[2] * way[2] > 1e-10f;
    g_walk_way[0] = way[0];
    g_walk_way[1] = way[2];
    g_walk_time = some ? GetTickCount64() : 0;
}

// The walk, from the camera calls /freelook found in it, and the one call of it
void find_walk()
{
    g_walk_searched = true;
    if (!g_free_searched)
        find_free();
    const std::uintptr_t start = g_free_getter != 0 ? g_free_site[1] - sizeof kWalkStart : 0;
    int calls = 0;
    if (start != 0 && std::memcmp(reinterpret_cast<const void*>(start), kWalkStart, sizeof kWalkStart) == 0) {
        for (std::uintptr_t at = g_free_site[0] - kWalkReach; at < g_free_site[0]; ++at) {
            if (*reinterpret_cast<const std::uint8_t*>(at) == 0xE8 && call_target(at) == start) {
                g_walk_site = at;
                ++calls;
            }
        }
    }
    if (calls == 1)
        g_walk = reinterpret_cast<WalkFn>(start);
    else
        log::write(L"Camera: the game's walk wasn't found; [camera] behind swings behind the way your character went, so it can "
                   L"curve on sloping ground");
}

// behind, once a frame: the call through walk_by_camera() while it's on and in the world, or straight again
void walk_frame(bool world)
{
    const bool on = world && g_settings.behind;
    if (on && !g_walk_searched)
        find_walk();
    if (g_walk == nullptr || on == g_walk_patched)
        return;
    std::uint8_t call[5];
    branch(call, 0xE8, g_walk_site, on ? reinterpret_cast<std::uintptr_t>(&walk_by_camera) : reinterpret_cast<std::uintptr_t>(g_walk));
    if (write_code(g_walk_site, call, sizeof call)) {
        g_walk_patched = on;
    } else {
        log::write(L"Camera: couldn't change the game's walk at FFXiMain.dll+0x%X; [camera] behind swings behind the way your "
                   L"character went",
                   static_cast<unsigned>(g_walk_site - reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"FFXiMain.dll"))));
        g_walk = nullptr; // not tried again
    }
    g_walk_time = 0;
}

// behind: the camera (`eye`) swung round the point it looks at toward behind the way the character's going (`moved` this frame, in
// `seconds`), about the up and down (the vertical is the second of the three), keeping its height and its distance across
void swing_behind(const float* at, float* eye, const float* moved, float seconds)
{
    const float x = eye[0] - at[0], z = eye[2] - at[2];
    const float across = std::sqrt(x * x + z * z);
    if (!(across > 0.01f)) {
        g_behind_left = NAN;
        return;
    }
    const float angle = std::atan2(z, x);
    const ULONGLONG now = GetTickCount64();
    // turned since the last frame, not by us: the player's (or the game's, locked on); waits behind.delay
    if (g_behind_locked || (!std::isnan(g_behind_left) && std::fabs(wrap(angle - g_behind_left)) > kBehindTurned))
        g_behind_turned = now;
    g_behind_left = angle;
    const float step = std::sqrt(moved[0] * moved[0] + moved[2] * moved[2]);
    const float speed = seconds > 0 ? step / seconds : 0.0f;
    // setting off (after standing kBehindStill, or a pause): behind.delay counts from here too, so the camera you turned while
    // standing stays put that long as you go
    if (speed >= kBehindMoving) {
        if (g_behind_moving == 0 || now - g_behind_moving > kBehindStill)
            g_behind_turned = now;
        g_behind_moving = now;
    }
    if (!g_settings.behind || g_free_on || speed < kBehindMoving ||
        now - g_behind_turned < static_cast<ULONGLONG>(g_settings.behind_delay * 1000.0f))
        return;
    // the way asked for; the way it went where the walk had no part in it
    const bool asked = g_walk_patched && g_walk_time != 0 && now - g_walk_time < kWalkKept;
    const float want = asked ? std::atan2(-g_walk_way[1], -g_walk_way[0]) : std::atan2(-moved[2], -moved[0]);
    const float off = wrap(want - angle);
    if (std::cos(off) < kBehindAhead) // toward the camera: left alone
        return;
    const float turn = std::copysign(std::fmax(std::fabs(off) - kBehindSlack, 0.0f), off);
    const float share = (1.0f - std::exp(-kBehindRate * g_settings.behind_speed * seconds)) *
                        (speed < kBehindFull ? speed / kBehindFull : 1.0f);
    if (turn != 0.0f) {
        const float next = angle + turn * share;
        eye[0] = at[0] + across * std::cos(next);
        eye[2] = at[2] + across * std::sin(next);
        g_behind_left = next;
    }
    if (g_game.controlled != nullptr)
        *g_game.controlled = 10;
}
