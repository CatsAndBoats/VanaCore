// The server's tabs: what's installed (FFXI from the registry, else where Locate found it, or a server's own client; VanaCore
// beside the app), and the settings to make before the game starts in the server's settings file ([graphics], [pivot],
// [pivot.order]): the Overview and Pivot pages, an account's Graphics, and the drop-downs.
#include "directory.h"
#include "../../src/shared/vanacore/files.hpp"
#include "home.h"
#include "pivot_scan.h"

#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <cwctype>
#include <cstring>
#include <cwchar>

#include "version.h"
#include "../../src/core/folders_make.h" // (the pivot folder, as VanaCore makes it at start)
#include "../../src/shared/vanacore/log_file.hpp" // (logs\vanacore.log, as VanaCore.exe and the game write it)

namespace vcapp {

namespace {

using vanacore::files::exists;
using vanacore::files::is_folder;
using vanacore::files::without_slash;
using vanacore::files::parent;

bool same(const std::wstring& a, const std::wstring& b)
{
    return _wcsicmp(a.c_str(), b.c_str()) == 0;
}

// HKLM\SOFTWARE\PlayOnline<region>\InstallFolder's `value` (32-bit view), "" when it isn't there
std::wstring install_value(const wchar_t* key_name, const wchar_t* value)
{
    std::wstring path = std::wstring(L"SOFTWARE\\") + key_name + L"\\InstallFolder";
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_QUERY_VALUE | KEY_WOW64_32KEY, &key) != ERROR_SUCCESS)
        return {};
    wchar_t text[MAX_PATH] = {};
    DWORD type = 0, size = sizeof(text) - sizeof(wchar_t);
    const bool ok = RegQueryValueExW(key, value, nullptr, &type, reinterpret_cast<BYTE*>(text), &size) == ERROR_SUCCESS && type == REG_SZ;
    RegCloseKey(key);
    return ok ? without_slash(text) : std::wstring();
}

// The PlayOnlines there can be, in the order VanaCore looks: [client] retail.region's value, its registry key, its tools' folder
// in FINAL FANTASY XI's, its name
struct Region {
    const wchar_t *name, *key, *tools, *label;
};
constexpr Region kRegions[] = {{L"us", L"PlayOnlineUS", L"ToolsUS", L"North America"},
                               {L"eu", L"PlayOnlineEU", L"ToolsEU", L"Europe"},
                               {L"jp", L"PlayOnline", L"Tools", L"Japan"}};

// The renderers an account's Graphics offers: [graphics] renderer's value, its name
struct Renderer {
    const wchar_t *value, *name;
};
constexpr Renderer kRenderers[] = {{L"d3d12", L"DirectX 12"}, {L"d3d11", L"DirectX 11"}, {L"d3d9", L"DirectX 9"}, {L"d3d8", L"Original"}};

} // namespace

// --- vanacore.ini ------------------------------------------------------------------------------------------------------

// The picked account's settings file, or vanacore.ini for the app's own sections ([app], [app.servers]); VanaCore's own settings
// (its Settings tab) read vanacore.ini and are written to every server's file
std::wstring Home::ini_get(const wchar_t* section, const wchar_t* key, const wchar_t* fallback) const
{
    wchar_t text[2048] = {};
    const bool app = _wcsnicmp(section, L"app", 3) == 0 || view_ == kAppView;
    GetPrivateProfileStringW(section, key, fallback, text, 2048, (app ? app_ini_ : ini_).c_str());
    return text;
}

void Home::ini_set(const wchar_t* section, const wchar_t* key, const std::wstring* value)
{
    if (_wcsnicmp(section, L"app", 3) == 0) {
        set_in(app_ini_, section, key, value);
    } else if (view_ == kAppView) {
        for (const std::wstring& file : settings_files(false))
            set_in(file, section, key, value);
    } else {
        set_in(ini_, section, key, value);
    }
}

// The settings file of the account or profile whose page is open (the picked one's while none is), and a value of it: what its
// Graphics shows and writes, whichever one's picked
std::wstring Home::form_ini() const
{
    const Server& s = current();
    return account_form_ >= 0 && account_form_ < static_cast<int>(s.accounts.size()) ? account_ini(s, s.accounts[account_form_]) : ini_;
}

std::wstring Home::form_get(const wchar_t* section, const wchar_t* key, const wchar_t* fallback) const
{
    wchar_t text[2048] = {};
    GetPrivateProfileStringW(section, key, fallback, text, 2048, form_ini().c_str());
    return text;
}

// `value` null: the key taken out. A new file is made UTF-16 (as VanaCore writes vanacore.ini), so Windows keeps it so.
void Home::set_in(const std::wstring& ini, const wchar_t* section, const wchar_t* key, const std::wstring* value)
{
    write_ini(ini, {{section, {{key, value != nullptr ? *value : L"", value == nullptr}}}});
}

// The keys written whole or not at all (ini_file.h); what couldn't be is in logs\vanacore.log
bool Home::write_ini(const std::wstring& ini, const std::vector<ini_file::Section>& sections)
{
    if (ini_file::write(ini, sections))
        return true;
    const DWORD error = GetLastError();
    vanacore::LogFile log;
    log.open(dir_);
    log.write(L"VanaCore App: couldn't write [" + (sections.empty() ? std::wstring() : sections[0].name) + L"] to " + ini + L" (error " +
              std::to_wstring(error) + L"); it's as it was");
    log.close();
    return false;
}

// --- what's installed --------------------------------------------------------------------------------------------------

