#pragma once
// The app's first view: VanaCore's card over the background picture. Down its left, the server rail: VanaCore's logo, Retail
// and each private server the player added (its icon, else its initials), and + to add one. Right of it, the server picked:
// its name and line (VanaCore's own settings, the gear, beside the close X), its tabs (Overview, Accounts, Addons, Pivot;
// Errors, red, when something's wrong) and their page, and under the page a glass bar floating like it: the account
// (a private server's; Retail's profile, or Multi-Account with two or more) and START.
// The pages: home_pages.cpp (Overview, Pivot, an account's Graphics), home_servers.cpp (the servers, Accounts, Add a server: Directory,
// From an install, By hand), home_addons.cpp, home_settings.cpp and home_profiles.cpp (VanaCore's Settings and Logs; Errors),
// home_setup.cpp (a server set up from its own launcher's install), home_bundled.cpp (the bundled addons, on the Addons tab), home_autostart.cpp (Multi-Account: the Multi Start profiles at once).

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "app_api.h"
#include "bundled.h"
#include "directory.h"
#include "game_update.h"
#include "ini_file.h"
#include "migrate.h"
#include "setup.h"
#include "ui.h"

namespace vcapp {

namespace net {
class Http;
}
namespace json {
struct Value;
}

// `path`'s ProductVersion (its version resource's string), "" when it has none
std::wstring product_version(const std::wstring& path);
// `dir`'s VanaCore in use: its VanaCore.exe running, or VanaCore.Core.dll in a game (home_update.cpp)
bool vanacore_in_use(const std::wstring& dir);
// Version `a` ("0.9.40", a leading v allowed) newer than `b`; false when either isn't one (home_update.cpp)
bool version_newer(const std::wstring& a, const std::wstring& b);

class Home {
public:
    explicit Home(const VanaCoreAppHost& host);
    Home(const Home&) = delete;
    Home& operator=(const Home&) = delete;

