// [camera] mouse.look (camera.cpp): the mouse turns the camera one to one, as in other online games. The right button held
// turns the camera and the character with it, the left looks around while the character keeps its way, both run forward.
// camera.cpp includes this inside its anonymous namespace, after wrap() and the free camera's mouse (fly_drag: the cursor
// hidden and held where the button went down); it is no file of its own.
#pragma once

// The buttons: a press over the world is held back from the game (look_mouse, from the window's procedure). Dragged past
// kLookDrag, the right button held kLookHold, or the other button pressed too, it turns the camera and the game never has it;
// let go before that it's a click, given to the game then (look_click). A press over the game's own windows, VanaCore's or an
// addon's is theirs, as is everything while locked on, in first person, in an event with its own camera and in the free camera.
//
// The camera turns from lock_follow() (look_turn): its angle round the character is ours while a button's held, its height goes
// up and down by the mouse from where it is, so what the game's ground and wall checks did to it stays.
//
// The character: the game walks it the way the keys say from the camera's view (free_camera()'s two numbers), so the walk is
// given the way we hold: the camera's with the right button, the way it had with the left (then, let go, till the camera has
// eased back behind it). Standing, or walking back, the character's facing is set after the game's step (look_step, in place of
// the one call of FUN_100A6040, StepControl): the game turns it only toward the way it walks.
constexpr LONG kLookDrag = 3;             // pixels
constexpr ULONGLONG kLookHold = 200;      // ms the right button is held before it turns the character without a drag
constexpr ULONGLONG kLookLost = 250;      // ms a button's been up without its release coming (the window lost the mouse)
constexpr float kLookBack = 0.12f;        // seconds: the camera easing back behind the character, to 63%
constexpr float kLookDone = 0.01f;        // radians: it's back
constexpr float kLookStep = 0.001f;       // units in a frame: less is standing
constexpr float kLookBehind = -0.3f;      // the step against the way we look (cos): less is walking back
constexpr float kLookSpeed[2] = {0.05f, 10.0f};

// The control's call of the step: push esi; mov esi,ecx; test byte [esi+88h],1; jnz; mov eax,[esi]; call [eax+310h]; test
// eax,eax; jnz; mov ecx,[esp+8]; push ecx; mov ecx,esi; call step; pop esi; ret 4
constexpr char kLookControl[] = "56 8B F1 F6 86 88 00 00 00 01 75 18 8B 06 FF 90 10 03 00 00 85 C0 75 0C 8B 4C 24 08 51 8B CE "
                                "E8 ?? ?? ?? ?? 5E C2 04 00";
constexpr std::ptrdiff_t kLookControlCall = 31;
// ... which asks for the two walking keys: push 4; push 3Fh; call input; fstp; push 5; push 3Fh; call input
constexpr char kLookKeys[] = "6A 04 6A 3F E8 ?? ?? ?? ?? D9 5C 24 ?? 6A 05 6A 3F E8";
constexpr std::ptrdiff_t kLookSideCall = 4, kLookForwardCall = 17;
constexpr std::size_t kLookKeysReach = 0x600;
constexpr int kLookSide = 4, kLookForward = 5; // the actions: to the side, and forward (below 0) and back
// Follow's reading of its two Reverse Camera options, before the zoom: push 8Bh; call config
constexpr std::ptrdiff_t kLookConfig = -0x807;
constexpr int kLookReversed[2] = {0x8B, 0x8C};
// In the walk (kWalkStart): auto-run's flag (mov al,[flag]), its way (fld [way]), and the one it follows (mov ecx,link; call get)
constexpr std::ptrdiff_t kLookAutoRun = 0x5E, kLookAutoWay = 0x6B, kLookFollowed = 0x11C;

