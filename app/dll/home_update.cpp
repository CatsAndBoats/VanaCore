// VanaCore kept up to date where VanaCoreInstaller.exe put it (its unins000.dat beside the app; a zip's VanaCore is left
// alone), as the app opens, nothing to press: the glass bar says "Checking for updates" in place of the profile and START; a
// newer published release than the installed VanaCore.Core.dll has its VanaCoreInstaller.exe downloaded (a bar), checked
// (signed, by whoever signed this app) and run silently over this folder (the player's settings, profiles and boot.txt kept,
// as any install over an install), then the profile and START come back with the new version in the head.
//
// No VanaCore.exe beside the app at all (the app on its own, a developer's build): the newest release installed into the
// app's folder the same way ("Getting VanaCore"), which is then the installer's and kept up to date as above.
//
// A version picked in Settings ([app] vanacore.version, "" Auto) is kept in place of the newest: its release's installer is run
// whenever the installed VanaCore isn't that version, older or newer, as the app opens and straight after the pick. Every
// release since 0.9.10 has one. The installer adds and overwrites, never deletes, so a newer version's own new files stay.
//
// The installer replaces VanaCoreApp.exe and .dll too, which this app has open: they're moved aside first (VanaCoreApp.exe.old,
// VanaCoreApp.dll.old: Windows lets a running file be renamed, not written), so it never has to close the app; the new ones
// run from the next start. An unsigned app (a developer's build), or one newer than the installer carries, keeps its own:
// they go back over the installer's. Nothing
// here stops the player: anything that fails gives the profile and START back, with a line.

#include "home.h"

#include <shellapi.h>

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <memory>
#include <thread>
#include <vector>

#include "net.h"
#include "version.h"
#include "../../src/core/folders_make.h" // (a fresh install's addon and plugin folders, as home.cpp makes them)
#include "../../src/shared/vanacore/log_file.hpp" // (logs\vanacore.log, as VanaCore.exe and the game write it)