    // Shows it (closing the splash once it's up) and waits until it's shut: the exit code
    int run();

private:
    // What's under the mouse: the card's controls; a page's list rows from kRow, four ids a row (kRow + row * 4 + part)
    enum Hit : int {
        kNone = 0,
        kClose,
        kPlay,
        kAccount,    // the glass bar's account button
        kRailAdd,    // the rail's +
        kRailApp,    // the head's gear: VanaCore's own settings
        kTab = 10,   // + the server's Tab
        kAddTab = 18, // + the Add a server tab (kDirectory, kInstall, kByHand)
        kAppTab = 21, // + VanaCore's tab (AppTab)
        kLocate = 24,
        kPad,
        kFfxiFolder,
        kFfxiConfig, // an account's Graphics': the game's own settings tool
        kRenderer = 30, // + the choice
        kVsync = 40, // an account's Graphics' switches
        kFpsCounter,
        kPivotOn = 50,
        kPivotRoot,
        kPivotOpen,
        kPivotCheck,
        kGithub = 60,
        kDiscord,     // the Overview's: the server's link (Retail: VanaCore's Discord)
        kFilesRetail, // the server form's game files: the retail install, its own client, its folder
        kFilesOwn,
        kFilesChoose,
        kScanChoose, // From an install: Choose, Use These
        kScanUse,
        kIconChoose, // the server form's icon
        kNewsRetry,  // the Updates tab: ask GitHub again, every release on GitHub
        kNewsAll,
        kNewAccount = 70,
        kFormSave,
        kFormCancel,
        kFormDelete,
        kFormField, // + the field (Field)
        kRow = 100,
        kAccountRow = 1000, // the Accounts (Retail: Profiles) tab's rows: + row * kAccountParts + part (0 pick, 1 edit, 2 delete,
                            // 3 shortcut, 4 duplicate, 5 a profile's Multi Start switch, 6 its graphics)
        kDrop = 5000,       // the drop-downs: + the drop-down
        kSetting = 5300,    // the Settings tab's rows: + the row
        kDirRow = 5400,     // the Directory's Add buttons: + the listing
        kLogsFolder = 5900,
        kPackage, // the Logs tab's Package Support Files (src\core\support.hpp)
        kModsOff, // the Settings tab's Disable DAT Mods
        kFromAshita = 5910, // the Addons tab's: From Ashita, From Windower, edit boot.txt, open the addons folder, active only, the search emptied
        kFromWindower,
        kOpenBoot,
        kOpenAddons,
        kActiveOnly,
        kFindClear,
        kBundledCheck = 5920, // the Addons tab's: a bundled addon's status, to check again
        kOtpGuide = 5930,     // Retail's profile form's Open Instructions: the One-Time Password key's setup page (GitHub)
        kFormDetails = 5935,  // an account's or profile's two pages: its name and login, its graphics
        kFormGraphics,
        kSetupChoose = 5940,  // a server's set up page: its folder picked, its website, Cancel, Continue
        kSetupSite,
        kSetupCancel,
        kSetupGo,
        kSetupLauncher, // and the Overview's: its launcher opened, this page opened there
        kSetupOpen,
        kNewsCore, // the Updates tab's two: VanaCore's releases, the App's
        kNewsApp,
        kScrollBar = 5950,  // a scroll bar under the mouse: + its place in bars_
        kLogRow = 6000,     // the Logs tab's rows: + the log
        kRail = 8000,       // the rail's servers: + the server (0 Retail)
        kAddonRow = 9000,   // the Addons tab's switches: + the addon
        kMenu = 90000,      // the account pick-list: + the account; kMenuMulti its first row (Retail, two profiles or more), kMenuManage its last
        kMenuMulti = 99998,
        kMenuManage = 99999,
        kDropItem = 100000, // the open drop-down's list: + the choice (above them all: the font list has hundreds)
    };
    static constexpr int kAccountParts = 7; // (kAccountRow's ids a row)
    // an account's Graphics' six (kMode to kBackgroundFps), then the Settings tab's, then the server form's, then the Settings
    // tab's VanaCore version
    enum Drop { kMode, kResolution, kUiResolution, kMaxFps, kCutsceneFps, kBackgroundFps, kAddonFont, kLoginVersion, kVanaCoreVersion, kPolSlot, kAutoGap, kPolRegion, kDrops };
    // A drop-down's choice: what's written, what's shown; sep: a line between groups
    struct Choice {
        std::wstring value, label;
        bool sep = false;
        bool header = false; // a group's name over its choices (not one to pick)
    };
    // What's right of the rail: a server, Add a server (or Edit), VanaCore's own settings
    enum View { kServerView, kAddView, kAppView };
    enum Tab { kOverview, kUpdates, kAccounts, kAddons, kPivot, kConfig, kErrors, kTabs }; // (Config: a private server's own)
    enum AddTab { kDirectory, kInstall, kByHand };
    enum AppTab { kAppSettings, kAppLogs, kAppTabs };
    // The text fields: the server form's, then the account form's, then the Addons tab's search
    enum Field { kFieldName, kFieldHost, kFieldLink, kFieldUser, kFieldPassword, kFieldOtp, kFieldFind, kFields };
    // A log file (logs\, chatlogs\: .txt and .csv): its path from the app's folder, when it was last written, its size
    struct Log {
        std::wstring path;
        FILETIME written{};
        unsigned long long bytes = 0;
    };
    // The FFXI install: its folder and PlayOnline's (the registry's, else what Locate picked; a server's own client), the
    // region's tools
    struct Install {
        std::wstring ffxi, pol, region, pad, config; // (pad: FFXiPadConfig.exe, config: FINAL FANTASY XI Config.exe; "" when there's none)
        bool registry = false;
        bool partial = false; // Retail's, with no FFXiMain.dll in `ffxi`: PlayOnline's there to put it back, so START stays
    };
    // A Pivot overlay: its name as [pivot.order] has it (a folder under the root, or a path), on when it's in the order
    struct Overlay {
        std::wstring name;
        bool on = false;
    };
    // A private server's account: its name, its password sealed for this Windows user (DPAPI, as hex), its settings file in the
    // server's folder (`file`: vanacore.<hash of its name>.ini, or random digits when another account has that one,
    // make_account_file's). Retail's are its
    // profiles (PlayOnline does the login): a name and a settings file of its own (`file`, in VanaCore's folder: vanacore.ini,
    // vanacore.profile-<n>.ini), its PlayOnline member slot as its file has it ([client] retail.slot, "" none), and whether
    // Multi-Account starts it, its Multi Start switch ([app.autostart] lists their files)
    struct Account {
        std::wstring user, sealed, file;
        std::wstring slot;
        bool autostart = false;
    };
    // A server: Retail (always the first: id "", vanacore.ini, PlayOnline's login) or a private one, servers\<id>\ (its
    // server.ini, its accounts' settings files and the vanacore.ini they're copied from, its icon). `version`: the XI Loader version its login reports ("" Auto);
    // `own`: its own client, `folder` its FINAL FANTASY XI folder (else the retail install); `icon`: "res:NAME", a full path, or "".
    // `signin`: the website a server's own launcher signs in on (its origin, "https://host"; "" none, a name and password):
    // its accounts are signed-in sessions, the name the website shows and the session's key sealed (signin.h)
    struct Server {
        std::wstring id, name, host, version, link, icon, folder, signin;
        bool own = false;
        bool set_up = false, follow = false; // set up from its launcher's install (home_setup.cpp); follow: pointed at it again when it has moved
        std::vector<Account> accounts;
        int account = 0;
        bool multi = false; // Retail: Multi-Account picked ([app] multi=1; `account` stays the one whose settings the tabs show)
        std::uint32_t colour = 0x3E5CB3, ink = 0xFFFFFF; // its initials' tile (no icon)
        bool retail() const { return id.empty(); }
    };
    // A website sign-in, and the game login START gets with it, on a thread (shared with it): for the server `server` (its
    // id); `start`: START waits on it. Done: `key`/`name` a new session ("" none), `user`/`token` the game login ("" none),
    // `error` what went wrong; `expired`: the saved session's no longer good.
    struct SignIn {
        std::mutex mutex;
        std::atomic<bool> stop{false};
        bool done = false, start = false, expired = false, waiting = false; // waiting: on the player, in the browser
        std::wstring server, site, name, error;
        std::string key, user, token;
    };
    // A line of a release's notes: a section's heading, a bullet (its label, its text) or a line of text
    struct NewsLine {
        enum Kind { kHeading, kBullet, kText } kind = kText;
        std::wstring label, text;
    };
    // A release of VanaCore or the App on GitHub: its version, the day it was published (this PC's time), its notes
    struct Release {
        std::wstring product, version, date;
        SYSTEMTIME published{};
        std::vector<NewsLine> lines;
    };
    // The releases the Updates tab shows, asked of GitHub as the app opens (shared with its thread)
    struct News {
        enum Stage { kNotAsked, kAsking, kGot, kFailed };
        std::mutex mutex;
        Stage stage = kNotAsked;
        std::vector<Release> releases;
        std::vector<std::wstring> versions; // every published VanaCore with its VanaCoreInstaller.exe, newest first ("0.9.40")
    };
    // Whether the game files a server's launcher updates are the newest (shared with its thread, which alone has `seen`)
    struct GameUpdate {
        std::mutex mutex;
        bool busy = false;
        std::wstring overlay; // the overlay it's about
        game_update::Answer answer = game_update::Answer::Unknown;
        ULONGLONG at = 0; // when that was answered (0: not yet)
        game_update::Cache seen;
    };
    struct GameNow {
        game_update::Answer answer = game_update::Answer::Unknown;
        bool first = false; // the first look at them is under way
    };
    // Something wrong, on the Errors tab: a line, more about it, and what fixes it (a hit, kNone: nothing to press)
    struct Error {
        std::wstring title, detail;
        int fix = kNone;
        std::wstring fix_label;
    };
    // An addon or plugin of VanaCore's collection: its name (its folder's, its .dll's), its kind (ashita, windower, vanacore),
    // and whether the server's boot script loads it. A plugin a package put in plugins\vanacore is Ashita's kind, which it
    // loads as, and `vanacore`
    struct Addon {
        std::wstring name, kind;
        bool plugin = false, on = false, vanacore = false;
        int rank = 0;          // VanaCore comes with it: its place at the list's top, 1 on; 0 any other
        int bundled = -1;      // its place in bundled::list() (the App keeps it up to date), -1: not there
        bool at_start = false; // it loads by itself, unless [addons] <name>=0 (not a boot script's line)
        bool locked = false;   // always on (/vana)
        bool kept = false;     // switched off with active only on: listed still, till the list's made again (a slip can be undone)
    };
    // What From an install found in another launcher's folder
    struct Scan {
        std::wstring root, name, ffxi, host, version, xiloader, pivot_root;
        std::wstring signin; // the website its launcher signs in on (its launcher.config.json's siteOrigin), "" none
        std::vector<std::wstring> overlays;
        std::vector<std::shared_ptr<migrate::Found>> installs; // its Ashita and Windower, their addons copied after Save
        int addons = 0, plugins = 0;
        bool blank = false; // its boot script starts empty (home_setup.cpp's)
    };