// The character (its drawn object)
constexpr std::ptrdiff_t kActorStatus = 0x70;    // its state, which has its status at +0x170
constexpr std::ptrdiff_t kActorFacing = 0xE8;    // the way it's to face: -atan2(z, x)
constexpr std::ptrdiff_t kActorFree = 0xF9;      // 0: locked on
constexpr std::ptrdiff_t kActorSideways = 0xFB;  // 1: it keeps its facing as it moves (the game's own sideways walk)
constexpr std::ptrdiff_t kActorQuarter = 0x598;  // which way it moves from its facing: 1 ahead, 2 and 4 the sides, 3 back
constexpr std::ptrdiff_t kActorDrawn = 0x620;    // the facing as drawn, easing to the other
constexpr std::ptrdiff_t kSpeedAhead = 0x1A0, kSpeedBack = 0x1B0; // its functions: its speeds, running and walking back

using LookStepFn = void(__thiscall*)(void* actor, float* place);
using LookConfigFn = int(__cdecl*)(int option);
using LookFollowedFn = void*(__thiscall*)(void* link);
using LookSpeedFn = float(__thiscall*)(void* actor);

bool g_look_searched = false;
bool g_look_failed = false;
std::uintptr_t g_look_control = 0;       // the step's call; 0: not found, mouse.look does nothing
std::uintptr_t g_look_key = 0;           // the step's call for the forward key
LookStepFn g_look_step = nullptr;        // where they called
StickInputFn g_look_input = nullptr;
LookConfigFn g_look_config = nullptr;    // nullptr: not found, never reversed
const std::uint8_t* g_look_auto = nullptr; // auto-run's flag (nullptr: not found, it keeps its way)
float* g_look_auto_way = nullptr;
void* g_look_link = nullptr;
LookFollowedFn g_look_followed = nullptr;

struct LookPress {
    unsigned bit = 0; // 1 left, 2 right; 0 none held back
    UINT message = 0;
    WPARAM wparam = 0;
    LPARAM lparam = 0;
    POINT at{};
    ULONGLONG since = 0;
};
LookPress g_look_press;
Click g_look_click;                      // a click to give the game (its press 0: none)
ULONGLONG g_look_up = 0;                 // since when no button of ours is down (0: one is)
unsigned g_look_was = 0;                 // the buttons that turned the camera when the mouse was last taken
bool g_look_read = false;                // the cursor's been read this frame (look_take)
float g_look_yaw = 0.0f;                 // the way the camera looks, atan2(z, x), while a button's held
float g_look_tilt = 0.0f;                // up or down, not yet given to the camera
float g_look_turned = 0.0f;              // turned with the right button, not yet given to the character's drawn facing
float g_look_right = -1.0f;              // the angle's sign to the right on screen, as the game's view has it
float g_look_sign[2] = {-1.0f, -1.0f};   // ... and of the view's _31 and _33 for the way it looks
bool g_look_apart = false;               // the left button turned the camera off the character's way
bool g_look_going = false;               // ... and it's moving, along g_look_walk
float g_look_walk = 0.0f;
bool g_look_moving = false;              // the character moved at the last step
bool g_look_asked = false;               // the step asked for the forward key: the character is free to move
bool g_look_backing = false;             // its sideways flag is ours
std::uint8_t* g_look_actor = nullptr;    // the character of the last step, till the frame's end
float g_look_eye[3] = {};                // the camera from the point it looks at, as the last frame left it
float g_look_camera[16] = {};            // look_camera()'s

bool patch_free(bool on);
std::wstring read(const wchar_t* key, const wchar_t* fallback);
float number(const wchar_t* key, float fallback, float low, float high);

bool looking()
{
    return g_look_on && !g_fc_on.load() && g_fc_drag.load();
}

bool steering()
{
    return looking() && (g_fc_buttons.load() & 2u) != 0;
}

bool look_first_person()
{
    return g_first_person != nullptr && *g_first_person != 0;
}

