// Our own addons (bundled.h) kept up to date as the app opens, after VanaCore itself (home_update.cpp) and the same way,
// nothing to press: those a server or profile loads, and VanaStore, which VanaCore comes with. The glass bar says "Checking for
// updates", a newer version's changed files are downloaded (a bar), checked and put in addons\vanacore\, and the profile and
// START come back. Switching one on checks it too. Unlike VanaCore, wherever VanaCore.exe is beside the app (a zip's too). Each
// one's version and how it went are on its row of the Addons tab. Nothing here stops the player: anything that fails leaves the
// addon as it was and gives START back, with a line.

#include "home.h"

#include <cstring>

#include "bundled.h"
#include "net.h"
#include "version.h"
#include "../exe/json.h"

namespace vcapp {

namespace {

constexpr std::size_t kMostList = 4u << 20; // (addons.json, a manifest)
constexpr std::uint32_t kVersionColour = 0xF3DE9C; // the head's light yellow

bool exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

} // namespace

// One addon, on the updates' thread: its version in addons.json, then (a newer one) the files that differ. `set` takes each
// stage; false: the app's closed.
Home::Bundled::Item Home::update_bundled(net::Http& http, const json::Value& catalogue, const std::wstring& dir, std::size_t index,
                                         const std::function<bool(const Bundled::Item&)>& set)
{
    const bundled::Addon& addon = bundled::list()[index];
    Bundled::Item item;
    item.installed = bundled::installed(dir, addon);
    const auto done = [&](Bundled::Stage stage, const std::wstring& note = {}) {
        item.stage = stage;
        item.note = note;
        return item;
    };
    bundled::Release release;
    if (!bundled::find_release(catalogue, addon, release))
        return done(Bundled::kUnknown, L"Couldn't check for a newer version"); // (offline, GitHub down)
    item.version = release.version;
    if (!item.installed.empty() && bundled::compare(release.version, item.installed) <= 0)
        return done(Bundled::kCurrent);
    if (vanacore_in_use(dir))
        return done(Bundled::kWaiting, release.version + L" is out: close the game and check again");
    item.stage = Bundled::kDownloading;
    set(item);
    const std::wstring name = std::wstring(addon.title) + L" " + release.version;
    const auto failed = [&](const std::wstring& note) {
        bundled::discard(dir, addon);
        return done(Bundled::kFailed, note);
    };
    std::string body;
    json::Value manifest;
    if (!http.get(release.manifest, L"*/*", kMostList, body, nullptr) || !json::parse(body, manifest) ||
        !bundled::read_manifest(manifest, addon, release))
        return failed(L"Couldn't download " + name);
    std::vector<bundled::File> missing;
    std::wstring why;
    if (!bundled::stage(dir, addon, release, missing, why))
        return failed(L"Couldn't install " + name + L": " + why);
    std::size_t total = 0, before = 0;
    for (const bundled::File& file : missing)
        total += file.size;
    int shown = 0;
    for (const bundled::File& file : missing) {
        const bool got = http.get(bundled::address(release, file), L"*/*", file.size, body, [&](std::size_t at, std::size_t) {
            const int percent = static_cast<int>(static_cast<double>(before + at) * 100 / static_cast<double>(total));
            if (percent == shown)
                return true;
            shown = percent;
            item.progress = static_cast<float>(percent) / 100.0f;
            return set(item);
        });
        if (!got || !bundled::matches(file, body)) // (a moment after a release GitHub may still hand out an old file)
            return failed(L"Couldn't download " + name);
        if (!bundled::put(dir, addon, file, body, why))
            return failed(L"Couldn't install " + name + L": " + why);
        before += file.size;
    }
    item.stage = Bundled::kInstalling;
    set(item);
    if (!bundled::install(dir, addon, release, why))
        return failed(L"Couldn't install " + name + L": " + why);
    item.installed = release.version;
    return done(Bundled::kCurrent);
}

// The `wanted` ones in turn (the updates' thread, after VanaCore's own; `state` is busy already), the rest's versions read
void Home::run_bundled(const std::shared_ptr<Bundled>& state, const std::wstring& dir, const std::vector<bool>& wanted, HWND window)
{
    if (exists(dir + L"\\VanaCore.exe")) {
        const auto& list = bundled::list();
        const auto set_item = [&](std::size_t i, const Bundled::Item& item) {
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                state->items[i] = item;
            }
            PostMessageW(window, ui::kRedraw, 0, 0);
            return IsWindow(window) != FALSE;
        };
        std::vector<std::size_t> checked;
        for (std::size_t i = 0; i < list.size(); ++i) {
            Bundled::Item item;
            item.installed = bundled::installed(dir, list[i]);
            if (wanted[i] && (list[i].always || !item.installed.empty()) && !bundled::linked(dir, list[i])) {
                item.stage = Bundled::kChecking;
                checked.push_back(i);
            }
            set_item(i, item);
        }
        const char* const version = VCAPP_DLL_VERSION_STR;
        net::Http http((L"VanaCoreApp/" + std::wstring(version, version + std::strlen(version))).c_str());
        std::string body;
        json::Value catalogue;
        if (http.get(bundled::kCatalogue, L"*/*", kMostList, body, nullptr) && json::parse(body, catalogue)) {
            std::lock_guard<std::mutex> lock(state->mutex);
            state->not_for_retail = bundled::not_for_retail(catalogue);
        } else {
            catalogue = {};
        }
        for (const std::size_t i : checked)
            set_item(i, update_bundled(http, catalogue, dir, i, [&](const Bundled::Item& item) { return set_item(i, item); }));
    }
    state->busy = false;
    PostMessageW(window, ui::kRedraw, 0, 0);
}

