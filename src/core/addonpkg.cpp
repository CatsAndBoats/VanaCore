#include "addonpkg.hpp"

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <map>
#include <set>
#include <string_view>
#include <vector>

#include <vanacore/version.hpp>

#include "json.hpp"
#include "log.hpp"
#include "zipread.hpp"

#pragma comment(lib, "bcrypt.lib") // a package's SHA-256 (Options::sha256)

namespace vanacore::addonpkg {

const char* const kFrameworks[3] = {"vanacore", "ashita-addon", "windower"};

// The addons folder of a framework Options names ("vanacore", "ashita-addon", "windower"), empty for one it doesn't
std::string framework_dir(std::string_view framework)
{
    if (framework.empty() || framework == "vanacore")
        return "vanacore";
    if (framework == "ashita-addon")
        return "ashita";
    if (framework == "windower")
        return "windower";
    return {};
}

void register_association(const std::wstring& install_dir); // addonpkg_win.cpp

namespace {

// publish_r2.py's limits (CatsAndBoats/cexi-addons): what the launcher publishes, a package may hold
constexpr std::uint32_t kMaxFile = 32u * 1024 * 1024;
constexpr std::uint64_t kMaxUnpacked = 256ull * 1024 * 1024;
constexpr std::size_t kMaxPackage = 256u * 1024 * 1024;
constexpr std::size_t kMaxEntries = 5000;
constexpr std::uint32_t kMaxManifest = 64 * 1024;
constexpr int kBackupsKept = 3;
constexpr wchar_t kMarker[] = L".vcaddon.json";

// The file types addons ship (publish_r2.py's ALLOWED_EXTENSIONS): nothing a program could be
constexpr const char* kExtensions[] = {
    "lua", "json", "xml", "xaml", "txt", "md", "csv", "ini", "cfg", "yml", "yaml", "tbl", "addon", "png", "jpg", "jpeg",
    "gif", "bmp", "ico", "ttf", "otf", "wav", "ogg", "mp3", "html", "htm", "css",
};
constexpr const char* kBareNames[] = {"license", "licence", "copying", "notice", "authors", "contributors", "changelog",
                                      "readme", "version"};
// What a zip made by Finder or Explorer carries beside the files: left out, not refused
// and what a repository's own files are, in a zip GitHub made of it (an author's published plain zip, Options)
constexpr const char* kJunk[] = {"__macosx", ".ds_store", "thumbs.db", "desktop.ini", ".git", ".github", ".gitignore",
                                 ".gitattributes", ".gitmodules", ".editorconfig", ".vscode", ".idea"};
// VanaCore's own addons (addons\vanacore), VanaStore (it ships with VanaCore's build from CatsAndBoats/cexi-addons and
// installs packages itself) and CatsEyeXI's required one: never a package's. Not VanaCam, which /freecam and /photo open:
// only the launcher's build comes with it, and elsewhere a package is how it's installed
constexpr const char* kReserved[] = {"vana", "keybinds", "freecam", "mcp", "hello", "libs", "apiexplorer", "plates",
                                     "sendkey", "minparty", "loadscreen", "vanastore", "customcolors",
                                     "actorscale", "example-hello", "example-minparty", "example-plates"};
// Ashita's and Windower's libraries, in their addons folders: never a package's
constexpr const char* kReservedAshita[] = {"libs", "customcolors"};
constexpr const char* kReservedWindower[] = {"libs", "res"};
constexpr const char* kDevices[] = {"con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "com5", "com6", "com7",
                                    "com8", "com9", "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};

template <size_t N>
bool listed(const char* const (&list)[N], std::string_view word)
{
    return std::any_of(std::begin(list), std::end(list), [&](const char* each) { return word == each; });
}

std::string lower(std::string_view text)
{
    std::string out(text);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return out;
}

std::wstring folder(std::wstring dir)
{
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/'))
        dir.pop_back();
    return dir;
}

bool is_dir(const std::wstring& path)
{
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool read_small(const std::wstring& path, std::string& out, DWORD most)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    out.assign(most, '\0');
    DWORD got = 0;
    const bool ok = ReadFile(file, out.data(), most, &got, nullptr) != 0;
    CloseHandle(file);
    out.resize(ok ? got : 0);
    return ok;
}

bool write_new(const std::wstring& path, const std::string& data, DWORD how = CREATE_NEW)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, how, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    const bool ok = data.empty() || (WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) != 0 &&
                                     written == data.size());
    CloseHandle(file);
    if (!ok)
        DeleteFileW(path.c_str());
    return ok;
}

// Every folder of `path` made, its parents first
bool make_dirs(const std::wstring& path)
{
    if (path.empty() || is_dir(path))
        return true;
    const size_t cut = path.find_last_of(L'\\');
    if (cut != std::wstring::npos && cut > 2 && !make_dirs(path.substr(0, cut)))
        return false;
    return CreateDirectoryW(path.c_str(), nullptr) != 0 || GetLastError() == ERROR_ALREADY_EXISTS;
}

// A folder and what's in it gone. A link (a junction), the folder itself or one inside, is removed itself, never followed.
bool remove_tree(const std::wstring& path)
{
    const DWORD self = GetFileAttributesW(path.c_str());
    if (self != INVALID_FILE_ATTRIBUTES && (self & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
        return RemoveDirectoryW(path.c_str()) != 0;
    WIN32_FIND_DATAW found{};
    HANDLE find = FindFirstFileW((path + L"\\*").c_str(), &found);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = found.cFileName;
            if (name == L"." || name == L"..")
                continue;
            const std::wstring full = path + L"\\" + name;
            SetFileAttributesW(full.c_str(), FILE_ATTRIBUTE_NORMAL);
            const bool dir = (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            const bool link = (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
            if (dir && !link)
                remove_tree(full);
            else if (dir)
                RemoveDirectoryW(full.c_str());
            else
                DeleteFileW(full.c_str());
        } while (FindNextFileW(find, &found));
        FindClose(find);
    }
    return RemoveDirectoryW(path.c_str()) != 0 || !exists(path);
}

// Valid UTF-8, printable: what a manifest or a Lua header says, for a dialog. Bytes that aren't UTF-8 become '?', control
// characters go (a line break stays where `lines`), and it's cut at `most` bytes.
std::string clean(std::string_view text, size_t most, bool lines = false)
{
    std::string out;
    for (size_t i = 0; i < text.size() && out.size() < most;) {
        const auto c = static_cast<unsigned char>(text[i]);
        size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        for (size_t k = 1; n != 0 && k < n; ++k)
            if (i + k >= text.size() || (static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80)
                n = 0;
        if (n == 0) {
            out += '?';
            ++i;
        } else if (n == 1 && (c < 0x20 || c == 0x7F)) {
            if (lines && c == '\n')
                out += '\n';
            else if (c == '\t')
                out += ' ';
            ++i;
        } else {
            out.append(text, i, n);
            i += n;
        }
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '\n'))
        out.pop_back();
    const size_t first = out.find_first_not_of(" \n");
    return first == std::string::npos ? std::string() : out.substr(first);
}

bool valid_name(std::string_view name)
{
    if (name.empty() || name.size() > 64 || name.front() == '.')
        return false;
    for (const char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
            return false;
    return name.find("..") == std::string_view::npos;
}

// The bytes' SHA-256 as lowercase hex, empty if Windows can't say
std::string sha256_hex(const std::string& data)
{
    std::string hex;
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0)))
        return hex;
    BCRYPT_HASH_HANDLE hash = nullptr;
    unsigned char digest[32] = {};
    bool ok = BCRYPT_SUCCESS(BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0));
    for (size_t at = 0; ok && at < data.size(); at += 1u << 30) {
        const ULONG part = static_cast<ULONG>(std::min<size_t>(data.size() - at, 1u << 30));
        ok = BCRYPT_SUCCESS(BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data() + at)), part, 0));
    }
    ok = ok && BCRYPT_SUCCESS(BCryptFinishHash(hash, digest, sizeof digest, 0));
    if (hash != nullptr)
        BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!ok)
        return hex;
    static const char kHex[] = "0123456789abcdef";
    for (const unsigned char b : digest) {
        hex += kHex[b >> 4];
        hex += kHex[b & 15];
    }
    return hex;
}

