// A server set up from its own launcher's install (Add a server > Directory, a listing with a `setup`: Unbound XI's; one that was
// added before has Set Up on its Overview): the
// install is found (setup.h), and one page says what's there, with Continue. That points the server at the install's game files
// and its Pivot at the overlay its launcher keeps there, first in the order, and has its boot script load the server's own addon, whose package
// is downloaded and installed then and kept up to date as the app opens (package.h), after VanaCore and the bundled addons.
// Nothing in the install is changed or copied, so what its launcher updates is what the game reads.
//
// A server set up so ([server] follow=1; 0: its folder was picked by hand) is pointed at the install again when its launcher's has moved (follow_installs), till
// its game folder is picked by hand.
#include "home.h"

#include <algorithm>
#include <cwctype>
#include <thread>

#include "directory.h"
#include "net.h"
#include "package.h"
#include "setup.h"
#include "version.h"
#include "../../src/shared/vanacore/files.hpp"
#include "../exe/json.h"

namespace vcapp {

namespace {

using vanacore::files::is_folder;
using vanacore::files::parent;
using vanacore::files::without_slash;

constexpr std::size_t kMostPackage = 32u << 20;
constexpr std::size_t kMostList = 16u << 20; // (a launcher's list of game files)

bool same(const std::wstring& a, const std::wstring& b)
{
    return _wcsicmp(a.c_str(), b.c_str()) == 0;
}

bool full_path(const std::wstring& path)
{
    return path.size() > 1 && (path[1] == L':' || path[0] == L'\\');
}

std::wstring leaf(const std::wstring& path)
{
    return path.substr(path.find_last_of(L"\\/") + 1); // (npos + 1: 0)
}

std::wstring value_of(const std::wstring& ini, const wchar_t* section, const wchar_t* key)
{
    wchar_t text[2048] = {};
    GetPrivateProfileStringW(section, key, L"", text, 2048, ini.c_str());
    return without_slash(text);
}

// [pivot.order]'s overlays in their order
std::vector<std::wstring> order_of(const std::wstring& ini)
{
    std::vector<wchar_t> keys(16384);
    const DWORD n = GetPrivateProfileStringW(L"pivot.order", nullptr, L"", keys.data(), static_cast<DWORD>(keys.size()), ini.c_str());
    std::vector<std::pair<int, std::wstring>> order;
    for (const wchar_t* key = keys.data(); key < keys.data() + n && *key != 0; key += wcslen(key) + 1)
        if (const std::wstring name = value_of(ini, L"pivot.order", key); !name.empty() && std::iswdigit(key[0]))
            order.push_back({_wtoi(key), name});
    std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<std::wstring> out;
    for (const auto& one : order)
        out.push_back(one.second);
    return out;
}

// The website's name as a page says it ("www.unboundxi.net")
std::wstring site_of(const std::wstring& url)
{
    const std::size_t from = url.find(L"://"), start = from == std::wstring::npos ? 0 : from + 3;
    return url.substr(start, url.find(L'/', start) - start);
}

} // namespace

// The settings files a private server plays with: its own, that its accounts' are copied from, and theirs
std::vector<std::wstring> Home::inis_of(const Server& s) const
{
    std::vector<std::wstring> out{server_dir(s) + L"\\vanacore.ini"};
    for (const Account& a : s.accounts)
        if (const std::wstring ini = account_ini(s, a); std::none_of(out.begin(), out.end(), [&](const std::wstring& had) { return same(had, ini); }))
            out.push_back(ini);
    return out;
}

// The server's settings files pointed at the install: its client, and Pivot on its overlays' folder with the server's own
// first. Overlays from another folder stay on, by their whole paths; a copy of the server's own there is left out. `fresh`: a new
// server, whose settings are a copy of Retail's: Retail's overlays aren't its
bool Home::point_at(const Server& s, const directory::Setup& how, const setup::Found& found, bool fresh)
{
    bool ok = true;
    for (const std::wstring& ini : inis_of(s)) {
        const std::wstring set = value_of(ini, L"pivot", L"rootfolder"), root = set.empty() ? L"pivot" : set;
        const std::wstring old = full_path(root) ? root : dir_ + L"\\" + root;
        ini_file::Section order{L"pivot.order", {{L"0", how.overlay}}, true};
        if (!fresh)
            for (const std::wstring& name : order_of(ini)) {
                if (same(leaf(name), how.overlay))
                    continue;
                const bool stays = full_path(name) || same(old, found.pivot_root);
                order.keys.push_back({std::to_wstring(order.keys.size()), stays ? name : old + L"\\" + name});
            }
        ok = write_ini(ini, {{L"client", {{L"pol", parent(found.ffxi) + L"\\PlayOnlineViewer"}, {L"ffxi", found.ffxi}}},
                             {L"pivot", {{L"enabled", L"1"}, {L"rootfolder", found.pivot_root}}},
                             order}) &&
             ok;
    }
    return ok;
}

// The page opened for a listing: a new server or the one there is with its host, or `server`, on its Overview
void Home::open_setup(int listing, int server)
{
    setup_ = std::make_unique<Setup>();
    setup_->listing = listing;
    setup_->server = server;
    look_again();
}

// The listing the server picked can be set up with, while it isn't or its game has gone; -1: none
int Home::setup_listing() const
{
    const Server& s = current();
    const auto& list = directory::list();
    if (!s.retail() && (!s.set_up || install_.ffxi.empty()))
        for (std::size_t i = 0; i < list.size(); ++i)
            if (!list[i].setup.addon.empty() && same(list[i].host, s.host))
                return static_cast<int>(i);
    return -1;
}

// The app in front again (its launcher may have installed or updated the game meanwhile): what's there looked at again
void Home::look_again()
{
    const directory::Listing* l = current().retail() ? nullptr : directory::find(current().host);
    launcher_ = l != nullptr ? setup::launcher(l->setup) : std::wstring();
    extras_overlay_ = false, extras_addon_.clear(), overlay_.clear();
    if (l != nullptr && !l->setup.addon.empty() && current().set_up) {
        const std::wstring root = value_of(server_ini(current()), L"pivot", L"rootfolder");
        const std::wstring overlay = (full_path(root) ? root : dir_ + L"\\" + root) + L"\\" + l->setup.overlay;
        extras_overlay_ = !root.empty() && is_folder(overlay);
        if (extras_overlay_ && !l->setup.updates.empty())
            overlay_ = overlay, check_game(l->setup);
        extras_addon_ = package::installed_version(dir_, l->setup.addon);
    }
    if (setup_ == nullptr)
        return;
    const directory::Setup& how = directory::list()[static_cast<std::size_t>(setup_->listing)].setup;
    setup_->launcher = setup::launcher(how);
    if (!setup_->picked)
        setup_->found = setup::find(how);
}

// The server's game files against its launcher's list. Again when the app's in front again: soon while an update waits (the
// launcher may have just installed it), else once in a while. Not while a game runs from here
void Home::check_game(const directory::Setup& how)
{
    using game_update::Answer;
    if (window_ == nullptr)
        return;
    const std::shared_ptr<GameUpdate> state = game_update_;
    {
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->busy)
            return;
        const ULONGLONG every = state->answer == Answer::Waiting ? 5000 : state->answer == Answer::Current ? 5 * 60000 : 60000;
        if (state->overlay == overlay_ && state->at != 0 && GetTickCount64() - state->at < every)
            return;
        if (state->overlay != overlay_)
            state->overlay = overlay_, state->answer = Answer::Unknown, state->at = 0;
        if (vanacore_in_use(dir_)) {
            state->at = GetTickCount64();
            return;
        }
        state->busy = true;
    }
    std::thread([state, how, overlay = overlay_, window = window_] {
        SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN); // (hundreds of files read: after everyone else's)
        const auto going = [window] { return IsWindow(window) != FALSE; };
        net::Http http(L"VanaCoreApp/" L"" VCAPP_DLL_VERSION_STR);
        std::string list, realm;
        json::Value rules;
        Answer answer = Answer::Unknown;
        if (http.get(how.updates, L"application/json", kMostList, list, nullptr)) {
            if (!how.realm.empty() && http.get(how.realm, L"application/json", kMostList, realm, nullptr))
                json::parse(realm, rules);
            answer = game_update::check(list, rules["meritProfile"].str(), overlay, state->seen, going);
        }
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->busy = false, state->answer = answer, state->at = GetTickCount64();
        }
        PostMessageW(window, ui::kRedraw, 0, 0);
    }).detach();
}

