// The boot script (scripts\boot.txt, or [addons] boot=) and how it follows the addons loaded and unloaded (addons.cpp's
// commands). addons.cpp includes this inside its anonymous namespace, after words() and find(); it is no file of its own.
#pragma once

// [addons] boot= when it's a file name ending .txt (no folders), else boot.txt
std::string boot_name()
{
    wchar_t text[MAX_PATH] = {};
    if (!g_settings_ini.empty())
        GetPrivateProfileStringW(L"addons", L"boot", L"", text, MAX_PATH, g_settings_ini.c_str());
    std::wstring name = text;
    name.erase(0, name.find_first_not_of(L" \t"));
    name.erase(name.find_last_not_of(L" \t") + 1);
    const bool ok = name.size() > 4 && name.find_first_of(L"\\/:*?\"<>|") == std::wstring::npos && name.find(L"..") == std::wstring::npos &&
                    _wcsicmp(name.c_str() + name.size() - 4, L".txt") == 0;
    if (!ok)
        return "boot.txt";
    char narrow[MAX_PATH * 2] = {};
    WideCharToMultiByte(CP_ACP, 0, name.c_str(), -1, narrow, static_cast<int>(sizeof narrow), nullptr, nullptr);
    return narrow;
}

// scripts\boot.txt (the boot script: [addons] boot=) follows a typed /addon load or /addon unload, as it follows the /vana window's switches (vana.lua's
// persist): on adds a `/addon load <name> <kind>` line unless one loads it already; off takes the name out of each line
// that does. `name` is lower case. The ones that load at start by themselves (kOwnDefaults) and CatsEyeXI's required
// addon aren't boot.txt's. `plugin`: a typed /plugin load or /plugin unload, and the `/plugin load <name> <kind>` lines
// instead.
void persist_boot(const std::string& name, bool on, bool plugin = false)
{
    if (!plugin && is_always_on(name))
        return;
    // the key binds window and VanaStore load by themselves at start, unless switched off: [addons] <name>=0 remembers
    // that. Off also takes out a boot.txt line from before (VanaStore switched on before it loaded by itself), which
    // would load it again at login
    if (!plugin && is_own_default(name)) {
        if (!g_settings_ini.empty())
            ini::set(g_settings_ini, L"addons", std::wstring(name.begin(), name.end()).c_str(), on ? L"1" : L"0");
        if (on)
            return;
    }
    if (is_required(name, plugin))
        return;
    // [addons] boot.follow=0 (/vana > Client > Boot.txt): boot.txt is the player's alone, loads and unloads leave it as it
    // is (a player whose alts load different addons by logincmd). Read at each write, so it changes while the game runs
    if (!g_settings_ini.empty() && GetPrivateProfileIntW(L"addons", L"boot.follow", 1, g_settings_ini.c_str()) == 0)
        return;
    const std::string word = plugin ? "plugin" : "addon";
    const std::string boot = boot_name(), path = g_install + "scripts\\" + boot;
    std::string text;
    const bool had = read_file(path, text);
    if (!had && GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) { // there, but another program holds it
        log::write(L"Addons: couldn't read scripts\\%hs, so it's left as it is (%hs)", boot.c_str(), name.c_str());
        return;
    }
    if (!had && !on)
        return;
    const bool bom = text.starts_with("\xEF\xBB\xBF");
    if (bom)
        text.erase(0, 3);
    const bool crlf = text.find("\r\n") != std::string::npos;
    std::vector<std::string> lines;
    for (size_t start = 0; start < text.size();) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        lines.push_back(std::move(line));
        start = end + 1;
    }
    bool changed = false;
    bool listed = false;
    for (size_t i = lines.size(); i-- > 0;) {
        const std::vector<std::string> parts = words(lines[i]);
        if (parts.size() < 3 || (lower(parts[0]) != "/" + word && lower(parts[0]) != "//" + word) || lower(parts[1]) != "load")
            continue;
        std::vector<std::string> kept;
        bool found = false;
        for (size_t at = 2; at < parts.size(); ++at) {
            if (lower(parts[at]) == name)
                found = true;
            else
                kept.push_back(parts[at]);
        }
        if (!found)
            continue;
        listed = true;
        if (on)
            continue;
        if (kept.empty() || (kept.size() == 1 && source_named(lower(kept[0])) != nullptr)) {
            lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(i)); // nothing but the kind is left
        } else {
            std::string rest;
            for (const std::string& item : kept)
                rest += " " + item;
            lines[i] = "/" + word + " load" + rest;
        }
        changed = true;
    }
    if (on && !listed) {
        std::string load; // "<name> <kind>", the name as its file spells it
        if (plugin) {
            for (const auto& [display, kind] : plugins::loaded_list())
                if (lower(display) == name)
                    load = display + " " + kind;
        } else if (const Addon* addon = find(name)) {
            load = addon->display + " " + source_of(addon->source).word;
        }
        if (load.empty())
            return;
        lines.push_back("/" + word + " load " + load);
        changed = true;
    }
    if (!changed)
        return;
    CreateDirectoryA((g_install + "scripts").c_str(), nullptr);
    std::string out = bom ? "\xEF\xBB\xBF" : "";
    for (const std::string& line : lines)
        out += line + (crlf ? "\r\n" : "\n");
    if (!write_script_file(path, out)) {
        log::write(L"Addons: couldn't write scripts\\%hs for %hs", boot.c_str(), name.c_str());
        return;
    }
    log::write(L"Addons: scripts\\%hs %hs %hs", boot.c_str(), on ? "now loads" : "no longer loads", name.c_str());
    if (!g_silent)
        chat::echo(name + (on ? " is in scripts\\" + boot + ": it loads at the next start" : " is out of scripts\\" + boot));
}

// A /plugin load or /plugin unload typed in the chat box, once it has run: boot.txt follows each plugin named (a kind last
// isn't one). One that didn't load, or crashed as it did, isn't added.
void persist_plugins(const std::vector<std::string>& parts)
{
    const std::string action = parts.size() > 2 ? lower(parts[1]) : "";
    if (action != "load" && action != "unload")
        return;
    size_t end = parts.size();
    if (end > 3 && source_named(lower(parts[end - 1])) != nullptr)
        --end;
    for (size_t i = 2; i < end; ++i) {
        const std::string name = lower(parts[i]);
        plugins::Details details;
        if (action == "unload" || (plugins::details(name, details) && !details.crashed))
            persist_boot(name, action == "load", true);
    }
}
