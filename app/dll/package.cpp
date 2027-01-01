// A server's own addon, installed (package.h). C++20, as src\core\addonpkg.hpp is.
#include "package.h"

#include <windows.h>

#include <cstdarg>
#include <cwchar>
#include <fstream>
#include <iterator>
#include <mutex>

#include "../../src/core/addonpkg.hpp"
#include "../../src/core/json.hpp"
#include "../../src/core/log.hpp"
#include "../../src/shared/vanacore/files.hpp"
#include "../../src/shared/vanacore/log_file.hpp"
#include "bundled.h"
#include "net.h"

// What addonpkg.cpp asks of the rest of VanaCore.Core: its log, which is logs\vanacore.log here too, and the .vcaddon file
// type, which only the game sets up
namespace {
std::mutex g_log_mutex;
std::wstring g_log_dir;
} // namespace

namespace vanacore::log {
void write(const wchar_t* format, ...)
{
    wchar_t text[2048] = {};
    va_list args;
    va_start(args, format);
    _vsnwprintf_s(text, _TRUNCATE, format, args);
    va_end(args);
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (g_log_dir.empty())
        return;
    LogFile file;
    file.open(g_log_dir);
    file.write(L"VanaCore App: " + std::wstring(text));
    file.close();
}
} // namespace vanacore::log

namespace vanacore::addonpkg {
void register_association(const std::wstring&) {}
} // namespace vanacore::addonpkg

namespace vcapp::package {

namespace {

namespace pkg = vanacore::addonpkg;

std::wstring folder_of(const std::wstring& dir, const std::wstring& name)
{
    return dir + L"\\addons\\vanacore\\" + name;
}

void log_to(const std::wstring& dir)
{
    std::lock_guard<std::mutex> lock(g_log_mutex);
    g_log_dir = dir;
}

// The package's file while it's read and installed, and the note beside it of where it came from: gone after
struct Temp {
    std::wstring path;
    Temp(const std::wstring& name, const std::wstring& url, const std::string& data)
    {
        wchar_t temp[MAX_PATH + 1] = {};
        GetTempPathW(MAX_PATH, temp);
        const std::wstring folder = std::wstring(temp) + L"VanaCore";
        CreateDirectoryW(folder.c_str(), nullptr);
        const std::wstring at = folder + L"\\" + name + L"-" + std::to_wstring(GetCurrentProcessId()) + L".vcaddon";
        if (net::write_file(at + L".from", pkg::narrow(url)) && net::write_file(at, data))
            path = at;
    }
    ~Temp()
    {
        if (path.empty())
            return;
        DeleteFileW(path.c_str());
        DeleteFileW((path + L".from").c_str());
    }
    Temp(const Temp&) = delete;
    Temp& operator=(const Temp&) = delete;
};

} // namespace

bool installed(const std::wstring& dir, const std::wstring& name)
{
    return vanacore::files::is_folder(folder_of(dir, name));
}

std::wstring installed_version(const std::wstring& dir, const std::wstring& name)
{
    std::ifstream file((folder_of(dir, name) + L"\\.vcaddon.json").c_str(), std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    vanacore::json::Value marker;
    std::string error;
    return vanacore::json::parse(text, marker, error) ? pkg::wide(marker.get_string("version")) : std::wstring();
}

bool linked(const std::wstring& dir, const std::wstring& name)
{
    const DWORD attributes = GetFileAttributesW(folder_of(dir, name).c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

Result install(const std::wstring& dir, const std::wstring& name, const std::wstring& url, const std::string& data, bool busy,
               std::wstring& version, std::wstring& why)
{
    log_to(dir);
    const Temp temp(name, url, data);
    if (temp.path.empty()) {
        why = L"it couldn't be saved";
        return Result::Failed;
    }
    pkg::Package p;
    if (!pkg::inspect(dir, temp.path, p) || !p.problem.empty()) {
        why = pkg::wide(p.problem);
        return Result::Failed;
    }
    version = pkg::wide(p.version);
    if (p.plugin || p.dir != "vanacore" || _wcsicmp(pkg::wide(p.name).c_str(), name.c_str()) != 0) {
        why = L"the file is another addon's";
        return Result::Failed;
    }
    if (!p.installed_version.empty() && bundled::compare(version, pkg::wide(p.installed_version)) <= 0)
        return Result::Current;
    if (busy)
        return Result::Waiting;
    std::string error;
    if (!pkg::install(dir, p, error)) {
        why = pkg::wide(error);
        return Result::Failed;
    }
    return Result::Installed;
}

bool load_at_start(const std::wstring& dir, const std::wstring& name, const std::wstring& boot)
{
    log_to(dir);
    return pkg::load_at_start(dir, pkg::narrow(name), pkg::narrow(boot));
}

} // namespace vcapp::package
