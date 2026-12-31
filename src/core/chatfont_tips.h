// chatfont.cpp's, inside its unnamed namespace: an item tooltip's parts read from the settings, each on the tooltips' own font.

// [client] tips.font.<part>.size: a tooltip part's rows (the item's name, its type, its stats, its jobs: d3d8_tips.h) in
// their font at this size, its letters centred in the game's widths made as much wider; none (or the rows' size) leaves them
// the rows'. .color: its letters' colour (#RRGGBB; none the game's); .space: the interface's pixels above it (not the title's);
// .numbers.color: its numbers' colour, signs and % with them (none the part's); .opacity: how opaque its letters are, 0 to 100
// (100), times tips.font.opacity's for every part; .bold, .italic and .outline (none the rows': tips.font's) its own font where
// they aren't the rows'; .uppercase: its letters in capitals (d3d8_tips.h cf_tip_upper; none tips.font.uppercase, every part's).
float read_opacity(const wchar_t* ini, const std::wstring& key)
{
    wchar_t text[32] = {}, * end = nullptr;
    GetPrivateProfileStringW(L"client", key.c_str(), L"", text, 32, ini);
    const float percent = std::wcstof(text, &end);
    if (end == text || !(percent < 100.0f)) // (empty, not a number, a NaN: opaque)
        return 1.0f;
    return percent > 0.0f ? percent / 100.0f : 0.0f;
}

void read_part(const wchar_t* ini, int part)
{
    const Want& tips = g_want[kTips];
    Want& own = g_want[kTipsTitle + part];
    own = tips;
    own.line = 1.0f, own.pad = own.pad_bottom = 0.0f; // (the rows' own: cf_spread reads them off the tooltips' font)
    const std::wstring key = std::wstring(L"tips.font.") + kTipParts[part];
    const float size = read_set(ini, key + L".size", -1.0f);
    const bool gone = size >= 0.0f && size < 0.5f; // (0: the part's letters not drawn, as at opacity 0)
    const bool sized = size >= 0.5f && std::fabs(size - tips.size) >= 0.5f;
    own.bold = GetPrivateProfileIntW(L"client", (key + L".bold").c_str(), tips.bold ? 1 : 0, ini) != 0;
    own.italic = GetPrivateProfileIntW(L"client", (key + L".italic").c_str(), tips.italic ? 1 : 0, ini) != 0;
    const float outline = read_set(ini, key + L".outline", tips.outline);
    own.outline = !(outline > 0.0f) ? 0.0f : outline > 4.0f ? 4.0f : outline;
    own.on = tips.on && (sized || own.bold != tips.bold || own.italic != tips.italic || std::fabs(own.outline - tips.outline) >= 0.01f);
    own.size = sized ? (size > 48.0f ? 48.0f : size) : tips.size;
    own.widths = own.size / tips.size;
    wchar_t text[32] = {};
    GetPrivateProfileStringW(L"client", (key + L".color").c_str(), L"", text, 32, ini);
    g_tip_parts[part].color = colour_of(text);
    GetPrivateProfileStringW(L"client", (key + L".numbers.color").c_str(), L"", text, 32, ini);
    g_tip_parts[part].numbers = colour_of(text);
    const float space = part == VANA_TIP_TITLE ? 0.0f : read_float(ini, key + L".space", L"0");
    g_tip_parts[part].space = !(space > 0.0f) ? 0.0f : space > 48.0f ? 48.0f : space;
    g_tip_parts[part].fade = gone ? 1.0f : 1.0f - read_opacity(ini, L"tips.font.opacity") * read_opacity(ini, key + L".opacity");
    const int every = static_cast<int>(GetPrivateProfileIntW(L"client", L"tips.font.uppercase", 0, ini));
    g_tip_parts[part].upper = GetPrivateProfileIntW(L"client", (key + L".uppercase").c_str(), every, ini) != 0 ? 1u : 0u;
}