// FFXI: the registry's install ([client] retail.region's, else US, EU, JP as VanaCore looks), else where Locate found it
// ([client] retail.pol, [app] ffxi); its tools' gamepad config for its region; FFXiMain.dll's date
void Home::detect()
{
    install_ = {};
    look_again();
    const Server& server = current();
    if (server.own) { // its own client: its FINAL FANTASY XI folder, PlayOnline beside it
        if (exists(server.folder + L"\\FFXiMain.dll")) {
            install_.ffxi = server.folder;
            const std::wstring pol = parent(server.folder) + L"\\PlayOnlineViewer";
            if (exists(pol + L"\\polcore.dll") || exists(pol + L"\\pol.exe"))
                install_.pol = pol;
        }
    }
    const std::wstring wanted = ini_get(L"client", L"retail.region");
    // Retail's two more passes: an install whose FFXiMain.dll is gone (taken out to mend an update) while its folder and
    // PlayOnline are there, as VanaCore.exe --retail finds it, so START can open the PlayOnline that puts the file back
    const int passes = server.retail() ? 4 : 2;
    for (int pass = 0; pass < passes && install_.ffxi.empty() && !server.own; ++pass)
        for (const Region& region : kRegions) {
            if (pass % 2 == 0 && !same(wanted, region.name))
                continue;
            const std::wstring ffxi = install_value(region.key, L"0001"), pol = install_value(region.key, L"1000");
            if (ffxi.empty() || (pass < 2 ? !exists(ffxi + L"\\FFXiMain.dll") : !exists(ffxi) || pol.empty() || !exists(pol + L"\\pol.exe")))
                continue;
            install_.ffxi = ffxi;
            install_.pol = pol;
            install_.region = region.name;
            install_.registry = true;
            install_.partial = pass >= 2;
            break;
        }
    const std::wstring pol = without_slash(ini_get(L"client", L"retail.pol")), ffxi = without_slash(ini_get(L"app", L"ffxi"));
    if (!server.own && !pol.empty() && exists(pol + L"\\pol.exe"))
        install_.pol = pol; // (VanaCore.exe --retail starts this one: as retail.pol says)
    if (!server.own && install_.ffxi.empty() && !ffxi.empty()) {
        if (exists(ffxi + L"\\FFXiMain.dll"))
            install_.ffxi = ffxi;
        else if (server.retail() && exists(ffxi) && !install_.pol.empty()) // (the folder Locate found, its FFXiMain.dll gone)
            install_.ffxi = ffxi, install_.partial = true;
    }
    if (install_.ffxi.empty())
        install_.pol.clear(); // (no game to play)
    if (install_.region.empty())
        install_.region = wanted.empty() ? L"us" : wanted;
    const wchar_t* tools = same(install_.region, L"eu") ? L"ToolsEU" : same(install_.region, L"jp") ? L"Tools" : L"ToolsUS";
    for (const wchar_t* folder : {tools, L"ToolsUS", L"ToolsEU", L"Tools"}) {
        const std::wstring at = install_.ffxi + L"\\" + folder + L"\\";
        if (!install_.ffxi.empty() && install_.pad.empty() && exists(at + L"FFXiPadConfig.exe"))
            install_.pad = at + L"FFXiPadConfig.exe";
        if (!install_.ffxi.empty() && install_.config.empty() && exists(at + L"FINAL FANTASY XI Config.exe"))
            install_.config = at + L"FINAL FANTASY XI Config.exe";
    }
    ffxi_date_.clear();
    WIN32_FILE_ATTRIBUTE_DATA data{};
    SYSTEMTIME utc{}, local{};
    if (!install_.ffxi.empty() && GetFileAttributesExW((install_.ffxi + L"\\FFXiMain.dll").c_str(), GetFileExInfoStandard, &data) &&
        FileTimeToSystemTime(&data.ftLastWriteTime, &utc) && SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) {
        static const wchar_t* const kMonths[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
        ffxi_date_ = std::to_wstring(local.wDay) + L" " + kMonths[(local.wMonth + 11) % 12] + L" " + std::to_wstring(local.wYear);
    }
}

// The PlayOnlines installed (as VanaCore.exe --retail finds them), and the one the profile form has when it isn't: the form
// offers them when there's more than one
std::vector<Home::Choice> Home::region_choices() const
{
    std::vector<Choice> out;
    for (const Region& region : kRegions) {
        const std::wstring pol = install_value(region.key, L"1000");
        const bool there = !pol.empty() && exists(pol + L"\\pol.exe") && !install_value(region.key, L"0001").empty();
        if (there || same(account_region_, region.name))
            out.push_back({region.name, there ? std::wstring(region.label) : std::wstring(region.label) + L" (not installed)"});
    }
    return out;
}

std::wstring Home::account_region() const
{
    if (!account_region_.empty())
        return account_region_;
    const std::vector<Choice> list = region_choices();
    return list.empty() ? L"" : list[0].value;
}

std::wstring Home::pick_folder(const wchar_t* title) const
{
    IFileOpenDialog* dialog = nullptr;
    std::wstring picked;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        return picked;
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dialog->SetTitle(title);
    IShellItem* item = nullptr;
    wchar_t* path = nullptr;
    if (SUCCEEDED(dialog->Show(window_)) && SUCCEEDED(dialog->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        picked = without_slash(path);
        CoTaskMemFree(path);
    }
    if (item != nullptr)
        item->Release();
    dialog->Release();
    return picked;
}

// Locate: a folder of the install (FINAL FANTASY XI's, PlayOnlineViewer's, SquareEnix or the one above it); the two found
// from it go to [app] ffxi and [client] retail.pol (VanaCore.exe --retail starts that PlayOnline)
void Home::locate()
{
    const std::wstring at = pick_folder(L"Where's FINAL FANTASY XI? (its folder, PlayOnline's, or the one they're in)");
    if (at.empty())
        return;
    std::wstring ffxi, pol;
    for (const std::wstring& p : {at, at + L"\\FINAL FANTASY XI", at + L"\\SquareEnix\\FINAL FANTASY XI", parent(at) + L"\\FINAL FANTASY XI"})
        if (ffxi.empty() && exists(p + L"\\FFXiMain.dll"))
            ffxi = p;
    for (const std::wstring& p : {at, at + L"\\PlayOnlineViewer", at + L"\\SquareEnix\\PlayOnlineViewer", parent(at) + L"\\PlayOnlineViewer",
                                  parent(ffxi) + L"\\PlayOnlineViewer"})
        if (pol.empty() && exists(p + L"\\pol.exe"))
            pol = p;
    if (ffxi.empty() || pol.empty()) {
        MessageBoxW(window_, ffxi.empty() ? L"There's no FINAL FANTASY XI (FFXiMain.dll) there." : L"There's no PlayOnline (pol.exe) beside FINAL FANTASY XI there.",
                    L"VanaCore", MB_OK | MB_ICONWARNING);
        return;
    }
    ini_set(L"app", L"ffxi", &ffxi);
    for (const std::wstring& file : settings_files(true)) // (every server on the retail install, and Retail's profiles, start it from there)
        set_in(file, L"client", L"retail.pol", &pol);
    detect();
}

void Home::open(const std::wstring& what, const wchar_t* args)
{
    ShellExecuteW(window_, nullptr, what.c_str(), args, parent(what).c_str(), SW_SHOWNORMAL);
}

// --- Pivot -------------------------------------------------------------------------------------------------------------

// [pivot] enabled and rootfolder (relative: from the app's folder; the default made when it isn't there), [pivot.order]'s
// overlays in their order (on), then the root's others (off)
void Home::load_pivot()
{
    pivot_check_ = {};
    if (!game_.empty())
        vanacore::folders::make_pivot(dir_, ini_);
    pivot_on_ = ini_get(L"pivot", L"enabled", L"0") == L"1";
    std::wstring root = without_slash(ini_get(L"pivot", L"rootfolder", L"pivot"));
    pivot_root_ = root.size() > 1 && (root[1] == L':' || root[0] == L'\\') ? root : dir_ + L"\\" + root;
    overlays_.clear();
    std::vector<std::pair<int, std::wstring>> order;
    wchar_t keys[8192] = {};
    const DWORD n = GetPrivateProfileStringW(L"pivot.order", nullptr, L"", keys, 8192, ini_.c_str());
    for (const wchar_t* key = keys; key < keys + n && *key != 0; key += wcslen(key) + 1) {
        const std::wstring name = without_slash(ini_get(L"pivot.order", key));
        if (!name.empty() && std::iswdigit(key[0]))
            order.push_back({_wtoi(key), name});
    }
    std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [index, name] : order)
        overlays_.push_back({name, true});
    for (const std::wstring& name : pivot_scan::find(pivot_root_)) {
        if (std::none_of(overlays_.begin(), overlays_.end(), [&](const Overlay& o) { return same(o.name, name); }))
            overlays_.push_back({name, false});
    }
}

// Check: the root looked through again, and what was found or is wrong said over the list
void Home::check_pivot()
{
    load_pivot();
    std::vector<std::wstring> on, off;
    for (const Overlay& o : overlays_)
        (o.on ? on : off).push_back(o.name);
    if (!is_folder(pivot_root_)) {
        pivot_check_ = {L"Folder not found", pivot_root_ + L" isn't there. Choose the folder your overlays are in.", ui::pal::amber};
        return;
    }
    const std::vector<std::wstring> wrong = pivot_scan::problems(pivot_root_, on, off);
    if (!wrong.empty()) {
        constexpr std::size_t kShown = 4; // (the list keeps its room)
        std::wstring text;
        for (std::size_t i = 0; i < wrong.size() && i < kShown; ++i)
            text += (i > 0 ? L"\n" : L"") + wrong[i];
        if (wrong.size() > kShown)
            text += L"\nAnd " + std::to_wstring(wrong.size() - kShown) + L" more.";
        pivot_check_ = {L"Needs fixing", text, ui::pal::amber};
        return;
    }
    if (overlays_.empty()) {
        pivot_check_ = {L"No overlays yet", L"Copy each mod into the pivot folder in a folder of its own, with its ROM folder in it, then press Check.",
                        ui::pal::dim};
        return;
    }
    const std::wstring counts = std::to_wstring(overlays_.size()) + (overlays_.size() == 1 ? L" overlay found, " : L" overlays found, ") +
                                std::to_wstring(on.size()) + L" switched on.";
    if (!pivot_on_)
        pivot_check_ = {L"Pivot is off", counts + L" None is used until Pivot is switched on.", ui::pal::amber};
    else if (on.empty())
        pivot_check_ = {L"Nothing switched on", counts, ui::pal::dim};
    else
        pivot_check_ = {L"Pivot is set up", counts, ui::pal::teal};
}

// [pivot.order] as the list has it: its keys each taken out (the section's notes stay), then 0= on for the ones that are on
void Home::save_pivot()
{
    wchar_t keys[8192] = {};
    const DWORD n = GetPrivateProfileStringW(L"pivot.order", nullptr, L"", keys, 8192, ini_.c_str());
    std::vector<std::wstring> old;
    for (const wchar_t* key = keys; key < keys + n && *key != 0; key += wcslen(key) + 1)
        old.push_back(key);
    for (const std::wstring& key : old)
        ini_set(L"pivot.order", key.c_str(), nullptr);
    int index = 0;
    for (const Overlay& o : overlays_)
        if (o.on)
            ini_set(L"pivot.order", std::to_wstring(index++).c_str(), &o.name);
}

// --- the pages ---------------------------------------------------------------------------------------------------------

float Home::t_of(int hit) const
{
    return hover_ != hit ? 0.0f : pressed_ == hit ? 1.0f : 0.6f;
}

void Home::draw_page(const D2D1_RECT_F& r)
{
    canvas_.fill(r.left, r.top, r.right - r.left, r.bottom - r.top, 8, ui::rgb(ui::pal::ink, 0.92f));
    if (view_ == kServerView && tab_ == kOverview && current().retail()) { // PlayOnline's globe, faint, off the top right corner
        constexpr float kGlobe = 136, kIn = 28, kDown = 82;             // (its radius; its middle that far in and down)
        const float gx = r.right - kIn, gy = r.top + kDown;
        canvas_.image_within(L"res:POL", D2D1::RectF(gx - kGlobe, gy - kGlobe, gx + kGlobe, gy + kGlobe), r, 8, 0.12f);
    }
    canvas_.inset_shadow(r, 8, 14);
    canvas_.outline(r.left, r.top, r.right - r.left, r.bottom - r.top, 8, ui::rgb(ui::pal::white, 0.08f));
    const D2D1_RECT_F in = D2D1::RectF(r.left + 16, r.top + 14, r.right - 16, r.bottom - 14);
    if (view_ == kAddView) {
        if (add_tab_ == kByHand)
            page_server_form(in);
        else if (add_tab_ == kDirectory)
            page_directory(in);
        else
            page_install(in);
        return;
    }
    if (view_ == kAppView) {
        if (app_tab_ == kAppSettings)
            page_settings(in);
        else
            page_logs(in);
        return;
    }
    switch (tab_) {
    case kOverview:
        page_overview(in);
        break;
    case kUpdates:
        page_updates(in);
        break;
    case kAccounts:
        page_accounts(in);
        break;
    case kAddons:
        page_addons(in);
        break;
    case kPivot:
        page_pivot(in);
        break;
    case kConfig: // (the form, filled with the server picked)
        if (editing_ != server_)
            open_config();
        page_server_form(in);
        break;
    case kErrors:
        page_errors(in);
        break;
    default:
        break;
    }
}

// A card of the Overview's or the set up page's: what it's about over what it has now, and a line on it; its state's icon at
// its right (`state` a ui::pal colour: teal fine, amber or rose not). `path`: the line is one, its first
// folders left out till it fits
void Home::info_card(const D2D1_RECT_F& r, wchar_t icon, const std::wstring& label, const std::wstring& value, const std::wstring& detail, std::uint32_t state,
                     bool path)
{
    const float w = r.right - r.left, h = r.bottom - r.top, cy = (r.top + r.bottom) / 2, x = r.left + 62, room = r.right - 14 - x;
    canvas_.fill(r.left, r.top, w, h, 8, ui::rgb(ui::pal::white, 0.035f));
    canvas_.outline(r.left, r.top, w, h, 8, ui::rgb(state == ui::pal::teal ? ui::pal::white : state, state == ui::pal::teal ? 0.07f : 0.3f));
    icon_tile(icon, r.left + 14, cy - 18, state == ui::pal::teal ? ui::pal::accent : state);
    canvas_.text(label, ui::Font::Label, x, cy - 21, ui::rgb(ui::pal::dim));
    canvas_.glyph(state == ui::pal::teal ? ui::icon::check : state == ui::pal::rose ? ui::icon::cancel : ui::icon::error, ui::Font::Icon, r.right - 20,
                  cy - 21, ui::rgb(state));
    canvas_.text(canvas_.fit(value, ui::Font::Button, room, false), ui::Font::Button, x, cy - 1, ui::rgb(ui::pal::text));
    std::wstring line = detail;
    for (std::size_t at = detail.find(L'\\'); path && at != std::wstring::npos && canvas_.text_width(line, ui::Font::Small) > room; at = detail.find(L'\\', at + 1))
        line = L"\x2026" + detail.substr(at);
    canvas_.text(canvas_.fit(line, ui::Font::Small, room, path), ui::Font::Small, x, cy + 19, ui::rgb(ui::pal::dim));
}

std::wstring Home::upper(std::wstring text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towupper(c)); });
    return text;
}

