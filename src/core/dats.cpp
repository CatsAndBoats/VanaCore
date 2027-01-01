#include "dats.hpp"

#include <windows.h>

#include <cstring>
#include <mutex>
#include <new>

#include "log.hpp"
#include "pivot.hpp"

namespace vanacore::dats {
namespace {

// ROM folders a client can have: ROM (1) to ROM9 for retail's expansions, more for private
// servers' own.
constexpr int kRoms = 20;
constexpr LONGLONG kMost = 256 * 1024 * 1024; // a file this size or more isn't read

struct Table {
    int rom = 0;
    std::vector<std::uint8_t> versions; // VTABLE: a byte per file id, the ROM it's in (0: none)
    std::vector<std::uint8_t> places;   // FTABLE: a u16 per file id, folder << 7 | file
};

std::once_flag g_loaded;
std::wstring g_folder;
std::vector<Table> g_tables; // ROM2 and up first (they're checked first), then ROM

} // namespace

namespace {

// Opens `file` to be read from start to end and hands its handle and size to `take`, whose answer it gives. False if it isn't
// there, is 256 MB or more, or there isn't the memory for it: the game is a 32-bit program, and a zone's model DAT read whole
// wants one free block its size, which it may not have (a 189 MB room with the largest block 177 MB, 2027-01-01: nothing caught
// the exception and the game closed as the room came in).
template <typename Take> bool with_file(const std::wstring& file, Take take)
{
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                      FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(handle, &size) && size.QuadPart < kMost;
    try {
        ok = ok && take(handle, static_cast<size_t>(size.QuadPart));
    } catch (const std::bad_alloc&) {
        log::write(L"DATs: not enough free memory in the game to read %ls (%lld MB)", file.c_str(), size.QuadPart >> 20);
        ok = false;
    }
    CloseHandle(handle);
    return ok;
}

bool read_exactly(HANDLE handle, std::uint8_t* to, size_t count)
{
    DWORD read = 0;
    return count == 0 || (ReadFile(handle, to, static_cast<DWORD>(count), &read, nullptr) && read == count);
}

} // namespace

bool read_file(const std::wstring& file, std::vector<std::uint8_t>& out)
{
    return with_file(file, [&out](HANDLE handle, size_t size) {
        out.resize(size);
        return read_exactly(handle, out.data(), size);
    });
}

namespace {

void load()
{
    g_folder = ffxi_folder();
    if (g_folder.empty())
        return;
    for (int rom = kRoms; rom >= 1; --rom) {
        const std::wstring suffix = rom == 1 ? L"" : std::to_wstring(rom);
        const std::wstring folder = rom == 1 ? g_folder : g_folder + L"ROM" + suffix + L"\\";
        Table table;
        table.rom = rom;
        if (read_file(pivot::resolve(folder + L"VTABLE" + suffix + L".DAT"), table.versions) &&
            read_file(pivot::resolve(folder + L"FTABLE" + suffix + L".DAT"), table.places))
            g_tables.push_back(std::move(table));
    }
    log::write(L"DATs: %zu file tables in %ls", g_tables.size(), g_folder.c_str());
}

} // namespace

std::wstring ffxi_folder()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return {};
    wchar_t file[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(game, file, MAX_PATH);
    std::wstring path(file, length);
    const size_t slash = path.find_last_of(L"\\/");
    return slash != std::wstring::npos ? path.substr(0, slash + 1) : std::wstring();
}

std::wstring rom_path(std::uint32_t file_id)
{
    std::call_once(g_loaded, &load);
    for (const Table& table : g_tables) {
        if (file_id >= table.versions.size() || file_id * 2 + 2 > table.places.size())
            continue;
        const std::uint8_t rom = table.versions[file_id];
        if (rom == 0)
            continue;
        const std::uint16_t place = static_cast<std::uint16_t>(table.places[file_id * 2] | (table.places[file_id * 2 + 1] << 8));
        const std::wstring folder = rom == 1 ? L"ROM" : L"ROM" + std::to_wstring(rom);
        return folder + L"\\" + std::to_wstring(place >> 7) + L"\\" + std::to_wstring(place & 0x7F) + L".DAT";
    }
    return {};
}

std::wstring path(std::uint32_t file_id)
{
    const std::wstring rom = rom_path(file_id);
    return rom.empty() ? rom : pivot::resolve(g_folder + rom);
}

bool read(std::uint32_t file_id, std::vector<std::uint8_t>& out)
{
    const std::wstring file = path(file_id);
    return !file.empty() && read_file(file, out);
}

bool read_without_models(std::uint32_t file_id, std::vector<std::uint8_t>& out)
{
    constexpr std::uint32_t kTexture = 0x20, kMesh = 0x2E;
    out.clear();
    const std::wstring file = path(file_id);
    const bool ok = !file.empty() && with_file(file, [&out](HANDLE handle, size_t size) {
        for (size_t at = 0; size - at >= 16;) {
            const size_t to = out.size();
            out.resize(to + 16);
            if (!read_exactly(handle, out.data() + to, 16))
                return false;
            std::uint32_t info = 0;
            std::memcpy(&info, out.data() + to + 4, 4);
            const size_t length = static_cast<size_t>(info >> 7 & 0x7FFFF) * 16;
            if (length < 16 || length > size - at)
                return true; // not a section: kept as the last one, where whoever walks them stops, as in the file read whole
            if ((info & 0x7F) == kTexture || (info & 0x7F) == kMesh) {
                out.resize(to);
                if (!SetFilePointerEx(handle, LARGE_INTEGER{{static_cast<DWORD>(length - 16), 0}}, nullptr, FILE_CURRENT))
                    return false;
            } else {
                out.resize(to + length);
                if (!read_exactly(handle, out.data() + to + 16, length - 16))
                    return false;
            }
            at += length;
        }
        return true;
    });
    if (!ok)
        out.clear();
    return ok;
}

Pieces::Pieces(std::uint32_t file_id)
{
    const std::wstring file = path(file_id);
    if (file.empty())
        return;
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(handle, &size) || size.QuadPart >= kMost) {
        CloseHandle(handle);
        return;
    }
    m_file = handle;
    m_size = static_cast<size_t>(size.QuadPart);
}

Pieces::~Pieces()
{
    if (m_file != nullptr)
        CloseHandle(m_file);
}

bool Pieces::get(std::size_t at, std::size_t length, std::vector<std::uint8_t>& out) const
{
    if (m_file == nullptr || at > m_size || length > m_size - at)
        return false;
    out.resize(length);
    return SetFilePointerEx(m_file, LARGE_INTEGER{{static_cast<DWORD>(at), 0}}, nullptr, FILE_BEGIN) && read_exactly(m_file, out.data(), length);
}

} // namespace vanacore::dats