namespace vcapp {

namespace {

constexpr wchar_t kLatest[] = L"https://api.github.com/repos/" VCAPP_GITHUB_REPO L"/releases/latest";
constexpr wchar_t kTag[] = L"https://api.github.com/repos/" VCAPP_GITHUB_REPO L"/releases/tags/v"; // + the version picked
constexpr char kSetup[] = "VanaCoreInstaller.exe";
constexpr std::size_t kMostJson = 4u << 20, kMostSetup = 512u << 20;
constexpr std::uint32_t kUpdateColour = 0xF3DE9C; // the bar's line: the head's light yellow
constexpr DWORD kMostInstall = 5 * 60 * 1000;     // ms the installer has

const wchar_t* agent()
{
    return L"VanaCoreApp/" L"" VCAPP_DLL_VERSION_STR;
}

// "0.9.11" (a leading v allowed) into its three numbers; false when it isn't one
bool parse(const std::wstring& text, unsigned (&v)[3])
{
    std::size_t at = !text.empty() && (text[0] == L'v' || text[0] == L'V') ? 1 : 0;
    for (int i = 0; i < 3; ++i) {
        if (at >= text.size() || !iswdigit(text[at]))
            return false;
        v[i] = 0;
        while (at < text.size() && iswdigit(text[at]))
            v[i] = v[i] * 10 + static_cast<unsigned>(text[at++] - L'0');
        if (i < 2 && (at >= text.size() || text[at++] != L'.'))
            return false;
    }
    return true;
}

bool parse_ok(const std::wstring& text)
{
    unsigned v[3] = {};
    return parse(text, v);
}

// both versions, and the same one
bool same_version(const std::wstring& a, const std::wstring& b)
{
    unsigned x[3] = {}, y[3] = {};
    return parse(a, x) && parse(b, y) && x[0] == y[0] && x[1] == y[1] && x[2] == y[2];
}

// A JSON string's value after `"key":` from `from` on, "" when there's none; `end` where it stopped
std::string json_string(const std::string& body, const char* key, std::size_t from, std::size_t* end = nullptr)
{
    const std::string quoted = std::string("\"") + key + "\"";
    std::size_t at = body.find(quoted, from);
    if (at == std::string::npos)
        return {};
    at = body.find_first_not_of(" \t\r\n:", at + quoted.size());
    if (at == std::string::npos || body[at] != '"')
        return {};
    std::string value;
    for (++at; at < body.size() && body[at] != '"'; ++at) {
        if (body[at] == '\\' && at + 1 < body.size())
            ++at;
        value += body[at];
    }
    if (end != nullptr)
        *end = at;
    return value;
}

bool exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// The installer's log, kept beside it (VanaCoreInstaller-<version>.log in %TEMP%\VanaCore, the installer deleted after)
std::wstring setup_log(const std::wstring& setup)
{
    return setup.substr(0, setup.size() - 4) + L".log"; // (".exe" to ".log")
}

// A line in <dir>\logs\vanacore.log, the one VanaCore.exe and the game write (appended to, as they do)
void log_line(const std::wstring& dir, const std::wstring& message)
{
    vanacore::LogFile file;
    file.open(dir);
    file.write(L"VanaCore App: " + message);
    file.close();
}

// What the installer's exit code means (Inno Setup's codes; -1 is run_setup's own)
const wchar_t* setup_code(long code)
{
    switch (code) {
    case -1: return L"it couldn't be started, or took over 5 minutes";
    case 1: return L"it couldn't start up";
    case 2: return L"cancelled before installing";
    case 3: return L"a fatal error getting ready to install";
    case 4: return L"a fatal error while installing";
    case 5: return L"stopped partway: a file it couldn't write (in use, or no permission)";
    case 6: return L"it was ended by another program";
    case 7: case 8: return L"it found it couldn't install here";
    default: return L"unknown";
    }
}

// The lines of a failed install's log that say why: the file it was on when it went wrong, then the error, exception,
// failed and abort lines (Inno's own time in front of each cut: vanacore.log's is enough). None when there's no log.
std::vector<std::wstring> setup_failure(const std::wstring& log)
{
    constexpr std::size_t kMostLines = 12;
    std::vector<std::wstring> out;
    const HANDLE h = CreateFileW(log.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return out;
    std::string data;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart < (4 << 20)) {
        data.resize(static_cast<std::size_t>(size.QuadPart));
        DWORD got = 0;
        if (!ReadFile(h, data.data(), static_cast<DWORD>(data.size()), &got, nullptr))
            got = 0;
        data.resize(got);
    }
    CloseHandle(h);
    if (data.compare(0, 3, "\xEF\xBB\xBF") == 0)
        data.erase(0, 3);
    std::wstring file; // (the last "Dest filename:" seen)
    bool named = false;
    for (std::size_t at = 0; at < data.size() && out.size() < kMostLines;) {
        std::size_t end = data.find('\n', at);
        if (end == std::string::npos)
            end = data.size();
        std::wstring line = net::wide(data.substr(at, end - at));
        at = end + 1;
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' '))
            line.pop_back();
        if (line.size() > 26 && line[4] == L'-' && line[13] == L':') { // ("2026-12-09 10:00:00.123   ")
            const std::size_t text = line.find_first_not_of(L' ', 23);
            line = text == std::wstring::npos ? std::wstring() : line.substr(text);
        }
        if (line.compare(0, 14, L"Dest filename:") == 0) {
            const std::size_t name = line.find_first_not_of(L' ', 14);
            file = name == std::wstring::npos ? std::wstring() : line.substr(name);
            continue;
        }
        std::wstring lower = line;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::towlower);
        if (lower.find(L"error") == std::wstring::npos && lower.find(L"exception") == std::wstring::npos &&
            lower.find(L"failed") == std::wstring::npos && lower.find(L"abort") == std::wstring::npos)
            continue;
        if (!named && !file.empty())
            out.push_back(L"on the file " + file);
        named = true;
        out.push_back(line);
    }
    return out;
}

// `setup` run silently over `dir` and waited for: its exit code (0: installed), -1 when it couldn't be run. It writes
// setup_log(setup): a failed install's file and Windows error are in it
long run_setup(const std::wstring& setup, const std::wstring& dir)
{
    const std::wstring log = setup_log(setup);
    const std::wstring args =
        L"/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /NOCLOSEAPPLICATIONS \"/DIR=" + dir + L"\" \"/LOG=" + log + L"\"";
    SHELLEXECUTEINFOW info{sizeof info};
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    info.lpFile = setup.c_str();
    info.lpParameters = args.c_str();
    info.nShow = SW_HIDE;
    if (!ShellExecuteExW(&info) || info.hProcess == nullptr)
        return -1;
    DWORD code = static_cast<DWORD>(-1);
    if (WaitForSingleObject(info.hProcess, kMostInstall) != WAIT_OBJECT_0 || !GetExitCodeProcess(info.hProcess, &code))
        code = static_cast<DWORD>(-1);
    CloseHandle(info.hProcess);
    return static_cast<long>(code);
}

} // namespace

