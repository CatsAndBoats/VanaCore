#include "gamecursor.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "imports.hpp"
#include "log.hpp"

namespace vanacore::gamecursor {
namespace {

decltype(&LoadCursorFromFileA) g_load = nullptr;

using Bytes = std::vector<std::uint8_t>;

constexpr std::size_t kMaxFile = 4u << 20; // a cursor file is a few KB
constexpr std::uint8_t kSolid = 32;        // a 32-bit pixel's alpha from which it's part of the picture (of 255)

std::uint16_t u16(const Bytes& d, std::size_t at)
{
    return at + 2 <= d.size() ? static_cast<std::uint16_t>(d[at] | d[at + 1] << 8) : 0;
}

std::uint32_t u32(const Bytes& d, std::size_t at)
{
    return at + 4 <= d.size() ? static_cast<std::uint32_t>(u16(d, at)) | static_cast<std::uint32_t>(u16(d, at + 2)) << 16 : 0;
}

bool tag(const Bytes& d, std::size_t at, const char* name)
{
    return at + 4 <= d.size() && std::memcmp(d.data() + at, name, 4) == 0;
}

bool read(const std::string& path, Bytes& out)
{
    const HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    const DWORD size = GetFileSize(file, nullptr);
    DWORD got = 0;
    const bool sized = size != INVALID_FILE_SIZE && size >= 22 && size <= kMaxFile;
    if (sized)
        out.resize(size);
    const bool ok = sized && ReadFile(file, out.data(), size, &got, nullptr) && got == size;
    CloseHandle(file);
    return ok;
}

// Where the file's cursors are: a .cur is one, an animated cursor (RIFF ACON) has one in each "icon" chunk of its
// LIST "fram". False for anything else.
bool frames(const Bytes& d, std::vector<std::size_t>& out)
{
    if (!tag(d, 0, "RIFF")) {
        out.push_back(0);
        return true;
    }
    if (!tag(d, 8, "ACON"))
        return false;
    for (std::size_t at = 12; at + 8 <= d.size();) {
        const std::size_t size = u32(d, at + 4);
        if (size > d.size() - at - 8)
            return false;
        if (tag(d, at, "LIST") && tag(d, at + 8, "fram")) {
            for (std::size_t in = at + 12; in + 8 <= at + 8 + size;) {
                const std::size_t part = u32(d, in + 4);
                if (part > at + 8 + size - in - 8)
                    return false;
                if (tag(d, in, "icon"))
                    out.push_back(in + 8);
                in += 8 + part + (part & 1);
            }
        }
        at += 8 + size + (size & 1);
    }
    return !out.empty();
}

// A cursor at `at`: reserved 0, type 2, how many pictures, then 16 bytes each (its hotspot at +4 and +6, where its
// picture is at +12). False for an icon (type 1: those two are its planes and depth) or a cut-off file.
bool cursor(const Bytes& d, std::size_t at, unsigned& count)
{
    count = u16(d, at + 4);
    return u16(d, at) == 0 && u16(d, at + 2) == 2 && count >= 1 && count <= 16 && at + 6 + 16u * count <= d.size();
}

// The file's click points all at the picture's corner (0,0), as a pack that never set them leaves them.
bool unset(const Bytes& d, const std::vector<std::size_t>& at)
{
    for (const std::size_t frame : at) {
        unsigned count = 0;
        if (!cursor(d, frame, count))
            return false;
        for (unsigned i = 0; i < count; ++i)
            if (u16(d, frame + 6 + 16u * i + 4) != 0 || u16(d, frame + 6 + 16u * i + 6) != 0)
                return false;
    }
    return true;
}

// The picture's own point: the first pixel of its top row that isn't see-through (a hand's fingertip, an arrow's tip,
// both drawn pointing up and to the left). The picture is a bitmap with its rows bottom up: 32-bit ones by their
// alpha, the others (and a 32-bit one with no alpha at all) by the mask after them, a bit a pixel, 0 where it's drawn.
// False for a picture kept as a PNG, a compressed one or a cut-off one.
bool tip(const Bytes& d, std::size_t frame, POINT& out, SIZE& size)
{
    const std::size_t head = frame + u32(d, frame + 6 + 12);
    const std::uint32_t header = u32(d, head), bits = u16(d, head + 14);
    const LONG width = static_cast<LONG>(u32(d, head + 4)), height = static_cast<LONG>(u32(d, head + 8)) / 2;
    if (header < 40 || header > 124 || u32(d, head + 16) != 0 || width < 1 || width > 256 || height < 1 || height > 256 ||
        (bits != 1 && bits != 4 && bits != 8 && bits != 24 && bits != 32))
        return false;
    std::uint32_t colours = bits <= 8 ? u32(d, head + 32) : 0;
    if (bits <= 8 && colours == 0)
        colours = 1u << bits;
    const std::size_t stride = (static_cast<std::size_t>(width) * bits + 31) / 32 * 4;
    const std::size_t mask_stride = (static_cast<std::size_t>(width) + 31) / 32 * 4;
    const std::size_t pixels = head + header + 4u * colours;
    const std::size_t mask = pixels + stride * static_cast<std::size_t>(height);
    if (mask + mask_stride * static_cast<std::size_t>(height) > d.size())
        return false;
    bool alpha = false;
    for (std::size_t i = 3; bits == 32 && !alpha && i < stride * static_cast<std::size_t>(height); i += 4)
        alpha = d[pixels + i] != 0;
    size = {width, height};
    for (LONG y = 0; y < height; ++y) {
        const std::size_t row = static_cast<std::size_t>(height - 1 - y);
        for (LONG x = 0; x < width; ++x) {
            const bool drawn = alpha ? d[pixels + row * stride + static_cast<std::size_t>(x) * 4 + 3] >= kSolid
                                     : (d[mask + row * mask_stride + static_cast<std::size_t>(x) / 8] & (0x80 >> (x % 8))) == 0;
            if (drawn) {
                out = {x, y};
                return true;
            }
        }
    }
    return false;
}

// The file with every click point at `at` (in a `from` picture: scaled for a picture of another size), loaded from a copy
// in the temp folder, which is gone again at once. Null if it can't be.
HCURSOR load_with(Bytes d, const std::vector<std::size_t>& at, POINT point, SIZE from, const char* name)
{
    for (const std::size_t frame : at) {
        unsigned count = 0;
        if (!cursor(d, frame, count))
            return nullptr;
        for (unsigned i = 0; i < count; ++i) {
            const std::size_t entry = frame + 6 + 16u * i;
            const int width = d[entry] != 0 ? d[entry] : 256, height = d[entry + 1] != 0 ? d[entry + 1] : 256;
            const int x = MulDiv(point.x, width, from.cx), y = MulDiv(point.y, height, from.cy);
            d[entry + 4] = static_cast<std::uint8_t>(x), d[entry + 5] = static_cast<std::uint8_t>(x >> 8);
            d[entry + 6] = static_cast<std::uint8_t>(y), d[entry + 7] = static_cast<std::uint8_t>(y >> 8);
        }
    }
    wchar_t temp[MAX_PATH + 2] = {};
    const DWORD length = GetTempPathW(MAX_PATH, temp);
    if (length == 0 || length > MAX_PATH)
        return nullptr;
    std::wstring folder(temp, length);
    while (!folder.empty() && (folder.back() == L'\\' || folder.back() == L'/'))
        folder.pop_back();
    folder += L"\\VanaCore";
    CreateDirectoryW(folder.c_str(), nullptr);
    std::wstring copy = folder + L"\\cursor." + std::to_wstring(GetCurrentProcessId()) + L".";
    for (const char* c = name; *c != '\0'; ++c)
        copy += static_cast<wchar_t>(static_cast<unsigned char>(*c));
    const HANDLE file = CreateFileW(copy.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return nullptr;
    DWORD wrote = 0;
    const bool ok = WriteFile(file, d.data(), static_cast<DWORD>(d.size()), &wrote, nullptr) && wrote == d.size();
    CloseHandle(file);
    const HCURSOR made = ok ? LoadCursorFromFileW(copy.c_str()) : nullptr;
    DeleteFileW(copy.c_str());
    return made;
}

// One of the game's two hands (the pointer, and the pointer over something to click)?
bool hand(const char* name)
{
    return _stricmp(name, "mousenor.ani") == 0 || _stricmp(name, "mousehit.ani") == 0;
}

// A hand whose click points were never set, with them on the fingertip: the pointer's (mousenor.ani beside it) for both,
// so the two pictures stay where the pack drew them over each other (the other hand's first pixel is the top of the lines
// it draws round the fingertip). Null for any other file, a hand whose click point is set or whose pointer's is, one with
// its fingertip in the corner already, and whatever can't be read: the game's own load does those.
HCURSOR fixed(const char* path)
{
    const char* slash = std::strrchr(path, '\\');
    if (const char* other = std::strrchr(path, '/'); other != nullptr && (slash == nullptr || other > slash))
        slash = other;
    const char* name = slash != nullptr ? slash + 1 : path;
    if (!hand(name))
        return nullptr;
    Bytes file, pointer;
    std::vector<std::size_t> at, pointer_at;
    if (!read(path, file) || !frames(file, at) || !unset(file, at))
        return nullptr;
    const std::string beside = std::string(path, static_cast<std::size_t>(name - path)) + "mousenor.ani";
    const bool own = _stricmp(name, "mousenor.ani") == 0;
    if (!own && (!read(beside, pointer) || !frames(pointer, pointer_at) || !unset(pointer, pointer_at)))
        return nullptr;
    POINT point{};
    SIZE size{};
    if (!tip(own ? file : pointer, own ? at.front() : pointer_at.front(), point, size) || (point.x < 2 && point.y < 2))
        return nullptr;
    const HCURSOR made = load_with(std::move(file), at, point, size, name);
    if (made != nullptr)
        log::write(L"Cursor: %hs has its click point at its picture's corner, %ld px left of its fingertip and %ld above "
                   L"(a %ldx%ld picture); loaded with it on the fingertip",
                   name, point.x, point.y, size.cx, size.cy);
    return made;
}

HCURSOR WINAPI load_cursor_from_file(LPCSTR path)
{
    if (path != nullptr) {
        if (const HCURSOR made = fixed(path); made != nullptr)
            return made;
    }
    return g_load(path);
}

} // namespace

void hook(HMODULE game)
{
    imports::hook(game, "USER32.dll", "LoadCursorFromFileA", &load_cursor_from_file, g_load);
}

} // namespace vanacore::gamecursor