    void draw_rail();
    void draw_head();
    void draw_tabs(float x, float y);
    void draw_footer();
    D2D1_RECT_F draw_picker(float left, float w, float mid, std::wstring name, int hit, bool open);
    void draw_menu();
    void draw_tip();
    void server_tile(const Server& s, const D2D1_RECT_F& r, float radius); // its icon, else its initials on its colour
    void tip(int hit, const std::wstring& text) { tips_.push_back({hit, text}); }
    void render();
    void press(int hit);
    bool play();
    bool can_play() const;
    bool launch(std::wstring& args, HANDLE* process);
    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT handle(UINT message, WPARAM wparam, LPARAM lparam);
    void mouse(UINT message, LPARAM lparam);
    void wheel(WPARAM wparam, LPARAM lparam);
    // A scroll bar down from (x, top), `h` tall, for *scroll (0..max: rows or DIPs), `share` of the list showing: drawn, and
    // its thumb dragged (or the track clicked) with the mouse
    void scroll_bar(int* scroll, int max, float share, float x, float top, float h);
    int bar_at(D2D1_POINT_2F p) const; // the scroll bar under `p` (its place in bars_), -1 none
    void drag_bar(float y);            // the dragged bar's thumb to the mouse at `y`

    // home_pages.cpp: what's installed, the settings files, the Overview and Pivot pages, and an account's Graphics
    void detect();
    void load_pivot();
    void save_pivot();
    void check_pivot();
    std::wstring ini_get(const wchar_t* section, const wchar_t* key, const wchar_t* fallback = L"") const;
    void ini_set(const wchar_t* section, const wchar_t* key, const std::wstring* value);
    std::wstring form_ini() const; // the settings file of the account or profile whose page is open
    std::wstring form_get(const wchar_t* section, const wchar_t* key, const wchar_t* fallback = L"") const;
    void form_set(const wchar_t* section, const wchar_t* key, const std::wstring* value) { set_in(form_ini(), section, key, value); }
    void set_in(const std::wstring& file, const wchar_t* section, const wchar_t* key, const std::wstring* value);
    bool write_ini(const std::wstring& file, const std::vector<ini_file::Section>& sections); // (false: said in vanacore.log)
    std::wstring pick_folder(const wchar_t* title) const;
    void locate();
    void open(const std::wstring& what, const wchar_t* args = nullptr);
    void draw_page(const D2D1_RECT_F& r);
    void page_overview(const D2D1_RECT_F& r);
    void page_graphics(const D2D1_RECT_F& r);
    void page_pivot(const D2D1_RECT_F& r);
    void info_card(const D2D1_RECT_F& r, wchar_t icon, const std::wstring& label, const std::wstring& value, const std::wstring& detail, std::uint32_t state,
                   bool path = false);
    void icon_tile(wchar_t icon, float x, float y, std::uint32_t tone);
    struct Notice;
    Notice overview_notice() const;
    bool press_page(int hit);
    std::wstring drop_value(int d) const;
    std::vector<Choice> choices(int d) const;
    void draw_field(int d, const D2D1_RECT_F& field, std::wstring shown, bool hit = true);
    std::vector<Choice> slot_choices() const;
    std::vector<Choice> region_choices() const;
    std::wstring account_region() const; // the profile form's PlayOnline: the one picked, else the first installed
    void draw_drop();
    void pick(int index);
    float t_of(int hit) const;