// Version numbers compared a dotted part at a time ("0.8.254" < "0.10"); what isn't a number counts as 0
int compare_versions(std::string_view a, std::string_view b)
{
    size_t i = 0, j = 0;
    const auto part = [](std::string_view text, size_t& at) {
        long n = 0;
        for (; at < text.size() && text[at] != '.'; ++at)
            if (text[at] >= '0' && text[at] <= '9' && n < 100000000)
                n = n * 10 + (text[at] - '0');
        ++at; // past the dot
        return n;
    };
    while (i < a.size() || j < b.size()) {
        const long x = part(a, i);
        const long y = part(b, j);
        if (x != y)
            return x < y ? -1 : 1;
    }
    return 0;
}

std::vector<std::string_view> split_path(std::string_view name)
{
    std::vector<std::string_view> parts;
    size_t start = 0;
    while (start <= name.size()) {
        const size_t slash = name.find('/', start);
        const size_t end = slash == std::string_view::npos ? name.size() : slash;
        parts.push_back(name.substr(start, end - start));
        if (slash == std::string_view::npos)
            break;
        start = slash + 1;
    }
    if (parts.size() > 1 && parts.back().empty())
        parts.pop_back(); // a directory's trailing '/'
    return parts;
}

bool junk(const zipread::Entry& e)
{
    for (const std::string_view part : split_path(e.name))
        if (listed(kJunk, lower(part)))
            return true;
    return split_path(e.name).back().starts_with("._"); // a Mac's resource fork beside a file
}

// Why one part of an entry's path can't be a file or folder on Windows, or empty
std::string part_problem(std::string_view part)
{
    if (part.empty())
        return "has an empty folder name in its path";
    if (part == "." || part == "..")
        return "reaches outside its folder";
    if (part.back() == '.' || part.back() == ' ' || part.front() == ' ')
        return "has a name Windows can't hold";
    const std::string stem = lower(part.substr(0, part.find('.')));
    if (listed(kDevices, stem))
        return "is named for a Windows device (" + stem + ")";
    return {};
}

// Why an entry can't be unpacked into addons\vanacore\<name>\ (a plugin's: into plugins\<host>\, where a .dll may go),
// or empty
std::string entry_problem(const zipread::Entry& e, const std::string& name, bool plugin)
{
    const std::string what = plugin ? "plugin" : "addon";
    const std::string& n = e.name;
    if (e.symlink())
        return "is a symbolic link";
    if ((e.flags & 1) != 0)
        return "is encrypted";
    if (n.empty() || n.size() > 240)
        return "has a name too long for Windows";
    if (n.front() == '/' || (n.size() > 1 && n[1] == ':'))
        return "is an absolute path";
    for (const char c : n) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7F || std::strchr("\\:*?\"<>|", c) != nullptr)
            return "has a character Windows can't hold in a name";
        if (u >= 0x80 && (e.flags & 0x800) == 0)
            return "has a name that isn't UTF-8";
    }
    const std::vector<std::string_view> parts = split_path(n);
    for (const std::string_view part : parts)
        if (std::string why = part_problem(part); !why.empty())
            return why;
    if (parts.front() != name || (parts.size() < 2 && !e.directory()))
        return "is outside the " + what + "'s folder (" + name + "\\)";
    if (!e.directory()) {
        const std::string file = lower(parts.back());
        const size_t dot = file.rfind('.');
        const std::string type = dot == std::string::npos ? std::string() : file.substr(dot + 1);
        const bool ok = dot == std::string::npos ? listed(kBareNames, file) : listed(kExtensions, type) || (plugin && type == "dll");
        if (!ok)
            return "isn't a kind of file " + what + "s ship (" + (dot == std::string::npos ? file : file.substr(dot)) + ")";
        if (e.size > kMaxFile)
            return "is " + std::to_string(e.size / (1024 * 1024)) + " MB, over the 32 MB a file may be";
    }
    return {};
}

// `key = 'value'` in a Lua file's first lines (addon.name, addon.version, ...): the value, or empty
std::string lua_field(const std::string& lua, const char* key)
{
    const std::string want = std::string("addon.") + key;
    for (size_t at = lua.find(want); at != std::string::npos; at = lua.find(want, at + 1)) {
        if (at > 0 && lua[at - 1] != '\n' && lua[at - 1] != ' ' && lua[at - 1] != '\t')
            continue;
        size_t i = at + want.size();
        while (i < lua.size() && (lua[i] == ' ' || lua[i] == '\t'))
            ++i;
        if (i >= lua.size() || lua[i] != '=')
            continue;
        ++i;
        while (i < lua.size() && (lua[i] == ' ' || lua[i] == '\t'))
            ++i;
        if (i >= lua.size() || (lua[i] != '\'' && lua[i] != '"'))
            continue;
        const size_t end = lua.find(lua[i], i + 1);
        if (end != std::string::npos && lua.find('\n', i) > end)
            return lua.substr(i + 1, end - i - 1);
    }
    return {};
}

const zipread::Entry* entry_named(const zipread::Archive& a, std::string_view name)
{
    for (const zipread::Entry& e : a.entries)
        if (e.name == name)
            return &e;
    return nullptr;
}