// An icon on a tile 36 square, tinted `tone`; 0: a person (the icon font has none)
void Home::icon_tile(wchar_t icon, float x, float y, std::uint32_t tone)
{
    constexpr float kSide = 36;
    canvas_.fill(x, y, kSide, kSide, 8, ui::rgb(tone, 0.14f));
    const float cx = x + kSide / 2, cy = y + kSide / 2;
    if (icon != 0) {
        canvas_.glyph(icon, ui::Font::IconBig, cx, cy, ui::rgb(tone));
        return;
    }
    canvas_.disc(cx, cy - 5, 4.5f, ui::rgb(tone));
    canvas_.clip(D2D1::RectF(x, y, x + kSide, cy + 9));
    canvas_.fill(cx - 8.5f, cy + 1.5f, 17, 16, 8, ui::rgb(tone));
    canvas_.unclip();
}

// What the Overview says over its cards: a word on how things are, and the one thing to press next (hit 0: nothing)
struct Home::Notice {
    std::wstring title, text, label;
    std::uint32_t tone = ui::pal::amber;
    int hit = 0;
    wchar_t icon = 0;
};

Home::Notice Home::overview_notice() const
{
    const Server& s = current();
    const bool sets_up = setup_listing() >= 0;
    if (install_.ffxi.empty() && !sets_up && !s.own)
        return {L"FINAL FANTASY XI not found", L"Choose the folder it's installed in.", L"Locate\x2026", ui::pal::amber, kLocate, ui::icon::folder};
    if (install_.ffxi.empty() && !sets_up)
        return {L"Game not found", L"Choose the game folder on the Config tab."};
    if (install_.partial)
        return {L"FINAL FANTASY XI is missing a file", L"FFXiMain.dll is missing. Press START, then run Check Files."};
    if (game_.empty())
        return updating() ? Notice{L"Installing VanaCore", L"You can play when it's done.", L"", ui::pal::accent}
                          : Notice{L"VanaCore not found", L"See the Errors tab."};
    if (sets_up)
        return {L"Set up " + s.name, L"Use your installed game and DATs, and download the maps.", L"Set Up", ui::pal::accent, kSetupOpen, ui::icon::check};
    if (!s.retail() && s.accounts.empty() && !s.signin.empty())
        return signing_in() ? Notice{L"Signing in", L"Finish in your browser.", L"", ui::pal::accent}
                            : Notice{L"Not signed in", L"Sign in to play " + s.name + L".", directory::button(s.host), ui::pal::accent, kNewAccount};
    if (!s.retail() && s.accounts.empty())
        return {L"No account", L"Add your " + s.name + L" account to play.", L"Add Account", ui::pal::accent, kNewAccount, ui::icon::add};
    if (game_now().answer == game_update::Answer::Waiting) {
        const std::wstring text = L"Open the " + directory::find(s.host)->name + L" launcher to install it.";
        return launcher_.empty() ? Notice{L"Update available", text} : Notice{L"Update available", text, L"Open Launcher", ui::pal::amber, kSetupLauncher, ui::icon::open};
    }
    if (s.retail())
        return {L"Welcome to VanaCore", L"Modern graphics, addons and a few comforts for FINAL FANTASY XI.", L"", ui::pal::accent};
    return {L"Ready to play", L"Playing as " + s.accounts[s.account].user, L"", ui::pal::teal};
}