    // home_update.cpp: VanaCore updated where the installer put it, or installed beside the app when it isn't there (its newest
    // release's VanaCoreInstaller.exe, run silently)
    struct Update {
        enum Stage { kNone, kChecking, kCurrent, kDownloading, kInstalling, kDone, kFailed }; // (kCurrent: nothing newer)
        std::mutex mutex;
        Stage stage = kNone;
        std::wstring version, note; // the release's version, what went wrong
        std::atomic<float> progress{0};
        bool fresh = false;   // no VanaCore beside the app: installing it, not updating it
        bool applied = false; // (kDone: the head's version read again)
        bool picked = false;  // a version picked ([app] vanacore.version), not the newest: kCurrent is that one's there
    };
    // home_bundled.cpp: our own addons kept up to date (bundled.h), checked after VanaCore on the same thread
    struct Bundled {
        enum Stage { kNone, kChecking, kUnknown, kCurrent, kDownloading, kInstalling, kWaiting, kFailed }; // (kNone: off, not
        // checked; kUnknown: no answer)
        struct Item {
            Stage stage = kNone;
            std::wstring installed, version, note; // the version there ("" none), the newest, what went wrong
            float progress = 0;
        };
        std::mutex mutex;
        std::vector<Item> items = std::vector<Item>(bundled::list().size());
        Item package; // the servers' own addons (home_setup.cpp): the one being seen to, or that failed
        std::wstring package_title;
        std::set<std::wstring> not_for_retail; // (bundled.h; empty till addons.json is read)
        std::atomic<bool> busy{false};
    };
    void check_update();
    bool updates_vanacore() const; // this folder's VanaCore is the installer's, or there's none: the App keeps it up to date
    std::wstring picked_version() const; // [app] vanacore.version: "" Auto (the newest), else the version kept ("0.9.38")
    std::vector<Choice> vanacore_choices() const;
    void pick_version(const std::wstring& version);
    void start_updates(bool vanacore, bool addons = true);
    static void update_vanacore(const std::shared_ptr<Update>& state, bool fresh, const std::wstring& installed, const std::wstring& picked,
                                const std::wstring& dir, HWND window);
    static Bundled::Item update_bundled(net::Http& http, const json::Value& catalogue, const std::wstring& dir, std::size_t index, const std::function<bool(const Bundled::Item&)>& set);
    static void run_bundled(const std::shared_ptr<Bundled>& state, const std::wstring& dir, const std::vector<bool>& wanted, HWND window);
    std::set<std::wstring> loaded_addons() const; // the VanaCore addons any server's or profile's boot script loads, lower case
    std::vector<bool> wanted_addons() const; // of bundled::list(): those any server or profile loads, and VanaStore
    static constexpr float kShareBusy = 2.0f;        // a bar's share while installing: no amount, the bar a marquee
    static constexpr UINT_PTR kMarqueeTimer = 2;     // (home.cpp's kTipTimer is 1)
    static constexpr UINT kMarqueeFrame = 16;        // ms till a marquee's drawn again
    std::wstring bundled_line(float& share, bool& failed) const;
    void draw_bundled(int index, float right, float cy);
    bool press_bundled(int hit);
    bool draw_update(float x, float w, float bottom, float& mid);
    bool updating() const;
    bool up_to_date() const;
    void updated();
    void reload_version();