// The mouse over the world may turn the camera
bool look_ready()
{
    return g_look_on && g_world && !g_fc_on.load() && !g_locked_on && !look_first_person() &&
           (g_player_camera == nullptr || *g_player_camera != 0);
}

void look_start(unsigned buttons)
{
    g_look_press.bit = 0;
    g_look_up = 0;
    g_fc_dx = 0;
    g_fc_dy = 0;
    g_fc_buttons = buttons;
    fly_drag(true);
    g_fc_cursor = g_look_press.at; // it shows again where the button went down, not where the drag had it by now
}

// The mouse moved with a press held back: true once that's a look, which has the movement
bool look_dragged()
{
    POINT now{};
    if (g_look_press.bit == 0 || !GetCursorPos(&now) ||
        (std::labs(now.x - g_look_press.at.x) <= kLookDrag && std::labs(now.y - g_look_press.at.y) <= kLookDrag))
        return false;
    look_start(g_look_press.bit);
    return true;
}

// A press over the world, held back; with the other button's already, both turn it
bool look_pressed(unsigned bit, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (!look_ready() || hideui::mouse_over_window())
        return false;
    if (g_look_press.bit != 0 && g_look_press.bit != bit) {
        look_start(3u);
        return true;
    }
    g_look_press = {bit, message, wparam, lparam, {}, GetTickCount64()};
    GetCursorPos(&g_look_press.at);
    return true;
}

// ... and let go before it was a look: a click for the game (look_click)
bool look_released(unsigned bit, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (g_look_press.bit != bit)
        return false;
    g_look_click = {g_look_press.message, g_look_press.wparam, g_look_press.lparam, message, wparam, lparam};
    g_look_press.bit = 0;
    return true;
}

// A float of the game's, and the camera from the point it looks at
float look_get(const std::uint8_t* at)
{
    float value;
    std::memcpy(&value, at, sizeof value);
    return value;
}

void look_put(std::uint8_t* at, float value)
{
    std::memcpy(at, &value, sizeof value);
}

float look_out(const std::uint8_t* camera, int axis)
{
    return look_get(camera + kEye + axis * 4) - look_get(camera + kAt + axis * 4);
}

// The way the camera looks, level: atan2(z, x)
float look_way(const std::uint8_t* camera)
{
    return std::atan2(-look_out(camera, 2), -look_out(camera, 0));
}

bool look_reversed(int axis)
{
    return g_look_config != nullptr && g_look_config(kLookReversed[axis]) != 0;
}

// The mouse's movement since it was last taken, into the angles we hold, and what the buttons held now mean for the character's
// way. From the camera's turn and the character's step, whichever comes first in a frame.
// The cursor is read here, once a frame, not only as its messages come: every 333 ms the game posts itself a "run a frame now"
// (kGameTick, window.cpp), and its loop runs the next frame as soon as it takes that from the queue. Windows hands over posted
// messages before the mouse's, so that frame had none of the mouse's movement and the next had both frames': the camera stood
// still and then jumped, three times a second.
void look_take()
{
    if (!g_look_read && looking() && !window::in_background()) {
        POINT now{};
        fly_read(now);
        g_look_read = true;
    }
    const std::uint8_t* const camera = offset_camera();
    const unsigned buttons = looking() && camera != nullptr ? g_fc_buttons.load() & 3u : 0u;
    const unsigned was = g_look_was;
    g_look_was = buttons;
    if ((was & 2u) != 0 && (buttons & 2u) == 0 && g_free_on)
        g_free_take = true; // /freelook goes on from the way the character was turned
    if (buttons == 0)
        return;
    if (was == 0) {
        g_look_yaw = look_way(camera);
        g_look_tilt = 0.0f;
        g_look_turned = 0.0f;
    }
    if ((buttons & 2u) != 0) {
        g_look_apart = false;
        g_look_going = false;
    } else if (was == 0 || (was & 2u) != 0) {
        if (!g_look_apart || !g_look_going) { // (not back behind its way yet from the last look: that way stays)
            g_look_going = g_look_moving;
            g_look_walk = g_look_yaw;
        }
        g_look_apart = !g_free_on;
    }
    const float rate = kFlyMouse * g_settings.look_speed;
    const float turn = static_cast<float>(g_fc_dx.exchange(0)) * rate * g_look_right * (look_reversed(0) ? -1.0f : 1.0f);
    g_look_yaw = wrap(g_look_yaw + turn);
    g_look_tilt += static_cast<float>(g_fc_dy.exchange(0)) * rate * (look_reversed(1) ? -1.0f : 1.0f);
    if ((buttons & 2u) != 0)
        g_look_turned += turn;
}