// The server's overview: what to do next, a card each for its game files, its account (Retail: VanaCore) and, set up from its
// launcher's install, that install's game updates and its own addon; the game's tools and the server's link at the page's foot
void Home::page_overview(const D2D1_RECT_F& r)
{
    if (setup_ != nullptr) { // (opened from here, for this server)
        page_setup(r);
        return;
    }
    bool unasked;
    {
        std::lock_guard<std::mutex> lock(game_update_->mutex); // (its game files: another server's were being looked at)
        unasked = !overlay_.empty() && !game_update_->busy && game_update_->overlay != overlay_;
    }
    if (unasked || extras_busy_ != updating()) // (its addon may have just been installed)
        extras_busy_ = updating(), look_again();
    const Server& s = current();
    const float w = r.right - r.left;
    const bool found = !install_.ffxi.empty();
    const Notice n = overview_notice();
    const float bh = canvas_.callout(r.left, r.top, w, n.title, L" ", n.tone);
    float room = w - 24;
    if (n.hit != 0) {
        const bool site = n.hit == kNewAccount && n.icon == 0;
        const float nw = canvas_.button_width(n.label, n.icon), cy = r.top + bh / 2;
        const D2D1_RECT_F b = D2D1::RectF(r.right - 12 - nw, cy - ui::kButtonH / 2, r.right - 12, cy + ui::kButtonH / 2);
        canvas_.button(b, n.label, site ? ui::Button::Glow : ui::Button::Accent, t_of(n.hit), true, n.icon);
        hits_.add(n.hit, b);
        room -= nw + 12;
    }
    canvas_.text(canvas_.fit(n.text, ui::Font::Small, room, false), ui::Font::Small, r.left + 12, r.top + 35, ui::rgb(ui::pal::text2));
    // the cards, two to a row: at the left what's read from the install there is, at the right what VanaCore has
    constexpr float kCardH = 78, kGap = 10;
    const float cw = (w - kGap) / 2;
    int card = 0;
    const auto next = [&] {
        const float x = r.left + (card % 2) * (cw + kGap), y = r.top + bh + 34 + (card / 2) * (kCardH + kGap);
        ++card;
        return D2D1::RectF(x, y, x + cw, y + kCardH);
    };
    const directory::Listing* const l = s.set_up ? directory::find(s.host) : nullptr;
    const float hy = r.top + bh + 22;
    canvas_.text(!s.own ? L"RETAIL INSTALL" : l != nullptr ? upper(l->name) + L" INSTALL" : L"GAME INSTALL", ui::Font::Label, r.left + 2,
                 hy, ui::rgb(ui::pal::text2));
    canvas_.text(L"VANACORE", ui::Font::Label, r.left + cw + kGap + 2, hy, ui::rgb(ui::pal::text2));
    info_card(next(), ui::icon::gamepad, L"GAME", found ? L"FINAL FANTASY XI" : L"Not found",
              install_.partial ? L"FFXiMain.dll is missing" : found ? parent(parent(install_.ffxi)) : s.own ? s.folder : L"Not installed",
              !found ? ui::pal::rose : install_.partial ? ui::pal::amber : ui::pal::teal, !install_.partial);
    if (s.retail()) {
        info_card(next(), ui::icon::play, L"VERSION", game_.empty() ? L"Not found" : vanacore_.empty() ? L"Installed" : vanacore_,
                  game_.empty() ? L"See the Errors tab" : dir_, game_.empty() ? ui::pal::rose : ui::pal::teal, !game_.empty());
    } else {
        const std::size_t count = s.accounts.size();
        const std::wstring how = s.signin.empty() ? L"XI Loader " + (s.version.empty() ? std::wstring(L"Auto") : s.version) : s.signin.substr(8);
        info_card(next(), 0, L"ACCOUNT",
                  count != 0 ? s.accounts[s.account].user : s.signin.empty() ? L"No account" : L"Not signed in", count > 1 ? std::to_wstring(count) + L" accounts" : how, count == 0 ? ui::pal::amber : ui::pal::teal);
    }
    if (l != nullptr && !l->setup.addon.empty()) {
        const GameNow game = game_now();
        const bool waiting = game.answer == game_update::Answer::Waiting, current = game.answer == game_update::Answer::Current;
        info_card(next(), ui::icon::sync, L"DATS", !extras_overlay_ ? L"Not installed" : waiting ? L"Update available" : current ? L"Up to date" : L"Installed",
                  !extras_overlay_ ? L"Open Launcher to install them"
                  : game.first     ? L"Checking for updates\x2026"
                  : current        ? L"Updated by the " + l->name + L" launcher"
                                   : L"Update in the " + l->name + L" launcher",
                  extras_overlay_ && !waiting ? ui::pal::teal : ui::pal::amber);
        const bool there = !extras_addon_.empty();
        info_card(next(), ui::icon::download, upper(l->setup.title), there ? L"Version " + extras_addon_ : updating() ? L"Downloading\x2026" : L"Not installed",
                  there ? L"Updates automatically" : L"Restart the App to download it", there ? ui::pal::teal : ui::pal::amber);
    }
    // the game's tools at the page's foot: its gamepad config, its folder, its own launcher; the server's link at the right
    const float y = r.bottom - ui::kButtonH / 2, h = ui::kButtonH / 2;
    float x = r.left;
    const auto tool = [&](int hit, const std::wstring& label, wchar_t icon) {
        const D2D1_RECT_F b = D2D1::RectF(x, y - h, x + canvas_.button_width(label, icon), y + h);
        canvas_.button(b, label, ui::Button::Secondary, t_of(hit), true, icon);
        hits_.add(hit, b);
        x = b.right + 8;
    };
    if (!launcher_.empty())
        tool(kSetupLauncher, L"Open Launcher", ui::icon::open);
    if (found)
        tool(kFfxiFolder, L"Open Folder", ui::icon::folder);
    if (!install_.pad.empty())
        tool(kPad, L"Gamepad Config", ui::icon::gamepad);
    if (!s.retail() && s.link.empty())
        return;
    const bool discord_link = s.retail() || s.link.find(L"discord") != std::wstring::npos; // (purple)
    const std::wstring label = discord_link ? L"Discord" : L"Website";
    const D2D1_RECT_F d = D2D1::RectF(r.right - canvas_.button_width(label, ui::icon::open), y - h, r.right, y + h);
    canvas_.button(d, label, discord_link ? ui::Button::Purple : ui::Button::Secondary, t_of(kDiscord), true, ui::icon::open);
    hits_.add(kDiscord, d);
    tip(kDiscord, s.retail() ? L"VanaCore's Discord" : s.link);
}

