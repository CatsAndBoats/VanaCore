// Windower's setkey, keyboard_blockinput and mouse_blockinput (keyboard.hpp), as Hook.dll does them: a 256-key array
// of held keys that its keyboard's GetDeviceState wrapper ORs into each read (0x80 for each held key), or copies over the
// read while the keyboard is blocked; while blocked, its GetDeviceData wrapper drops the read's events and its keyboard
// hook the key messages; mouse_blockinput keeps the mouse's window messages from the game.

#include "keyboard.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstring>
#include <string_view>

#include "../../chat.hpp"
#include "../../log.hpp"

namespace vanacore::windower::keyboard {
namespace {

// Hook.dll's own key names (the table its key handling builds, first name kept as std::map's insert does): each a
// DirectInput key code. Windower's mmvolup and mmvoldown are the other way round from DirectInput's, as in Hook.dll.
struct Key {
    const char* name;
    unsigned char dik;
};
constexpr Key kKeys[] = {
    {"`", 0x29}, {"escape", 0x01}, {"1", 0x02}, {"2", 0x03}, {"3", 0x04}, {"4", 0x05}, {"5", 0x06}, {"6", 0x07},
    {"7", 0x08}, {"8", 0x09}, {"9", 0x0A}, {"0", 0x0B}, {"-", 0x0C}, {"=", 0x0D}, {"backspace", 0x0E}, {"tab", 0x0F},
    {"q", 0x10}, {"w", 0x11}, {"e", 0x12}, {"r", 0x13}, {"t", 0x14}, {"y", 0x15}, {"u", 0x16}, {"i", 0x17},
    {"o", 0x18}, {"p", 0x19}, {"[", 0x1A}, {"]", 0x1B}, {"enter", 0x1C}, {"return", 0x1C}, {"ctrl", 0x1D},
    {"lctrl", 0x1D}, {"a", 0x1E}, {"s", 0x1F}, {"d", 0x20}, {"f", 0x21}, {"g", 0x22}, {"h", 0x23}, {"j", 0x24},
    {"k", 0x25}, {"l", 0x26}, {";", 0x27}, {"'", 0x28}, {"shift", 0x2A}, {"lshift", 0x2A}, {"\\", 0x2B}, {"z", 0x2C},
    {"x", 0x2D}, {"c", 0x2E}, {"v", 0x2F}, {"b", 0x30}, {"n", 0x31}, {"m", 0x32}, {",", 0x33}, {".", 0x34},
    {"/", 0x35}, {"rshift", 0x36}, {"numpad*", 0x37}, {"alt", 0x38}, {"lalt", 0x38}, {"space", 0x39},
    {"capslock", 0x3A}, {"f1", 0x3B}, {"f2", 0x3C}, {"f3", 0x3D}, {"f4", 0x3E}, {"f5", 0x3F}, {"f6", 0x40},
    {"f7", 0x41}, {"f8", 0x42}, {"f9", 0x43}, {"f10", 0x44}, {"numlock", 0x45}, {"numpad/", 0xB5},
    {"scrolllock", 0x46}, {"numpad7", 0x47}, {"numpad8", 0x48}, {"numpad9", 0x49}, {"numpad-", 0x4A},
    {"numpad4", 0x4B}, {"numpad5", 0x4C}, {"numpad6", 0x4D}, {"numpad+", 0x4E}, {"numpad1", 0x4F}, {"numpad2", 0x50},
    {"numpad3", 0x51}, {"numpad0", 0x52}, {"numpad.", 0x53}, {"f11", 0x57}, {"f12", 0x58}, {"f13", 0x64},
    {"f14", 0x65}, {"f15", 0x66}, {"kana", 0x70}, {"convert", 0x79}, {"noconvert", 0x7B}, {"yen", 0x7D},
    {"kanji", 0x94}, {"numpadenter", 0x9C}, {"rctrl", 0x9D}, {"sysrq", 0xB7}, {"ralt", 0xB8}, {"pause", 0xC5},
    {"home", 0xC7}, {"up", 0xC8}, {"pageup", 0xC9}, {"left", 0xCB}, {"right", 0xCD}, {"end", 0xCF}, {"down", 0xD0},
    {"pagedown", 0xD1}, {"insert", 0xD2}, {"delete", 0xD3}, {"windows", 0xDB}, {"lwindows", 0xDB},
    {"rwindows", 0xDC}, {"apps", 0xDD}, {"mail", 0xEC}, {"mmselect", 0xED}, {"mmstop", 0xA4}, {"mute", 0xA0},
    {"mycomputer", 0xEB}, {"mmnext", 0xD1}, {"mmnexttrack", 0x99}, {"mmplaypause", 0xA2}, {"mmprevtrack", 0x90},
    {"mmvolup", 0xAE}, {"mmvoldown", 0xB0}, {"webback", 0xEA}, {"webfav", 0xE6}, {"webforward", 0xE9},
    {"webhome", 0xB2}, {"webrefresh", 0xE7}, {"websearch", 0xE5}, {"webstop", 0xE8},
};

std::array<std::atomic<bool>, 256> g_held{};
std::atomic<bool> g_block_keyboard{false};
std::atomic<bool> g_block_mouse{false};
std::atomic<bool> g_any_held{false};

std::string lower(std::string_view text)
{
    std::string out(text);
    for (char& c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

void say(const std::string& text, bool error)
{
    chat::write(chat::kDefaultMode, chat::header() + (error ? chat::colour(chat::kError, text) : text), "VanaCore");
}

int dik_of(const std::string& name)
{
    for (const Key& key : kKeys)
        if (name == key.name)
            return key.dik;
    return -1;
}

// Hook.dll's on/off word: none switches it, "1" or "true" is on, anything else off
bool switch_word(const std::vector<std::string>& parts, bool now)
{
    if (parts.size() < 2)
        return !now;
    const std::string word = lower(parts[1]);
    return word == "1" || word == "true";
}

void setkey(const std::vector<std::string>& parts, bool typed)
{
    if (parts.size() < 2) {
        say("/setkey <key> [down|up]: holds a key down in the game, or lets it go", true);
        return;
    }
    const std::string name = lower(parts[1]);
    const int dik = dik_of(name);
    if (dik < 0) {
        say("/setkey: there's no key named " + parts[1], true);
        return;
    }
    const std::string state = parts.size() > 2 ? lower(parts[2]) : "down";
    const bool down = state == "down" || state == "1";
    g_held[static_cast<size_t>(dik)] = down;
    g_any_held = std::any_of(g_held.begin(), g_held.end(), [](const std::atomic<bool>& held) { return held.load(); });
    if (typed)
        say("Key " + name + (down ? " held down" : " let go"), false);
}

void block(const std::vector<std::string>& parts, bool typed, std::atomic<bool>& flag, const char* what)
{
    const bool on = switch_word(parts, flag);
    if (on != flag.load())
        log::write(L"Windower: %ls %hs input (%hs)", on ? L"blocking" : L"unblocking", what, typed ? "typed" : "an addon or script");
    flag = on;
    if (typed)
        say(std::string(on ? "Blocking " : "Unblocking ") + what + " input", false);
}

} // namespace

bool command(const std::vector<std::string>& parts, bool typed)
{
    if (parts.empty())
        return false;
    std::string word = lower(parts[0]);
    if (!word.starts_with('/'))
        return false;
    word.erase(0, word.find_first_not_of('/'));
    if (word == "setkey")
        setkey(parts, typed);
    else if (word == "keyboard_blockinput")
        block(parts, typed, g_block_keyboard, "keyboard");
    else if (word == "mouse_blockinput")
        block(parts, typed, g_block_mouse, "mouse");
    else
        return false;
    return true;
}

void on_state(void* keys, DWORD size)
{
    if (keys == nullptr || (!g_block_keyboard && !g_any_held))
        return;
    auto* bytes = static_cast<BYTE*>(keys);
    const DWORD count = std::min<DWORD>(size, 256);
    for (DWORD key = 0; key < count; ++key) {
        if (g_held[key])
            bytes[key] |= 0x80;
        else if (g_block_keyboard)
            bytes[key] = 0;
    }
}

void on_data(DWORD object_size, void* data, DWORD* count)
{
    if (!g_block_keyboard || data == nullptr || count == nullptr || object_size < 2 * sizeof(DWORD))
        return;
    auto* bytes = static_cast<BYTE*>(data);
    DWORD kept = 0;
    for (DWORD i = 0; i < *count; ++i) {
        if ((reinterpret_cast<const DWORD*>(bytes + i * object_size)[1] & 0x80) != 0) // DIDEVICEOBJECTDATA: dwOfs, dwData
            continue;
        if (kept != i)
            std::memmove(bytes + kept * object_size, bytes + i * object_size, object_size);
        ++kept;
    }
    *count = kept;
}

bool keyboard_blocked()
{
    return g_block_keyboard;
}

bool mouse_blocked()
{
    return g_block_mouse;
}

} // namespace vanacore::windower::keyboard
