// chatfont.cpp's, inside its unnamed namespace: the title screen's buttons' True Font (titlebuttons.cpp draws them), an area of its
// own with no glyphs in the graphics layer: its labels are drawn whole, before the interface is ever laid onto the screen.
// [client] title.buttons.font: on until it's game, not by the menus' switch; its keys follow none but the default font's.
// Its sizes are the title screen's units, 768 to the screen's height.

constexpr wchar_t kTitlePrefix[] = L"title.buttons.font";
constexpr float kTitleSize = 16.0f;
Want g_title;
unsigned g_title_reads = 0;

void read_title(const wchar_t* ini, const Want& look, bool off)
{
    const auto key = [](const wchar_t* suffix) { return std::wstring(kTitlePrefix) + suffix; };
    const auto number = [&](const wchar_t* suffix, float unset, float lo, float hi) {
        const float v = read_set(ini, key(suffix), unset);
        return v < lo ? lo : v > hi ? hi : v;
    };
    const auto flag = [&](const wchar_t* suffix) { return GetPrivateProfileIntW(L"client", key(suffix).c_str(), 0, ini) != 0; };
    Want want = look;
    wchar_t text[128] = {};
    GetPrivateProfileStringW(L"client", fonteverywhere::key(g_everywhere, kTitlePrefix).c_str(), L"", text, 128, ini);
    want.on = !off && _wcsicmp(text, L"game") != 0;
    GetPrivateProfileStringW(L"client", fonteverywhere::key(g_everywhere, key(L".family")).c_str(), L"", text, 128, ini);
    if (text[0] != L'\0')
        want.family = text;
    want.bold = flag(L".bold"), want.italic = flag(L".italic"), want.upper = flag(L".uppercase");
    const float size = number(L".size", kTitleSize, 0.0f, 48.0f);
    want.none = size < 0.5f;
    want.size = want.none ? kTitleSize : size;
    want.outline = number(L".outline", look.outline, 0.0f, 4.0f);
    want.outline_opacity = number(L".outline.opacity", look.outline_opacity * 100.0f, 0.0f, 100.0f) / 100.0f;
    want.shadow = flag(L".shadow");
    want.shadow_blur = number(L".shadow.blur", 2.0f, 0.0f, 10.0f);
    want.shadow_thick = number(L".shadow.thickness", 0.0f, 0.0f, 5.0f);
    want.shadow_x = number(L".shadow.x", 0.0f, -8.0f, 8.0f);
    want.shadow_y = number(L".shadow.y", want.shadow_x, -8.0f, 8.0f);
    want.shadow_opacity = number(L".shadow.opacity", 70.0f, 0.0f, 100.0f) / 100.0f;
    g_title = want;
    ++g_title_reads;
}