// An account's or profile's Graphics, on its page (page_account_form): its own settings file's, written as they're picked
void Home::page_graphics(const D2D1_RECT_F& r)
{
    std::wstring now = form_get(L"graphics", L"renderer", L"d3d8");
    float y = r.top + 6;
    canvas_.text(L"RENDERER", ui::Font::Label, r.left, y, ui::rgb(ui::pal::dim));
    y += 28;
    float x = r.left;
    int picked = 3;
    for (int i = 0; i < 4; ++i)
        if (same(now, kRenderers[i].value))
            picked = i;
    for (int i = 0; i < 4; ++i) {
        const float bw = canvas_.button_width(kRenderers[i].name);
        const D2D1_RECT_F b = D2D1::RectF(x, y - ui::kButtonH / 2, x + bw, y + ui::kButtonH / 2);
        canvas_.button(b, kRenderers[i].name, i == picked ? ui::Button::Accent : ui::Button::Secondary, t_of(kRenderer + i));
        hits_.add(kRenderer + i, b);
        x += bw + 6;
    }
    // the window's mode, the game's resolution and the interface's, then the frame rate: /vana's drop-downs (Graphics > Display's
    // Screen, Resolution, Frame rate), three a row
    y += 38;
    static const wchar_t* const kLabels[] = {L"MODE", L"RESOLUTION", L"UI RESOLUTION", L"MAX FPS", L"CUTSCENE FPS", L"BACKGROUND FPS"};
    const float gap = 12, w = (r.right - r.left - gap * 2) / 3;
    for (int d = 0; d <= kBackgroundFps; ++d) {
        const float fx = r.left + (d % 3) * (w + gap), fy = y + (d / 3) * 56;
        canvas_.text(kLabels[d], ui::Font::Label, fx, fy, ui::rgb(ui::pal::dim));
        const std::vector<Choice> list = choices(d);
        const std::wstring value = drop_value(d);
        std::wstring shown = value;
        for (const Choice& c : list)
            if (!c.sep && !c.header && same(c.value, value))
                shown = c.label;
        draw_field(d, D2D1::RectF(fx, fy + 12, fx + w, fy + 42), shown);
    }
    // at the bottom: V-Sync and the FPS counter's switches, and the game's own settings tool
    const float by = r.bottom - ui::kButtonH / 2;
    const struct {
        int hit;
        const wchar_t* label;
        bool on;
    } kSwitches[] = {{kVsync, L"V-Sync", form_get(L"graphics", L"vsync", L"0") == L"1"},
                     {kFpsCounter, L"FPS counter", form_get(L"client", L"fps.display", L"1") != L"0"}};
    float sx = r.left;
    for (const auto& s : kSwitches) {
        canvas_.toggle(sx, by, s.on, hover_ == s.hit);
        canvas_.text(s.label, ui::Font::Body, sx + 42, by - 1, ui::rgb(ui::pal::text));
        const float right = sx + 42 + canvas_.text_width(s.label, ui::Font::Body);
        hits_.add(s.hit, D2D1::RectF(sx, by - 11, right, by + 11));
        sx = right + 28;
    }
    tip(kFpsCounter, L"Shows the frames per second in the game");
    const std::wstring config = L"FFXI Config";
    const float cw = canvas_.button_width(config, ui::icon::settings);
    const D2D1_RECT_F c = D2D1::RectF(r.right - cw, by - ui::kButtonH / 2, r.right, by + ui::kButtonH / 2);
    canvas_.button(c, config, ui::Button::Secondary, t_of(kFfxiConfig), !install_.config.empty(), ui::icon::settings);
    if (!install_.config.empty())
        hits_.add(kFfxiConfig, c);
    tip(kFfxiConfig, L"FINAL FANTASY XI's own settings");
}

// --- the drop-downs (an account's Graphics', the Settings tab's, the server form's) --------------------------------------------

// A drop-down's field showing `shown` (a size after " - " left out when it's too long); it opens from here (`hit` false: the
// caller adds its hit)
void Home::draw_field(int d, const D2D1_RECT_F& field, std::wstring shown, bool hit)
{
    const float w = field.right - field.left;
    const bool open = drop_ == d, over = hover_ == kDrop + d;
    canvas_.fill(field.left, field.top, w, 30, 4, ui::rgb(over || open ? ui::pal::hover : ui::pal::well, 0.95f));
    canvas_.outline(field.left, field.top, w, 30, 4, open ? ui::rgb(ui::pal::accent, 0.8f) : ui::rgb(over ? ui::pal::accent_lo : ui::pal::well_edge));
    const std::size_t dash = shown.find(L" - "); // (too long for the field: without its size)
    if (canvas_.text_width(shown, ui::Font::Body) > w - 40 && dash != std::wstring::npos)
        shown.resize(dash);
    canvas_.text(canvas_.fit(shown, ui::Font::Body, w - 40, false), ui::Font::Body, field.left + 10, field.top + 14, ui::rgb(ui::pal::text));
    canvas_.glyph(open ? ui::icon::up : ui::icon::down, ui::Font::IconBig, field.right - 16, field.top + 15, ui::rgb(over || open ? ui::pal::white : ui::pal::text2));
    if (hit)
        hits_.add(kDrop + d, field);
    drop_at_[d] = field;
}

// The frame rate drop-downs' [client] keys, and what each is unset
namespace {
struct FpsKey {
    const wchar_t *key, *fallback;
};
constexpr FpsKey kFpsKeys[] = {{L"fps.max", L"60"}, {L"fps.cutscene", L""}, {L"fps.background", L"30"}};
} // namespace