bool version_newer(const std::wstring& a, const std::wstring& b)
{
    unsigned x[3] = {}, y[3] = {};
    if (!parse(a, x) || !parse(b, y))
        return false;
    for (int i = 0; i < 3; ++i)
        if (x[i] != y[i])
            return x[i] > y[i];
    return false;
}

// This folder's VanaCore in use (its VanaCore.exe running, or VanaCore.Core.dll in a game): the files the update replaces.
// Another install's game (a developer's build) doesn't count. Opened for writing (nothing's written): a program or DLL
// that's only loaded has no handle open on it, so reading it alone is never refused, and the installer's delete is
// (LuaCore.dll, error 5, in a PlayOnline left running).
bool vanacore_in_use(const std::wstring& dir)
{
    for (const wchar_t* f : {L"\\VanaCore.exe", L"\\VanaCore.Core.dll", L"\\LuaCore.dll"}) {
        const HANDLE h = CreateFileW((dir + f).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
        else if (GetLastError() == ERROR_SHARING_VIOLATION)
            return true;
    }
    return false;
}

// VanaCore's update when this folder is the installer's or has no VanaCore (else it's left alone), then the bundled addons'
void Home::check_update()
{
    // last update's moved-aside exe (the DLL's .old stays: VanaCoreApp.exe goes back to it when a new DLL won't load)
    DeleteFileW((dir_ + L"\\VanaCoreApp.exe.old").c_str());
    start_updates(updates_vanacore());
}

bool Home::updates_vanacore() const
{
    return game_.empty() || (!vanacore_.empty() && exists(dir_ + L"\\unins000.dat"));
}

std::wstring Home::picked_version() const
{
    std::wstring v = ini_get(L"app", L"vanacore.version");
    v.erase(0, v.find_first_not_of(L" \tvV"));
    v.erase(v.find_last_not_of(L" \t") + 1);
    return _wcsicmp(v.c_str(), L"auto") == 0 ? std::wstring() : v;
}

// Auto (the newest named once it's known), then every VanaCore with an installer, newest first, the installed one marked
std::vector<Home::Choice> Home::vanacore_choices() const
{
    std::vector<std::wstring> versions;
    News::Stage stage;
    {
        std::lock_guard<std::mutex> lock(news_->mutex);
        versions = news_->versions;
        stage = news_->stage;
    }
    std::vector<Choice> out{{L"", versions.empty() ? L"Auto" : L"Auto (newest: v" + versions.front() + L")"}};
    if (versions.empty()) {
        out.push_back({L"", stage == News::kFailed ? L"Couldn't get the versions from GitHub" : L"Getting the versions\x2026", false, true});
    } else {
        out.push_back({L"", L"", true});
        for (const std::wstring& v : versions)
            out.push_back({v, L"v" + v + (same_version(v, vanacore_) ? L" (installed)" : L"")});
    }
    const std::wstring now = picked_version();
    if (!now.empty() && std::none_of(versions.begin(), versions.end(), [&](const std::wstring& v) { return _wcsicmp(v.c_str(), now.c_str()) == 0; }))
        out.push_back({now, L"v" + now});
    return out;
}

// A version picked (or Auto): written to the App's vanacore.ini, and installed now unless VanaCore's being updated already
// (then as the app next opens)
void Home::pick_version(const std::wstring& version)
{
    if (_wcsicmp(version.c_str(), picked_version().c_str()) == 0)
        return;
    ini_set(L"app", L"vanacore.version", version.empty() ? nullptr : &version);
    bool busy;
    {
        std::lock_guard<std::mutex> lock(update_->mutex);
        busy = update_->stage == Update::kChecking || update_->stage == Update::kDownloading || update_->stage == Update::kInstalling;
    }
    if (updates_vanacore() && !busy)
        start_updates(true, false);
}

// Both in the background, one after the other (`vanacore` false: the bundled addons only; `addons` false: VanaCore only)
void Home::start_updates(bool vanacore, bool addons)
{
    if (addons)
        bundled_->busy = true;
    const std::wstring picked = picked_version();
    if (vanacore) {
        std::lock_guard<std::mutex> lock(update_->mutex);
        update_->stage = Update::kChecking;
        update_->fresh = game_.empty();
        update_->note.clear();
        update_->applied = false;
        update_->picked = !picked.empty();
    }
    std::thread([vanacore, addons, picked, wanted = wanted_addons(), packages = wanted_packages(loaded_addons()), update = update_, bundled = bundled_, installed = vanacore_, dir = dir_, window = window_] {
        if (vanacore)
            update_vanacore(update, update->fresh, installed, picked, dir, window);
        if (addons) {
            run_packages(bundled, dir, packages, window);
            run_bundled(bundled, dir, wanted, window);
        }
    }).detach();
}

// The whole update of VanaCore (the updates' thread): to the newest, or to the version `picked` ("" Auto)
void Home::update_vanacore(const std::shared_ptr<Update>& state, bool fresh, const std::wstring& installed, const std::wstring& picked,
                           const std::wstring& dir, HWND window)
{
    const auto set = [&](Update::Stage stage, const std::wstring& note = {}, const std::wstring& version = {}) {
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->stage = stage;
            state->note = note;
            if (!version.empty())
                state->version = version;
        }
        if (stage == Update::kFailed) // (the player's line, in vanacore.log too)
            log_line(dir, note);
        PostMessageW(window, ui::kRedraw, 0, 0);
    };
    net::Http http(agent());
    std::string body;
    if (!http.get(picked.empty() ? std::wstring(kLatest) : kTag + picked, L"application/vnd.github+json", kMostJson, body, nullptr))
        return set(Update::kNone); // (offline, GitHub down, a version picked that isn't there any more: nothing said)
    const std::wstring tag = net::wide(json_string(body, "tag_name", 0));
    if (!parse_ok(tag))
        return set(Update::kNone);
    // (the newest only when it's newer; a version picked whenever it isn't the one there)
    if (!fresh && (picked.empty() ? !version_newer(tag, installed) : same_version(tag, installed)))
        return set(Update::kCurrent);
    std::wstring url;
    for (std::size_t at = 0;;) {
        const std::string u = json_string(body, "browser_download_url", at, &at);
        if (u.empty())
            break;
        if (u.size() > sizeof kSetup && u.compare(u.size() - (sizeof kSetup - 1), std::string::npos, kSetup) == 0 &&
            u[u.size() - sizeof kSetup] == '/')
            url = net::wide(u);
    }
    if (url.empty())
        return set(Update::kNone); // (a release without its installer yet: next start)
    const std::wstring version = tag.substr(tag[0] == L'v' ? 1 : 0);
    if (vanacore_in_use(dir))
        return set(Update::kFailed, picked.empty() ? L"VanaCore " + version + L" is out: close the game and open this again to update"
                                                   : L"VanaCore " + version + L" is picked: close the game and open this again to change to it");
    set(Update::kDownloading, {}, version);
    std::string data;
    int shown = -1;
    const bool got = http.get(url, L"application/octet-stream", kMostSetup, data, [&](std::size_t done, std::size_t total) {
        const int percent = total > 0 ? static_cast<int>(done * 100 / total) : 0;
        if (percent != shown) {
            shown = percent;
            state->progress = static_cast<float>(percent) / 100.0f;
            PostMessageW(window, ui::kRedraw, 0, 0);
        }
        return IsWindow(window) != FALSE; // (the app closed: stop)
    });
    if (!got)
        return set(Update::kFailed, L"Couldn't download VanaCore " + version);
    set(Update::kInstalling); // (saved and its signature checked first: the marquee for that too, not a bar short of full)
    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring folder = std::wstring(temp) + L"VanaCore", setup = folder + L"\\VanaCoreInstaller-" + version + L".exe";
    CreateDirectoryW(folder.c_str(), nullptr);
    if (!net::write_file(setup, data))
        return set(Update::kFailed, L"Couldn't save VanaCore " + version + L"'s installer");
    data.clear();
    data.shrink_to_fit();
    // signed, and by whoever signed this app (an unsigned app, a developer's: any valid signature)
    const std::wstring mine = net::signer_of(dir + L"\\VanaCoreApp.exe");
    if (!net::signature_valid(setup) || (!mine.empty() && net::signer_of(setup) != mine)) {
        DeleteFileW(setup.c_str());
        return set(Update::kFailed, L"VanaCore " + version + L"'s installer isn't signed as it should be");
    }
    // this app's own files moved aside for the installer's (back again when it fails and left none)
    static const wchar_t* const kOwn[] = {L"\\VanaCoreApp.exe", L"\\VanaCoreApp.dll"};
    for (const wchar_t* f : kOwn)
        MoveFileExW((dir + f).c_str(), (dir + f + L".old").c_str(), MOVEFILE_REPLACE_EXISTING);
    const long code = run_setup(setup, dir);
    // the two back over the installer's when this app is newer than the one it carries (an older version picked brings the
    // App of its day), and always for an unsigned app, a developer's build
    const bool keep_own = mine.empty() || version_newer(product_version(dir + L"\\VanaCoreApp.dll.old"), product_version(dir + L"\\VanaCoreApp.dll"));
    for (const wchar_t* f : kOwn)
        if (keep_own || !exists(dir + f))
            MoveFileExW((dir + f + L".old").c_str(), (dir + f).c_str(), MOVEFILE_REPLACE_EXISTING);
    DeleteFileW(setup.c_str());
    if (code != 0) {
        set(Update::kFailed, L"Couldn't install VanaCore " + version + L" (" + std::to_wstring(code) + L")");
        log_line(dir, L"the installer stopped with code " + std::to_wstring(code) + L": " + setup_code(code) + L". Its log: " +
                          setup_log(setup));
        for (const std::wstring& line : setup_failure(setup_log(setup)))
            log_line(dir, L"  installer: " + line);
        return;
    }
    set(Update::kDone);
}

