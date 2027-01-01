#include "dat_mods.h"

#include <windows.h>

#include <cwchar>
#include <set>
#include <string_view>

#include "../../src/shared/vanacore/strings.hpp"
#include "ini_file.h"

namespace vcapp::dat_mods {

int disable(const std::vector<std::wstring>& inis)
{
    constexpr unsigned long kWait = 500; // ms another program is given to let go of a file
    std::set<std::wstring> mods;
    bool all = true;
    for (const std::wstring& ini : inis) {
        if (!ini_file::readable(ini, kWait)) {
            all = false;
            continue;
        }
        std::wstring lines(32767, L'\0'); // GetPrivateProfileSection's maximum
        const DWORD length = GetPrivateProfileSectionW(L"datmods", lines.data(), static_cast<DWORD>(lines.size()), ini.c_str());
        ini_file::Section off{L"datmods", {}};
        for (std::size_t at = 0; at < length;) {
            const std::wstring line = lines.c_str() + at;
            at += line.size() + 1;
            const std::size_t equals = line.find(L'=');
            if (equals == std::wstring::npos || vanacore::strings::trimmed(line.substr(equals + 1)) == L"0")
                continue;
            const std::wstring id = vanacore::strings::trimmed(line.substr(0, equals));
            off.keys.push_back({id, L"0"});
            mods.insert(vanacore::strings::lower(id));
        }
        if (!off.keys.empty() && !ini_file::write(ini, {off}))
            all = false;
    }
    return all ? static_cast<int>(mods.size()) : -1;
}

} // namespace vcapp::dat_mods
