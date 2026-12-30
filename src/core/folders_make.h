#pragma once

// The addon and plugin folders (addons\ashita, addons\windower, plugins\ashita, plugins\windower), the pivot folder
// (make_pivot) and their README.txt, made where they aren't there: by VanaCore at start (folders.cpp, pivot.cpp) and by
// VanaCore App as it opens (app\dll\home.cpp), so a new install shows where things go whichever runs first. Header only, Windows alone: the App builds it too.

#include <windows.h>

#include <string>

namespace vanacore::folders {

struct Folder {
    const wchar_t* path; // under VanaCore's folder
    const char* readme;  // README.txt's text, \n line ends (written as \r\n)
};

inline constexpr Folder kFolders[] = {
    {L"addons\\ashita",
     "Ashita addons go here, one folder per addon, as in Ashita's own addons folder:\n"
     "\n"
     "    addons\\ashita\\<name>\\<name>.lua\n"
     "\n"
     "Load one in game with /addon load <name> (or /addon load <name> ashita when a Windower addon has the same\n"
     "name). To load it at every start, put that line in scripts\\boot.txt.\n"
     "\n"
     "Ashita's libraries (common, settings, imgui, ...) come with VanaCore: Ashita's addons\\libs isn't needed here.\n"
     "Ashita plugins (.dll) go in plugins\\ashita, not here.\n"},
    {L"addons\\windower",
     "Windower addons go here, one folder per addon, as in Windower's own addons folder:\n"
     "\n"
     "    addons\\windower\\<name>\\<name>.lua\n"
     "\n"
     "Load one in game with /addon load <name> (or /addon load <name> windower when an Ashita addon has the same\n"
     "name). Commands take one slash in VanaCore: /gs, not //gs. To load it at every start, put that line in\n"
     "scripts\\boot.txt.\n"
     "\n"
     "This folder stands for Windower's own folder too: what Windower keeps in Windower\\res and Windower\\addons\\libs\n"
     "is addons\\windower\\res and addons\\windower\\libs here. Neither is needed: Windower's libraries and resources\n"
     "come with VanaCore (addons\\vanacore\\libs\\windower), and a file an addon reads from libs\\ or res\\ that isn't\n"
     "here is read from VanaCore's copy. A file you put in addons\\windower\\libs or res is used instead of VanaCore's.\n"
     "\n"
     "Windower plugins (.dll) go in plugins\\windower, not here.\n"},
    {L"plugins\\ashita",
     "Ashita plugins go here: the .dll itself, not in a folder of its own.\n"
     "\n"
     "    plugins\\ashita\\<name>.dll\n"
     "\n"
     "Load one in game with /plugin load <name> (or /plugin load <name> ashita). To load it at every start, put that\n"
     "line in scripts\\boot.txt. Ashita addons (.lua) go in addons\\ashita, not here.\n"},
    {L"plugins\\preboot",
     "Plugins that have to be in before the game's own code go here: the .dll itself, not in a folder of its own.\n"
     "They're Ashita's POL plugins (its polplugins folder).\n"
     "\n"
     "    plugins\\preboot\\<name>.dll\n"
     "\n"
     "Switch one on in your settings file (vanacore.ini, or the account's own), then start the game again:\n"
     "\n"
     "    [preboot]\n"
     "    <name>=1\n"
     "\n"
     "Ordinary Ashita plugins go in plugins\\ashita, not here.\n"},
    {L"plugins\\windower",
     "Windower plugins go here: the .dll itself, not in a folder of its own.\n"
     "\n"
     "    plugins\\windower\\<name>.dll\n"
     "\n"
     "Load one in game with /plugin load <name> windower. To load it at every start, put that line in\n"
     "scripts\\boot.txt. Windower addons (.lua) go in addons\\windower, not here.\n"},
};

// README.txt in `folder`, unless it has one (the player's own, or one they changed): true when it was written
inline bool write_readme(const std::wstring& folder, const char* text)
{
    const std::wstring file = folder + L"\\README.txt";
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false; // there already, or the folder can't be written: either way, nothing to do
    std::string out;
    for (const char* c = text; *c != '\0'; ++c) {
        if (*c == '\n')
            out += '\r';
        out += *c;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(handle, out.data(), static_cast<DWORD>(out.size()), &written, nullptr);
    CloseHandle(handle);
    if (ok == FALSE || written != out.size()) {
        DeleteFileW(file.c_str()); // not half a README
        return false;
    }
    return true;
}

// Every folder under `install_dir` made where it isn't there, with its README; `wrote` told each README written
template <typename Wrote> void make(const std::wstring& install_dir, Wrote&& wrote)
{
    const std::wstring root = install_dir + L"\\";
    CreateDirectoryW((root + L"addons").c_str(), nullptr);
    CreateDirectoryW((root + L"plugins").c_str(), nullptr);
    for (const Folder& folder : kFolders) {
        const std::wstring path = root + folder.path;
        CreateDirectoryW(path.c_str(), nullptr);
        if (write_readme(path, folder.readme))
            wrote(path + L"\\README.txt");
    }
}

inline constexpr char kPivotReadme[] =
    "Overlays go here: mods for the game's files (maps, HD textures, music), kept apart from the game's own.\n"
    "Each is a folder of its own, laid out like the FINAL FANTASY XI folder:\n"
    "\n"
    "    pivot\\<name>\\ROM\\...\n"
    "\n"
    "Overlays from Ashita work as they are: copy the folders in Ashita's polplugins\\DATs here.\n"
    "\n"
    "Then switch Pivot and the overlay on in VanaCore App's Pivot tab. In game, /vana pivot has the overlays too, and\n"
    "its Check button says what was found and what's wrong.\n";

// The pivot folder VanaCore uses when [pivot] rootfolder in `ini` isn't set (pivot, in `install_dir`), made with its README
// where it isn't there. A rootfolder that's anywhere else (Ashita's polplugins\DATs, one the player picked) is left alone, and
// no pivot folder is made then: it wouldn't be used. True when that folder is the one in use and it's there.
inline bool make_pivot(const std::wstring& install_dir, const std::wstring& ini)
{
    wchar_t text[1024] = {};
    GetPrivateProfileStringW(L"pivot", L"rootfolder", L"pivot", text, 1024, ini.c_str());
    std::wstring root = text;
    while (!root.empty() && (root.back() == L'\\' || root.back() == L'/' || root.back() == L' '))
        root.pop_back();
    const std::wstring own = install_dir + L"\\pivot";
    if (!root.empty() && _wcsicmp(root.c_str(), L"pivot") != 0 && _wcsicmp(root.c_str(), L".\\pivot") != 0 &&
        _wcsicmp(root.c_str(), own.c_str()) != 0)
        return false;
    CreateDirectoryW(own.c_str(), nullptr);
    write_readme(own, kPivotReadme);
    const DWORD attributes = GetFileAttributesW(own.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

} // namespace vanacore::folders
