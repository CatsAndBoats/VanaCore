// The DAT mods: changed game files (a map, a model) that VanaStore's DAT Mods page keeps in VanaCore's own folder,
// datmods\<id>\, each laid out as an overlay. They are an overlay of VanaCore's own: looked in before [pivot.order]'s and
// before the server's catseyexi, which has maps of its own that would cover them, with [pivot] on or off. Only a mod
// switched on is used ([datmods] <id>=1, /vana > Mods > DAT Mods; none is at first), and only while VanaCore's own
// renderer draws the game (Direct3D 11 or 12): a mod's models may be packed, which nothing else can draw (gfx: packed_mesh.h).
// An include unit of pivot.cpp (inside its namespace).

std::wstring& g_mods = forever<std::wstring>(); // the datmods folder, absolute; set at start, there or not
std::atomic<bool> g_mods_drawn{false};          // the renderer can draw them
std::atomic<bool> g_hooked{false};              // the game's file functions are pivot's

// Whether `name` is one of the game's own folders a mod may have files in (ROM, ROM2, sound9): nothing else in a mod's
// folder is the game's (mod.json), and its tables (VTABLE.DAT, FTABLE.DAT) are never a mod's
bool game_folder(std::wstring_view name)
{
    const std::wstring key = lower(name);
    for (const std::wstring_view kind : {std::wstring_view(L"rom"), std::wstring_view(L"sound")})
        if (key.starts_with(kind) && key.find_first_not_of(L"0123456789", kind.size()) == std::wstring::npos)
            return true;
    return false;
}

// The mods [datmods] switches on, in A to Z order (the first with a file serves it): folder names, never a path
std::vector<std::wstring> read_mods(const wchar_t* ini)
{
    std::vector<std::wstring> mods;
    if (!g_mods_drawn.load() || g_mods.empty())
        return mods;
    std::wstring section(32767, L'\0'); // GetPrivateProfileSection's maximum
    const DWORD length = GetPrivateProfileSectionW(L"datmods", section.data(), static_cast<DWORD>(section.size()), ini);
    for (size_t at = 0; at < length;) {
        const std::wstring_view line = std::wstring_view(section).substr(at, section.find(L'\0', at) - at);
        at += line.size() + 1;
        const size_t equals = line.find(L'=');
        if (equals == std::wstring_view::npos)
            continue;
        std::wstring id = lower(trim(line.substr(0, equals)));
        const auto fits = [](wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'_' || c == L'-'; };
        if (!id.empty() && std::all_of(id.begin(), id.end(), fits) && trim(line.substr(equals + 1)) == L"1")
            mods.push_back(std::move(id));
    }
    std::sort(mods.begin(), mods.end());
    mods.erase(std::unique(mods.begin(), mods.end()), mods.end());
    return mods;
}

// Each of `mods` into `table`, before any other overlay is
void list_mods(Table& table, const std::vector<std::wstring>& mods)
{
    for (const std::wstring& id : mods) {
        const std::wstring folder = g_mods + L'\\' + id;
        if (!is_folder(folder)) {
            log::write(L"Pivot: DAT mod %ls is switched on but not there (%ls); skipped", id.c_str(), folder.c_str());
            continue;
        }
        const auto overlay = static_cast<std::uint16_t>(table.overlays.size());
        table.overlays.push_back({L"DAT mod " + id, folder});
        size_t added = 0, hidden = 0;
        std::error_code error;
        for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
            const std::wstring name = it->path().filename().wstring();
            std::error_code unread;
            if (!game_folder(name) || !it->is_directory(unread))
                continue;
            table.files.emplace(lower(name), Entry{overlay, true});
            list(table.files, folder + L'\\' + name, lower(name) + L'\\', overlay, 1, added, hidden);
        }
        log::write(L"Pivot: DAT mod %ls: %zu file%ls, %zu more that a DAT mod before it has (%ls)", id.c_str(), added,
                   added == 1 ? L"" : L"s", hidden, folder.c_str());
    }
}