// The camera turned (`eye` round `at`): by the mouse, or back behind the character's way after the left button. False when
// neither is on: it's where the game and [camera] behind have it
bool look_turn(const float* at, float* eye, float seconds)
{
    if (!g_look_on)
        return false;
    // walking back, the game puts the camera where its own sideways walk last had it, before this: where it was instead
    if (g_look_backing)
        for (int i = 0; i < 3; ++i)
            eye[i] = at[i] + g_look_eye[i];
    look_take();
    const bool held = looking();
    if (!held && !(g_look_apart && g_look_going))
        return false;
    const float x = eye[0] - at[0], up = at[1] - eye[1], z = eye[2] - at[2]; // (the game's y points down)
    const float across = std::sqrt(x * x + z * z), length = std::sqrt(across * across + up * up);
    if (!(across > 0.01f))
        return held;
    float yaw = g_look_yaw;
    if (!held) {
        const float now = std::atan2(-z, -x), off = wrap(g_look_walk - now);
        yaw = now + off * (1.0f - std::exp(-seconds / kLookBack));
        if (std::fabs(off) < kLookDone) {
            g_look_apart = false;
            g_look_going = false;
        }
    }
    // no steeper than leaves it the game's nearest out to the side (it would be pushed out), nor past where it already is
    const float side = (g_patched ? g_values[Min] : kGame[Min]) * 1.02f;
    const float tilt = std::atan2(up, across);
    const float limit = std::max(std::fabs(tilt), side < length ? std::acos(side / length) : 0.0f);
    const float next = std::clamp(tilt + g_look_tilt, -limit, limit);
    g_look_tilt = 0.0f;
    const float out = length * std::cos(next);
    eye[0] = at[0] - out * std::cos(yaw);
    eye[1] = at[1] - length * std::sin(next);
    eye[2] = at[2] - out * std::sin(yaw);
    if (g_game.controlled != nullptr)
        *g_game.controlled = 10;
    g_behind_left = NAN; // [camera] behind waits, as after any turn of the player's
    g_behind_turned = GetTickCount64();
    return true;
}

// The camera the game's walk reads, while the character's way is ours (else nullptr: the game's, or /freelook's). Level, so the
// way doesn't bend toward the sides as the camera looks down, as the game's own does
std::uint8_t* look_camera()
{
    const bool steer = steering() && g_look_was != 0;
    if (!steer && !(g_look_on && g_look_apart && g_look_going))
        return nullptr;
    const float yaw = steer ? g_look_yaw : g_look_walk;
    g_look_camera[kFreeX / 4] = g_look_sign[0] * std::cos(yaw);
    g_look_camera[kFreeZ / 4] = g_look_sign[1] * std::sin(yaw);
    return reinterpret_cast<std::uint8_t*>(g_look_camera);
}

// The step's question for the forward key: held down while both buttons are, unless a key says otherwise
float __cdecl look_forward(int group, int action)
{
    g_look_asked = true;
    const float value = g_look_input(group, action);
    return value == 0.0f && steering() && (g_fc_buttons.load() & 3u) == 3u ? -1.0f : value;
}