// The update's line and bar in the glass bar while it runs (true: the footer's account and START hidden); after it, a line
// under them only when it failed (done: the head's UP TO DATE pill), at the glass's `bottom`, `mid` moved up to make room
bool Home::draw_update(float x, float w, float bottom, float& mid)
{
    const float cx = x + w / 2; // (the glass bar's middle: right of the server rail)
    std::wstring line;
    Update::Stage stage;
    {
        std::lock_guard<std::mutex> lock(update_->mutex);
        stage = update_->stage;
        line = stage == Update::kChecking      ? (update_->fresh ? L"Getting VanaCore\x2026" : L"Checking for updates\x2026")
               : stage == Update::kDownloading ? L"Downloading VanaCore " + update_->version + L"\x2026"
               : stage == Update::kInstalling  ? L"Installing VanaCore " + update_->version + L"\x2026"
                                               : update_->note;
    }
    bool busy = stage == Update::kChecking || stage == Update::kDownloading || stage == Update::kInstalling;
    bool failed = stage == Update::kFailed;
    float share = stage == Update::kDownloading ? update_->progress.load() : stage == Update::kInstalling ? kShareBusy : -1.0f;
    if (!busy) { // (VanaCore's done: the bundled addons)
        bool addon_failed = false;
        busy = bundled_->busy;
        const std::wstring addons = bundled_line(share, addon_failed);
        if (busy || (line.empty() && addon_failed))
            line = addons, failed = addon_failed;
    }
    if (busy) {
        constexpr float bw = 300;
        const bool bar = share >= 0; // (the download's share; a marquee while it installs)
        canvas_.text_centred(line, ui::Font::Body, cx, bar ? mid - 10 : mid, ui::rgb(ui::pal::white));
        if (share >= kShareBusy) {
            canvas_.marquee(cx - bw / 2, mid + 10, bw);
            SetTimer(window_, kMarqueeTimer, kMarqueeFrame, nullptr); // (drawn again then: home.cpp's WM_TIMER)
        } else if (bar) {
            canvas_.bar(cx - bw / 2, mid + 10, bw, share);
        }
        return true;
    }
    if (!line.empty()) {
        mid -= 8;
        canvas_.text_centred(line, ui::Font::Small, cx, bottom - 11, ui::rgb(failed ? ui::pal::rose : kUpdateColour));
    }
    return false;
}

bool Home::up_to_date() const
{
    std::lock_guard<std::mutex> lock(update_->mutex);
    return update_->stage == Update::kCurrent || update_->stage == Update::kDone;
}

bool Home::updating() const
{
    if (bundled_->busy)
        return true;
    std::lock_guard<std::mutex> lock(update_->mutex);
    return update_->stage == Update::kChecking || update_->stage == Update::kDownloading || update_->stage == Update::kInstalling;
}

// After an update: the head's version read again from the new VanaCore.Core.dll; after a fresh install, START's VanaCore.exe
// and the addon and plugin folders too
void Home::updated()
{
    bool fresh = false;
    {
        std::lock_guard<std::mutex> lock(update_->mutex);
        if (update_->stage != Update::kDone || update_->applied)
            return;
        update_->applied = true;
        fresh = update_->fresh;
    }
    reload_version();
    if (fresh && exists(dir_ + L"\\VanaCore.exe")) {
        game_ = dir_ + L"\\VanaCore.exe";
        vanacore::folders::make(dir_, [](const std::wstring&) {});
        vanacore::folders::make_pivot(dir_, ini_);
    }
}

} // namespace vcapp