// What a drop-down has now: [ffxi] mode (unset: Borderless fullscreen, as VanaCore hands it to the game), resolution.game
// (unset: auto), resolution.ui (unset: Same as Resolution); [client] fps.max (unset: 60), fps.cutscene (unset: the same),
// fps.background (unset: 30, Reduced FPS)
std::wstring Home::drop_value(int d) const
{
    if (d == kLoginVersion) // (the server form's, not a file's: "" Auto)
        return form_.version;
    if (d == kPolSlot) // (Retail's profile form's: "" none)
        return account_slot_;
    if (d == kPolRegion)
        return account_region();
    if (d == kAddonFont) // ([client] imgui.font: unset, Agave)
        return without_slash(ini_get(L"client", L"imgui.font"));
    if (d == kVanaCoreVersion) // ([app] vanacore.version: unset, Auto)
        return picked_version();
    if (d == kAutoGap) // ([app] autostart.gap, seconds: unset, 2)
        return std::to_wstring(auto_gap());
    if (d >= kMaxFps) {
        const FpsKey& k = kFpsKeys[d - kMaxFps];
        const std::wstring v = without_slash(form_get(L"client", k.key, k.fallback));
        return v.empty() ? k.fallback : v;
    }
    if (d == kMode) {
        std::wstring mode = form_get(L"ffxi", L"mode");
        mode.erase(std::remove_if(mode.begin(), mode.end(), [](wchar_t c) { return c == L' ' || c == L'_' || c == L'-'; }), mode.end());
        for (wchar_t& c : mode)
            c = static_cast<wchar_t>(std::towlower(c));
        return mode.empty() ? L"borderlessfullscreen" : mode == L"0" ? L"fullscreen" : mode == L"1" ? L"windowed" : mode == L"2" ? L"borderless" : mode == L"3" ? L"borderlessfullscreen" : mode;
    }
    std::wstring v = form_get(L"ffxi", d == kResolution ? L"resolution.game" : L"resolution.ui");
    v.erase(std::remove(v.begin(), v.end(), L' '), v.end());
    for (wchar_t& c : v)
        c = static_cast<wchar_t>(std::towlower(c));
    return v.empty() && d == kResolution ? L"auto" : v;
}

// A drop-down's choices, as /vana lists them (data.lua's Client page): the mode's three (the old Full screen too while the
// file has it); the resolutions' shares of the screen (and of the game window for the interface's), a line, then the sizes,
// widest first, the screen's own marked (added when it isn't one of them), and a size the file has that isn't listed
std::vector<Home::Choice> Home::choices(int d) const
{
    std::vector<Choice> out;
    if (d == kMode) {
        if (drop_value(kMode) == L"fullscreen")
            out.push_back({L"fullscreen", L"Full screen"});
        out.push_back({L"windowed", L"Windowed"});
        out.push_back({L"borderless", L"Borderless windowed"});
        out.push_back({L"borderlessfullscreen", L"Borderless fullscreen"});
        return out;
    }
    if (d == kAddonFont)
        return font_choices();
    if (d == kLoginVersion)
        return version_choices();
    if (d == kPolSlot)
        return slot_choices();
    if (d == kPolRegion)
        return region_choices();
    if (d == kVanaCoreVersion)
        return vanacore_choices();
    if (d == kAutoGap) { // (Multi-Account's gap; one the file has that isn't listed too)
        const int now = auto_gap();
        bool listed = false;
        for (const int seconds : {1, 2, 3, 5, 10, 15, 20, 30, 45, 60}) {
            if (!listed && now < seconds)
                out.push_back({std::to_wstring(now), std::to_wstring(now) + L" seconds"});
            listed = listed || now <= seconds;
            out.push_back({std::to_wstring(seconds), seconds == 1 ? std::wstring(L"1 second") : std::to_wstring(seconds) +
                                                         (seconds == kAutoGapUnset ? L" seconds (default)" : L" seconds")});
        }
        if (!listed)
            out.push_back({std::to_wstring(now), std::to_wstring(now) + L" seconds"});
        return out;
    }
    if (d >= kMaxFps) { // (/vana's Max FPS, Cutscene FPS, Background FPS; a rate the file has that isn't listed too)
        if (d == kCutsceneFps)
            out.push_back({L"", L"Same as Max FPS"});
        if (d == kBackgroundFps) {
            out.push_back({L"0", L"Same as Max FPS"});
            out.push_back({L"30", L"Reduced FPS"});
        } else {
            out.push_back({L"30", L"30 FPS"});
            if (d == kMaxFps)
                out.push_back({L"45", L"45 FPS"});
            out.push_back({L"60", L"60 FPS"});
            if (d == kMaxFps) // (above 60 with TrueFPS's timing, as /vana's)
                for (const wchar_t* rate : {L"120", L"144", L"165", L"240"})
                    out.push_back({rate, std::wstring(rate) + L" FPS"});
            out.push_back({L"0", L"Unlocked"});
        }
        const std::wstring now = drop_value(d);
        if (std::none_of(out.begin(), out.end(), [&](const Choice& c) { return same(c.value, now); }))
            out.push_back({now, now + L" FPS"});
        return out;
    }
    // the screen the app is on, and its work area (less the taskbar), in pixels
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &mi);
    const int mw = mi.rcMonitor.right - mi.rcMonitor.left, mh = mi.rcMonitor.bottom - mi.rcMonitor.top;
    const int ww = mi.rcWork.right - mi.rcWork.left, wh = mi.rcWork.bottom - mi.rcWork.top;
    auto size = [](int w, int h) { return std::to_wstring(w) + L" x " + std::to_wstring(h); };
    if (d == kUiResolution) {
        out.push_back({L"", L"Same as Resolution"});
        out.push_back({L"window", L"Fit the game window"});
        out.push_back({L"window-75", L"75% of the game window"});
        out.push_back({L"window-50", L"50% of the game window"});
    }
    for (int share : {100, 75, 50}) {
        const std::wstring at = mw > 0 ? L" - " + size((mw * share + 50) / 100, (mh * share + 50) / 100) : L"";
        out.push_back({share == 100 ? L"auto" : L"auto-" + std::to_wstring(share), (share == 100 ? L"Screen (auto)" : std::to_wstring(share) + L"% of the screen") + at});
        if (share == 100 && d == kResolution)
            out.push_back({L"auto-taskbar", L"Screen without the taskbar" + (ww > 0 ? L" - " + size(ww, wh) : L"")});
    }
    out.push_back({L"", L"", true});
    static const int kSizes[][2] = {{1280, 720}, {1280, 800}, {1366, 768}, {1440, 900}, {1600, 900}, {1680, 1050}, {1920, 1080},
                                    {1920, 1200}, {2400, 1350}, {2560, 1080}, {2560, 1440}, {2560, 1600}, {3440, 1440}, {3840, 2160}};
    std::vector<std::pair<int, int>> sizes;
    for (const auto& s : kSizes)
        sizes.push_back({s[0], s[1]});
    if (mw > 0 && std::find(sizes.begin(), sizes.end(), std::make_pair(mw, mh)) == sizes.end())
        sizes.push_back({mw, mh});
    std::sort(sizes.begin(), sizes.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second > b.second; });
    for (const auto& [w, h] : sizes)
        out.push_back({std::to_wstring(w) + L"x" + std::to_wstring(h), size(w, h) + (w == mw && h == mh ? L" (screen)" : L"")});
    const std::wstring now = drop_value(d);
    if (std::none_of(out.begin(), out.end(), [&](const Choice& c) { return !c.sep && same(c.value, now); }))
        out.push_back({now, now});
    return out;
}

