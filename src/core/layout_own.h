// Part of layout.cpp (included there, in its unnamed namespace, after layout_shared.h): which layout.json and imgui.ini this
// game has. An account's settings file (vanacore.<id>.ini, --ini) has a copy of its own of each beside the shared ones,
// config\layout.<id>.json and config\imgui.<id>.ini, made from them the first time a game starts with it, so every account
// begins with what it had and moves nothing of another's after that. vanacore.ini's game has the shared ones, which stay as
// they are. Not [addons] layout.account, which also holds an addon to one place whichever of the account's characters plays.

std::wstring full_path(const std::wstring& path)
{
    std::wstring full(32768, L'\0');
    const DWORD length = GetFullPathNameW(path.c_str(), static_cast<DWORD>(full.size()), full.data(), nullptr);
    full.resize(length < full.size() ? length : 0);
    return full;
}

// The <id> of settings file `settings`: the middle of vanacore.<id>.ini, a private server's (servers\<server>\) after that
// folder's name, whose accounts can have the same. "" for vanacore.ini in `install` (which ends in a backslash), or no file.
std::wstring files_id(const std::wstring& install, const std::wstring& settings)
{
    const std::wstring path = settings.empty() ? std::wstring() : full_path(settings);
    const size_t slash = path.find_last_of(L'\\');
    if (slash == std::wstring::npos)
        return {};
    std::wstring id = path.substr(slash + 1);
    if (id.size() > 4 && _wcsicmp(id.c_str() + id.size() - 4, L".ini") == 0)
        id.resize(id.size() - 4);
    if (_wcsicmp(id.c_str(), L"vanacore") == 0)
        id.clear();
    else if (_wcsnicmp(id.c_str(), L"vanacore.", 9) == 0)
        id.erase(0, 9);
    const std::wstring folder = path.substr(0, slash + 1);
    if (_wcsicmp(folder.c_str(), full_path(install).c_str()) == 0)
        return id;
    const size_t parent = folder.find_last_of(L'\\', slash - 1);
    if (parent == std::wstring::npos)
        return id; // (a drive's root)
    const std::wstring name = folder.substr(parent + 1, slash - parent - 1);
    return id.empty() ? name : name + L"." + id;
}

// `own`, made as a copy of `shared` when it isn't there (`empty` when that isn't either, so a later shared one isn't taken for
// it). `shared` itself when it can't be made: this game plays with that, and the next start tries again.
std::wstring own_file(const std::wstring& shared, const std::wstring& own, const char* empty)
{
    if (GetFileAttributesW(own.c_str()) != INVALID_FILE_ATTRIBUTES)
        return own;
    std::string text;
    Read read = read_shared(shared, text);
    // (ImGui empties imgui.ini as it writes it: another game may be at that)
    for (int tries = 0; tries < 10 && read != Read::Missing && text.empty(); ++tries) {
        Sleep(10);
        read = read_shared(shared, text);
    }
    if (read == Read::Missing)
        text = empty;
    bool ok = read != Read::Refused;
    if (ok) {
        const std::wstring temporary = own + L"." + std::to_wstring(GetCurrentProcessId()) + L".writing";
        FILE* f = nullptr;
        ok = _wfopen_s(&f, temporary.c_str(), L"wb") == 0 && f != nullptr;
        if (ok) {
            ok = fwrite(text.data(), 1, text.size(), f) == text.size();
            ok = fclose(f) == 0 && ok;
            // (not over one another game with this settings file has just made)
            ok = ok && (MoveFileExW(temporary.c_str(), own.c_str(), MOVEFILE_WRITE_THROUGH) || GetFileAttributesW(own.c_str()) != INVALID_FILE_ATTRIBUTES);
            DeleteFileW(temporary.c_str());
        }
    }
    log::write(ok ? L"Layout: %ls made, this account's own copy of %ls" : L"Layout: %ls couldn't be made: this game shares %ls",
               own.c_str(), shared.c_str());
    return ok ? own : shared;
}

// g_file and g_ini for the game started with `settings`; `install` ends in a backslash
void choose_files(const std::wstring& install, const std::wstring& settings)
{
    const std::wstring config = install + L"config\\";
    g_file = config + L"layout.json";
    g_ini = config + L"imgui.ini";
    const std::wstring id = files_id(install, settings);
    if (id.empty())
        return;
    const SharedLock lock;
    g_file = own_file(g_file, config + L"layout." + id + L".json", "{\n  \"windows\": {}\n}\n");
    g_ini = own_file(g_ini, config + L"imgui." + id + L".ini", "");
}
