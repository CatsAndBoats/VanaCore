/* A bind's key is a place on the keyboard: binds.cpp includes this inside its anonymous namespace, after Ashita's key
 * names. It is no file of its own. */
#pragma once

// Ashita and Windower both match a bind by DirectInput's key code (Ashita.dll 4.30's GetDeviceData at 0x10148120, Windower's
// Hook.dll at 0x10061e50): where the key is, whatever the keyboard's layout prints on it, and their key names are a US
// keyboard's. ";" is the key right of L: Ö on a German keyboard, M on a French one. VanaCore matched the virtual key instead,
// which Windows moves with the layout (a US ";" is VK_OEM_1, a German keyboard's Ü), so a bind on a key that isn't a US
// keyboard's ran from another key, or from none. So a key that types is known by its place, as the virtual key a US keyboard
// has there, and every other key by its virtual key, which no layout moves.
struct Place {
    unsigned dik, key;
};
constexpr Place kPlaces[] = {
    {0x02, '1'}, {0x03, '2'}, {0x04, '3'}, {0x05, '4'}, {0x06, '5'}, {0x07, '6'}, {0x08, '7'}, {0x09, '8'}, {0x0A, '9'},
    {0x0B, '0'}, {0x0C, VK_OEM_MINUS}, {0x0D, VK_OEM_PLUS}, {0x10, 'Q'}, {0x11, 'W'}, {0x12, 'E'}, {0x13, 'R'}, {0x14, 'T'},
    {0x15, 'Y'}, {0x16, 'U'}, {0x17, 'I'}, {0x18, 'O'}, {0x19, 'P'}, {0x1A, VK_OEM_4}, {0x1B, VK_OEM_6}, {0x1E, 'A'},
    {0x1F, 'S'}, {0x20, 'D'}, {0x21, 'F'}, {0x22, 'G'}, {0x23, 'H'}, {0x24, 'J'}, {0x25, 'K'}, {0x26, 'L'}, {0x27, VK_OEM_1},
    {0x28, VK_OEM_7}, {0x29, VK_OEM_3}, {0x2B, VK_OEM_5}, {0x2C, 'Z'}, {0x2D, 'X'}, {0x2E, 'C'}, {0x2F, 'V'}, {0x30, 'B'},
    {0x31, 'N'}, {0x32, 'M'}, {0x33, VK_OEM_COMMA}, {0x34, VK_OEM_PERIOD}, {0x35, VK_OEM_2},
    {0x3A, VK_CAPITAL}, // (another virtual key on a Japanese keyboard)
};

// Keys a US keyboard hasn't (the one left of Z, Brazil's and Japan's own) are this and their DirectInput code; Ashita's names
// for them (oem_102, abnt_c1, yen, at, colon, ...) are the names they have
constexpr unsigned kPlace = 0x400;

bool own_place(unsigned dik)
{
    switch (dik) {
    case 0x56: case 0x70: case 0x73: case 0x79: case 0x7B: case 0x7D: case 0x7E: case 0x91: case 0x92: case 0x94:
        return true;
    default:
        return false;
    }
}

// DirectInput gives a Japanese 106 keyboard's keys codes of their own (dinput8.dll's table for it): what it prints on them
// is where US names have them ([ ] \), or a key of its own (^ @ : and the kanji key)
unsigned dik_of_scan(unsigned scan)
{
    static const bool japanese = GetKeyboardType(0) == 7 && GetKeyboardType(1) == 2;
    if (!japanese)
        return scan;
    switch (scan) {
    case 0x0D: return 0x90;
    case 0x1A: return 0x91;
    case 0x1B: return 0x1A;
    case 0x28: return 0x92;
    case 0x29: return 0x94;
    case 0x2B: return 0x1B;
    case 0x73: return 0x2B;
    default: return scan;
    }
}

// A virtual key the layout places: letters, digits, the symbols (VK_OEM_*), an input method's keys and its stand-in for any
// key it took (VK_PROCESSKEY). Not VK_PACKET (a character sent with no key) or the unassigned 0xE8.
bool layout_key(unsigned vk)
{
    return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || (vk >= 0x15 && vk <= 0x1A) || (vk >= 0x1C && vk <= 0x1F) ||
           (vk >= VK_OEM_1 && vk <= 0xF5 && vk != VK_PACKET && vk != 0xE8);
}

// A DirectInput key code's key, as binds have it: a place's (above), the numpad's keys as numpad keys (Windows gives their
// scan codes the keys they are without Num Lock: Home, End, ...), the extended ones (0x80 and up) through their E0 scan codes
unsigned from_dik(unsigned dik)
{
    static constexpr Place kNumpad[] = {
        {0x47, VK_NUMPAD7}, {0x48, VK_NUMPAD8}, {0x49, VK_NUMPAD9}, {0x4B, VK_NUMPAD4}, {0x4C, VK_NUMPAD5},
        {0x4D, VK_NUMPAD6}, {0x4F, VK_NUMPAD1}, {0x50, VK_NUMPAD2}, {0x51, VK_NUMPAD3}, {0x52, VK_NUMPAD0},
        {0x53, VK_DECIMAL}, {0x37, VK_MULTIPLY}, {0x4A, VK_SUBTRACT}, {0x4E, VK_ADD}, {0xB5, VK_DIVIDE},
        {0x9C, kNumpadEnter},
    };
    for (const Place& place : kPlaces)
        if (place.dik == dik)
            return place.key;
    for (const Place& entry : kNumpad)
        if (entry.dik == dik)
            return entry.key;
    if (own_place(dik))
        return kPlace | dik;
    const UINT scan = (dik & 0x7F) | ((dik & 0x80) != 0 ? 0xE000 : 0);
    return MapVirtualKeyA(scan, MAPVK_VSC_TO_VK_EX);
}

// The place of a key message's key, 0 if its virtual key is one no layout moves. A message sent with no scan code (a program's)
// has the one the layout gives its virtual key.
unsigned place_of(unsigned vk, unsigned scan)
{
    if (!layout_key(vk))
        return 0;
    const unsigned code = scan != 0 ? scan : MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    const unsigned dik = dik_of_scan(code & 0x7F);
    const bool place = own_place(dik) || dik == 0x90 ||
                       std::any_of(std::begin(kPlaces), std::end(kPlaces), [dik](const Place& each) { return each.dik == dik; });
    return place ? from_dik(dik) : 0;
}

// What the player's own keyboard prints on a key that types (Ö for the US ";"), in UTF-8; empty for any other key
std::string printed_on(unsigned key)
{
    for (unsigned scan = 0x02; scan < 0x7F; ++scan) {
        const unsigned vk = MapVirtualKeyW(scan, MAPVK_VSC_TO_VK);
        if (vk == 0 || place_of(vk, scan) != key)
            continue;
        const wchar_t character = static_cast<wchar_t>(MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) & 0xFFFF); // (a dead key's has bit 31)
        char text[8] = {};
        if (character <= L' ' || WideCharToMultiByte(CP_UTF8, 0, &character, 1, text, sizeof(text) - 1, nullptr, nullptr) <= 0)
            return {};
        return text;
    }
    return {};
}
