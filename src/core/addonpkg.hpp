#pragma once

#include <cstdint>
#include <string>
#include <string_view>

// Addon packages: a .vcaddon file is a zip holding addon.json (the manifest) and one addon's folder, <name>\, with
// <name>\<name>.lua in it, or one plugin's, with <name>\<name>.dll in it (below). A player opens one (a double-click, /vana > Addons > Install from file, or a file dropped in
// <VanaCore>\addons\install\) and is asked, with what the manifest says and where the file came from, whether to install
// it; only then is anything written, into <VanaCore>\addons\vanacore\<name>\ and nowhere else.
//
// Where it goes, in this order: an addon.json makes it a VanaCore addon, in addons\vanacore, whatever a catalog lists it as;
// a plugin.json of kind "vanacore" makes it a VanaCore plugin, in plugins\vanacore; a package that says neither goes by what
// it holds (a plugin's DLL) or by the framework the catalog gives (Options).
//
// What a package may do: install an addon, over the one of its name if that's there, whatever put it there (a package,
// the launcher, a copy by hand): the old folder is kept in <VanaCore>\backups\addons\, and what it had that the package
// hasn't is copied into the new one. Never VanaCore's own addons or CatsEyeXI's required one. Every entry is checked
// before any is written (zip-slip, absolute paths, Windows' reserved names, symlinks, the file types addons ship, 32 MB a
// file, 256 MB in all, 5000 files). The format is in tools\vcaddon\README.md.
//
// A plugin's package: its manifest is plugin.json in place of addon.json (the same fields), or addon.json says "kind":
// "plugin", or says no kind (or there's no manifest) and the folder has <name>.dll and no <name>.lua.
// Whose plugin it is comes from the DLL itself, by what it exports (what the plugin hosts ask a DLL for: Ashita's
// expCreatePlugin and expGetInterfaceVersion, Windower's CreateInstance and GetInterfaceVersion), read from the file's
// bytes: nothing is loaded. <name>.dll goes to <VanaCore>\plugins\<ashita|windower>\<name>.dll and the rest of the folder
// to plugins\<ashita|windower>\<name>\ (where .vcaddon.json says a package put it there); plugins\vanacore\ for one whose
// plugin.json says "kind": "vanacore", which is built as an Ashita plugin and loaded as one. The same rules hold, with .dll
// files allowed; never over a plugin VanaCore ships (one in plugins\vanacore with no .vcaddon.json). A copy of it in
// the other of plugins\vanacore and plugins\ashita goes to the backups. An update keeps the old DLL and folder in
// backups\plugins\, and copies into the new folder what the old one had that the package hasn't (the settings the plugin
// wrote there).
namespace vanacore::addonpkg {

// A package as read, before anything is written
struct Package {
    std::wstring path;              // the .vcaddon
    std::string name;               // its folder, addons\<dir>\<name>
    std::string dir = "vanacore";   // the addons folder it goes in: vanacore, ashita or windower (Options::framework)
    bool plugin = false;            // a plugin, not an addon: plugins\<host>\<name>.dll, and the folder of its name there
    std::string host;               // a plugin's kind, by its DLL's exports: "ashita" or "windower" (empty when neither)
    std::string place;              // the plugins folder a plugin goes in: "vanacore" when its manifest says so, else host
    std::string moves_from;         // the folder a copy of it is moved out of (to the backups) as it's installed, empty for none:
                                    // "ashita" or "windower" of addons\, "ashita" or "vanacore" of plugins\ (a plugin's)
    std::string title, version, author, description, homepage, min_vanacore;
    std::string from;               // where it came from: the URL it was downloaded from, else the file's path
    std::uint32_t files = 0;
    std::uint64_t bytes = 0;        // unpacked
    std::string installed_version;  // the version there now ("?" when unknown), empty when it isn't installed
    std::string problem;            // why it can't be installed; empty when it can
};

// How a package is to be read, from VanaStore (vana.addons.package_info / package_install's second argument):
//   framework  whose addon it is, the site's word: "vanacore" (the default), "ashita-addon" or "windower": the addon
//              goes in addons\vanacore, addons\ashita or addons\windower. Never a plugin's, and not asked when the
//              package has an addon.json: that's a VanaCore addon's.
//   name, root a plain zip, as its author published it (no addon.json): its files are those under the folder `root`
//              in it ("" for the zip's top), installed as the folder `name`, whose <name>.lua is the main file. Entries
//              outside `root` are left out. Empty name: a package as above (addon.json, or the zip of one folder).
//   sha256     the file's SHA-256 as the site gives it (hex): the bytes read are hashed, at inspect and again at install,
//              and a file that differs is refused.
struct Options {
    std::string framework, name, root, sha256;
};

// The frameworks Options::framework takes, for vana.addons.package_frameworks
extern const char* const kFrameworks[3];
// Their addons folders: "vanacore", "ashita", "windower"; empty for a framework packages don't install
std::string framework_dir(std::string_view framework);

// Reads and checks the package at `path` for the VanaCore in `install_dir` (with or without a trailing backslash).
// False only when it can't be read as a package at all (its `problem` says why); a package that reads but can't be
// installed here (one of VanaCore's own addons, a newer VanaCore needed) is true with `problem` set. `own`: read
// for the addon's update of itself (install_own).
bool inspect(const std::wstring& install_dir, const std::wstring& path, Package& out, bool own = false,
             const Options* options = nullptr);

// Installs a package inspect() found nothing wrong with (it's read and checked again): unpacked beside the addon's
// folder, then put in its place, the old one moved to backups\addons\<name> <version> (<when>)\ (the last three kept) and
// its files the package hasn't copied into the new one. The addon must not be loaded meanwhile. False with `error`.
// `options`: the ones it was inspected with.
bool install(const std::wstring& install_dir, const Package& package, std::string& error, const Options* options = nullptr);

// An addon's update of itself (vana.addons.package_update_self; VanaStore's): as install(), but its name may be one of
// VanaCore's reserved ones (VanaStore's is), and nothing of the old folder is carried into the new one. Every check of the
// package itself still holds. `backup`: where the old folder went (empty when there was none), for restore_own. The addon must not be loaded meanwhile. False with `error`.
bool install_own(const std::wstring& install_dir, const Package& package, std::wstring& backup, std::string& error);
// The old folder install_own kept put back in the addon's place (the new one deleted): the update didn't load. False when
// it can't be.
bool restore_own(const std::wstring& install_dir, const std::string& name, const std::wstring& backup);

// scripts\boot.txt loads `name` at each start: an "/addon load <name> <dir>" line added unless one loads it already
// (`dir`: vanacore, ashita or windower, its addons folder). `host`: a plugin's ("ashita" or "windower"), whose line is
// "/plugin load <name> <host>".
bool load_at_start(const std::wstring& install_dir, const std::string& name, const std::string& boot = "boot.txt",
                   const std::string& host = {}, const std::string& dir = "vanacore");

// <VanaCore>\addons\install\, where packages wait to be offered in game
std::wstring inbox(const std::wstring& install_dir);

// Copies `path` into the inbox (a .from file beside it says where it came from), for the game to offer. False with
// `error`.
bool queue(const std::wstring& install_dir, const std::wstring& path, std::string& error);

// The game started from `install_dir` (VanaCoreInstall): .vcaddon opens with this VanaCore (the one started last), and
// a double-click knows a game is running from it.
void start(const wchar_t* install_dir);

// The VanaCore folder start() was given (no trailing backslash); empty outside the game.
const std::wstring& home();

// True while a game runs from `install_dir`.
bool game_running(const std::wstring& install_dir);

// The next package waiting in the inbox (its size steady for a second: not still being copied in), claimed by this
// game so another started from the same folder doesn't offer it too; empty when none is. Game thread.
std::wstring next_waiting();
// A package offered is done with: moved from the inbox to its done\ folder if it waited there (its .from deleted), and
// its claim let go.
void finish(const std::wstring& path);
// A package's claim let go without an answer (the prompt's addon unloaded): it's offered again.
void release(const std::wstring& path);

// Text between UTF-8 and UTF-16
std::string utf8(const std::wstring& text);
std::wstring wide(const std::string& text);

} // namespace vanacore::addonpkg
