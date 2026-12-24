#include "commands.hpp"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cwchar>
#include <mutex>
#include <string>
#include <vector>

#include "log.hpp"
#include "scan.hpp"

namespace vanacore::commands {
namespace {

// What VanaCore needs to be run at all: loading addons and plugins (the /vana window is an addon), scripts and their waits,
// binds and aliases; and /console, Windower's way to run a command. A [commands] key for one of these is ignored.
constexpr const char* kKept[] = {"console", "addon", "plugin", "exec", "vana", "wait", "bind", "unbind", "unbindall", "alias", "unalias", "keybinds"};

std::mutex g_lock;
std::vector<std::string> g_off; // lower case, without the slashes

std::string bare(std::string_view word)
{
    while (!word.empty() && word.front() == '/')
        word.remove_prefix(1);
    std::string out(word);
    for (char& c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool kept(const std::string& name)
{
    return std::find_if(std::begin(kKept), std::end(kKept), [&](const char* each) { return name == each; }) != std::end(kKept);
}

// [commands] as "key=value\0key=value\0\0": each key whose value is 0 (or off, false) is a command switched off
void read(const wchar_t* ini)
{
    std::vector<wchar_t> section(8192, L'\0');
    const DWORD length = GetPrivateProfileSectionW(L"commands", section.data(), static_cast<DWORD>(section.size()), ini);
    std::vector<std::string> off;
    for (const wchar_t* at = section.data(); length != 0 && *at != L'\0'; at += std::wcslen(at) + 1) {
        const wchar_t* equals = std::wcschr(at, L'=');
        if (equals == nullptr)
            continue;
        std::wstring value(equals + 1);
        std::erase_if(value, [](wchar_t c) { return c == L' ' || c == L'\t'; });
        if (value != L"0" && _wcsicmp(value.c_str(), L"off") != 0 && _wcsicmp(value.c_str(), L"false") != 0)
            continue;
        std::string name;
        for (const wchar_t* c = at; c != equals; ++c)
            if (*c != L' ' && *c != L'\t' && *c < 0x80)
                name += static_cast<char>(*c);
        name = bare(name);
        if (!name.empty() && !kept(name))
            off.push_back(name);
    }
    std::sort(off.begin(), off.end());
    const std::lock_guard lock(g_lock);
    if (off == g_off)
        return;
    g_off = std::move(off);
    std::string list;
    for (const std::string& name : g_off)
        list += (list.empty() ? "/" : ", /") + name;
    log::write(L"Commands: switched off: %hs", list.empty() ? "none" : list.c_str());
}

// The game's own commands, read from its table in FFXiMain.dll: 24-byte records, the name ("/assist", "/as", "/p") in 20
// bytes padded with zeros, then its id and flags (277 of them, /ver to /localsettings). Found by the /assist record and
// walked both ways while records look like names, so a build that moves or adds to the table is read as it is.
constexpr size_t kRecord = 24, kName = 20;
constexpr char kAssistRecord[] = "2F 61 73 73 69 73 74 00 00 00 00 00 00 00 00 00 00 00 00 00";
std::vector<std::string> g_game; // lower case, without the slash, sorted
bool g_game_read = false;

// Whether the 24 bytes at `at` are one of its records, inside the module from `begin` to `end`
bool command_record(const unsigned char* at, const unsigned char* begin, const unsigned char* end)
{
    if (at < begin || at + kRecord > end || at[0] != '/')
        return false;
    size_t length = 1;
    while (length < kName && at[length] > 0x20 && at[length] < 0x7F)
        ++length;
    return length > 1 && length < kName && std::all_of(at + length, at + kName, [](unsigned char c) { return c == 0; });
}

void read_game()
{
    HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return; // (asked again once it's loaded)
    g_game_read = true;
    const auto* begin = reinterpret_cast<const unsigned char*>(game);
    const LONG nt = reinterpret_cast<const IMAGE_DOS_HEADER*>(game)->e_lfanew;
    const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(begin + nt);
    const unsigned char* end = begin + headers->OptionalHeader.SizeOfImage;
    const auto* found = reinterpret_cast<const unsigned char*>(
        scan::find(reinterpret_cast<std::uintptr_t>(begin), headers->OptionalHeader.SizeOfImage, kAssistRecord));
    if (!command_record(found, begin, end)) {
        log::write(L"Commands: the game's command list wasn't found in FFXiMain.dll: a /command an addon has stays the game's");
        return;
    }
    const unsigned char* first = found;
    while (command_record(first - kRecord, begin, end))
        first -= kRecord;
    for (const unsigned char* at = first; command_record(at, begin, end); at += kRecord)
        g_game.push_back(bare(reinterpret_cast<const char*>(at)));
    std::sort(g_game.begin(), g_game.end());
    log::write(L"Commands: the game's %zu commands read from FFXiMain.dll", g_game.size());
}

} // namespace

void install(const wchar_t* ini)
{
    read(ini);
}

void reload(const wchar_t* ini)
{
    read(ini);
}

bool on(std::string_view word)
{
    const std::string name = bare(word);
    const std::lock_guard lock(g_lock);
    return g_off.empty() || !std::binary_search(g_off.begin(), g_off.end(), name);
}

bool game_has(std::string_view word)
{
    const std::string name = bare(word);
    const std::lock_guard lock(g_lock);
    if (!g_game_read)
        read_game();
    return g_game.empty() || std::binary_search(g_game.begin(), g_game.end(), name);
}

} // namespace vanacore::commands