    // home_servers.cpp: the servers ([app.servers]: their folders in order, [app] server the one picked), their accounts,
    // the Accounts page, Add a server (the directory, another launcher's install, by hand) and Edit, and START's arguments
    void load_servers();
    // The lists as the files have them (the profiles, the servers, each one's server.ini) into `lists`: false while one can't
    // be read. refresh_servers: loaded again when another App window has changed them (true)
    bool lists_text(std::wstring& lists, unsigned long wait) const;
    bool refresh_servers();
    void lists_saved();
    void save_servers();
    void save_server(const Server& s);
    void use_server(int index);
    void use_account(int index);
    void show_settings();
    std::vector<std::wstring> settings_files(bool retail_install) const; // every server's (and Retail profile's) file
    void make_shortcut(int index);
    void write_launch(const std::wstring& file, const std::wstring& profile);
    Server& current() { return servers_[server_]; }
    const Server& current() const { return servers_[server_]; }
    std::wstring server_ini(const Server& s) const; // the settings file START uses (its account's), full path
    std::wstring account_ini(const Server& s, const Account& a) const;
    std::wstring ini_arg(const Server& s) const; // START's --ini for it
    bool make_account_file(const Server& s, Account& a, const std::wstring& from) const;
    bool recycle(const std::wstring& path) const;
    std::wstring server_dir(const Server& s) const;
    void open_add();
    void open_config();
    void close_form(bool save);
    void delete_server();
    bool form_key(UINT message, WPARAM wparam);
    bool form_ready() const;
    std::vector<Choice> version_choices() const;
    std::wstring& field_text(int field);
    void draw_text_field(int field, const D2D1_RECT_F& box, const wchar_t* hint, bool secret, bool kept = false, wchar_t icon = 0);
    void page_accounts(const D2D1_RECT_F& r);
    void page_account_form(const D2D1_RECT_F& r);
    bool form_graphics() const { return account_graphics_ && account_form_ >= 0; } // (the account being edited: its graphics showing)
    void page_directory(const D2D1_RECT_F& r);
    void page_install(const D2D1_RECT_F& r);
    void page_server_form(const D2D1_RECT_F& r);
    void scan_install(const std::wstring& root);
    void choose_icon();
    void choose_client();
    bool press_servers(int hit);
    bool server_args(std::wstring& args);
    // the website sign-in (a server with `signin`): START's login and Sign In's session got on a thread, then used here
    void start_signin(bool start);
    bool signing_in() const { return signin_ != nullptr; }
    void signin_finished();
    bool launch_signed_in(const Server& s, const std::string& user, const std::string& token);

