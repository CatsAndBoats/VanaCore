// The settings files as the App writes them (vanacore.ini, a server's server.ini, an account's): each write whole or not at
// all. Windows' WritePrivateProfileString changes the file where it is, a key at a time, so a list written with it (the
// profiles, a server's accounts) was left without what came after a write that was refused or cut short.
#pragma once

#include <string>
#include <vector>

namespace vcapp::ini_file {

// A key to write; `gone`: its line taken out
struct Key {
    std::wstring name, value;
    bool gone = false;
};

// Keys of a section; `whole`: they're all it has from now on (its other keys go, its comments stay)
struct Section {
    std::wstring name;
    std::vector<Key> keys;
    bool whole = false;
};

// `path` can be read, or isn't there: false while another program keeps it to itself, asked again for up to `wait` ms
bool readable(const std::wstring& path, unsigned long wait);

// The sections' keys in the file at `path`, all in one: a new file put in its place, under the lock VanaCore's own writes
// take (src\shared\vanacore\settings_file.hpp), tried again while another program has it. Every other line is kept, byte for
// byte, in the file's own encoding; one that isn't there, or has UTF-8's byte order mark, is made UTF-16, as VanaCore writes
// its own. False: nothing was written.
bool write(const std::wstring& path, const std::vector<Section>& sections);

} // namespace vcapp::ini_file