Home::GameNow Home::game_now() const
{
    std::lock_guard<std::mutex> lock(game_update_->mutex);
    if (overlay_.empty() || game_update_->overlay != overlay_)
        return {};
    return {game_update_->answer, game_update_->busy && game_update_->at == 0};
}

// The server the page sets up: the one it was opened for, else the one there is with the listing's host (one not set up yet
// first); -1: a new one
int Home::setup_target() const
{
    const int count = static_cast<int>(servers_.size());
    if (setup_->server > 0 && setup_->server < count)
        return setup_->server;
    const std::wstring& host = directory::list()[static_cast<std::size_t>(setup_->listing)].host;
    int out = -1;
    for (int i = 0; i < count; ++i)
        if (!servers_[i].retail() && same(servers_[i].host, host) && (out < 0 || (servers_[out].set_up && !servers_[i].set_up)))
            out = i;
    return out;
}

void Home::page_setup(const D2D1_RECT_F& r)
{
    const directory::Listing& l = directory::list()[static_cast<std::size_t>(setup_->listing)];
    const setup::Found& f = setup_->found;
    const bool found = !f.ffxi.empty();
    const float w = r.right - r.left;
    Server tile;
    tile.id = tile.name = l.name;
    tile.icon = l.icon;
    tile.colour = ui::pal::accent_lo;
    server_tile(tile, D2D1::RectF(r.left, r.top, r.left + 48, r.top + 48), 12);
    canvas_.text(L"Set up " + l.name, ui::Font::Title, r.left + 62, r.top + 14, ui::rgb(ui::pal::white));
    // the server it's for: a new one, or the one there is
    const int target = setup_target();
    const std::wstring so_far = target < 0 ? L"This adds " + l.name + L" to your servers."
                                           : L"This updates your " + servers_[target].name + L" server. Your accounts and addons are kept.";
    canvas_.text(canvas_.fit(so_far, ui::Font::Small, w - 62, false), ui::Font::Small, r.left + 62, r.top + 36, ui::rgb(ui::pal::text2));
    // two panels: what's installed already, and what Continue installs
    constexpr float kGap = 10, kIn = 12, kPanelH = 186;
    const float top = r.top + 62, rw = 196, lw = w - rw - kGap, lx = r.left, rx = r.right - rw;
    const auto panel = [&](float x, float pw, const std::wstring& heading, std::uint32_t edge, float alpha) {
        canvas_.fill(x, top, pw, kPanelH, 8, ui::rgb(ui::pal::white, 0.035f));
        canvas_.outline(x, top, pw, kPanelH, 8, ui::rgb(edge, alpha));
        canvas_.text(heading, ui::Font::Label, x + kIn, top + 16, ui::rgb(ui::pal::text2));
    };
    const auto pill = [&](float right, float cy, const std::wstring& state, std::uint32_t tone) {
        const float pw = canvas_.text_width(state, ui::Font::Label) + 16;
        canvas_.fill(right - pw, cy - 10, pw, 20, 10, ui::rgb(tone, 0.14f));
        canvas_.text(state, ui::Font::Label, right - pw + 8, cy, ui::rgb(tone));
        return pw;
    };
    panel(lx, lw, found ? L"ALREADY INSTALLED" : L"NOT INSTALLED", found ? ui::pal::white : ui::pal::amber, found ? 0.07f : 0.3f);
    // its folder, and Change
    const float fy = top + 46;
    canvas_.fill(lx + kIn, fy - 17, lw - kIn * 2, 34, 6, ui::rgb(ui::pal::well, 0.9f));
    canvas_.glyph(ui::icon::folder, ui::Font::Icon, lx + kIn + 16, fy, ui::rgb(ui::pal::dim));
    const std::wstring change = found ? L"Change\x2026" : L"Choose\x2026";
    const D2D1_RECT_F b = D2D1::RectF(lx + lw - kIn - 4 - canvas_.compact_width(change), fy - ui::kCompactH / 2, lx + lw - kIn - 4, fy + ui::kCompactH / 2);
    canvas_.button(b, change, ui::Button::Secondary, t_of(kSetupChoose));
    hits_.add(kSetupChoose, b);
    canvas_.text(canvas_.fit(found ? parent(parent(f.ffxi)) : L"Choose your " + l.name + L" folder", ui::Font::Small, b.left - 10 - (lx + kIn + 32), found), ui::Font::Small,
                 lx + kIn + 32, fy, ui::rgb(found ? ui::pal::text2 : ui::pal::amber));
    const struct {
        wchar_t icon;
        bool ok;
        std::wstring title, state, detail;
    } rows[] = {
        {ui::icon::gamepad, found, L"Game", found ? L"Found" : L"Not found", found ? L"FINAL FANTASY XI" : L"Install with the " + l.name + L" launcher"},
        {ui::icon::sync, f.overlay, L"DATs", f.overlay ? L"Found" : L"Not found", (f.overlay ? L"Update in the " : L"Install with the ") + l.name + L" launcher"},
    };
    float cy = top + 94;
    for (const auto& row : rows) {
        const std::uint32_t tone = row.ok ? ui::pal::teal : ui::pal::amber;
        icon_tile(row.icon, lx + kIn, cy - 18, row.ok ? ui::pal::accent : ui::pal::amber);
        const float room = lw - kIn * 2 - 48 - pill(lx + lw - kIn, cy, row.state, tone) - 8;
        canvas_.text(row.title, ui::Font::Button, lx + kIn + 48, cy - 10, ui::rgb(ui::pal::text));
        canvas_.text(canvas_.fit(row.detail, ui::Font::Small, room, false), ui::Font::Small, lx + kIn + 48, cy + 10, ui::rgb(ui::pal::dim));
        cy += 50;
    }
    // the server's own addon
    const bool there = package::installed(dir_, l.setup.addon);
    panel(rx, rw, there ? L"ALREADY INSTALLED" : L"WILL BE INSTALLED", ui::pal::accent, 0.3f);
    icon_tile(ui::icon::download, rx + kIn, top + 30, ui::pal::accent);
    canvas_.text(l.setup.title, ui::Font::Button, rx + kIn, top + 86, ui::rgb(ui::pal::text));
    canvas_.paragraph(L"Downloads from " + site_of(l.setup.package) + L". Updates automatically.", ui::Font::Small, rx + kIn, top + 98, rw - kIn * 2,
                      ui::rgb(ui::pal::dim));
    // the foot: its launcher (the server's website when neither that nor the game is here), the one to press while there's no
    // game; Cancel and Continue
    const float by = r.bottom - ui::kButtonH / 2, h = ui::kButtonH / 2;
    const bool launcher = !setup_->launcher.empty(), can = found && !updating();
    if (launcher || (!found && !l.link.empty())) {
        const int hit = launcher ? kSetupLauncher : kSetupSite;
        const std::wstring label = launcher ? L"Open Launcher" : L"Get " + l.name;
        const D2D1_RECT_F o = D2D1::RectF(r.left, by - h, r.left + canvas_.button_width(label, ui::icon::open), by + h);
        canvas_.button(o, label, found ? ui::Button::Secondary : ui::Button::Accent, t_of(hit), true, ui::icon::open);
        hits_.add(hit, o);
    }
    const std::wstring go = L"Continue", cancel = L"Cancel";
    const float gw = canvas_.button_width(go, ui::icon::check), nw = canvas_.button_width(cancel);
    const D2D1_RECT_F g = D2D1::RectF(r.right - gw, by - h, r.right, by + h), c = D2D1::RectF(g.left - 8 - nw, by - h, g.left - 8, by + h);
    canvas_.button(c, cancel, ui::Button::Secondary, t_of(kSetupCancel));
    hits_.add(kSetupCancel, c);
    canvas_.button(g, go, ui::Button::Accent, t_of(kSetupGo), can, ui::icon::check);
    if (can)
        hits_.add(kSetupGo, g);
}