    // home_setup.cpp: a server set up from its own launcher's install (setup.h), and its own addon kept up to date (package.h)
    struct Setup {
        int listing = 0;     // in directory::list()
        int server = -1;     // the server already there that's set up, on its Overview; -1: from Add a server
        setup::Found found;
        std::wstring launcher; // its .exe, "" when it isn't installed
        bool picked = false; // its folder was picked by hand: not followed when the launcher's moves
    };
    std::vector<std::wstring> inis_of(const Server& s) const;
    bool point_at(const Server& s, const directory::Setup& how, const setup::Found& found, bool fresh);
    void open_setup(int listing, int server = -1);
    int setup_listing() const;
    int setup_target() const;
    static std::wstring upper(std::wstring text);
    void page_setup(const D2D1_RECT_F& r);
    bool press_setup(int hit);
    void set_up_server();
    void look_again();
    void check_game(const directory::Setup& how); // its game files looked at for an update, on a thread, unless they just were
    GameNow game_now() const;
    void follow_installs();
    std::vector<int> wanted_packages(const std::set<std::wstring>& loaded) const;
    static void run_packages(const std::shared_ptr<Bundled>& state, const std::wstring& dir, const std::vector<int>& wanted, HWND window);

    // home_news.cpp: the Updates tab, the newest VanaCore and VanaCore App releases' notes (GitHub's releases), scrolled
    void fetch_news();
    bool news_today(const wchar_t* product = nullptr) const; // a release shown (of `product`'s) is today's: NEW on the tab
    void news_tabs(float x, float y);
    void page_updates(const D2D1_RECT_F& r);
    bool press_news(int hit);

    // home_addons.cpp: the Addons tab (the collection, a switch each for the server's boot script), Ashita's or Windower's
    // addons, plugins and boot script brought over (migrate.h)
    struct Migration {
        std::mutex mutex;
        std::atomic<bool> running{false};
        bool done = false, fresh = false; // (fresh: just done, the tab's counts read again)
        migrate::Kind kind = migrate::Kind::Ashita;
        std::wstring now;      // the part being copied
        std::atomic<float> progress{0};
        migrate::Result result;
    };
    std::wstring boot_name(const Server& s) const;
    static std::wstring boot_in(const std::wstring& ini); // the boot script a settings file names
    void ensure_boot(const Server& s, bool fresh, bool blank = false);
    void load_addons();
    bool ini_on(const std::wstring& name) const;
    void toggle_addon(int index);
    bool own_install(const Server& s, migrate::Kind kind, migrate::Found& found) const;
    void start_migrate(migrate::Kind kind);
    void run_migrate(std::vector<std::shared_ptr<migrate::Found>> found, const std::wstring& boot);
    void addons_head(const D2D1_RECT_F& r, float y);
    std::vector<int> found_addons() const;
    void page_addons(const D2D1_RECT_F& r);
    bool press_addons(int hit);

