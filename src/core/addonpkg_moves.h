// Where a package goes when a copy of what it holds is in another folder of VanaCore's: that copy moved to the backups,
// and the boot script's lines pointed at the new place. An include unit of addonpkg.cpp (in its unnamed namespace).
#pragma once

// A copy of an addon or plugin moved out of the way: its folder (and a plugin's DLL beside it), and where they went
struct Aside {
    std::wstring dir, backup;
    bool had_dir = false, had_dll = false;
};

// The copy a package takes the place of in another folder: a plugin's in plugins\<moves_from>\, an addon's in
// addons\<moves_from>\. Its folder; empty for none.
std::wstring other_copy(const std::wstring& install_dir, const Package& p)
{
    if (p.moves_from.empty())
        return {};
    return without_slash(install_dir) + (p.plugin ? L"\\plugins\\" : L"\\addons\\") + wide(p.moves_from) + L"\\" + wide(p.name);
}

// An Aside put back as it was
void put_back(const Aside& a, const Package& p)
{
    if (a.backup.empty())
        return;
    if (a.had_dll)
        MoveFileExW((a.backup + L"\\" + wide(p.name) + L".dll").c_str(), (a.dir + L".dll").c_str(), 0);
    if (a.had_dir)
        MoveFileExW(a.backup.c_str(), a.dir.c_str(), 0);
    else
        RemoveDirectoryW(a.backup.c_str());
}

// other_copy moved to the backups (`out`: nothing in it when there's no such copy). False with `error`, nothing moved.
bool set_aside(const std::wstring& install_dir, const Package& p, Aside& out, std::string& error)
{
    const std::wstring dir = other_copy(install_dir, p);
    if (dir.empty())
        return true;
    const std::wstring backups = without_slash(install_dir) + (p.plugin ? L"\\backups\\plugins" : L"\\backups\\addons\\" + wide(p.moves_from));
    const bool had_dir = exists(dir), had_dll = p.plugin && exists(dir + L".dll");
    if (!had_dir && !had_dll)
        return true;
    const std::wstring backup = backup_path(backups, p);
    const auto failed = [&] {
        error = "the copy of " + p.name + " in " + (p.plugin ? "plugins\\" : "addons\\") + p.moves_from +
                " can't be moved aside (it's loaded, or a file in it is open?)";
        return false;
    };
    if (!make_dirs(backups) || !(had_dir ? MoveFileExW(dir.c_str(), backup.c_str(), 0) != 0 : make_dirs(backup)))
        return failed();
    out = {dir, backup, had_dir, false};
    if (had_dll && !MoveFileExW((dir + L".dll").c_str(), (backup + L"\\" + wide(p.name) + L".dll").c_str(), MOVEFILE_REPLACE_EXISTING)) {
        put_back(out, p);
        out = {};
        return failed();
    }
    out.had_dll = had_dll;
    prune_backups(backups, p.name);
    return true;
}

// What a boot script's line loads: "/addon load a b ashita" is the names a and b, and `said` ashita (empty when the line
// names no folder)
struct LoadLine {
    std::vector<std::string> names;
    std::string said;
};

// `line` read as one of `load`'s ("/addon load " or "/plugin load ", a second slash before it taken too). False for any other.
bool read_load_line(const std::string& line, const std::string& load, LoadLine& out)
{
    const size_t first = line.find_first_not_of(" \t");
    if (first == std::string::npos)
        return false;
    const size_t skip = first + (line.compare(first, 2, "//") == 0 ? 1 : 0);
    if (lower_ascii(line.substr(skip, load.size())) != load)
        return false;
    out = {};
    for (size_t at = line.find_first_not_of(" \t\r", skip + load.size()); at != std::string::npos;) {
        const size_t end = std::min(line.find_first_of(" \t\r", at), line.size());
        out.names.push_back(line.substr(at, end - at));
        at = line.find_first_not_of(" \t\r", end);
    }
    if (!out.names.empty())
        if (const std::string last = lower_ascii(out.names.back()); last == "vanacore" || last == "ashita" || last == "windower") {
            out.said = last;
            out.names.pop_back();
        }
    return true;
}

// Whether `line` names `name` (any case) among what it loads; those names taken out of it
bool take_name(LoadLine& line, const std::string& name)
{
    const auto end = std::remove_if(line.names.begin(), line.names.end(), [&](const std::string& n) { return lower_ascii(n) == lower_ascii(name); });
    const bool there = end != line.names.end();
    line.names.erase(end, line.names.end());
    return there;
}

constexpr DWORD kMaxScript = 1024 * 1024;

// A boot script's text. False when it's there and can't be read whole (then it's left as it is).
bool read_script(const std::wstring& path, std::string& text)
{
    return (read_small(path, text, kMaxScript) || !exists(path)) && text.size() != kMaxScript;
}

bool write_script(const std::wstring& path, const std::string& text)
{
    const std::wstring temp = path + L".tmp";
    return write_new(temp, text, CREATE_ALWAYS) && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

// A script's text with each "/addon load <name> <from>" made "/addon load <name> vanacore" (a line that loads others from
// there too keeps those, the addon on a line of its own after it). Empty when no line does.
std::string repointed(const std::string& text, const std::string& name, const std::string& from)
{
    const std::string load = "/addon load ";
    std::string out;
    bool changed = false;
    for (size_t start = 0; start < text.size();) {
        const size_t end = std::min(text.find('\n', start), text.size() - 1) + 1;
        const std::string line = text.substr(start, end - start);
        start = end;
        LoadLine l;
        const std::string body = line.substr(0, line.find_first_of("\r\n"));
        const std::string eol = body.size() < line.size() ? line.substr(body.size()) : "\r\n";
        if (!read_load_line(body, load, l) || l.said != from || !take_name(l, name)) {
            out += line;
            continue;
        }
        changed = true;
        if (!l.names.empty()) {
            out += load;
            for (const std::string& each : l.names)
                out += each + " ";
            out += from + eol;
        }
        out += load + name + " vanacore" + eol;
    }
    return changed ? out : std::string();
}

// Every boot script (scripts\boot.txt and the accounts' boot_<token>.txt) that loaded the addon from addons\<from> loads
// it from addons\vanacore now
void repoint_boot(const std::wstring& install_dir, const std::string& name, const std::string& from)
{
    const std::wstring scripts = without_slash(install_dir) + L"\\scripts\\";
    WIN32_FIND_DATAW found{};
    HANDLE find = FindFirstFileW((scripts + L"boot*.txt").c_str(), &found);
    if (find == INVALID_HANDLE_VALUE)
        return;
    do {
        std::string text;
        const std::wstring path = scripts + found.cFileName;
        if (!read_script(path, text))
            continue;
        const std::string bom = text.starts_with("\xEF\xBB\xBF") ? text.substr(0, 3) : "";
        const std::string changed = repointed(text.substr(bom.size()), name, from);
        if (!changed.empty())
            log::write(L"Addon packages: %ls %hs %hs from addons\\vanacore", found.cFileName,
                       write_script(path, bom + changed) ? "now loads" : "couldn't be changed to load", name.c_str());
    } while (FindNextFileW(find, &found));
    FindClose(find);
}
