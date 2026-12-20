// The game's low-level keyboard hook comes off Windows' hook chain once the game reads its keyboard as raw input. An
// include unit of input.cpp (KeyboardHook, g_keyboard_hooks, g_keyboard_mutex, g_unhook_windows_hook and once are in scope).
//
// Windows calls no low-level keyboard hook of a program that has raw keyboard input registered while that program is in
// front, and goes no further down the chain from it. So every hook set before the game's (PowerToys' Keyboard Manager,
// AutoHotkey, any key remapper started before the game) got no key with the game in front, and a remapped key did
// nothing in game. Found with a remapper standing in for PowerToys (Numpad 0 to F8, started before the game): its hook
// was never called once the game was up, a hook set from inside the game was never called either, and both were called
// again with the game's hook off the chain or the game's raw keyboard registration taken away.
//
// DirectInput registers raw input for the game's keyboard on current Windows (usage page 1, usage 6), so there the hook
// did nothing in game but end the chain: its own block of the Windows keys and VanaCore's (block_win, win_bind) never
// ran, which is why keyboard.windowskeyenabled=0 is DISCL_NOWINKEY (input_nowinkey.h). Ashita never lets the game set
// the hook at all: its SetWindowsHookExA gives every hook the calling thread's id, which Windows refuses for a low-level
// one. Here it's set as the game asks and taken off once the game is seen reading raw keyboard input. The game keeps its
// handle, and its own UnhookWindowsHookEx is answered as before. Where DirectInput doesn't read raw input the hook
// stays, as it does under Wine, which calls it whatever DirectInput reads.

bool under_wine();

constexpr DWORD kRawCheckMs = 500;
std::atomic<bool> g_keyboard_out[kKeyboardSlots]; // the slot's hook is off Windows' chain already
std::atomic<DWORD> g_raw_checked{0};
std::atomic<bool> g_logged_raw_hook{false};

// True while this process has raw keyboard input registered: the keyboard's own usage, or the whole generic desktop page
// without the keyboard left out of it.
bool reads_raw_keyboard()
{
    RAWINPUTDEVICE devices[32];
    UINT count = 32;
    const UINT got = GetRegisteredRawInputDevices(devices, &count, sizeof(RAWINPUTDEVICE));
    if (got == static_cast<UINT>(-1)) // (more than 32: no game or addon registers that many)
        return false;
    bool keyboard = false, page = false, left_out = false;
    for (UINT i = 0; i < got; ++i) {
        const RAWINPUTDEVICE& device = devices[i];
        if (device.usUsagePage != 1)
            continue;
        const DWORD mode = device.dwFlags & RIDEV_EXMODEMASK;
        if (device.usUsage == 6 && mode == RIDEV_EXCLUDE)
            left_out = true;
        else if (device.usUsage == 6)
            keyboard = true;
        else if (mode == RIDEV_PAGEONLY)
            page = true;
    }
    return keyboard || (page && !left_out);
}

// The game's thread, each time it reads its messages; looked at twice a second.
void raw_keyboard_tick()
{
    const DWORD now = GetTickCount();
    if (now - g_raw_checked.load(std::memory_order_relaxed) < kRawCheckMs)
        return;
    g_raw_checked.store(now, std::memory_order_relaxed);
    static const bool wine = under_wine();
    if (wine)
        return;
    std::lock_guard lock(g_keyboard_mutex);
    bool raw = false;
    for (int i = 0; i < kKeyboardSlots; ++i) {
        const KeyboardHook& slot = g_keyboard_hooks[i];
        if (slot.type != WH_KEYBOARD_LL || slot.handle == nullptr || g_keyboard_out[i].load())
            continue;
        if (!raw && !(raw = reads_raw_keyboard()))
            return;
        g_unhook_windows_hook(slot.handle);
        g_keyboard_out[i].store(true);
        once(g_logged_raw_hook, L"the game's low-level keyboard hook is off Windows' hook chain: the game reads its "
                                L"keyboard as raw input, so Windows called none of its low-level keyboard hooks with the "
                                L"game in front and ended the chain at it, and key remappers and hotkey programs started "
                                L"before the game got no keys");
    }
}