// The addon's folder when there's no addon.json: the first part of every entry's path, if they all share one
std::string only_folder(const zipread::Archive& a)
{
    std::string name;
    for (const zipread::Entry& e : a.entries) {
        if (junk(e))
            continue;
        const std::string first(split_path(e.name).front());
        if (name.empty())
            name = first;
        else if (first != name)
            return {};
    }
    return name;
}

// A package's manifest, at its root: addon.json, or plugin.json (a plugin's)
bool is_manifest(std::string_view name)
{
    return name == "addon.json" || name == "plugin.json";
}

// The manifest's fields (addon.json's, or plugin.json's) into `out`, and its "kind" as it says it (empty when it says
// none). False with out.problem.
bool read_manifest(const zipread::Archive& a, const zipread::Entry& entry, Package& out, std::string& kind)
{
    std::string text, error;
    json::Value m;
    if (entry.size > kMaxManifest || !zipread::extract(a, entry, text, error) || !json::parse(text, m, error) || !m.is_object()) {
        out.problem = "Its " + entry.name + " can't be read" + (error.empty() ? std::string() : ": " + error);
        return false;
    }
    if (m.get_number("format", 1) != 1) {
        out.problem = "It's a newer kind of package than this VanaCore reads: update VanaCore";
        return false;
    }
    kind = m.get_string("kind");
    if (!kind.empty() && kind != "vanacore" && kind != "plugin") {
        out.problem = "It holds a " + clean(kind, 20) + " addon: packages hold VanaCore addons, and Ashita or Windower plugins";
        return false;
    }
    out.name = m.get_string("name");
    out.version = clean(m.get_string("version"), 32);
    out.title = clean(m.get_string("title"), 64);
    out.author = clean(m.get_string("author"), 64);
    out.description = clean(m.get_string("description"), 1200, true);
    out.homepage = clean(m.get_string("homepage"), 200);
    out.min_vanacore = clean(m.get_string("min_vanacore"), 32);
    if (!out.homepage.starts_with("https://") && !out.homepage.starts_with("http://"))
        out.homepage.clear();
    return true;
}

// The package's manifest found and read: plugin.json makes it a plugin's whatever else it says, addon.json says its kind
// or leaves it to the folder's main file (`kind` empty). A plugin.json of kind "vanacore" is a plugin made for VanaCore
// (out.place). `found` false when it has neither (a zip of the folder). False with out.problem.
bool find_manifest(const zipread::Archive& a, Package& out, std::string& kind, bool& found)
{
    const zipread::Entry* addon = entry_named(a, "addon.json");
    const zipread::Entry* plugin = entry_named(a, "plugin.json");
    found = addon != nullptr || plugin != nullptr;
    if (addon != nullptr && plugin != nullptr) {
        out.problem = "It has an addon.json and a plugin.json: a package holds an addon or a plugin, not both";
        return false;
    }
    if (!found)
        return true;
    if (!read_manifest(a, plugin != nullptr ? *plugin : *addon, out, kind))
        return false;
    if (plugin != nullptr) {
        if (kind == "vanacore")
            out.place = kind;
        kind = "plugin";
    }
    return true;
}

// The details addon.json left out, from the addon's Lua (what /vana's Addons page shows of it)
void fill_from_lua(const zipread::Archive& a, Package& out)
{
    const zipread::Entry* main = entry_named(a, out.name + "/" + out.name + ".lua");
    std::string lua, error;
    if (main == nullptr || main->size > kMaxFile || !zipread::extract(a, *main, lua, error))
        return;
    lua.resize(std::min<size_t>(lua.size(), 64 * 1024));
    if (out.version.empty())
        out.version = clean(lua_field(lua, "version"), 32);
    if (out.author.empty())
        out.author = clean(lua_field(lua, "author"), 64);
    if (out.description.empty())
        out.description = clean(lua_field(lua, "desc"), 1200, true);
    if (out.homepage.empty()) {
        const std::string link = clean(lua_field(lua, "link"), 200);
        if (link.starts_with("https://") || link.starts_with("http://"))
            out.homepage = link;
    }
}

// A number of `bytes` bytes at `at` in a file's bytes, low byte first; 0 past its end
std::uint32_t number_at(const std::string& d, std::size_t at, std::size_t bytes)
{
    std::uint32_t value = 0;
    if (at > d.size() || d.size() - at < bytes)
        return 0;
    for (std::size_t i = bytes; i > 0; --i)
        value = (value << 8) | static_cast<unsigned char>(d[at + i - 1]);
    return value;
}

// The names a 32-bit DLL exports, from the file's bytes (its PE headers and export table): nothing is loaded or run.
// False with `why` when it isn't a DLL the game, a 32-bit program, can load.
bool dll_exports(const std::string& d, std::set<std::string>& names, std::string& why)
{
    const std::size_t pe = number_at(d, 0x3C, 4);
    if (d.size() < 0x200 || d[0] != 'M' || d[1] != 'Z' || pe > d.size() - 0x100 || number_at(d, pe, 4) != 0x4550 ||
        (number_at(d, pe + 22, 2) & 0x2000) == 0) {
        why = "isn't a DLL";
        return false;
    }
    const std::size_t optional = pe + 24;
    if (number_at(d, pe + 4, 2) != 0x14C || number_at(d, optional, 2) != 0x10B) {
        why = "isn't a 32-bit DLL (the game is a 32-bit program)";
        return false;
    }
    const std::size_t sections = optional + number_at(d, pe + 20, 2);
    const std::uint32_t count = number_at(d, pe + 6, 2);
    // a place in the loaded DLL (an RVA) as a place in the file; the file's size when no section holds it
    const auto in_file = [&](std::uint32_t rva) -> std::size_t {
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::size_t s = sections + i * 40;
            const std::uint32_t start = number_at(d, s + 12, 4);
            if (rva >= start && rva - start < number_at(d, s + 16, 4)) {
                const std::uint64_t at = std::uint64_t{number_at(d, s + 20, 4)} + (rva - start);
                return at < d.size() ? static_cast<std::size_t>(at) : d.size();
            }
        }
        return d.size();
    };
    const std::size_t table = number_at(d, optional + 92, 4) > 0 ? in_file(number_at(d, optional + 96, 4)) : d.size();
    const std::size_t list = in_file(number_at(d, table + 32, 4));
    const std::uint32_t named = std::min<std::uint32_t>(number_at(d, table + 24, 4), 4096);
    for (std::uint32_t i = 0; i < named; ++i) {
        const std::size_t name = in_file(number_at(d, list + i * 4, 4));
        const std::size_t end = name < d.size() ? d.find('\0', name) : std::string::npos;
        if (end != std::string::npos && end - name <= 128)
            names.emplace(d, name, end - name);
    }
    return true;
}

