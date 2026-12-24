// The number row and the macros (input.cpp): an include unit, inside its anonymous namespace after g_hidden_keys.
//
// The game runs a macro on the number key's press alone: its poll (0x10005A40 in FFXiMain.dll) marks a key pressed when a
// read shows it down and the read before had it up, so a key held is one press. A read that showed a held key as up made
// its next one a second press: with a macro that changes the page ("/macro set 2" on Alt+1), Alt+1 still held then ran the
// new page's Alt+1 at once. So a number key held through a read that's kept from the game (an ImGui window has the
// keyboard, a modal window is up), or held as a macro line changes the page, stays up for the game until it's let go. Only
// these keys: the game acts on their press and never on their hold, where a movement key held must go on working.

bool number_key(unsigned key)
{
    return key >= DIK_1 && key <= DIK_0;
}

// The key is down as Windows has it, whatever a read of the game's keyboard said (one that failed has every key up)
bool really_down(unsigned key)
{
    const UINT vk = MapVirtualKeyW(key, MAPVK_VSC_TO_VK);
    return vk != 0 && (GetAsyncKeyState(static_cast<int>(vk)) & 0x8000) != 0;
}

// A whole read about to be kept from the game: the number keys down in it are hidden until they're let go
void hide_kept_numbers(const BYTE* keys, DWORD size)
{
    for (unsigned key = DIK_1; key <= DIK_0 && key < size; ++key)
        if ((keys[key] & 0x80) != 0)
            g_hidden_keys[key] = true;
}
