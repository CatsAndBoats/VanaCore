// [client] truefont.everywhere=1 (/vana: Game Options > True Font > Default font everywhere): every text is True Font's in the
// default font (truefont.family), whatever its own switch and font say. Those are neither read nor written while it's on, so
// turning it off gives back the fonts there were. What an area is given meanwhile is kept apart, under the same name after
// "everywhere.": everywhere.<area>=game leaves it the game's letters, everywhere.<area>.family is a font of its own. Its size,
// bold, italic, capitals, outline and shadow are its usual ones. truefont.disable=1 is over it.
#pragma once
#include <windows.h>

#include <string>

namespace vanacore::fonteverywhere {

inline bool on(const wchar_t* ini)
{
    return GetPrivateProfileIntW(L"client", L"truefont.everywhere", 0, ini) != 0 &&
           GetPrivateProfileIntW(L"client", L"truefont.disable", 0, ini) == 0;
}

// The key a font switch or family is read from: `key` itself, or the one kept apart while it's on
inline std::wstring key(bool everywhere, const std::wstring& key)
{
    return everywhere ? L"everywhere." + key : key;
}

} // namespace vanacore::fonteverywhere
