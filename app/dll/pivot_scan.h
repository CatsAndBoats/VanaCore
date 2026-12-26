#pragma once

#include <string>
#include <vector>

// The pivot folder looked through: the overlays in it, and what's wrong with how they're set up, as the /vana Pivot page
// has them (addons\vanacore\vana\data.lua: is_overlay, find_overlays, M.pivot.problems).
namespace vcapp::pivot_scan {

// The overlays under `root`, by name ("ffxi-hd", "ffxi-maps\1024x1024"): walking down from it, each folder that's the first
// laid out like the FFXI folder, down to 4 folders deep
std::vector<std::wstring> find(const std::wstring& root);

// What's wrong, a line each: `on` the overlays switched on (as [pivot.order] has them), `off` the others find() found
std::vector<std::wstring> problems(const std::wstring& root, const std::vector<std::wstring>& on, const std::vector<std::wstring>& off);

} // namespace vcapp::pivot_scan