bool Home::press_setup(int hit)
{
    if (hit == kSetupLauncher) {
        const std::wstring& exe = setup_ != nullptr ? setup_->launcher : launcher_;
        if (!exe.empty())
            open(exe);
        return true;
    }
    if (hit == kSetupOpen) {
        if (const int listing = setup_listing(); listing >= 0)
            open_setup(listing, server_);
        return true;
    }
    if (setup_ == nullptr || hit < kSetupChoose || hit > kSetupGo)
        return false;
    const directory::Listing& l = directory::list()[static_cast<std::size_t>(setup_->listing)];
    if (hit == kSetupCancel) {
        setup_.reset();
    } else if (hit == kSetupSite) {
        open(l.link);
    } else if (hit == kSetupChoose) {
        const std::wstring at = pick_folder((l.name + L"'s game folder").c_str());
        if (at.empty())
            return true;
        const setup::Found found = setup::look(l.setup, at);
        if (found.ffxi.empty())
            MessageBoxW(window_, L"There's no FINAL FANTASY XI (FFXiMain.dll) in that folder.", L"VanaCore", MB_OK | MB_ICONWARNING);
        else
            setup_->found = found, setup_->picked = true;
    } else if (!updating()) {
        set_up_server();
    }
    return true;
}

// Continue: the server added (or the one there is taken), pointed at the install, its addon loaded by its boot script and
// downloaded in the background; then its Accounts tab, to sign in
void Home::set_up_server()
{
    const Setup job = *setup_;
    const directory::Listing& l = directory::list()[static_cast<std::size_t>(job.listing)];
    const int target = setup_target();
    const bool fresh = target < 0;
    auto at = fresh ? servers_.end() : servers_.begin() + target;
    if (fresh) {
        form_ = Server{};
        form_.name = l.name, form_.host = l.host, form_.version = l.version, form_.link = l.link, form_.icon = l.icon, form_.signin = l.signin;
        form_.own = true;
        form_.folder = job.found.ffxi;
        editing_ = -1;
        import_ = std::make_shared<Scan>();
        import_->blank = true; // (its boot script: its own addon alone, not what Retail loads)
        close_form(true);
        at = servers_.end() - 1;
    }
    setup_.reset();
    Server& s = *at;
    s.own = true;
    s.folder = job.found.ffxi;
    s.set_up = true;
    s.follow = !job.picked;
    bool ok = point_at(s, l.setup, job.found, fresh);
    save_server(s);
    std::vector<std::wstring> boots;
    const std::wstring own = L"boot." + s.id + L".txt", scripts = dir_ + L"\\scripts\\";
    for (const std::wstring& ini : inis_of(s)) {
        if (same(boot_in(ini), L"boot.txt")) { // (Retail's: the server's addon has no place there. The server's own, a copy, instead)
            CopyFileW((scripts + L"boot.txt").c_str(), (scripts + own).c_str(), TRUE);
            set_in(ini, L"addons", L"boot", &own);
        }
        if (const std::wstring boot = boot_in(ini); std::none_of(boots.begin(), boots.end(), [&](const std::wstring& had) { return same(had, boot); }))
            boots.push_back(boot);
    }
    for (const std::wstring& boot : boots)
        ok = package::load_at_start(dir_, l.setup.addon, boot) && ok;
    use_server(static_cast<int>(at - servers_.begin()));
    view_ = kServerView;
    tab_ = s.accounts.empty() ? kAccounts : kOverview; // (to sign in)
    if (fresh && s.signin.empty())
        account_form_ = -1, field_ = kFieldUser; // (its first account's form)
    note_ = ok ? L"Set up" : L"";
    if (!ok)
        error_ = L"Couldn't save all of " + s.name + L"'s settings. Close the game, then press Set Up again.", tab_ = kErrors;
    start_updates(false);
}

