// /freecam's keys (camera.cpp): which they are, and which of them are down for it (kFlyKeys, fly_keys, fly_keys_ignore).
// camera.cpp includes this inside its anonymous namespace, before the free camera's state; it is no file of its own.
#pragma once

enum FlyAction { Forward, Back, Left, Right, Up, Down, TurnLeft, TurnRight, LookUp, LookDown, Still };
struct FlyKey {
    unsigned dik; // DirectInput's key code
    int vk;       // Windows'
    FlyAction action;
};
// Still: the numpad's arrows, which walk the character too; the arrows turn the camera
constexpr FlyKey kFlyKeys[] = {
    {0x11, 'W', Forward},   {0x1F, 'S', Back},       {0x1E, 'A', Left},       {0x20, 'D', Right},
    {0x12, 'E', Up},        {0x39, VK_SPACE, Up},    {0x10, 'Q', Down},       {0x2E, 'C', Down},
    {0xCB, VK_LEFT, TurnLeft}, {0xCD, VK_RIGHT, TurnRight}, {0xC8, VK_UP, LookUp}, {0xD0, VK_DOWN, LookDown},
    {0x4B, VK_NUMPAD4, Still}, {0x4D, VK_NUMPAD6, Still}, {0x48, VK_NUMPAD8, Still}, {0x50, VK_NUMPAD2, Still},
};
constexpr unsigned kFlyShift = 1u << std::size(kFlyKeys); // Shift's bit in fly_keys(), after the table's
static_assert(std::size(kFlyKeys) < 32);

// The keys that were down as the free camera came on: they do nothing in it until they're let go. Windows can have a key down that
// nobody holds (its release never reached it): the Up arrow left so turned the camera to the sky and held it there (2026-12-12)
unsigned g_fc_ignored = 0;

// The free camera's keys Windows has down: bit n kFlyKeys' n, and kFlyShift
unsigned fly_keys_down()
{
    unsigned down = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0 ? kFlyShift : 0u;
    for (unsigned i = 0; i < std::size(kFlyKeys); ++i)
        if ((GetAsyncKeyState(kFlyKeys[i].vk) & 0x8000) != 0)
            down |= 1u << i;
    return down;
}

// The free camera comes on: the keys down now are ignored till they're let go
void fly_keys_ignore()
{
    g_fc_ignored = fly_keys_down();
}

// Once a frame: the keys down that count. One let go counts again from its next press
unsigned fly_keys()
{
    const unsigned down = fly_keys_down();
    g_fc_ignored &= down;
    return down & ~g_fc_ignored;
}
