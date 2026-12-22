#include "bundled.h"

#include <windows.h>

#include <bcrypt.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cwctype>
#include <iterator>

#include "net.h"
#include "../exe/json.h"

#pragma comment(lib, "bcrypt.lib")

namespace vcapp::bundled {

namespace {

constexpr char kRepo[] = "CatsAndBoats/cexi-addons";
constexpr wchar_t kRaw[] = L"https://raw.githubusercontent.com/CatsAndBoats/cexi-addons/main/";
constexpr std::size_t kMostEntries = 5000;
constexpr std::size_t kMostFile = 32u << 20;
constexpr std::size_t kMostUnpacked = 256u << 20;

// The file types addons ship, as VanaCore's packages have them (addonpkg.cpp): nothing a program could be
constexpr const char* kTypes[] = {".lua", ".json", ".xml", ".xaml", ".txt", ".md", ".csv", ".ini", ".cfg", ".yml", ".yaml", ".tbl", ".addon", ".png",
                                  ".jpg", ".jpeg", ".gif", ".bmp", ".ico", ".ttf", ".otf", ".wav", ".ogg", ".mp3", ".html", ".htm", ".css"};
constexpr const char* kBareNames[] = {"license", "licence", "copying", "notice", "authors", "contributors", "changelog", "readme", "version"};

bool exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::string lower(std::string s)
{
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string narrow(const std::wstring& s) // (an addon's name: ASCII)
{
    std::string out;
    for (const wchar_t c : s)
        out += static_cast<char>(c);
    return out;
}

bool is_version(const std::wstring& s)
{
    return !s.empty() && s.size() <= 24 && std::iswdigit(s[0]) && s.find_first_not_of(L"0123456789.") == std::wstring::npos;
}

// Every folder of `path` made, its parents first
bool make_dirs(const std::wstring& path)
{
    if (exists(path))
        return true;
    const std::size_t cut = path.find_last_of(L'\\');
    if (cut != std::wstring::npos && cut > 2 && !make_dirs(path.substr(0, cut)))
        return false;
    return CreateDirectoryW(path.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}

// A folder and what's in it gone. A link (a junction) inside is removed itself, never followed.
void remove_tree(const std::wstring& path)
{
    WIN32_FIND_DATAW found{};
    const HANDLE find = FindFirstFileW((path + L"\\*").c_str(), &found);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = found.cFileName, full = path + L"\\" + name;
            if (name == L"." || name == L"..")
                continue;
            const bool dir = (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            const bool link = (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
            SetFileAttributesW(full.c_str(), FILE_ATTRIBUTE_NORMAL);
            if (dir && !link)
                remove_tree(full);
            else if (dir)
                RemoveDirectoryW(full.c_str());
            else
                DeleteFileW(full.c_str());
        } while (FindNextFileW(find, &found));
        FindClose(find);
    }
    RemoveDirectoryW(path.c_str());
}

template <std::size_t N>
bool listed(const char* const (&list)[N], const std::string& word)
{
    return std::any_of(std::begin(list), std::end(list), [&](const char* each) { return word == each; });
}

// A path's parts all plain names ("/" between them): none empty, . or .., none ending in a dot or space
bool plain_path(const std::string& path)
{
    std::string part;
    for (const char c : path + "/") {
        if (c == '/') {
            if (part.empty() || part.back() == '.' || part.back() == ' ')
                return false;
            part.clear();
        } else if (std::isalnum(static_cast<unsigned char>(c)) || std::string(" ._-+()[]&'@").find(c) != std::string::npos) {
            part += c;
        } else {
            return false;
        }
    }
    return true;
}

// A file that may be written: a plain path, a type addons ship
bool safe(const std::string& path)
{
    if (path.size() > 160 || !plain_path(path))
        return false;
    const std::string file = lower(path.substr(path.find_last_of('/') + 1));
    const std::size_t dot = file.find_last_of('.');
    return dot == std::string::npos ? listed(kBareNames, file) : listed(kTypes, file.substr(dot));
}

// A path's characters as an address has them (the "/" between its folders kept)
std::wstring url_path(const std::string& path)
{
    static const wchar_t kHex[] = L"0123456789ABCDEF";
    std::wstring out;
    for (const char c : path) {
        const auto u = static_cast<unsigned char>(c);
        if (std::isalnum(u) || std::string("/._-").find(c) != std::string::npos)
            out += static_cast<wchar_t>(u);
        else
            out += {L'%', kHex[u >> 4], kHex[u & 15]};
    }
    return out;
}

// The catalogue's hash of a file: the first 6 hex digits of its SHA-1 ("" when Windows can't)
std::string short_hash(const std::string& data)
{
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    unsigned char digest[20] = {};
    std::string hex;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, nullptr, 0) == 0 && BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0 &&
        BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())), static_cast<ULONG>(data.size()), 0) == 0 &&
        BCryptFinishHash(hash, digest, sizeof digest, 0) == 0) {
        static const char kHex[] = "0123456789abcdef";
        for (int i = 0; i < 3; ++i)
            hex += {kHex[digest[i] >> 4], kHex[digest[i] & 15]};
    }
    if (hash != nullptr)
        BCryptDestroyHash(hash);
    if (alg != nullptr)
        BCryptCloseAlgorithmProvider(alg, 0);
    return hex;
}

