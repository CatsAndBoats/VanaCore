#pragma once
// The addons the App keeps up to date: CatsEyeXI's own for VanaCore (CatsAndBoats/cexi-addons, addons\vanacore\). That
// repository's addons.json names each one's version and its manifests\<id>.json each one's files, with a size and hash each;
// the App reads both as plain files (raw.githubusercontent.com, not GitHub's API), downloads the files that differ, and swaps
// the new version in as it opens (home_bundled.cpp). Another addon is another line in bundled.cpp's list.

#include <cstddef>
#include <set>
#include <string>
#include <vector>

namespace vcapp::json {
struct Value;
}

namespace vcapp::bundled {

struct Addon {
    const wchar_t *name, *title; // its folder (addons\vanacore\<name>) and its name
    bool always;                 // VanaCore comes with it: put there when it isn't, and kept up to date whether it's on or not
};
const std::vector<Addon>& list();

struct File {
    std::string path, hash; // under the addon's folder ("fonts/a.ttf"), the first 6 hex digits of its SHA-1
    std::size_t size = 0;
};
struct Release {
    std::wstring version, manifest, base; // the newest, its file list's address, its files' folder's
    std::vector<File> files;
};
extern const wchar_t* const kCatalogue; // addons.json's address
// The addon's version and addresses from addons.json; false when it isn't there
bool find_release(const json::Value& catalogue, const Addon& addon, Release& out);
// The addons addons.json flags as not working on retail ("no_retail"), any framework's: "vanacore\<name>", "ashita\<name>",
// a plugin "plugin\<name>", in lower case
std::set<std::wstring> not_for_retail(const json::Value& catalogue);
// Its files from its manifest; false when one of them isn't a file an addon may have
bool read_manifest(const json::Value& manifest, const Addon& addon, Release& out);
std::wstring address(const Release& release, const File& file);
bool matches(const File& file, const std::string& data); // the file's size and hash

// -1, 0, 1: versions of numbers and dots ("0.3.10" after "0.3.9"; a part that isn't there is 0)
int compare(const std::wstring& a, const std::wstring& b);

// The version in VanaCore's folder `dir` (its main file's addon.version; "0" without one), "" when it isn't there
std::wstring installed(const std::wstring& dir, const Addon& addon);

// Its folder is a link (a developer's, to their working copy): left alone
bool linked(const std::wstring& dir, const Addon& addon);

// A new version made ready under cache\bundled\<name>, then put in the addon's place:
// stage: the files the one there has already, copied; `missing`, those to download
bool stage(const std::wstring& dir, const Addon& addon, const Release& release, std::vector<File>& missing, std::wstring& why);
// put: a downloaded one
bool put(const std::wstring& dir, const Addon& addon, const File& file, const std::string& data, std::wstring& why);
// install: swapped in, with the files the player added to the old folder, which is kept in backups\addons\. False, with
// `why`, and the addon as it was, when it can't be.
bool install(const std::wstring& dir, const Addon& addon, const Release& release, std::wstring& why);
// discard: not going ahead
void discard(const std::wstring& dir, const Addon& addon);

} // namespace vcapp::bundled