// Auto-run turned to the way we look, unless it's following someone
void look_autorun()
{
    if (g_look_auto == nullptr || *g_look_auto == 0 || g_look_followed(g_look_link) != nullptr)
        return;
    float* const way = g_look_auto_way;
    const float speed = std::sqrt(way[0] * way[0] + way[2] * way[2]);
    if (!(speed > 1e-4f))
        return;
    way[0] = speed * std::cos(g_look_yaw);
    way[2] = speed * std::sin(g_look_yaw);
}

bool look_mounted(const std::uint8_t* actor)
{
    const auto* const state = *reinterpret_cast<const std::uint8_t* const*>(actor + kActorStatus);
    const int status = state != nullptr ? *reinterpret_cast<const int*>(state + 0x170) : 0;
    return status == 5 || status == 85; // a chocobo, any other mount
}

// The right button held, after the game's step from `before` to `place`: the character faced the way we look unless it's running
// some other way. Walking back it keeps that facing (the game's own walk back, its steps and its speed; not mounted, where the
// game has none and turns round)
void look_face(std::uint8_t* actor, const float* before, float* place)
{
    look_put(actor + kActorDrawn, wrap(look_get(actor + kActorDrawn) - g_look_turned)); // with the mouse, at once; the rest of the way it eases, as the game has it
    g_look_turned = 0.0f;
    const float x = place[0] - before[0], z = place[2] - before[2];
    const float step = std::sqrt(x * x + z * z);
    if (!(step > kLookStep)) {
        look_put(actor + kActorFacing, -g_look_yaw);
        return;
    }
    const float along = (x * std::cos(g_look_yaw) + z * std::sin(g_look_yaw)) / step;
    if (along > kLookBehind || !(g_look_input(0x3F, kLookForward) > 0.0f) || look_mounted(actor))
        return;
    look_put(actor + kActorFacing, -std::atan2(-z, -x));
    actor[kActorSideways] = 1;
    *reinterpret_cast<int*>(actor + kActorQuarter) = 3;
    g_look_backing = true;
    const auto* const functions = *reinterpret_cast<const std::uint8_t* const*>(actor);
    const float ahead = (*reinterpret_cast<const LookSpeedFn*>(functions + kSpeedAhead))(actor);
    const float back = (*reinterpret_cast<const LookSpeedFn*>(functions + kSpeedBack))(actor);
    const float share = ahead > 0.0f && back >= 0.0f && back < ahead ? back / ahead : 1.0f;
    for (int i = 0; i < 3; ++i)
        place[i] = before[i] + (place[i] - before[i]) * share;
}

// The game's own step; true when it got as far as asking for the forward key (look_forward): the character is free to move
bool look_game_step(std::uint8_t* actor, float* place)
{
    g_look_step(actor, place);
    return std::exchange(g_look_asked, false);
}

// The game's step of the character the player controls: `place` is where it is, moved to where it's to go
void __fastcall look_step(std::uint8_t* actor, void*, float* place)
{
    g_look_actor = actor;
    if (g_look_backing) { // set for the frame that was drawn
        actor[kActorSideways] = 0;
        g_look_backing = false;
    }
    if (actor[kActorFree] == 0 || look_first_person() || g_fc_on.load()) {
        look_game_step(actor, place);
        return;
    }
    look_take();
    const bool keys = g_look_input(0x3F, kLookSide) != 0.0f || g_look_input(0x3F, kLookForward) != 0.0f;
    if (g_look_apart && !g_look_going && keys) { // setting off with the camera turned: the way the character faces
        g_look_going = true;
        g_look_walk = wrap(-look_get(actor + kActorFacing));
    }
    const bool steer = steering();
    if (steer)
        look_autorun();
    const float before[3] = {place[0], place[1], place[2]};
    const bool asked = look_game_step(actor, place);
    const float x = place[0] - before[0], z = place[2] - before[2];
    const bool moved = x * x + z * z > kLookStep * kLookStep;
    g_look_moving = moved || keys;
    if (g_look_apart && !g_look_moving) {
        g_look_going = false;
    } else if (g_look_apart && !keys) { // auto-run's or /follow's way
        g_look_going = true;
        g_look_walk = std::atan2(z, x);
    }
    if (steer && asked)
        look_face(actor, before, place);
}