std::wstring local(std::string path) // ("fonts/a.ttf": fonts\a.ttf)
{
    std::replace(path.begin(), path.end(), '/', '\\');
    return net::wide(path);
}

// A file read whole; false when it isn't there, can't be read, or is bigger than any an addon has
bool read_file(const std::wstring& path, std::string& data)
{
    data.clear();
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(file, &size) && size.QuadPart <= static_cast<LONGLONG>(kMostFile);
    if (ok && size.QuadPart > 0) {
        data.resize(static_cast<std::size_t>(size.QuadPart));
        DWORD got = 0;
        ok = ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &got, nullptr) && got == data.size();
    }
    CloseHandle(file);
    return ok;
}

// What `from` has that `to` hasn't (a player's own sounds and pictures, put in the addon's folder) copied over; links left out
bool copy_rest(const std::wstring& from, const std::wstring& to)
{
    WIN32_FIND_DATAW found{};
    const HANDLE find = FindFirstFileW((from + L"\\*").c_str(), &found);
    if (find == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    bool ok = true;
    do {
        const std::wstring name = found.cFileName, source = from + L"\\" + name, target = to + L"\\" + name;
        if (name == L"." || name == L".." || (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
            continue;
        if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
            ok = copy_rest(source, target);
        else if (!exists(target))
            ok = make_dirs(to) && CopyFileW(source.c_str(), target.c_str(), TRUE);
    } while (ok && FindNextFileW(find, &found));
    FindClose(find);
    return ok;
}

// The version in the .vcaddon.json of an addon that came as a package (VanaCore's addonpkg.cpp writes it, and VanaStore goes
// by it) moved to `version`; one without the file is left without
void mark_version(const std::wstring& folder, const std::wstring& version)
{
    const std::wstring path = folder + L"\\.vcaddon.json";
    std::string text;
    json::Value marker;
    if (!read_file(path, text) || !json::parse(text, marker) || marker["version"].str().empty())
        return;
    const std::string was = "\"" + marker["version"].str() + "\"";
    const std::size_t key = text.find("\"version\""), at = key == std::string::npos ? key : text.find(was, key + sizeof "\"version\"" - 1);
    if (at != std::string::npos)
        net::write_file(path, text.replace(at, was.size(), "\"" + narrow(version) + "\""));
}

std::wstring staging_of(const std::wstring& dir, const Addon& addon)
{
    return dir + L"\\cache\\bundled\\" + addon.name;
}

std::wstring folder_of(const std::wstring& dir, const Addon& addon)
{
    return dir + L"\\addons\\vanacore\\" + addon.name;
}

// `addon.version = '...'` in a main file's text, "" without one
std::wstring version_in(const std::string& lua)
{
    constexpr std::size_t kKey = sizeof "addon.version" - 1;
    for (std::size_t at = 0; (at = lua.find("addon.version", at)) != std::string::npos; at += kKey) {
        const std::size_t line = lua.find_last_of('\n', at), from = line == std::string::npos ? 0 : line + 1;
        if (lua.find_first_not_of(" \t", from) != at) // (in the middle of a line: a comment, or a use of it)
            continue;
        std::size_t p = lua.find_first_not_of(" \t", at + kKey);
        if (p == std::string::npos || lua[p] != '=')
            continue;
        p = lua.find_first_not_of(" \t", p + 1);
        if (p == std::string::npos || (lua[p] != '\'' && lua[p] != '"'))
            continue;
        const std::size_t end = lua.find(lua[p], p + 1);
        return end == std::string::npos ? L"" : net::wide(lua.substr(p + 1, end - p - 1));
    }
    return {};
}

std::wstring version_of(const std::wstring& lua_path)
{
    const HANDLE file = CreateFileW(lua_path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return {};
    std::string text(64 * 1024, '\0');
    DWORD got = 0;
    if (!ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &got, nullptr))
        got = 0;
    CloseHandle(file);
    text.resize(got);
    const std::wstring version = version_in(text);
    return version.empty() ? L"0" : version; // (there, without a version: any release is newer)
}

// The number at `at` in a version, `at` then past its dot
unsigned long part(const std::wstring& s, std::size_t& at)
{
    unsigned long n = 0;
    for (; at < s.size() && s[at] != L'.'; ++at)
        if (std::iswdigit(s[at]))
            n = n * 10 + static_cast<unsigned long>(s[at] - L'0');
    ++at;
    return n;
}

} // namespace

const wchar_t* const kCatalogue = L"https://raw.githubusercontent.com/CatsAndBoats/cexi-addons/main/addons.json";

const std::vector<Addon>& list()
{
    static const std::vector<Addon> all = {
        {L"vanastore", L"VanaStore", true},
        {L"auctionhouse-vanacore", L"Auction House", false},
        {L"clawmark-vanacore", L"Clawmark", false},
        {L"partyfinder-vanacore", L"Party Finder", false},
        {L"vanacam", L"VanaCam", false},
        {L"vanamaps", L"VanaMaps", false},
        {L"vanaradio", L"VanaRadio", false},
    };
    return all;
}

int compare(const std::wstring& a, const std::wstring& b)
{
    for (std::size_t i = 0, j = 0; i < a.size() || j < b.size();) {
        const unsigned long x = part(a, i), y = part(b, j);
        if (x != y)
            return x < y ? -1 : 1;
    }
    return 0;
}

bool find_release(const json::Value& catalogue, const Addon& addon, Release& out)
{
    out = {};
    const std::string name = narrow(addon.name);
    for (const auto& [id, entry] : catalogue["addons"].members) {
        const auto& targets = entry["targets"].items;
        if (entry["install"].str() != name || entry["source"]["repo"].str() != kRepo ||
            std::none_of(targets.begin(), targets.end(), [](const json::Value& t) { return t.str() == "vanacore"; }))
            continue;
        const std::string& manifest = entry["manifest"].str();
        out.version = net::wide(entry["launcher"]["v"].str());
        out.manifest = kRaw + url_path(manifest);
        out.base = kRaw + url_path("addons/vanacore/" + name + "/");
        return is_version(out.version) && plain_path(manifest);
    }
    return false;
}

std::set<std::wstring> not_for_retail(const json::Value& catalogue)
{
    std::set<std::wstring> out;
    for (const auto& [id, entry] : catalogue["addons"].members)
        if (entry["flags"]["no_retail"].is_true())
            for (const json::Value& target : entry["targets"].items)
                out.insert(net::wide(lower((entry["flags"]["is_plugin"].is_true() ? "plugin" : target.str()) + "\\" + entry["install"].str())));
    return out;
}

bool read_manifest(const json::Value& manifest, const Addon& addon, Release& out)
{
    out.files.clear();
    std::uint64_t total = 0;
    std::set<std::string> seen;
    for (const auto& [path, file] : manifest["files"].members) {
        const double size = file["s"].number;
        const std::string hash = lower(file["h"].str());
        if (!safe(path) || hash.size() != 6 || !(size >= 0 && size <= kMostFile) || !seen.insert(lower(path)).second)
            return false;
        out.files.push_back({path, hash, static_cast<std::size_t>(size)});
        total += out.files.back().size;
    }
    return total <= kMostUnpacked && out.files.size() <= kMostEntries && seen.count(narrow(addon.name) + ".lua") != 0;
}

bool matches(const File& file, const std::string& data)
{
    return data.size() == file.size && short_hash(data) == file.hash;
}

std::wstring address(const Release& release, const File& file)
{
    return release.base + url_path(file.path);
}

bool linked(const std::wstring& dir, const Addon& addon)
{
    const DWORD attributes = GetFileAttributesW(folder_of(dir, addon).c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

std::wstring installed(const std::wstring& dir, const Addon& addon)
{
    return version_of(folder_of(dir, addon) + L"\\" + addon.name + L".lua");
}

bool stage(const std::wstring& dir, const Addon& addon, const Release& release, std::vector<File>& missing, std::wstring& why)
{
    const std::wstring target = folder_of(dir, addon), staging = staging_of(dir, addon);
    remove_tree(staging); // (one the App was closed in the middle of)
    missing.clear();
    std::string data;
    for (const File& file : release.files) {
        if (!read_file(target + L"\\" + local(file.path), data) || !matches(file, data))
            missing.push_back(file);
        else if (!put(dir, addon, file, data, why))
            return false;
    }
    return true;
}

bool put(const std::wstring& dir, const Addon& addon, const File& file, const std::string& data, std::wstring& why)
{
    const std::wstring path = staging_of(dir, addon) + L"\\" + local(file.path);
    if (make_dirs(path.substr(0, path.find_last_of(L'\\'))) && net::write_file(path, data))
        return true;
    why = L"VanaCore's folder can't be written to";
    return false;
}

void discard(const std::wstring& dir, const Addon& addon)
{
    remove_tree(staging_of(dir, addon));
}

bool install(const std::wstring& dir, const Addon& addon, const Release& release, std::wstring& why)
{
    const std::wstring target = folder_of(dir, addon), staging = staging_of(dir, addon);
    bool ok = compare(version_of(staging + L"\\" + addon.name + L".lua"), release.version) == 0;
    if (!ok) // (it'd be downloaded at every start)
        why = L"its files aren't version " + release.version;
    if (ok && exists(target) && !copy_rest(target, staging)) {
        why = L"the files you added to it can't be kept";
        ok = false;
    }
    if (ok)
        mark_version(staging, release.version);
    std::wstring kept;
    if (ok && exists(target)) {
        const std::wstring was = installed(dir, addon), backups = dir + L"\\backups\\addons";
        kept = backups + L"\\" + addon.name + L" " + (is_version(was) ? was : L"0");
        remove_tree(kept);
        ok = make_dirs(backups) && MoveFileExW(target.c_str(), kept.c_str(), 0);
        if (!ok) {
            why = L"the one there can't be replaced (a file in it is open?)";
            kept.clear();
        }
    }
    if (ok && !(make_dirs(dir + L"\\addons\\vanacore") && MoveFileExW(staging.c_str(), target.c_str(), 0))) {
        why = L"VanaCore's folder can't be written to";
        ok = false;
        if (!kept.empty())
            MoveFileExW(kept.c_str(), target.c_str(), 0);
    }
    if (!ok)
        remove_tree(staging);
    return ok;
}

} // namespace vcapp::bundled
