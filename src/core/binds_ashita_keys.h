/* Ashita's key names: binds.cpp includes this inside its namespace, before key_named, which takes these names too. It is
 * no file of its own. */
#pragma once

// Ashita 4's own table (Keyboard's, read from Ashita.dll 4.16 and 4.30, which have the same names): each DirectInput key
// code with the names IKeyboard::S2D takes for it, either case, the first being the one D2S gives. An addon's bind goes
// S2D(name) -> Bind(code): VanaCore's S2D asked Windows for the keys' names ("Num +", "Num 0", "Page Up"), so an addon
// binding ^NUMPAD+, NUMPAD0 or PAGEUP got 0 and no bind (statustimers' keyboard selection, issue 86).
struct AshitaKey {
    unsigned dik;
    const char* names; // space between them
};
constexpr AshitaKey kAshitaKeys[] = {
    {0x01, "ESCAPE ESC"}, {0x02, "1"}, {0x03, "2"}, {0x04, "3"}, {0x05, "4"}, {0x06, "5"}, {0x07, "6"}, {0x08, "7"},
    {0x09, "8"}, {0x0A, "9"}, {0x0B, "0"}, {0x0C, "MINUS -"}, {0x0D, "EQUALS EQUAL ="}, {0x0E, "BACK BACKSPACE"},
    {0x0F, "TAB"}, {0x10, "Q"}, {0x11, "W"}, {0x12, "E"}, {0x13, "R"}, {0x14, "T"}, {0x15, "Y"}, {0x16, "U"},
    {0x17, "I"}, {0x18, "O"}, {0x19, "P"}, {0x1A, "LBRACKET LEFTBRACKET ["}, {0x1B, "RBRACKET RIGHTBRACKET ]"},
    {0x1C, "RETURN ENTER"}, {0x1D, "LCONTROL LCTRL LEFTCONTROL"}, {0x1E, "A"}, {0x1F, "S"}, {0x20, "D"}, {0x21, "F"},
    {0x22, "G"}, {0x23, "H"}, {0x24, "J"}, {0x25, "K"}, {0x26, "L"}, {0x27, "SEMICOLON ;"}, {0x28, "APOSTROPHE '"},
    {0x29, "GRAVE TILDE ` ~"}, {0x2A, "LSHIFT LEFTSHIFT"}, {0x2B, "BACKSLASH \\"}, {0x2C, "Z"}, {0x2D, "X"},
    {0x2E, "C"}, {0x2F, "V"}, {0x30, "B"}, {0x31, "N"}, {0x32, "M"}, {0x33, "COMMA ,"}, {0x34, "PERIOD ."},
    {0x35, "SLASH /"}, {0x36, "RSHIFT RIGHTSHIFT"}, {0x37, "MULTIPLY NUMPAD* *"}, {0x38, "LMENU LALT LEFTALT"},
    {0x39, "SPACE SPACEBAR"}, {0x3A, "CAPITAL CAPS CAPSLOCK"}, {0x3B, "F1"}, {0x3C, "F2"}, {0x3D, "F3"}, {0x3E, "F4"},
    {0x3F, "F5"}, {0x40, "F6"}, {0x41, "F7"}, {0x42, "F8"}, {0x43, "F9"}, {0x44, "F10"}, {0x45, "NUMLOCK"},
    {0x46, "SCROLL SCROLLLOCK"}, {0x47, "NUMPAD7"}, {0x48, "NUMPAD8"}, {0x49, "NUMPAD9"}, {0x4A, "SUBTRACT NUMPAD-"},
    {0x4B, "NUMPAD4"}, {0x4C, "NUMPAD5"}, {0x4D, "NUMPAD6"}, {0x4E, "ADD NUMPAD+"}, {0x4F, "NUMPAD1"},
    {0x50, "NUMPAD2"}, {0x51, "NUMPAD3"}, {0x52, "NUMPAD0"}, {0x53, "DECIMAL NUMPAD."}, {0x56, "OEM_102"},
    {0x57, "F11"}, {0x58, "F12"}, {0x64, "F13"}, {0x65, "F14"}, {0x66, "F15"}, {0x70, "KANA"}, {0x73, "ABNT_C1"},
    {0x79, "CONVERT"}, {0x7B, "NOCONVERT"}, {0x7D, "YEN"}, {0x7E, "ABNT_C2"}, {0x8D, "NUMPADEQUALS NUMPAD="},
    {0x90, "PREVTRACK CIRCUMFLEX"}, {0x91, "AT"}, {0x92, "COLON"}, {0x93, "UNDERLINE"}, {0x94, "KANJI"},
    {0x95, "STOP"}, {0x96, "AX"}, {0x97, "UNLABELED"}, {0x99, "NEXTTRACK"}, {0x9C, "NUMPADENTER"},
    {0x9D, "RCONTROL RIGHTCONTROL RCTRL"}, {0xA0, "MUTE"}, {0xA1, "CALCULATOR CALC"}, {0xA2, "PLAYPAUSE PLAY"},
    {0xA4, "MEDIASTOP"}, {0xAE, "VOLUMEDOWN VDOWN VOLDOWN"}, {0xB0, "VOLUMEUP VUP VOLUP"}, {0xB2, "WEBHOME"},
    {0xB3, "NUMPADCOMMA NUMPAD,"}, {0xB5, "DIVIDE NUMPAD/ NUMPADDIVIDE"}, {0xB7, "SYSRQ PRTSCR PRINTSCREEN"},
    {0xB8, "RMENU RIGHTALT RALT"}, {0xC5, "PAUSE BREAK"}, {0xC7, "HOME"}, {0xC8, "UP"}, {0xC9, "PRIOR PAGEUP"},
    {0xCB, "LEFT"}, {0xCD, "RIGHT"}, {0xCF, "END"}, {0xD0, "DOWN"}, {0xD1, "NEXT PAGEDOWN"}, {0xD2, "INSERT INS"},
    {0xD3, "DELETE DEL"}, {0xDB, "LWIN LEFTWINDOWS LEFTWIN"}, {0xDC, "RWIN RIGHTWINDOWS RIGHTWIN"},
    {0xDD, "APPS MENU"}, {0xDE, "POWER"}, {0xDF, "SLEEP"}, {0xE3, "WAKE"}, {0xE5, "WEBSEARCH"},
    {0xE6, "WEBFAVORITES"}, {0xE7, "WEBREFRESH"}, {0xE8, "WEBSTOP"}, {0xE9, "WEBFORWARD"}, {0xEA, "WEBBACK"},
    {0xEB, "MYCOMPUTER"}, {0xEC, "MAIL"}, {0xED, "MEDIASELECT"},
};

// One of the space-separated names in `names`, either case
bool ashita_names_hold(std::string_view names, std::string_view name)
{
    size_t at = 0;
    while (at < names.size()) {
        size_t end = names.find(' ', at);
        if (end == std::string_view::npos)
            end = names.size();
        const std::string_view word = names.substr(at, end - at);
        if (word.size() == name.size() && _strnicmp(word.data(), name.data(), name.size()) == 0)
            return true;
        at = end + 1;
    }
    return false;
}