// A plugin package's DLL read: out.host from what it exports, the functions the plugin hosts ask a DLL for
// (compat\ashita\host.cpp, compat\windower\host.cpp), and out.place where its manifest didn't say. False with out.problem.
bool read_plugin(const zipread::Archive& a, Package& out)
{
    const std::string file = out.name + ".dll";
    const zipread::Entry* main = entry_named(a, out.name + "/" + file);
    std::string dll, why;
    std::set<std::string> names;
    if (main == nullptr || !zipread::extract(a, *main, dll, why)) {
        out.problem = "Its " + file + " can't be read" + (why.empty() ? std::string() : ": " + why);
        return false;
    }
    if (!dll_exports(dll, names, why)) {
        out.problem = "Its " + file + " " + why;
        return false;
    }
    if (names.count("expCreatePlugin") != 0 && names.count("expGetInterfaceVersion") != 0)
        out.host = "ashita";
    else if (names.count("CreateInstance") != 0 && names.count("GetInterfaceVersion") != 0)
        out.host = "windower";
    else
        out.problem = "Its " + file + " isn't an Ashita or Windower plugin (it has neither's functions)";
    if (!out.place.empty() && out.host == "windower") { // (VanaCore loads what's in plugins\vanacore as Ashita's)
        out.problem = "Its plugin.json says it's a VanaCore plugin, and " + file + " is built as a Windower one: VanaCore's are built as Ashita's";
        return false;
    }
    if (out.place.empty())
        out.place = out.host; // (the manifest doesn't say it's VanaCore's: the folder is its host's)
    return !out.host.empty();
}

// Every entry checked, and counted. False with out.problem.
bool check_entries(const zipread::Archive& a, Package& out)
{
    std::set<std::string> seen;
    bool has_main = false;
    const std::string main = out.name + "/" + out.name + (out.plugin ? ".dll" : ".lua");
    for (const zipread::Entry& e : a.entries) {
        if (is_manifest(e.name) || junk(e))
            continue;
        if (std::string why = entry_problem(e, out.name, out.plugin); !why.empty()) {
            out.problem = "It can't be installed safely: " + clean(e.name, 120) + " " + why;
            return false;
        }
        if (!seen.insert(lower(e.directory() ? e.name.substr(0, e.name.size() - 1) : e.name)).second) {
            out.problem = "It can't be installed safely: " + clean(e.name, 120) + " is in it twice (Windows' names ignore case)";
            return false;
        }
        if (e.directory())
            continue;
        has_main = has_main || e.name == main;
        out.files += 1;
        out.bytes += e.size;
    }
    if (out.bytes > kMaxUnpacked) {
        out.problem = "It unpacks to " + std::to_string(out.bytes / (1024 * 1024)) + " MB, over the 256 MB " +
                      (out.plugin ? "a plugin" : "an addon") + " may be";
        return false;
    }
    if (!has_main) {
        out.problem = "It has no " + out.name + "\\" + out.name + (out.plugin ? ".dll, the plugin itself" : ".lua, the file VanaCore loads");
        return false;
    }
    return true;
}

std::wstring addon_dir(const std::wstring& install_dir, const std::string& name, const std::string& dir = "vanacore")
{
    return folder(install_dir) + L"\\addons\\" + wide(dir) + L"\\" + wide(name);
}

// A plugin's folder, plugins\<place>\<name>: its DLL is the same path with ".dll" after it
std::wstring plugin_dir(const std::wstring& install_dir, const Package& p)
{
    return folder(install_dir) + L"\\plugins\\" + wide(p.place) + L"\\" + wide(p.name);
}

// The version the package that put `dir` there had (its .vcaddon.json), "?" when it doesn't say; empty when no package did
std::string packaged_version(const std::wstring& dir)
{
    std::string text, error;
    json::Value marker;
    if (!read_small(dir + L"\\" + kMarker, text, kMaxManifest) || !json::parse(text, marker, error))
        return {};
    const std::string version = clean(marker.get_string("version", "?"), 32);
    return version.empty() ? "?" : version;
}

// check_here for a plugin: its DLL and the folder of its name, in the plugins folder it goes in, and a copy in the other
// folder VanaCore loads Ashita's plugins from (plugins\vanacore, plugins\ashita), which this one takes the place of
void check_plugin_here(const std::wstring& install_dir, Package& out)
{
    const std::wstring plugins = folder(install_dir) + L"\\plugins\\", name = wide(out.name);
    const std::wstring own = plugins + L"vanacore\\" + name;
    if (exists(own + L".dll") && !exists(own + L"\\" + kMarker)) { // (no package put it there)
        out.problem = out.name + " comes with VanaCore: a package can't replace it";
        return;
    }
    const auto there = [&](const std::string& place) {
        const std::wstring dir = plugins + wide(place) + L"\\" + name;
        if (!exists(dir) && !exists(dir + L".dll"))
            return false;
        if (out.installed_version.empty())
            out.installed_version = packaged_version(dir);
        if (out.installed_version.empty())
            out.installed_version = "?"; // copied in by hand, or the launcher's: replaced all the same
        return true;
    };
    there(out.place);
    const std::string other = out.host != "ashita" ? "" : out.place == "vanacore" ? "ashita" : "vanacore";
    if (!other.empty() && there(other))
        out.moves_from = other;
}

// check_here for an addon whose manifest makes it VanaCore's: the same author's, put in addons\ashita or addons\windower by
// a package before (VanaStore went by the site's word for it alone), which this one takes the place of
void check_misplaced(const std::wstring& install_dir, Package& out)
{
    for (const char* dir : {"ashita", "windower"}) {
        const std::wstring there = addon_dir(install_dir, out.name, dir);
        std::string text, error;
        json::Value marker;
        if (out.author.empty() || !read_small(there + L"\\" + kMarker, text, kMaxManifest) || !json::parse(text, marker, error) ||
            clean(marker.get_string("author"), 64) != out.author)
            continue;
        out.moves_from = dir;
        if (out.installed_version.empty())
            out.installed_version = packaged_version(there);
        return;
    }
}

// The addon of its name in the folder it goes in: its version
void check_addon_here(const std::wstring& install_dir, Package& out)
{
    const std::wstring dir = addon_dir(install_dir, out.name, out.dir);
    if (!exists(dir))
        return;
    out.installed_version = packaged_version(dir);
    if (!out.installed_version.empty())
        return;
    std::string lua; // no package put it there: the version its main file says
    if (read_small(dir + L"\\" + wide(out.name) + L".lua", lua, 64 * 1024))
        out.installed_version = clean(lua_field(lua, "version"), 32);
    if (out.installed_version.empty())
        out.installed_version = "?";
}