// Which way round the game's view has the angles, from the view itself, while nothing's turning it
void look_signs(const std::uint8_t* camera)
{
    float view[16];
    std::memcpy(view, camera + 4, sizeof view);
    const float yaw = look_way(camera), x = std::cos(yaw), z = std::sin(yaw);
    const float right = x * view[8] - z * view[0];
    if (std::fabs(right) > 0.5f)
        g_look_right = std::copysign(1.0f, right);
    if (std::fabs(x) > 0.5f && std::fabs(view[8]) > 0.05f)
        g_look_sign[0] = std::copysign(1.0f, view[8] * x);
    if (std::fabs(z) > 0.5f && std::fabs(view[10]) > 0.05f)
        g_look_sign[1] = std::copysign(1.0f, view[10] * z);
}

// The step's call and the forward key's; auto-run and the Reverse Camera options, which it does without if they aren't found
void find_look()
{
    g_look_searched = true;
    if (!g_free_searched)
        find_free();
    const HMODULE module = GetModuleHandleW(L"FFXiMain.dll");
    const std::uintptr_t control = module != nullptr ? scan::find(module, kLookControl) : 0;
    const std::uintptr_t step = control != 0 ? call_target(control + kLookControlCall) : 0;
    const std::uintptr_t keys = step != 0 ? scan::find(step, kLookKeysReach, kLookKeys) : 0;
    if (keys == 0 || g_free_getter == 0 || g_lock_site == 0 || call_target(keys + kLookSideCall) != call_target(keys + kLookForwardCall)) {
        log::write(L"Camera: the game's walking by the camera wasn't found; [camera] mouse.look does nothing");
        return;
    }
    g_look_control = control + kLookControlCall;
    g_look_step = reinterpret_cast<LookStepFn>(step);
    g_look_key = keys + kLookForwardCall;
    g_look_input = reinterpret_cast<StickInputFn>(call_target(g_look_key));
    const std::uint8_t reversed[] = {0x68, 0x8B, 0x00, 0x00, 0x00, 0xE8};
    const std::uintptr_t config = g_game.zoom + kLookConfig;
    if (g_game.zoom != 0 && std::memcmp(reinterpret_cast<const void*>(config), reversed, sizeof reversed) == 0)
        g_look_config = reinterpret_cast<LookConfigFn>(call_target(config + 5));
    const std::uintptr_t walk = g_free_site[1] - sizeof kWalkStart;
    const auto* code = reinterpret_cast<const std::uint8_t*>(walk);
    if (std::memcmp(code, kWalkStart, sizeof kWalkStart) != 0 || code[kLookAutoRun] != 0xA0 || code[kLookAutoWay] != 0xD9 ||
        code[kLookAutoWay + 1] != 0x05 || code[kLookFollowed] != 0xB9 || code[kLookFollowed + 5] != 0xE8) {
        log::write(L"Camera: the game's auto-run wasn't found; with [camera] mouse.look the right button doesn't turn it");
        return;
    }
    g_look_auto = reinterpret_cast<const std::uint8_t*>(static_cast<std::uintptr_t>(scan::operand(walk, kLookAutoRun + 1)));
    g_look_auto_way = reinterpret_cast<float*>(static_cast<std::uintptr_t>(scan::operand(walk, kLookAutoWay + 2)));
    g_look_link = reinterpret_cast<void*>(static_cast<std::uintptr_t>(scan::operand(walk, kLookFollowed + 1)));
    g_look_followed = reinterpret_cast<LookFollowedFn>(call_target(walk + kLookFollowed + 5));
}