    // home_settings.cpp: VanaCore's Settings tab, its settings in sections and what's installed, scrolled by the wheel (the
    // view's ini_get reads vanacore.ini, its ini_set writes every server's file)
    void page_settings(const D2D1_RECT_F& r);
    bool press_settings(int hit);
    std::vector<Choice> font_choices() const;

    // home_autostart.cpp: Multi-Account, picked beside START on Retail (two profiles or more): START (n) starts every profile
    // with Multi Start on, one after another, each once, the App shut after the last. A run: the profiles (their names and
    // files as it began), the next to start, the VanaCore.exe last started till it's done (and the pol.exe there were before
    // it), when the last one began or was done with, what didn't start
    struct AutoRun {
        struct Item {
            std::wstring user, file;
        };
        std::vector<Item> queue;
        std::size_t next = 0;
        ULONGLONG gap = 0;     // ms from one's PlayOnline coming up to the next being started ([app] autostart.gap)
        bool starting = false; // inside launch()
        HANDLE process = nullptr;
        std::vector<unsigned long> before; // the pol.exe running before the one waited for was started
        ULONGLONG since = 0;
        bool waiting = false; // one started and its PlayOnline not up yet
        std::wstring failed;  // a line each
        bool running = false;
    };
    std::vector<int> auto_list() const; // Retail's profiles with Multi Start on
    bool multi() const;                 // Retail picked, and Multi-Account (it has two profiles or more)
    void pick_multi(bool on);           // Multi-Account picked, or not ([app] multi)
    bool can_auto_start() const;
    int auto_gap() const; // seconds from one's PlayOnline coming up to the next being started ([app] autostart.gap)
    static constexpr int kAutoGapUnset = 2, kAutoGapMost = 120;
    bool start_auto(); // (false: the App's shut)
    bool auto_step();
    bool auto_waiting(ULONGLONG now);
    bool draw_auto(float x, float w, float mid);
    static constexpr UINT_PTR kAutoTimer = 3; // (home.cpp's kTipTimer is 1, kMarqueeTimer 2)
    static constexpr UINT kAutoTick = 250;    // ms between looks at the VanaCore.exe last started

    // home_profiles.cpp: the Errors and Logs pages
    std::vector<Error> errors() const;
    void page_errors(const D2D1_RECT_F& r);
    bool press_logs(int hit);
    void load_logs();
    void page_logs(const D2D1_RECT_F& r);

