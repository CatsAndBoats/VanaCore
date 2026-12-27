// text.cpp's: the fonts a text is drawn in. Included in text.cpp's unnamed namespace, after Layout.
//
// A text is in Style::family, but for its Japanese letters where Style::japanese names a font for them ([client]
// truefont.japanese): its runs are split where one goes over to the other, and each is measured and drawn in its own font, on
// the line's one baseline. Until 2026-12-27 only the letters laid one by one had that font (chatfont_wide.h add_glyph), and the
// texts drawn whole (the menus' lists, the chat, item names...) kept the area's own, Windows' Gothic for any it hasn't.

// `c` is a letter Style::japanese is for: kana, kanji, the full-width forms, and the signs, Greek and Cyrillic that a Japanese
// font has full width
bool japanese_letter(wchar_t c)
{
    return (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) ||
           (c >= 0xFF01 && c <= 0xFFEF) || (c >= 0x2190 && c <= 0x266F) || c == 0x203B || (c >= 0x0391 && c <= 0x03C9) ||
           (c >= 0x0401 && c <= 0x0451);
}

// `layout` with its runs split into Style::japanese's letters and the rest; as it was with no such font
Layout split_japanese(Layout layout, const Style& style)
{
    if (style.japanese.empty() || style.japanese == style.family)
        return layout;
    for (std::vector<Run>& line : layout.lines) {
        std::vector<Run> split;
        for (const Run& run : line)
            for (size_t from = 0, to = 0; from < run.text.size(); from = to) {
                const bool japanese = japanese_letter(run.text[from]);
                while (to < run.text.size() && japanese_letter(run.text[to]) == japanese)
                    ++to;
                split.push_back({run.text.substr(from, to - from), run.colour, japanese, to < run.text.size()});
            }
        line = std::move(split);
    }
    return layout;
}

bool has_japanese(const Layout& layout)
{
    return std::any_of(layout.lines.begin(), layout.lines.end(), [](const std::vector<Run>& line) {
        return std::any_of(line.begin(), line.end(), [](const Run& run) { return run.japanese; });
    });
}

// True when DirectWrite has the font family: one installed in Windows. The fonts VanaCore loads from
// its fonts\ folder (the icons' Material Symbols) are GDI's alone (AddFontMemResourceEx), so GDI draws
// those. Asked once a family.
bool dwrite_has(IDWriteFactory* factory, const std::wstring& family)
{
    static std::mutex lock;
    static std::unordered_map<std::wstring, bool> known;
    const std::lock_guard guard(lock);
    if (const auto found = known.find(family); found != known.end())
        return found->second;
    bool exists = false;
    IDWriteFontCollection* fonts = nullptr;
    if (SUCCEEDED(factory->GetSystemFontCollection(&fonts, FALSE))) {
        UINT32 index = 0;
        BOOL found = FALSE;
        exists = SUCCEEDED(fonts->FindFamilyName(family.c_str(), &index, &found)) && found;
        fonts->Release();
    }
    known.emplace(family, exists);
    return exists;
}

// The font DirectWrite draws a style in: its family and the face in it
struct Face {
    std::wstring family;
    DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL;
    DWRITE_FONT_STYLE style = DWRITE_FONT_STYLE_NORMAL;
    DWRITE_FONT_STRETCH stretch = DWRITE_FONT_STRETCH_NORMAL;
};

// A family DirectWrite hasn't by that name, named as GDI names its faces ("Segoe UI Semibold" is DirectWrite's "Segoe
// UI" at weight 600): the face GDI would pick for the style, as DirectWrite has it. False if it hasn't it.
bool gdi_face(IDWriteFactory* factory, const Style& style, Face& face)
{
    static std::mutex lock;
    static std::unordered_map<std::wstring, std::pair<bool, Face>> known;
    const std::wstring key = style.family + L'|' + std::to_wstring(style.weight) + (style.italic ? L"|i" : L"|n");
    const std::lock_guard guard(lock);
    if (const auto found = known.find(key); found != known.end()) {
        face = found->second.second;
        return found->second.first;
    }
    bool ok = false;
    IDWriteGdiInterop* gdi = nullptr;
    IDWriteFont* font = nullptr;
    IDWriteFontFamily* family = nullptr;
    IDWriteLocalizedStrings* names = nullptr;
    LOGFONTW logfont{};
    logfont.lfWeight = style.weight;
    logfont.lfItalic = style.italic ? TRUE : FALSE;
    logfont.lfCharSet = DEFAULT_CHARSET;
    wcsncpy_s(logfont.lfFaceName, style.family.c_str(), _TRUNCATE);
    if (SUCCEEDED(factory->GetGdiInterop(&gdi)) && SUCCEEDED(gdi->CreateFontFromLOGFONT(&logfont, &font)) &&
        SUCCEEDED(font->GetFontFamily(&family)) && SUCCEEDED(family->GetFamilyNames(&names)) && names->GetCount() > 0) {
        UINT32 index = 0;
        BOOL exists = FALSE;
        if (FAILED(names->FindLocaleName(L"en-us", &index, &exists)) || !exists)
            index = 0;
        UINT32 length = 0;
        if (SUCCEEDED(names->GetStringLength(index, &length))) {
            std::wstring name(length + 1, L'\0');
            if (SUCCEEDED(names->GetString(index, name.data(), length + 1))) {
                name.resize(length);
                face = {name, font->GetWeight(), font->GetStyle(), font->GetStretch()};
                ok = true;
            }
        }
    }
    for (IUnknown* object : {static_cast<IUnknown*>(names), static_cast<IUnknown*>(family), static_cast<IUnknown*>(font),
                             static_cast<IUnknown*>(gdi)})
        if (object != nullptr)
            object->Release();
    known.emplace(key, std::make_pair(ok, face));
    return ok;
}

// The face DirectWrite draws `family` in for the style. False if it hasn't it (GDI draws the text then).
bool face_for(IDWriteFactory* factory, Style style, const std::wstring& family, Face& face)
{
    style.family = family;
    face = {family, static_cast<DWRITE_FONT_WEIGHT>(style.weight),
            style.italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL};
    // a face's GDI name only for scaled text, which GDI's whole-pixel letters don't scale smoothly: the rest as it was
    return dwrite_has(factory, family) || (style.scalable && gdi_face(factory, style, face));
}