// The glass bar's line for them: what's being done, its bar's share (-1: no bar; kShareBusy: installing), or the first that
// failed (`failed`)
std::wstring Home::bundled_line(float& share, bool& failed) const
{
    share = -1;
    failed = false;
    const bool busy = bundled_->busy;
    std::lock_guard<std::mutex> lock(bundled_->mutex);
    if (busy && bundled_->package.stage == Bundled::kDownloading)
        return L"Downloading " + bundled_->package_title + L"\x2026";
    if (!busy && bundled_->package.stage == Bundled::kFailed) {
        failed = true;
        return bundled_->package.note;
    }
    for (std::size_t i = 0; i < bundled_->items.size(); ++i) {
        const Bundled::Item& item = bundled_->items[i];
        const bool downloading = item.stage == Bundled::kDownloading;
        if (busy && (downloading || item.stage == Bundled::kInstalling)) {
            share = downloading ? item.progress : kShareBusy;
            return (downloading ? L"Downloading " : L"Installing ") + std::wstring(bundled::list()[i].title) + L" " + item.version + L"\x2026";
        }
        if (!busy && item.stage == Bundled::kFailed) {
            failed = true;
            return item.note;
        }
    }
    return busy ? L"Checking for updates\x2026" : L"";
}

// One's version and status at the right of its row on the Addons tab (off: the version only): one that isn't up to date can be
// pressed to check again
void Home::draw_bundled(int index, float right, float cy)
{
    Bundled::Item item;
    {
        std::lock_guard<std::mutex> lock(bundled_->mutex);
        item = bundled_->items[static_cast<std::size_t>(index)];
    }
    const std::wstring version = item.installed.empty() || item.installed == L"0" ? L"" : L"v" + item.installed;
    if (item.stage == Bundled::kNone && !bundled::list()[static_cast<std::size_t>(index)].always) {
        canvas_.text(version, ui::Font::Small, right - canvas_.text_width(version, ui::Font::Small), cy, ui::rgb(kVersionColour));
        return;
    }
    std::wstring state = item.installed.empty() ? L"NOT INSTALLED" : L"INSTALLED";
    std::uint32_t tone = ui::pal::dim;
    switch (item.stage) {
    case Bundled::kChecking:
        state = L"CHECKING";
        break;
    case Bundled::kUnknown:
        state = item.installed.empty() ? L"COULDN'T DOWNLOAD" : L"COULDN'T CHECK", tone = ui::pal::amber;
        break;
    case Bundled::kDownloading:
        state = L"DOWNLOADING " + std::to_wstring(static_cast<int>(item.progress * 100 + 0.5f)) + L"%", tone = ui::pal::accent2;
        break;
    case Bundled::kInstalling:
        state = L"INSTALLING", tone = ui::pal::accent2;
        break;
    case Bundled::kCurrent:
        state = L"UP TO DATE", tone = ui::pal::teal;
        break;
    case Bundled::kWaiting:
        state = L"UPDATE WAITING", tone = ui::pal::amber;
        break;
    case Bundled::kFailed:
        state = L"FAILED", tone = ui::pal::rose;
        break;
    default:
        break;
    }
    const float w = canvas_.text_width(state, ui::Font::Label) + 16, x = right - w;
    const bool again = (item.stage == Bundled::kUnknown || item.stage == Bundled::kWaiting || item.stage == Bundled::kFailed) && !updating();
    canvas_.fill(x, cy - 9, w, 18, 9, ui::rgb(tone, again && hover_ == kBundledCheck ? 0.34f : 0.18f));
    canvas_.outline(x, cy - 9, w, 18, 9, ui::rgb(tone, 0.6f));
    canvas_.text_centred(state, ui::Font::Label, x + w / 2, cy, ui::rgb(tone));
    if (again) {
        hits_.add(kBundledCheck, D2D1::RectF(x, cy - 12, right, cy + 12));
        tip(kBundledCheck, item.note + L": click to check again");
    }
    canvas_.text(version, ui::Font::Small, x - 10 - canvas_.text_width(version, ui::Font::Small), cy, ui::rgb(kVersionColour));
}

bool Home::press_bundled(int hit)
{
    if (hit != kBundledCheck || updating() || game_.empty())
        return false;
    start_updates(false);
    return true;
}

} // namespace vcapp