// The step's call and the forward key's through ours, and the walk's camera (free_camera()), or the game's again
bool patch_look(bool on)
{
    std::uint8_t step[5], key[5];
    branch(step, 0xE8, g_look_control, on ? reinterpret_cast<std::uintptr_t>(&look_step) : reinterpret_cast<std::uintptr_t>(g_look_step));
    branch(key, 0xE8, g_look_key, on ? reinterpret_cast<std::uintptr_t>(&look_forward) : reinterpret_cast<std::uintptr_t>(g_look_input));
    bool ok = write_code(g_look_control, step, sizeof step) && write_code(g_look_key, key, sizeof key);
    const bool through = on || g_free_on;
    if (through != g_free_patched)
        ok = patch_free(through) && ok;
    return ok;
}

// mouse.look put in or taken out, as the setting and the world say
void look_apply(bool world)
{
    const bool want = world && g_settings.look;
    if (want && !g_look_searched)
        find_look();
    const bool on = want && g_look_step != nullptr && !g_look_failed;
    if (on == g_look_on)
        return;
    if (!on && looking())
        fly_drag(false);
    g_look_on = on;
    g_look_press.bit = 0;
    g_look_was = 0;
    g_look_apart = false;
    g_look_going = false;
    g_look_moving = false;
    if (g_look_backing && g_look_actor != nullptr)
        g_look_actor[kActorSideways] = 0;
    g_look_backing = false;
    if (patch_look(on))
        return;
    log::write(L"Camera: couldn't change the game's walking by the camera; [camera] mouse.look does nothing");
    g_look_failed = true;
    g_look_on = false;
    patch_look(false);
}

// Each frame: mouse.look as the setting says; a look ended that can't go on or whose release never came, and one begun by the
// right button held still
void look_frame(bool world, ULONGLONG now)
{
    look_apply(world);
    g_look_actor = nullptr;
    g_look_read = false;
    if (!g_look_on)
        return;
    if (const std::uint8_t* const camera = offset_camera()) {
        for (int i = 0; i < 3; ++i)
            g_look_eye[i] = look_out(camera, i);
        if (g_look_was == 0 && !g_fc_on.load())
            look_signs(camera);
    }
    if (!look_ready()) { // locked on, first person, an event: the camera's the game's from here
        g_look_apart = false;
        g_look_going = false;
    }
    if (g_look_press.bit == 0 && !looking())
        return;
    const bool swapped = GetSystemMetrics(SM_SWAPBUTTON) != 0; // (as fly_held)
    const int key = (g_look_press.bit == 1u) != swapped ? VK_LBUTTON : VK_RBUTTON;
    const bool down = g_look_press.bit != 0 ? (GetAsyncKeyState(key) & 0x8000) != 0 : fly_held();
    g_look_up = down ? 0 : g_look_up != 0 ? g_look_up : now;
    if (!look_ready() || window::in_background() || (g_look_up != 0 && now - g_look_up > kLookLost)) {
        g_look_press.bit = 0;
        if (looking())
            fly_drag(false);
    } else if (g_look_press.bit == 2u && down && now - g_look_press.since > kLookHold) {
        look_start(2u);
    }
}

// [camera] mouse.look, mouse.look.speed
void look_settings(Settings& next)
{
    const std::wstring look = read(L"mouse.look", L"0");
    next.look = _wcsicmp(look.c_str(), L"1") == 0 || _wcsicmp(look.c_str(), L"on") == 0;
    next.look_speed = number(L"mouse.look.speed", 1.0f, kLookSpeed[0], kLookSpeed[1]);
    if (next.look != g_settings.look)
        log::write(next.look ? L"Camera: the right mouse button turns the camera and your character, the left looks around, both run "
                               L"forward ([camera] mouse.look=1)"
                             : L"Camera: the mouse turns the camera as the game has it ([camera] mouse.look=0)");
}