// The version of the VanaCore in `install_dir`: this one's, or another folder's (the card's pencil), read from its DLL's
// ProductVersion
std::string vanacore_version(const std::wstring& install_dir)
{
    const std::wstring dll = folder(install_dir) + L"\\VanaCore.Core.dll";
    std::string version = utf8(kVersion);
    HMODULE self = nullptr;
    wchar_t own[MAX_PATH * 2] = {};
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&vanacore_version), &self);
    GetModuleFileNameW(self, own, static_cast<DWORD>(std::size(own)));
    if (_wcsicmp(own, dll.c_str()) == 0)
        return version;
    HMODULE there = LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE);
    if (there == nullptr)
        return version;
    HRSRC found = FindResourceW(there, MAKEINTRESOURCEW(VS_VERSION_INFO), RT_VERSION);
    HGLOBAL loaded = found != nullptr ? LoadResource(there, found) : nullptr;
    if (const auto* text = loaded != nullptr ? static_cast<const wchar_t*>(LockResource(loaded)) : nullptr) {
        const std::wstring_view all(text, SizeofResource(there, found) / sizeof(wchar_t));
        const std::wstring_view key(L"ProductVersion");
        const size_t at = all.find(key);
        const size_t from = at == std::wstring_view::npos ? at : all.find_first_not_of(L'\0', at + key.size());
        if (from != std::wstring_view::npos)
            version = utf8(std::wstring(all.substr(from, all.find(L'\0', from) - from)));
    }
    FreeLibrary(there);
    return version;
}

// What's there already, whatever put it there (a package, the launcher, a copy by hand): installed_version. And the problem
// when a package can't go there. `own`: the addon's update of itself (install_own), whose name may be a reserved one.
// `manifest`: the package has one
void check_here(const std::wstring& install_dir, Package& out, bool own, bool manifest)
{
    const std::string shown = out.title.empty() ? out.name : out.title;
    if (!own && !out.plugin && out.dir == "vanacore" && listed(kReserved, lower(out.name))) {
        out.problem = out.name + " is one of VanaCore's own addons: a package can't replace it";
        return;
    }
    if ((out.dir == "ashita" && listed(kReservedAshita, lower(out.name))) ||
        (out.dir == "windower" && listed(kReservedWindower, lower(out.name)))) {
        out.problem = out.name + " is one of " + (out.dir == "ashita" ? "Ashita's" : "Windower's") + " libraries: a package can't replace it";
        return;
    }
    const std::string version = out.min_vanacore.empty() ? std::string() : vanacore_version(install_dir);
    if (!out.min_vanacore.empty() && compare_versions(version, out.min_vanacore) < 0) {
        out.problem = shown + " needs VanaCore " + out.min_vanacore + " or newer; this is " + version;
        return;
    }
    if (out.plugin) {
        check_plugin_here(install_dir, out);
        return;
    }
    check_addon_here(install_dir, out);
    if (!own && manifest && out.dir == "vanacore")
        check_misplaced(install_dir, out);
}

// The URL the file was downloaded from (Windows' mark on it), else empty
std::string downloaded_from(const std::wstring& path)
{
    std::string zone;
    if (!read_small(path + L":Zone.Identifier", zone, 8192))
        return {};
    for (const char* key : {"HostUrl=", "ReferrerUrl="}) {
        const size_t at = zone.find(key);
        if (at == std::string::npos)
            continue;
        std::string url = zone.substr(at + std::strlen(key));
        url.resize(std::min(url.size(), url.find_first_of("\r\n")));
        if (url.starts_with("http"))
            return clean(url, 300);
    }
    return {};
}

std::string origin(const std::wstring& path)
{
    std::string from;
    if (read_small(path + L".from", from, 2048) && !clean(from, 600).empty())
        return clean(from, 600);
    from = downloaded_from(path);
    return from.empty() ? utf8(path) : from;
}

// The package read and checked (a.k.a. inspect, keeping the archive for install)
// A plain zip's entries (Options::name, root) renamed as the addon's folder would hold them: those under `root` put under
// `name`\, the rest left out. False with out.problem.
bool as_folder(zipread::Archive& a, const Options& o, Package& out)
{
    std::string root = o.root;
    std::replace(root.begin(), root.end(), '\\', '/');
    while (!root.empty() && root.back() == '/')
        root.pop_back();
    for (const std::string_view part : split_path(root))
        if (!root.empty() && !part_problem(part).empty()) {
            out.problem = "The catalog's folder for it, " + clean(o.root, 120) + ", isn't one VanaCore can read";
            return false;
        }
    const std::string prefix = root.empty() ? std::string() : root + "/";
    std::vector<zipread::Entry> kept;
    for (zipread::Entry e : a.entries) {
        if (!prefix.empty() && !e.name.starts_with(prefix))
            continue; // (beside the addon's folder in the zip: a readme, the repository's own files)
        e.name = o.name + "/" + e.name.substr(prefix.size());
        kept.push_back(std::move(e));
    }
    if (kept.empty()) {
        out.problem = "It has nothing in " + (root.empty() ? std::string("it") : clean(root, 120)) + ", where the catalog says its files are";
        return false;
    }
    a.entries = std::move(kept);
    return true;
}

bool read_package(const std::wstring& install_dir, const std::wstring& path, Package& out, zipread::Archive& a, bool own,
                  const Options* o)
{
    out = {};
    out.path = path;
    out.from = origin(path);
    std::string error;
    if (!zipread::open(path, kMaxPackage, kMaxEntries, a, error)) {
        out.problem = "It isn't an addon package: " + error;
        return false;
    }
    if (o != nullptr && !o->sha256.empty()) {
        // (the bytes read, the ones every check below and the install use)
        const std::string got = sha256_hex(a.data);
        if (got.empty() || lower(got) != lower(o->sha256)) {
            out.problem = got.empty() ? "Its SHA-256 can't be worked out" : "It isn't the file the site lists: its SHA-256 differs";
            return false;
        }
    }
    if (o != nullptr) {
        out.dir = framework_dir(o->framework);
        if (out.dir.empty()) {
            out.problem = "VanaCore doesn't install " + clean(o->framework, 32) + " addons";
            return false;
        }
    }
    const bool plain = o != nullptr && !o->name.empty();
    if (plain && !valid_name(o->name)) {
        out.problem = "Its name, " + clean(o->name, 64) + ", isn't one VanaCore can load";
        return false;
    }
    if (plain && !as_folder(a, *o, out))
        return false;
    std::string kind;
    bool manifest = false;
    if (plain)
        out.name = o->name; // (a plain zip's own addon.json, if any, is one of its files: the catalog names it)
    else if (!find_manifest(a, out, kind, manifest))
        return false;
    if (!plain && !manifest)
        out.name = only_folder(a); // a zip of the addon's folder, renamed
    if (!valid_name(out.name)) {
        out.problem = out.name.empty() ? "It isn't an addon package: it holds no addon.json or plugin.json and no single folder"
                                       : "Its name, " + clean(out.name, 64) + ", isn't one VanaCore can load";
        return false;
    }
    // a plugin: addon.json says so, or says nothing and the folder's main file is <name>.dll, with no <name>.lua
    const std::string main = out.name + "/" + out.name;
    out.plugin = !plain && (kind == "plugin" || (kind.empty() && entry_named(a, main + ".lua") == nullptr && entry_named(a, main + ".dll") != nullptr));
    if (out.plugin && out.dir != "vanacore") {
        out.problem = "It holds a plugin, not the " + clean(o->framework, 32) + " addon the catalog says";
        return true;
    }
    if (manifest && !out.plugin)
        out.dir = "vanacore"; // (an addon.json is a VanaCore addon's, whatever the catalog lists it as)
    if (!check_entries(a, out) || (out.plugin && !read_plugin(a, out)))
        return true; // a package, which can't be installed: its name and details show with why
    if (!out.plugin)
        fill_from_lua(a, out);
    check_here(install_dir, out, own, manifest);
    return true;
}