// The open drop-down's list, under its field (above it when there's no room): eight rows at most, the wheel scrolls the rest
void Home::draw_drop()
{
    const std::vector<Choice> list = choices(drop_);
    const D2D1_RECT_F field = drop_at_[drop_];
    const float row = 28, sep = 9;
    const int most = 8, count = static_cast<int>(list.size());
    auto height_of = [&](const Choice& c) { return c.sep ? sep : row; };
    // the rows that show: from drop_scroll_, as many as fit in `most` rows' height
    drop_scroll_ = std::max(0, std::min(drop_scroll_, std::max(0, count - most)));
    float h = 8;
    int shown = 0;
    for (int i = drop_scroll_; i < count && h + height_of(list[i]) <= most * row + 8; ++i, ++shown)
        h += height_of(list[i]);
    const float w = std::max(field.right - field.left, 250.0f);
    const float below = field.bottom + 4, above = field.top - 4 - h;
    const float top = below + h <= canvas_.height() - 8 || above < 8 ? below : above;
    const float left = std::min(field.left, canvas_.width() - 8 - w);
    for (int i = 5; i >= 1; --i) {
        const float g = static_cast<float>(i);
        canvas_.fill(left - g, top - g + 4, w + 2 * g, h + 2 * g, 6 + g, ui::rgb(0x000000, 0.07f));
    }
    canvas_.fill(left, top, w, h, 6, ui::rgb(0x0B0E18, 0.98f));
    canvas_.outline(left, top, w, h, 6, ui::rgb(ui::pal::white, 0.14f));
    const std::wstring now = drop_value(drop_);
    float y = top + 4;
    for (int k = 0; k < shown; ++k) {
        const int i = drop_scroll_ + k;
        const Choice& c = list[i];
        if (c.sep) {
            canvas_.line(left + 10, y + sep / 2, left + w - 10, y + sep / 2, ui::rgb(ui::pal::white, 0.1f));
            y += sep;
            continue;
        }
        if (c.header) {
            canvas_.text(canvas_.fit(c.label, ui::Font::Label, w - 24, false), ui::Font::Label, left + 12, y + row / 2 + 2, ui::rgb(ui::pal::dim));
            y += row;
            continue;
        }
        const bool picked = same(c.value, now), over = hover_ == kDropItem + i;
        if (over)
            canvas_.fill(left + 4, y, w - 8, row, 4, ui::rgb(ui::pal::white, 0.08f));
        if (picked)
            canvas_.glyph(ui::icon::check, ui::Font::Icon, left + 18, y + row / 2, ui::rgb(ui::pal::teal));
        canvas_.text(canvas_.fit(c.label, ui::Font::Body, w - 44, false), ui::Font::Body, left + 34, y + row / 2 - 1,
                     ui::rgb(picked || over ? ui::pal::white : ui::pal::text2));
        hits_.add(kDropItem + i, D2D1::RectF(left + 4, y, left + w - 4, y + row));
        y += row;
    }
    if (drop_scroll_ > 0 || drop_scroll_ + shown < count) // (more than show: where in the list)
        scroll_bar(&drop_scroll_, std::max(0, count - most), static_cast<float>(shown) / count, left + w - 10, top + 6, h - 12);
    // (the list's rows first: Hits::at takes the first match, and the list lies over the page)
    std::stable_partition(hits_.list.begin(), hits_.list.end(), [](const auto& hit) { return hit.first >= kDropItem; });
}

// A pick from the open drop-down: a Graphics one written to its account's file (a resolution pick also takes out [window] lastsize, the size
// the window's edges were dragged to, as /vana does, so the window is the size picked)
void Home::pick(int index)
{
    const std::vector<Choice> list = choices(drop_);
    if (index < 0 || index >= static_cast<int>(list.size()) || list[index].sep)
        return;
    if (list[index].header)
        return;
    const std::wstring& value = list[index].value;
    if (drop_ == kLoginVersion) {
        form_.version = value;
    } else if (drop_ == kPolSlot) {
        account_slot_ = value;
    } else if (drop_ == kPolRegion) {
        account_region_ = value;
    } else if (drop_ == kAddonFont) {
        ini_set(L"client", L"imgui.font", value.empty() ? nullptr : &value);
    } else if (drop_ == kVanaCoreVersion) {
        pick_version(value);
    } else if (drop_ == kAutoGap) { // (the default: the key taken out)
        ini_set(L"app", L"autostart.gap", value == std::to_wstring(kAutoGapUnset) ? nullptr : &value);
    } else if (drop_ >= kMaxFps) {
        form_set(L"client", kFpsKeys[drop_ - kMaxFps].key, value.empty() ? nullptr : &value);
    } else if (drop_ == kMode) {
        form_set(L"ffxi", L"mode", &value);
    } else {
        form_set(L"ffxi", drop_ == kResolution ? L"resolution.game" : L"resolution.ui", value.empty() ? nullptr : &value);
        if (drop_ == kResolution)
            form_set(L"window", L"lastsize", nullptr);
    }
}