// The servers set up from an install, as the lists are loaded: one whose launcher has its game elsewhere now is pointed there
void Home::follow_installs()
{
    if (unread_)
        return;
    for (Server& s : servers_) {
        const directory::Listing* l = s.follow && s.own ? directory::find(s.host) : nullptr;
        if (l == nullptr || l->setup.addon.empty())
            continue;
        const setup::Found found = setup::find(l->setup);
        if (found.ffxi.empty() || same(found.ffxi, s.folder))
            continue;
        for (const std::wstring& ini : inis_of(s)) {
            std::vector<ini_file::Section> sections{{L"client", {{L"pol", parent(found.ffxi) + L"\\PlayOnlineViewer"}, {L"ffxi", found.ffxi}}}};
            const std::wstring root = value_of(ini, L"pivot", L"rootfolder");
            if (same(leaf(root), leaf(l->setup.overlays)) && !same(root, found.pivot_root)) // (one picked since is left)
                sections.push_back({L"pivot", {{L"rootfolder", found.pivot_root}}});
            write_ini(ini, sections);
        }
        s.folder = found.ffxi;
        save_server(s);
    }
}

// The listings whose addon some server's boot script loads (`loaded`: the addons those load, lower case)
std::vector<int> Home::wanted_packages(const std::set<std::wstring>& loaded) const
{
    std::vector<int> out;
    const auto& list = directory::list();
    for (std::size_t i = 0; i < list.size(); ++i) {
        std::wstring name = list[i].setup.addon;
        std::transform(name.begin(), name.end(), name.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
        if (!name.empty() && loaded.count(name) != 0 && !package::linked(dir_, name))
            out.push_back(static_cast<int>(i));
    }
    return out;
}

// Their packages (the updates' thread): downloaded, and installed when they're newer than what's there. One that can't be
// had is said only when the addon isn't there at all; an update waits for the next time while a game runs
void Home::run_packages(const std::shared_ptr<Bundled>& state, const std::wstring& dir, const std::vector<int>& wanted, HWND window)
{
    const auto set = [&](const Bundled::Item& item, const std::wstring& title) {
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->package = item;
            state->package_title = title;
        }
        PostMessageW(window, ui::kRedraw, 0, 0);
    };
    set({}, {});
    if (GetFileAttributesW((dir + L"\\VanaCore.exe").c_str()) == INVALID_FILE_ATTRIBUTES)
        return;
    net::Http http(L"VanaCoreApp/" L"" VCAPP_DLL_VERSION_STR);
    for (const int i : wanted) {
        const directory::Listing& l = directory::list()[static_cast<std::size_t>(i)];
        const bool there = package::installed(dir, l.setup.addon);
        Bundled::Item item;
        item.stage = there ? Bundled::kChecking : Bundled::kDownloading;
        const std::wstring title = l.name + L" " + l.setup.title;
        set(item, title);
        std::string data;
        std::wstring why;
        if (!http.get(l.setup.package, L"*/*", kMostPackage, data, [&](std::size_t, std::size_t) { return IsWindow(window) != FALSE; })) {
            item.stage = there ? Bundled::kUnknown : Bundled::kFailed;
            item.note = L"Couldn't download " + title + L". Restart the App to try again.";
        } else {
            switch (package::install(dir, l.setup.addon, l.setup.package, data, there && vanacore_in_use(dir), item.version, why)) {
            case package::Result::Failed:
                item.stage = Bundled::kFailed;
                item.note = L"Couldn't install " + title + L": " + why;
                break;
            case package::Result::Waiting:
                item.stage = Bundled::kWaiting;
                break;
            default:
                item.stage = Bundled::kCurrent;
                break;
            }
        }
        set(item, title);
        if (item.stage == Bundled::kFailed)
            return; // (said in the glass bar)
    }
}

} // namespace vcapp