std::string timestamp(const char* format)
{
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char text[40];
    std::snprintf(text, sizeof text, format, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return text;
}

// Every entry written under `staging` (which isn't there yet), then the marker. False with `error`.
bool unpack(const zipread::Archive& a, const Package& p, const std::wstring& staging, std::string& error)
{
    if (!make_dirs(staging)) {
        error = "its folder can't be made (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    for (const zipread::Entry& e : a.entries) {
        if (is_manifest(e.name) || junk(e))
            continue;
        std::wstring rest = wide(e.name.substr(p.name.size()));
        std::replace(rest.begin(), rest.end(), L'/', L'\\');
        while (!rest.empty() && rest.back() == L'\\')
            rest.pop_back();
        const std::wstring target = staging + rest;
        std::string data;
        if (e.directory()) {
            if (!make_dirs(target)) {
                error = "a folder can't be made: " + e.name;
                return false;
            }
            continue;
        }
        if (!make_dirs(target.substr(0, target.find_last_of(L'\\'))) || !zipread::extract(a, e, data, error) ||
            !write_new(target, data)) {
            error = error.empty() ? "a file can't be written: " + e.name : error;
            return false;
        }
    }
    json::Value marker = json::Value::make_object();
    marker["name"] = p.name;
    marker["version"] = p.version;
    marker["title"] = p.title;
    marker["author"] = p.author;
    marker["from"] = p.from;
    if (p.dir != "vanacore")
        marker["framework"] = p.dir;
    if (p.plugin)
        marker["plugin"] = p.host;
    marker["installed"] = timestamp("%04u-%02u-%02u %02u:%02u:%02u");
    if (!write_new(staging + L"\\" + kMarker, json::dump(marker))) {
        error = "its .vcaddon.json can't be written";
        return false;
    }
    return true;
}

// The newest kBackupsKept of an addon's backups kept, the older ones removed
void prune_backups(const std::wstring& backups, const std::string& name)
{
    std::vector<std::pair<ULONGLONG, std::wstring>> found;
    WIN32_FIND_DATAW f{};
    HANDLE find = FindFirstFileW((backups + L"\\" + wide(name) + L" *").c_str(), &f);
    if (find == INVALID_HANDLE_VALUE)
        return;
    do {
        if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
            found.emplace_back((static_cast<ULONGLONG>(f.ftCreationTime.dwHighDateTime) << 32) | f.ftCreationTime.dwLowDateTime,
                               f.cFileName);
    } while (FindNextFileW(find, &f));
    FindClose(find);
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (size_t i = kBackupsKept; i < found.size(); ++i)
        remove_tree(backups + L"\\" + found[i].second);
}

std::string safe_version(const std::string& version)
{
    std::string out;
    for (const char c : version)
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '_')
            out += c;
    return out.empty() ? "unknown" : out;
}

// Where the installed one goes when it's replaced: backups\<name> <its version> (<now>), a number after it if that's taken
std::wstring backup_path(const std::wstring& backups, const Package& p)
{
    const std::wstring stem = backups + L"\\" + wide(p.name + " " + safe_version(p.installed_version) + " (" +
                                                   timestamp("%04u-%02u-%02u %02u.%02u.%02u") + ")");
    std::wstring backup = stem;
    for (int n = 2; exists(backup) && n < 100; ++n)
        backup = stem + L" " + std::to_wstring(n);
    return backup;
}