void Home::page_pivot(const D2D1_RECT_F& r)
{
    // the switch, the root folder, Check, Choose and Open
    float y = r.top + 8;
    canvas_.toggle(r.left, y, pivot_on_, hover_ == kPivotOn);
    canvas_.text(L"Pivot", ui::Font::Body, r.left + 42, y - 1, ui::rgb(ui::pal::text));
    hits_.add(kPivotOn, D2D1::RectF(r.left, y - 11, r.left + 42 + canvas_.text_width(L"Pivot", ui::Font::Body), y + 11));
    const float ow = ui::kButtonH, cw = canvas_.button_width(L"Choose\x2026", ui::icon::folder), h = ui::kButtonH / 2;
    const D2D1_RECT_F open = D2D1::RectF(r.right - ow, y - h, r.right, y + h), choose = D2D1::RectF(open.left - 6 - cw, y - h, open.left - 6, y + h);
    canvas_.button(choose, L"Choose\x2026", ui::Button::Secondary, t_of(kPivotRoot), true, ui::icon::folder);
    canvas_.button(open, L"", ui::Button::Ghost, t_of(kPivotOpen), is_folder(pivot_root_), ui::icon::open);
    const float kw = canvas_.button_width(L"Check", ui::icon::sync);
    const D2D1_RECT_F check = D2D1::RectF(choose.left - 6 - kw, y - h, choose.left - 6, y + h);
    canvas_.button(check, L"Check", ui::Button::Secondary, t_of(kPivotCheck), true, ui::icon::sync);
    hits_.add(kPivotCheck, check);
    tip(kPivotCheck, L"Look for new overlays, and check the ones there are set up right");
    hits_.add(kPivotRoot, choose);
    if (is_folder(pivot_root_))
        hits_.add(kPivotOpen, open);
    tip(kPivotOpen, L"Open the overlays' folder");
    const float px = r.left + 42 + canvas_.text_width(L"Pivot", ui::Font::Body) + 14;
    canvas_.text(canvas_.fit(pivot_root_, ui::Font::Small, check.left - 10 - px, true), ui::Font::Small, px, y, ui::rgb(ui::pal::dim));
    // the overlays: on ones in their order (looked in first at the top), then the rest
    y += 22;
    canvas_.line(r.left, y, r.right, y, ui::rgb(ui::pal::white, 0.08f));
    float top = y + 4;
    if (!pivot_check_.title.empty())
        top += 4 + canvas_.callout(r.left, top + 4, r.right - r.left, pivot_check_.title, pivot_check_.text, pivot_check_.tone) + 4;
    const float row = 27;
    const int rows = static_cast<int>((r.bottom - top) / row);
    if (overlays_.empty()) {
        if (!pivot_check_.title.empty())
            return; // (Check's says it)
        canvas_.text(is_folder(pivot_root_) ? L"No overlays here yet: each mod goes in a folder of its own, with its ROM folder in it" : L"There's no such folder: Choose one",
                     ui::Font::Small, r.left, top + row / 2, ui::rgb(ui::pal::dim));
        return;
    }
    pivot_scroll_ = std::max(0, std::min(pivot_scroll_, static_cast<int>(overlays_.size()) - rows));
    int on_count = 0;
    for (const Overlay& o : overlays_)
        on_count += o.on ? 1 : 0;
    for (int k = 0; k < rows && pivot_scroll_ + k < static_cast<int>(overlays_.size()); ++k) {
        const int i = pivot_scroll_ + k;
        const Overlay& o = overlays_[i];
        const float cy = top + k * row + row / 2;
        const int id = kRow + i * 4;
        if (hover_ >= id && hover_ < id + 4)
            canvas_.fill(r.left - 6, cy - row / 2 + 1, r.right - r.left + 12, row - 2, 4, ui::rgb(ui::pal::white, 0.04f));
        canvas_.toggle(r.left, cy, o.on, hover_ == id);
        hits_.add(id, D2D1::RectF(r.left, cy - 10, r.left + 30, cy + 10));
        tip(id, o.on ? L"Turn off" : L"Turn on");
        if (o.on)
            canvas_.text(std::to_wstring(i + 1), ui::Font::Small, r.left + 40, cy, ui::rgb(ui::pal::accent2));
        canvas_.text(canvas_.fit(o.name, ui::Font::Body, r.right - r.left - 130, true), ui::Font::Body, r.left + 58, cy - 1,
                     !pivot_on_ ? ui::rgb(ui::pal::rose, o.on ? 1.0f : 0.5f) : ui::rgb(o.on ? ui::pal::text : ui::pal::dim)); // (red: Pivot's off, none is used)
        if (!o.on)
            continue;
        const bool up = i > 0, down = i + 1 < on_count;
        const float ax = r.right - 52;
        for (int part = 1; part <= 2; ++part) {
            const bool can = part == 1 ? up : down;
            const D2D1_RECT_F b = D2D1::RectF(ax + (part - 1) * 26, cy - 11, ax + (part - 1) * 26 + 24, cy + 11);
            if (can && hover_ == id + part)
                canvas_.fill(b.left, b.top, b.right - b.left, b.bottom - b.top, 4, ui::rgb(ui::pal::white, pressed_ == id + part ? 0.16f : 0.1f));
            canvas_.glyph(part == 1 ? ui::icon::up : ui::icon::down, ui::Font::IconBig, (b.left + b.right) / 2, cy,
                          ui::rgb(can ? (hover_ == id + part ? ui::pal::white : ui::pal::text2) : ui::pal::faint));
            if (can)
                hits_.add(id + part, b), tip(id + part, part == 1 ? L"Up: looked in sooner" : L"Down: looked in later");
        }
    }
    if (static_cast<int>(overlays_.size()) > rows) // (more than fit: the wheel scrolls them)
        canvas_.text(std::to_wstring(pivot_scroll_ + 1) + L"\x2013" + std::to_wstring(std::min<int>(pivot_scroll_ + rows, static_cast<int>(overlays_.size()))) +
                         L" of " + std::to_wstring(overlays_.size()),
                     ui::Font::Small, r.right - 64, r.bottom + 3, ui::rgb(ui::pal::faint));
}

// A click on a page's control: true when it changed something to draw
bool Home::press_page(int hit)
{
    if (hit == kLocate) {
        locate();
        return true;
    }
    if (hit == kPad) {
        open(install_.pad);
        return false;
    }
    if (hit == kFfxiFolder) {
        open(install_.ffxi);
        return false;
    }
    if (hit == kDiscord) { // (a server's link: http or https only)
        const Server& s = current();
        std::wstring url = s.retail() ? L"https://discord.gg/tgzMpDb3vA" : s.link;
        if (url.find(L"://") == std::wstring::npos)
            url = L"https://" + url;
        if (_wcsnicmp(url.c_str(), L"https://", 8) == 0 || _wcsnicmp(url.c_str(), L"http://", 7) == 0)
            ShellExecuteW(window_, nullptr, url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return false;
    }
    if (hit == kFfxiConfig) {
        open(install_.config);
        return false;
    }
    if (hit == kVsync || hit == kFpsCounter) {
        const bool vsync = hit == kVsync;
        const bool on = vsync ? form_get(L"graphics", L"vsync", L"0") == L"1" : form_get(L"client", L"fps.display", L"1") != L"0";
        const std::wstring value = on ? L"0" : L"1";
        form_set(vsync ? L"graphics" : L"client", vsync ? L"vsync" : L"fps.display", &value);
        return true;
    }
    if (hit >= kRenderer && hit < kRenderer + 4) {
        const std::wstring value = kRenderers[hit - kRenderer].value;
        form_set(L"graphics", L"renderer", &value);
        return true;
    }
    if (hit == kPivotOn) {
        pivot_check_ = {};
        pivot_on_ = !pivot_on_;
        const std::wstring value = pivot_on_ ? L"1" : L"0";
        ini_set(L"pivot", L"enabled", &value);
        return true;
    }
    if (hit == kPivotRoot) {
        std::wstring root = pick_folder(L"The folder holding Pivot's overlays");
        if (root.empty())
            return false;
        const std::wstring under = dir_ + L"\\";
        if (root.size() > under.size() && _wcsnicmp(root.c_str(), under.c_str(), under.size()) == 0)
            root = root.substr(under.size()); // (VanaCore's own folder: kept relative, as the default)
        ini_set(L"pivot", L"rootfolder", &root);
        load_pivot();
        return true;
    }
    if (hit == kPivotCheck) {
        check_pivot();
        return true;
    }
    if (hit == kPivotOpen) {
        open(pivot_root_);
        return false;
    }
    if (hit >= kRow && hit < kAccountRow) { // the Pivot's overlays
        const int i = (hit - kRow) / 4, part = (hit - kRow) % 4;
        if (i >= static_cast<int>(overlays_.size()))
            return false;
        pivot_check_ = {};
        if (part == 0) { // on: to the end of the on ones; off: to the top of the off ones
            Overlay o = overlays_[i];
            o.on = !o.on;
            overlays_.erase(overlays_.begin() + i);
            const auto at = std::find_if(overlays_.begin(), overlays_.end(), [](const Overlay& x) { return !x.on; });
            overlays_.insert(at, o);
        } else if (part == 1 && i > 0) {
            std::swap(overlays_[i], overlays_[i - 1]);
        } else if (part == 2 && i + 1 < static_cast<int>(overlays_.size()) && overlays_[i + 1].on) {
            std::swap(overlays_[i], overlays_[i + 1]);
        }
        save_pivot();
        return true;
    }
    return false;
}

} // namespace vcapp
