#pragma once
// Whether a server's own game files (the Pivot overlay its launcher installs and updates) are the newest: the launcher's own
// check, made with its public list of them. Read only: the launcher is what updates them.

#include <functional>
#include <string>
#include <unordered_map>

namespace vcapp::game_update {

enum class Answer { Unknown, Current, Waiting }; // Unknown: no list, or one that isn't understood; Waiting: an update is

// A file as it was last read, so that only what has changed is read again
struct Seen {
    unsigned long long size = 0, time = 0;
    std::string sha256;
};
using Cache = std::unordered_map<std::wstring, Seen>;

// The overlay's files against `list` (the launcher's list, its JSON): each one there, of its size and SHA-256, and none left of
// those the launcher installed that the list hasn't any more. `profile`: which of the list's few files that differ by the
// server's rules it has now; one the list hasn't ("": not known): any. `going` false stops it (Unknown)
Answer check(const std::string& list, const std::string& profile, const std::wstring& overlay, Cache& seen, const std::function<bool()>& going);

} // namespace vcapp::game_update
