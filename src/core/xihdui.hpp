#pragma once

#include <atomic>
#include <string>
#include <cstring>

namespace vanacore::xihdui {
// The addon manager admits only one instance of a given name across both hosts.
inline std::atomic_bool loaded{false};
inline void note(bool external, const std::string& name, bool active)
{
    if (external && _stricmp(name.c_str(), "xihdui") == 0)
        loaded = active;
}
inline bool disable_font = true; // session preference, refreshed with the overlay settings
inline bool yielding = false;    // latched at the frame boundary, for every text path together
inline bool update()
{
    const bool next = disable_font && loaded.load(std::memory_order_relaxed);
    if (next == yielding)
        return false;
    yielding = next;
    return true;
}
} // namespace vanacore::xihdui