// What the old folder, `from`, has that the new one, `to`, hasn't, copied across: the settings an addon or plugin wrote
// there, files the player added. Nothing the package brought is written over; a link (a junction) is left where it is.
void carry_over(const std::wstring& from, const std::wstring& to)
{
    WIN32_FIND_DATAW found{};
    HANDLE find = FindFirstFileW((from + L"\\*").c_str(), &found);
    if (find == INVALID_HANDLE_VALUE)
        return;
    do {
        const std::wstring name = found.cFileName;
        if (name == L"." || name == L".." || name == kMarker || (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
            continue;
        if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            CopyFileW((from + L"\\" + name).c_str(), (to + L"\\" + name).c_str(), TRUE);
        else if (make_dirs(to + L"\\" + name))
            carry_over(from + L"\\" + name, to + L"\\" + name);
    } while (FindNextFileW(find, &found));
    FindClose(find);
}

// MoveFileExW, waited for up to 3 seconds while another program has the file, or one in the folder, open: a virus scanner or
// Windows' search reads a file just written, and Windows moves no folder with an open file in it (error 5)
bool move_when_free(const std::wstring& from, const std::wstring& to, DWORD flags = 0)
{
    const ULONGLONG until = GetTickCount64() + 3000;
    for (;;) {
        if (MoveFileExW(from.c_str(), to.c_str(), flags))
            return true;
        const DWORD error = GetLastError();
        if ((error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION) || GetTickCount64() >= until) {
            SetLastError(error);
            return false;
        }
        Sleep(50);
    }
}

// swap_in for a plugin: the unpacked folder put at plugins\<place>\<name>\ and its <name>.dll moved out beside it, where
// the host loads it from; the old folder and DLL (if any) moved to backups\plugins first, and what the old folder had
// that the package hasn't carried over. False with `error`, the old ones back in place.
bool swap_in_plugin(const std::wstring& install_dir, const Package& p, const std::wstring& staging, std::string& error,
                    std::wstring& kept)
{
    const std::wstring dir = plugin_dir(install_dir, p), dll = dir + L".dll", file = L"\\" + wide(p.name) + L".dll";
    const std::wstring backups = folder(install_dir) + L"\\backups\\plugins";
    const bool had_dir = exists(dir), had_dll = exists(dll);
    std::wstring backup;
    if (had_dir || had_dll) {
        backup = backup_path(backups, p);
        if (!make_dirs(backups) || !(had_dir ? move_when_free(dir, backup) : make_dirs(backup))) {
            error = "the installed " + p.name + " can't be moved aside (a file in it is open?)";
            return false;
        }
    }
    const auto undo = [&] { // the new folder back where it was unpacked (the caller removes it), the old one in its place
        move_when_free(dir, staging);
        if (had_dir)
            move_when_free(backup, dir);
        else if (!backup.empty())
            RemoveDirectoryW(backup.c_str());
    };
    if (!move_when_free(staging, dir)) {
        error = "it can't be put in place (error " + std::to_string(GetLastError()) + ")";
        undo();
        return false;
    }
    if (had_dir)
        carry_over(backup, dir);
    if (had_dll && !move_when_free(dll, backup + file, MOVEFILE_REPLACE_EXISTING)) {
        error = "the installed " + p.name + ".dll can't be moved aside (the plugin is loaded?)";
        undo();
        return false;
    }
    if (!move_when_free(dir + file, dll)) {
        error = "its DLL can't be put in place (error " + std::to_string(GetLastError()) + ")";
        if (had_dll)
            move_when_free(backup + file, dll);
        undo();
        return false;
    }
    if (!backup.empty())
        prune_backups(backups, p.name);
    kept = backup;
    return true;
}

// The unpacked folder put in the addon's place, the old one (if any) moved to backups first (`kept`: where, empty when
// there was none), and what it had that the package hasn't carried over, as unzipping over it would leave (not for an
// addon's update of itself, `own`: its folder becomes the package's). False with `error`.
bool swap_in(const std::wstring& install_dir, const Package& p, const std::wstring& staging, bool own, std::string& error,
             std::wstring& kept)
{
    const std::wstring target = addon_dir(install_dir, p.name, p.dir);
    const std::wstring backups = folder(install_dir) + L"\\backups\\addons" + (p.dir == "vanacore" ? std::wstring() : L"\\" + wide(p.dir));
    std::wstring backup;
    if (exists(target)) {
        backup = backup_path(backups, p);
        if (!make_dirs(backups) || !move_when_free(target, backup)) {
            error = "the installed " + p.name + " can't be moved aside (a file in it is open?)";
            return false;
        }
    }
    if (!move_when_free(staging, target)) {
        error = "it can't be put in place (error " + std::to_string(GetLastError()) + ")";
        if (!backup.empty())
            move_when_free(backup, target);
        return false;
    }
    if (!backup.empty() && !own)
        carry_over(backup, target);
    if (!backup.empty())
        prune_backups(backups, p.name);
    kept = backup;
    return true;
}

#include "addonpkg_moves.h"

// The claims on packages in the inbox this game holds: their lock files, open with no sharing
std::map<std::wstring, HANDLE> g_claims;
std::map<std::wstring, std::pair<ULONGLONG, ULONGLONG>> g_sizes; // a file seen: its size, and since when
std::wstring g_install;
HANDLE g_running = nullptr;
ULONGLONG g_next_look = 0;

std::wstring running_name(const std::wstring& install_dir)
{
    std::wstring dir = folder(install_dir);
    CharLowerBuffW(dir.data(), static_cast<DWORD>(dir.size()));
    unsigned long long h = 1469598103934665603ull;
    for (const wchar_t c : dir)
        h = (h ^ c) * 1099511628211ull;
    wchar_t name[64];
    std::swprintf(name, std::size(name), L"Local\\VanaCore.Game.%016llx", h);
    return name;
}

// A package in the inbox, and whether its size has held for a second (not still being copied in)
bool settled(const std::wstring& path, ULONGLONG size, ULONGLONG now)
{
    auto it = g_sizes.find(path);
    if (it == g_sizes.end() || it->second.first != size) {
        g_sizes[path] = {size, now};
        return false;
    }
    if (now - it->second.second < 1000)
        return false;
    // and nobody writing it: a copy still open for writing keeps a read without write sharing out
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    CloseHandle(file);
    return true;
}

bool claim(const std::wstring& path)
{
    HANDLE lock = CreateFileW((path + L".lock").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                              FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (lock == INVALID_HANDLE_VALUE)
        return false; // another game has it
    g_claims[path] = lock;
    return true;
}

const char kInboxReadme[] =
    "Drop an addon or plugin package (a .vcaddon file) in this folder while the game runs, or before you start it:\r\n"
    "VanaCore shows what's in it and asks whether to install it.\r\n"
    "\r\n"
    "Packages it has offered move to the done folder here.\r\n";

} // namespace

std::string utf8(const std::wstring& text)
{
    if (text.empty())
        return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(std::max(n, 0)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring wide(const std::string& text)
{
    if (text.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(std::max(n, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
    return out;
}

bool inspect(const std::wstring& install_dir, const std::wstring& path, Package& out, bool own, const Options* options)
{
    zipread::Archive a;
    return read_package(install_dir, path, out, a, own, options);
}

namespace {

bool install_as(const std::wstring& install_dir, const Package& package, std::string& error, bool own, std::wstring& kept,
                const Options* options = nullptr)
{
    Package p;
    zipread::Archive a;
    if (!read_package(install_dir, package.path, p, a, own, options) || !p.problem.empty() || p.name != package.name ||
        p.dir != package.dir) {
        error = p.problem.empty() ? "the package changed since it was read" : p.problem;
        return false;
    }
    if (own && p.plugin) {
        error = "the package holds a plugin, not an addon";
        return false;
    }
    const std::wstring beside = p.plugin ? L"\\plugins\\" + wide(p.place) : L"\\addons\\" + wide(p.dir);
    const std::wstring staging = folder(install_dir) + beside + L"\\." + wide(p.name) + L".installing";
    if (exists(staging))
        remove_tree(staging);
    Aside other; // the copy in another folder, which this one takes the place of
    const bool ok = unpack(a, p, staging, error) && set_aside(install_dir, p, other, error) &&
                    (p.plugin ? swap_in_plugin(install_dir, p, staging, error, kept) : swap_in(install_dir, p, staging, own, error, kept));
    if (!ok) {
        remove_tree(staging);
        put_back(other, p);
    } else if (!other.backup.empty()) {
        const std::wstring target = p.plugin ? plugin_dir(install_dir, p) : addon_dir(install_dir, p.name, p.dir);
        carry_over(other.backup, target);
        if (p.plugin)
            DeleteFileW((target + L"\\" + wide(p.name) + L".dll").c_str()); // (the old DLL, copied with the rest: the new one is beside the folder)
        else
            repoint_boot(install_dir, p.name, p.moves_from);
    }
    log::write(L"Addon packages: %ls %hs %hs%hs from %hs%hs%hs%hs", ok ? L"installed" : L"couldn't install", p.name.c_str(),
               p.version.c_str(), p.plugin ? (" (" + p.place + " plugin)").c_str() : p.dir != "vanacore" ? (" (" + p.dir + ")").c_str() : "",
               p.from.c_str(),
               own ? " (its own update)" : "", ok ? "" : ": ", ok ? "" : error.c_str());
    return ok;
}

} // namespace

bool install(const std::wstring& install_dir, const Package& package, std::string& error, const Options* options)
{
    std::wstring kept;
    return install_as(install_dir, package, error, false, kept, options);
}

bool install_own(const std::wstring& install_dir, const Package& package, std::wstring& backup, std::string& error)
{
    backup.clear();
    return install_as(install_dir, package, error, true, backup);
}

bool restore_own(const std::wstring& install_dir, const std::string& name, const std::wstring& backup)
{
    const std::wstring target = addon_dir(install_dir, name);
    const std::wstring failed = folder(install_dir) + L"\\addons\\vanacore\\." + wide(name) + L".failed";
    if (backup.empty() || !exists(backup))
        return false;
    if (exists(failed))
        remove_tree(failed);
    if (exists(target) && !MoveFileExW(target.c_str(), failed.c_str(), 0))
        return false;
    if (!MoveFileExW(backup.c_str(), target.c_str(), 0)) {
        MoveFileExW(failed.c_str(), target.c_str(), 0);
        return false;
    }
    remove_tree(failed);
    log::write(L"Addon packages: %hs put back from %ls", name.c_str(), backup.c_str());
    return true;
}

bool load_at_start(const std::wstring& install_dir, const std::string& name, const std::string& boot, const std::string& host,
                   const std::string& dir)
{
    const std::string load = host.empty() ? "/addon load " : "/plugin load ";
    const std::string word = host.empty() ? (dir.empty() ? std::string("vanacore") : dir) : host; // the line's last word
    const std::wstring scripts = folder(install_dir) + L"\\scripts";
    const std::wstring path = scripts + L"\\" + std::wstring(boot.begin(), boot.end());
    std::string text;
    if (!read_script(path, text)) { // there, but not read whole: left as it is
        log::write(L"Addon packages: couldn't read %ls, so %hs isn't added to it", path.c_str(), name.c_str());
        return false;
    }
    const std::string bom = text.starts_with("\xEF\xBB\xBF") ? text.substr(0, 3) : "";
    text.erase(0, bom.size());
    for (size_t start = 0; start < text.size();) {
        const size_t end = std::min(text.find('\n', start), text.size());
        LoadLine line;
        const bool loads = read_load_line(text.substr(start, end - start), load, line);
        start = end + 1;
        if (!loads)
            continue;
        if (line.said.empty() && host.empty())
            line.said = "vanacore"; // (an addon's line that names no folder is VanaCore's)
        if ((line.said.empty() || line.said == word) && take_name(line, name))
            return true; // loaded by a line already
    }
    const std::string eol = text.find("\r\n") != std::string::npos || text.empty() ? "\r\n" : "\n";
    if (!text.empty() && text.back() != '\n')
        text += eol;
    text += load + name + " " + word + eol;
    make_dirs(scripts);
    return write_script(path, bom + text);
}

std::wstring inbox(const std::wstring& install_dir)
{
    return folder(install_dir) + L"\\addons\\install";
}

bool queue(const std::wstring& install_dir, const std::wstring& path, std::string& error)
{
    const std::wstring dir = inbox(install_dir);
    make_dirs(dir);
    std::wstring file = path.substr(path.find_last_of(L"\\/") + 1);
    const size_t dot = file.rfind(L'.');
    const std::wstring stem = dot == std::wstring::npos ? file : file.substr(0, dot);
    std::wstring target = dir + L"\\" + stem + L".vcaddon";
    for (int n = 2; exists(target) && n < 100; ++n)
        target = dir + L"\\" + stem + L" (" + std::to_wstring(n) + L").vcaddon";
    write_new(target + L".from", origin(path), CREATE_ALWAYS);
    const std::wstring part = target + L".part";
    if (!CopyFileW(path.c_str(), part.c_str(), FALSE) || !MoveFileExW(part.c_str(), target.c_str(), 0)) {
        error = "it can't be copied into " + utf8(dir) + " (error " + std::to_string(GetLastError()) + ")";
        DeleteFileW(part.c_str());
        DeleteFileW((target + L".from").c_str());
        return false;
    }
    return true;
}

void start(const wchar_t* install_dir)
{
    g_install = folder(install_dir != nullptr ? install_dir : L"");
    if (g_install.empty())
        return;
    g_running = CreateMutexW(nullptr, FALSE, running_name(g_install).c_str());
    const std::wstring dir = inbox(g_install);
    make_dirs(dir);
    if (!exists(dir + L"\\README.txt"))
        write_new(dir + L"\\README.txt", kInboxReadme);
    register_association(g_install);
}

const std::wstring& home()
{
    return g_install;
}

bool game_running(const std::wstring& install_dir)
{
    HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, running_name(install_dir).c_str());
    if (m == nullptr)
        return false;
    CloseHandle(m);
    return true;
}

std::wstring next_waiting()
{
    const ULONGLONG now = GetTickCount64();
    if (g_install.empty() || now < g_next_look)
        return {};
    g_next_look = now + 500;
    const std::wstring dir = inbox(g_install);
    WIN32_FIND_DATAW f{};
    HANDLE find = FindFirstFileW((dir + L"\\*.vcaddon").c_str(), &f);
    if (find == INVALID_HANDLE_VALUE)
        return {};
    std::wstring picked;
    do {
        const std::wstring path = dir + L"\\" + f.cFileName;
        if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 || g_claims.count(path) != 0)
            continue;
        const ULONGLONG size = (static_cast<ULONGLONG>(f.nFileSizeHigh) << 32) | f.nFileSizeLow;
        if (settled(path, size, now) && claim(path)) {
            picked = path;
            break;
        }
    } while (FindNextFileW(find, &f));
    FindClose(find);
    return picked;
}

void release(const std::wstring& path)
{
    if (auto it = g_claims.find(path); it != g_claims.end()) {
        CloseHandle(it->second);
        g_claims.erase(it);
    }
    g_sizes.erase(path);
}

void finish(const std::wstring& path)
{
    release(path);
    const std::wstring dir = inbox(g_install);
    if (g_install.empty() || _wcsnicmp(path.c_str(), (dir + L"\\").c_str(), dir.size() + 1) != 0)
        return; // a file picked elsewhere stays where it is
    // kept, not deleted: a file dragged into the folder in Finder or Explorer may have been moved, not copied
    const std::wstring done = dir + L"\\done";
    make_dirs(done);
    MoveFileExW(path.c_str(), (done + path.substr(path.find_last_of(L'\\'))).c_str(), MOVEFILE_REPLACE_EXISTING);
    DeleteFileW((path + L".from").c_str());
}

} // namespace vanacore::addonpkg