    const VanaCoreAppHost& host_;
    std::wstring dir_, app_ini_, ini_; // the app's folder, its vanacore.ini (Retail's, and the app's own [app] keys), the picked account's file
    std::wstring game_;                // VanaCore.exe beside the app, "" when it isn't there
    std::wstring vanacore_;            // its version (VanaCore.Core.dll's ProductVersion), "" when it has none
    std::wstring error_;               // what went wrong starting it (the Errors tab says)
    AutoRun auto_;                     // Multi-Account's run
    std::shared_ptr<Update> update_ = std::make_shared<Update>(); // (shared with its threads, which may outlive the window)
    std::shared_ptr<Bundled> bundled_ = std::make_shared<Bundled>();
    std::shared_ptr<News> news_ = std::make_shared<News>();
    int news_scroll_ = 0;     // the Updates tab scrolled this many DIPs (clamped when drawn), its content's height
    float news_height_ = 0;
    bool news_app_ = false;   // its Launcher tab picked, not VanaCore's
    Install install_;
    std::wstring ffxi_date_; // FFXiMain.dll's date, "" without it
    std::wstring pivot_root_;
    bool pivot_on_ = false;
    std::vector<Overlay> overlays_;
    int pivot_scroll_ = 0;
    // what the Pivot tab's Check found, over its list till something on the tab is changed or the tab's left ("" title: nothing)
    struct PivotCheck {
        std::wstring title, text;
        std::uint32_t tone = 0;
    };
    PivotCheck pivot_check_;
    std::vector<Server> servers_; // Retail first
    std::wstring lists_;   // lists_text as servers_ was loaded or last saved
    bool unread_ = false;  // a list couldn't be read, so servers_ isn't all there is: none is saved until it's been read
    int server_ = 0, rail_scroll_ = 0, account_scroll_ = 0, dir_scroll_ = 0;
    View view_ = kServerView;
    Tab tab_ = kOverview;
    int add_tab_ = kDirectory, app_tab_ = 0;
    // the server form (Add a server, the Config tab): what it has, which server it edits (-1 a new one), where it was filled from
    Server form_;
    int editing_ = -1;
    std::wstring source_;
    std::shared_ptr<Scan> scan_, import_; // From an install: what was found; what Use These brought to the form
    std::wstring launcher_;               // the server picked's own launcher's .exe, "" when it has none here
    bool extras_overlay_ = false;         // ... its game updates are there; the version of its addon, "" when that isn't; as of the
    std::wstring extras_addon_;           // last look (look_again), with updates running or not
    bool extras_busy_ = false;
    std::wstring overlay_;                // ... where those game updates are, "" when there's no list to check them with
    std::shared_ptr<GameUpdate> game_update_ = std::make_shared<GameUpdate>();
    std::unique_ptr<Setup> setup_;        // the directory's set up page (null: the list)
    std::shared_ptr<SignIn> signin_;      // the website sign-in under way (null: none)
    // the account form: -2 shut, -1 a new account, else the account being edited; its name and password (plain, till saved)
    int account_form_ = -2;
    bool account_graphics_ = false; // the account being edited: its graphics, not its name and login
    std::wstring account_user_, account_password_;
    std::wstring account_slot_; // a Retail profile's PlayOnline member slot ("" none, "1" to "20"): [client] retail.slot
    std::wstring account_region_; // ... its [client] retail.region ("us", "eu", "jp"; "" the first installed)
    std::wstring account_otp_;  // ... and that slot's One-Time Password key as typed (plain, till saved; "" keeps the one saved)
    int field_ = -1; // the field being typed in (Field), -1 none
    std::wstring note_; // the Profiles tab's line after something was done (a shortcut made), till the tab's left
    std::vector<Log> logs_; // newest first, read again each time the tab opens
    std::wstring logs_note_; // the Logs tab's line after Package Support Files (logs_ok_: made, else what went wrong), till the tab's left
    bool logs_ok_ = false;
    int logs_scroll_ = 0;
    std::wstring mods_note_; // the Settings tab's line after Disable DAT Mods (mods_ok_: done, else what went wrong), till the tab's left
    bool mods_ok_ = false;
    int settings_scroll_ = 0; // the Settings tab scrolled this many DIPs (clamped when drawn)
    mutable std::vector<Choice> fonts_; // the addon windows' font's choices, read from the font folders once
    std::shared_ptr<Migration> migration_ = std::make_shared<Migration>(); // (shared with its thread)
    std::vector<Addon> addons_; // the Addons tab's list, read as it opens and as the server changes
    int addons_scroll_ = 0;
    std::wstring addon_find_;    // its search, as typed
    bool addons_active_ = false; // only those that load
    bool menu_ = false; // the glass bar's account pick-list is open
    int menu_scroll_ = 0; // its accounts scrolled this many rows
    int drop_ = -1, drop_scroll_ = 0; // the open drop-down (-1: none), its list scrolled this many rows
    D2D1_RECT_F drop_at_[kDrops] = {};
    HWND window_ = nullptr;
    ui::Canvas canvas_;
    ui::Hits<int> hits_;
    int hover_ = kNone, pressed_ = kNone;
    // this frame's scroll bars: what they scroll, its most, their track and thumb (in the card's DIPs); the one being dragged
    // (what it scrolls, nullptr none) and where on its thumb it was taken
    struct Bar {
        int* scroll;
        int max;
        D2D1_RECT_F hit, thumb;
        float top, h;
    };
    std::vector<Bar> bars_;
    int* dragging_ = nullptr;
    float grab_ = 0;
    std::vector<std::pair<int, std::wstring>> tips_; // this frame's tooltips, by control
    bool tip_up_ = false;                            // the hovered control's tooltip shows (after kTipDelay still)
    bool tracking_ = false;
};

} // namespace vcapp
