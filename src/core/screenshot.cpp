#include "screenshot.hpp"

#include <windows.h>

#include <wincodec.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <new>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "chat.hpp"
#include "d3d8.hpp"
#include "game.hpp"
#include "plugins.hpp"
#include "graphics.hpp"
#include "imports.hpp"
#include "log.hpp"
#include "shellopen.hpp"
#include "window.hpp"

#include "../gfx/vanacore_gfx.h"

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace vanacore::screenshot {
namespace {

using d3d8::call;
namespace slot = d3d8::slot;

std::wstring g_folder;          // <install>\screenshots
bool g_default_overlays = false; // [screenshots] overlays=
std::atomic<bool> g_copy_to_clipboard{true}; // [screenshots] clipboard=
std::atomic<int> g_pending{-1}; // the next frame's shot: -1 none, 0 without VanaCore's drawing, 1 with (asked on the hook thread)
std::atomic<ULONGLONG> g_last_request{0};

// Finished (or failed) shots, from the encoding threads, for the chat log.
std::mutex g_lock;
std::deque<std::string> g_results;

// A captured frame, 24-bit BGR rows (bottom-up is not used: top row first).
struct Frame {
    UINT width = 0;
    UINT height = 0;
    UINT stride = 0;
    std::vector<BYTE> pixels;
};

void report(std::string message)
{
    const std::lock_guard lock(g_lock);
    g_results.push_back(std::move(message));
}

// A row of a Direct3D 8 surface as 24-bit BGR; false for a format a back buffer or the scene's target doesn't have.
bool row_to_bgr(DWORD format, const BYTE* row, UINT width, BYTE* out)
{
    for (UINT x = 0; x < width; ++x, out += 3) {
        switch (format) {
        case d3d8::kFormatX8R8G8B8:
        case d3d8::kFormatA8R8G8B8:
            std::memcpy(out, row + x * 4, 3); // B, G, R
            break;
        case d3d8::kFormatR5G6B5: {
            const std::uint16_t v = reinterpret_cast<const std::uint16_t*>(row)[x];
            out[0] = static_cast<BYTE>((v & 31) * 255 / 31);
            out[1] = static_cast<BYTE>(((v >> 5) & 63) * 255 / 63);
            out[2] = static_cast<BYTE>(((v >> 11) & 31) * 255 / 31);
            break;
        }
        case d3d8::kFormatX1R5G5B5:
        case d3d8::kFormatA1R5G5B5: {
            const std::uint16_t v = reinterpret_cast<const std::uint16_t*>(row)[x];
            out[0] = static_cast<BYTE>((v & 31) * 255 / 31);
            out[1] = static_cast<BYTE>(((v >> 5) & 31) * 255 / 31);
            out[2] = static_cast<BYTE>(((v >> 10) & 31) * 255 / 31);
            break;
        }
        default:
            return false;
        }
    }
    return true;
}

// `frame` made width x height from a surface's rows, `pitch` bytes apart; false and why for a format that isn't read.
bool fill(Frame& frame, DWORD format, UINT width, UINT height, const BYTE* bits, size_t pitch, std::string& error)
{
    frame.width = width;
    frame.height = height;
    frame.stride = (width * 3 + 3) & ~3u;
    frame.pixels.assign(static_cast<size_t>(frame.stride) * height, 0);
    for (UINT y = 0; y < height; ++y) {
        if (!row_to_bgr(format, bits + y * pitch, width, frame.pixels.data() + static_cast<size_t>(y) * frame.stride)) {
            error = "the picture's format (" + std::to_string(format) + ") isn't supported";
            return false;
        }
    }
    return true;
}

// Copies the back buffer into `frame`. Render targets can't be locked, so it goes through a system
// memory surface of the same format.
bool capture(void* device, Frame& frame, std::string& error)
{
    void* back = nullptr;
    if (FAILED(call(device, slot::GetBackBuffer, 0u, d3d8::kBackBufferMono, &back)) || back == nullptr) {
        error = "no back buffer";
        return false;
    }
    d3d8::SurfaceDesc desc{};
    call(back, slot::SurfaceGetDesc, &desc);
    void* copy = nullptr;
    HRESULT result = call(device, slot::CreateImageSurface, desc.width, desc.height, desc.format, &copy);
    if (SUCCEEDED(result))
        result = call(device, slot::CopyRects, back, static_cast<const RECT*>(nullptr), 0u, copy, static_cast<const POINT*>(nullptr));
    call<ULONG>(back, slot::Release);
    if (FAILED(result)) {
        if (copy != nullptr)
            call<ULONG>(copy, slot::Release);
        char text[64];
        sprintf_s(text, "the frame couldn't be copied (0x%08lX)", static_cast<unsigned long>(result));
        error = text;
        return false;
    }
    d3d8::LockedRect locked{};
    constexpr DWORD kReadOnly = 0x10; // D3DLOCK_READONLY
    if (FAILED(call(copy, slot::SurfaceLockRect, &locked, static_cast<const RECT*>(nullptr), kReadOnly))) {
        call<ULONG>(copy, slot::Release);
        error = "the frame couldn't be read";
        return false;
    }
    bool supported = false;
    try {
        supported = fill(frame, desc.format, desc.width, desc.height, static_cast<const BYTE*>(locked.bits),
                         static_cast<size_t>(locked.pitch), error);
    } catch (const std::bad_alloc&) { // the copy goes back either way: it's another 16 MB at 2560x1600
        call(copy, slot::SurfaceUnlockRect);
        call<ULONG>(copy, slot::Release);
        throw;
    }
    call(copy, slot::SurfaceUnlockRect);
    call<ULONG>(copy, slot::Release);
    return supported;
}

// Writes `frame` to `path` as a PNG. Runs on its own thread.
bool encode(const Frame& frame, const std::wstring& path, std::string& error)
{
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    IWICImagingFactory* factory = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* page = nullptr;
    HRESULT result = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (SUCCEEDED(result))
        result = factory->CreateStream(&stream);
    if (SUCCEEDED(result))
        result = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
    if (SUCCEEDED(result))
        result = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    if (SUCCEEDED(result))
        result = encoder->Initialize(stream, WICBitmapEncoderNoCache);
    if (SUCCEEDED(result))
        result = encoder->CreateNewFrame(&page, nullptr);
    if (SUCCEEDED(result))
        result = page->Initialize(nullptr);
    if (SUCCEEDED(result))
        result = page->SetSize(frame.width, frame.height);
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    if (SUCCEEDED(result))
        result = page->SetPixelFormat(&format);
    if (SUCCEEDED(result) && format != GUID_WICPixelFormat24bppBGR)
        result = E_FAIL; // the PNG encoder always takes 24-bit BGR
    if (SUCCEEDED(result))
        result = page->WritePixels(frame.height, frame.stride, static_cast<UINT>(frame.pixels.size()),
                                   const_cast<BYTE*>(frame.pixels.data()));
    if (SUCCEEDED(result))
        result = page->Commit();
    if (SUCCEEDED(result))
        result = encoder->Commit();
    if (page != nullptr)
        page->Release();
    if (encoder != nullptr)
        encoder->Release();
    if (stream != nullptr)
        stream->Release();
    if (factory != nullptr)
        factory->Release();
    if (com)
        CoUninitialize();
    if (FAILED(result)) {
        DeleteFileW(path.c_str());
        char text[64];
        sprintf_s(text, "the PNG couldn't be written (0x%08lX)", static_cast<unsigned long>(result));
        error = text;
        return false;
    }
    return true;
}

// The logged-in character's name, or "screenshot" (at the title screen, say).
std::wstring shot_name()
{
    game::PartyMember members[18];
    game::Alliance alliance;
    if (game::party(members, alliance) && members[0].active && members[0].id != 0 && !members[0].name.empty()) {
        std::wstring name;
        for (const char c : members[0].name)
            name += (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ? static_cast<wchar_t>(c) : L'_';
        return name;
    }
    return L"screenshot";
}

// screenshots\<yyyy-mm-dd>\<name>_<yyyy.mm.dd>_<hhmmss>.png, made unique if two land in a second.
std::wstring shot_path(std::wstring& relative)
{
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t day[16], stamp[32];
    swprintf_s(day, L"%04u-%02u-%02u", now.wYear, now.wMonth, now.wDay);
    swprintf_s(stamp, L"%04u.%02u.%02u_%02u%02u%02u", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    CreateDirectoryW(g_folder.c_str(), nullptr);
    const std::wstring folder = g_folder + L"\\" + day;
    CreateDirectoryW(folder.c_str(), nullptr);
    const std::wstring base = shot_name() + L"_" + stamp;
    std::wstring name = base + L".png";
    for (int n = 2; GetFileAttributesW((folder + L"\\" + name).c_str()) != INVALID_FILE_ATTRIBUTES; ++n)
        name = base + L"_" + std::to_wstring(n) + L".png";
    relative = std::wstring(L"screenshots\\") + day + L"\\" + name;
    return folder + L"\\" + name;
}

// Puts `frame` on the clipboard as a bottom-up 24-bit DIB (what paint programs and chat apps paste).
// Runs on the encoding thread.
bool copy_to_clipboard(const Frame& frame)
{
    const size_t bytes = static_cast<size_t>(frame.stride) * frame.height;
    const HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + bytes);
    if (memory == nullptr)
        return false;
    BYTE* data = static_cast<BYTE*>(GlobalLock(memory));
    if (data == nullptr) {
        GlobalFree(memory);
        return false;
    }
    BITMAPINFOHEADER header{};
    header.biSize = sizeof(header);
    header.biWidth = static_cast<LONG>(frame.width);
    header.biHeight = static_cast<LONG>(frame.height);
    header.biPlanes = 1;
    header.biBitCount = 24;
    header.biCompression = BI_RGB;
    header.biSizeImage = static_cast<DWORD>(bytes);
    std::memcpy(data, &header, sizeof(header));
    for (UINT y = 0; y < frame.height; ++y)
        std::memcpy(data + sizeof(header) + static_cast<size_t>(frame.height - 1 - y) * frame.stride,
                    frame.pixels.data() + static_cast<size_t>(y) * frame.stride, frame.stride);
    GlobalUnlock(memory);
    // another program may hold the clipboard for a moment
    bool opened = false;
    for (int attempt = 0; attempt < 10 && !opened; ++attempt) {
        opened = OpenClipboard(nullptr) != FALSE;
        if (!opened)
            Sleep(20);
    }
    if (!opened) {
        GlobalFree(memory);
        return false;
    }
    EmptyClipboard();
    const bool ok = SetClipboardData(CF_DIB, memory) != nullptr;
    if (!ok)
        GlobalFree(memory); // the clipboard owns it once set
    CloseClipboard();
    return ok;
}

std::string narrow(const std::wstring& text)
{
    std::string out;
    for (const wchar_t c : text)
        out += c < 128 ? static_cast<char>(c) : '?';
    return out;
}

// VanaCore's own drawing, which renderer=d3d12 keeps in a layer of the window's size over the frame:
// laid over the frame at the frame's size (each pixel the average of the layer's it covers).
void add_ui_layer(Frame& frame)
{
    unsigned lw = 0, lh = 0;
    std::vector<unsigned char> layer;
    if (!graphics::ui_layer(lw, lh, layer))
        return;
    for (UINT y = 0; y < frame.height; ++y) {
        const unsigned y0 = y * lh / frame.height, y1 = std::max(y0 + 1, (y + 1) * lh / frame.height);
        BYTE* out = frame.pixels.data() + static_cast<size_t>(y) * frame.stride;
        for (UINT x = 0; x < frame.width; ++x, out += 3) {
            const unsigned x0 = x * lw / frame.width, x1 = std::max(x0 + 1, (x + 1) * lw / frame.width);
            unsigned sum[4] = {0, 0, 0, 0}, n = 0;
            for (unsigned ly = y0; ly < y1 && ly < lh; ++ly)
                for (unsigned lx = x0; lx < x1 && lx < lw; ++lx, ++n) {
                    const unsigned char* p = layer.data() + (static_cast<size_t>(ly) * lw + lx) * 4;
                    sum[0] += p[0], sum[1] += p[1], sum[2] += p[2], sum[3] += p[3];
                }
            if (n == 0 || sum[3] == 0)
                continue;
            const unsigned a = sum[3] / n; // premultiplied: out = layer + frame * (1 - alpha)
            for (int c = 0; c < 3; ++c)
                out[c] = static_cast<BYTE>(std::min(255u, sum[c] / n + out[c] * (255 - a) / 255));
        }
    }
}

// What a capture says when the picture's memory can't be had: a 2560x1600 frame is 12 MB in one piece, and the 32-bit
// game can be short of a piece that size (a frame copy that wrote through no memory crashed the game, 2026-12-06)
constexpr char kNoMemory[] = "not enough memory for a picture this size";

// capture() and, `with_ui`, VanaCore's drawing laid over it; false and why when it couldn't be had, never an exception
// out of the game's Present
bool capture_frame(void* device, bool with_ui, Frame& frame, std::string& error)
{
    try {
        if (!capture(device, frame, error))
            return false;
        if (with_ui)
            add_ui_layer(frame);
        return true;
    } catch (const std::bad_alloc&) {
        frame = Frame{};
        error = kNoMemory;
        return false;
    }
}

// The window's inside, width over height, or 0 while it has no size.
float window_shape()
{
    RECT client{};
    const HWND window = window::handle();
    if (window == nullptr || !GetClientRect(window, &client) || client.right <= 0 || client.bottom <= 0)
        return 0.0f;
    return static_cast<float>(client.right) / static_cast<float>(client.bottom);
}

// `frame` given the shape it's shown at, `shape` (width over height), by its height: the back buffer is the game's
// resolution, the one it started with, and the window may since have another shape (a window maximized over the taskbar:
// a 2560x1600 frame shown at 2560x1498), with the 3D projected for the window's (graphics.cpp fix_aspect). Kept as it is
// within half a percent. Each row is a tent filter of the rows it spans, so it shrinks and grows smoothly.
void fit_shape(Frame& frame, float shape)
{
    if (!(shape > 0) || frame.width == 0 || frame.height == 0)
        return;
    const UINT height = std::max(1u, static_cast<UINT>(static_cast<float>(frame.width) / shape + 0.5f));
    if (std::abs(static_cast<int>(height) - static_cast<int>(frame.height)) <= static_cast<int>(frame.height / 200))
        return;
    std::vector<BYTE> out(static_cast<size_t>(frame.stride) * height);
    const float scale = static_cast<float>(frame.height) / static_cast<float>(height);
    const float radius = std::max(1.0f, scale); // the filter's half-width in the frame's rows
    const UINT row_bytes = frame.width * 3;
    std::vector<float> sum(row_bytes);
    for (UINT y = 0; y < height; ++y) {
        const float centre = (static_cast<float>(y) + 0.5f) * scale - 0.5f;
        const int first = std::max(0, static_cast<int>(std::ceil(centre - radius)));
        const int last = std::min(static_cast<int>(frame.height) - 1, static_cast<int>(std::floor(centre + radius)));
        std::fill(sum.begin(), sum.end(), 0.0f);
        float total = 0.0f;
        for (int sy = first; sy <= last; ++sy) {
            const float weight = 1.0f - std::abs(static_cast<float>(sy) - centre) / radius;
            if (weight <= 0.0f)
                continue;
            total += weight;
            const BYTE* row = frame.pixels.data() + static_cast<size_t>(sy) * frame.stride;
            for (UINT i = 0; i < row_bytes; ++i)
                sum[i] += row[i] * weight;
        }
        BYTE* row = out.data() + static_cast<size_t>(y) * frame.stride;
        if (total <= 0.0f) {
            const int nearest = std::clamp(static_cast<int>(centre + 0.5f), 0, static_cast<int>(frame.height) - 1);
            std::memcpy(row, frame.pixels.data() + static_cast<size_t>(nearest) * frame.stride, row_bytes);
            continue;
        }
        for (UINT i = 0; i < row_bytes; ++i)
            row[i] = static_cast<BYTE>(std::min(255.0f, sum[i] / total + 0.5f));
    }
    frame.height = height;
    frame.pixels = std::move(out);
}

// `frame` written as a PNG under screenshots\ (and put on the clipboard), off the game's thread; the chat log says where
void save(Frame frame)
{
    std::wstring relative;
    const std::wstring path = shot_path(relative);
    const float shape = window_shape(); // (read here, on the game's thread)
    // Encoding a PNG takes a while: off the game's thread.
    const bool clipboard = g_copy_to_clipboard;
    std::thread([frame = std::move(frame), path, relative, clipboard, shape]() mutable {
        try {
            fit_shape(frame, shape);
        } catch (const std::bad_alloc&) {
            log::write(L"Screenshot: no memory to give the picture the window's shape: saved at the game's resolution");
        }
        std::string problem;
        if (encode(frame, path, problem)) {
            log::write(L"Screenshot: %ls (%ux%u)", path.c_str(), frame.width, frame.height);
            std::string message = "Screenshot saved: " + narrow(relative);
            if (clipboard) {
                if (copy_to_clipboard(frame)) {
                    message += " (copied to the clipboard)";
                } else {
                    log::write(L"Screenshot: the clipboard couldn't be set");
                    message += " (couldn't copy it to the clipboard)";
                }
            }
            report(message);
        } else {
            log::write(L"Screenshot: %ls: %hs", path.c_str(), problem.c_str());
            report("Screenshot failed: " + problem);
        }
    }).detach();
}

void take(void* device, bool with_ui)
{
    Frame frame;
    std::string error;
    if (!capture_frame(device, with_ui, frame, error)) {
        log::write(L"Screenshot: %hs", error.c_str());
        report("Screenshot failed: " + error);
        return;
    }
    save(std::move(frame));
}

// ---- settings --------------------------------------------------------------------------------

bool read_overlays(const wchar_t* ini)
{
    return ini == nullptr || ini[0] == L'\0' || GetPrivateProfileIntW(L"screenshots", L"overlays", 1, ini) != 0;
}

// [screenshots] clipboard=: on unless the file says 0
bool read_clipboard(const wchar_t* ini)
{
    return ini == nullptr || ini[0] == L'\0' || GetPrivateProfileIntW(L"screenshots", L"clipboard", 1, ini) != 0;
}

// ---- the game's own screenshots ----------------------------------------------------------------
// The game's own screenshot key (its keyboard settings; not VanaCore's Print Screen) makes PlayOnline's
// pub\homeNN\open\ScreenShots\FinalFantasyXI\ with one CreateDirectoryA, then has PlayOnline count the files in
// ...\ScreenShots\ on a thread of its own and waits in a loop until the count comes back (retail FFXiMain 0x1C2070, and
// 0x1C2100 as it saves). PlayOnline's count gives nothing back when it can't list the folder, the same as "not done
// yet", so with ScreenShots not there, or there but not listable by this Windows account (its permissions), the game
// waits for good (issue 101). The game's CreateDirectoryA makes the folders above the one it asks for, and PlayOnline's
// listing of ...\open\ScreenShots that fails makes a missing folder and lists it again, else lists an empty one.

// Makes each folder above `path` (its last part left out), outermost first: a drive's root or a share's name just fails.
template <typename Char, typename Create>
void make_parents(std::basic_string<Char> path, Create create)
{
    static constexpr Char kSeparators[] = {Char('\\'), Char('/'), Char(0)};
    while (path.size() > 3 && (path.back() == Char('\\') || path.back() == Char('/')))
        path.pop_back();
    for (size_t at = path.find_first_of(kSeparators, 3); at != std::basic_string<Char>::npos;
         at = path.find_first_of(kSeparators, at + 1))
        create(path.substr(0, at).c_str(), nullptr);
}

using CreateDirectoryAFn = BOOL(WINAPI*)(LPCSTR path, LPSECURITY_ATTRIBUTES security);
CreateDirectoryAFn g_create_directory = nullptr;

BOOL WINAPI game_create_directory(LPCSTR path, LPSECURITY_ATTRIBUTES security)
{
    if (g_create_directory(path, security))
        return TRUE;
    if (path == nullptr || GetLastError() != ERROR_PATH_NOT_FOUND)
        return FALSE;
    make_parents(std::string(path), &CreateDirectoryA);
    const BOOL made = g_create_directory(path, security);
    const DWORD error = GetLastError();
    static bool said = false;
    if (!said) {
        said = true;
        log::write(L"Screenshots: the game's folder %hs %ls with the folders above it", path,
                   made ? L"made" : L"couldn't be made");
    }
    SetLastError(error);
    return made;
}

using FindFirstFileExWFn = decltype(&::FindFirstFileExW);
FindFirstFileExWFn g_find_first = nullptr;

// The folder a search names where it's PlayOnline's ...\open\ScreenShots\* (it writes ScreenShots\\*), else empty
std::wstring screenshots_listed(LPCWSTR search)
{
    std::wstring folder(search != nullptr ? search : L"");
    if (folder.empty() || folder.back() != L'*')
        return {};
    folder.pop_back();
    while (!folder.empty() && (folder.back() == L'\\' || folder.back() == L'/'))
        folder.pop_back();
    const size_t name = folder.find_last_of(L"\\/");
    if (name == std::wstring::npos || name == 0 || _wcsicmp(folder.c_str() + name + 1, L"ScreenShots") != 0)
        return {};
    const size_t parent = folder.find_last_of(L"\\/", name - 1);
    if (parent == std::wstring::npos || name - parent - 1 != 4 || _wcsnicmp(folder.c_str() + parent + 1, L"open", 4) != 0)
        return {};
    return folder;
}

// A listing of an empty folder of VanaCore's own (%TEMP%\VanaCore\empty), in place of a ScreenShots folder that can't be
// listed: PlayOnline counts no screenshots there, and the game goes on.
HANDLE list_nothing(FINDEX_INFO_LEVELS level, LPVOID data, FINDEX_SEARCH_OPS search, LPVOID filter, DWORD flags)
{
    wchar_t temp[MAX_PATH + 2] = {};
    const DWORD length = GetTempPathW(MAX_PATH, temp);
    if (length == 0 || length > MAX_PATH)
        return INVALID_HANDLE_VALUE;
    std::wstring folder(temp, length);
    while (!folder.empty() && (folder.back() == L'\\' || folder.back() == L'/'))
        folder.pop_back();
    folder += L"\\VanaCore";
    CreateDirectoryW(folder.c_str(), nullptr);
    folder += L"\\empty";
    CreateDirectoryW(folder.c_str(), nullptr);
    return g_find_first((folder + L"\\*").c_str(), level, data, search, filter, flags);
}

// PlayOnline's ...\open\ScreenShots\* listing, which failed with `error`: a missing folder is made (with the folders
// above it) and listed again; one that still can't be listed, Windows' permissions on it say, is listed as empty.
HANDLE list_screenshots(const std::wstring& folder, DWORD error, LPCWSTR path, FINDEX_INFO_LEVELS level, LPVOID data,
                        FINDEX_SEARCH_OPS search, LPVOID filter, DWORD flags)
{
    const bool missing = error == ERROR_PATH_NOT_FOUND || error == ERROR_FILE_NOT_FOUND;
    HANDLE found = INVALID_HANDLE_VALUE;
    DWORD listed_error = error;
    bool made = false;
    if (missing) {
        make_parents(folder, &CreateDirectoryW);
        made = CreateDirectoryW(folder.c_str(), nullptr) != FALSE;
        found = g_find_first(path, level, data, search, filter, flags);
        listed_error = found != INVALID_HANDLE_VALUE ? ERROR_SUCCESS : GetLastError();
    }
    if (found == INVALID_HANDLE_VALUE)
        found = list_nothing(level, data, search, filter, flags);
    static int said = 0;
    if (said < 3) { // a few: each press of the key lists it again
        ++said;
        if (listed_error == ERROR_SUCCESS)
            log::write(L"Screenshots: PlayOnline's %ls wasn't there for the game's screenshot: made and listed now",
                       folder.c_str());
        else
            log::write(L"Screenshots: PlayOnline can't list %ls for the game's screenshot (error %lu%ls): %ls",
                       folder.c_str(), listed_error,
                       !missing ? L"" : made ? L", made just now" : L", not there and couldn't be made",
                       found != INVALID_HANDLE_VALUE ? L"counted as empty, so the game goes on" : L"the game may stop");
    }
    SetLastError(found != INVALID_HANDLE_VALUE ? ERROR_SUCCESS : listed_error);
    return found;
}

HANDLE WINAPI polcore_find_first(LPCWSTR path, FINDEX_INFO_LEVELS level, LPVOID data, FINDEX_SEARCH_OPS search,
                                 LPVOID filter, DWORD flags)
{
    const HANDLE found = g_find_first(path, level, data, search, filter, flags);
    if (found != INVALID_HANDLE_VALUE)
        return found;
    const DWORD error = GetLastError();
    const std::wstring folder = screenshots_listed(path);
    if (folder.empty()) {
        SetLastError(error);
        return found;
    }
    return list_screenshots(folder, error, path, level, data, search, filter, flags);
}

void on_game_loaded(HMODULE module)
{
    if (!imports::hook(module, "KERNEL32.dll", "CreateDirectoryA", &game_create_directory, g_create_directory))
        log::write(L"Screenshots: the game's CreateDirectoryA couldn't be hooked: it doesn't make the folders above its "
                   L"screenshot folder");
}

// polcore.dll (or polcoreEU.dll) as it loads: its C runtime lists folders with FindFirstFileExW
void on_polcore(HMODULE module)
{
    if (!imports::hook(module, "KERNEL32.dll", "FindFirstFileExW", &polcore_find_first, g_find_first))
        log::write(L"Screenshots: PlayOnline's FindFirstFileExW couldn't be hooked: the game's own screenshot key can stop "
                   L"the game where PlayOnline's ScreenShots folder isn't there");
}

} // namespace

void install(const wchar_t* install_dir, const wchar_t* ini)
{
    imports::when_loaded(L"FFXiMain.dll", &on_game_loaded);
    imports::when_loaded(L"polcore.dll", &on_polcore);
    imports::when_loaded(L"polcoreEU.dll", &on_polcore);
    g_folder = std::wstring(install_dir) + L"\\screenshots";
    g_default_overlays = read_overlays(ini);
    g_copy_to_clipboard = read_clipboard(ini);
    log::write(L"Screenshots: Print Screen takes them (a key bind, /bind printscreen /screenshot); copied to the clipboard: %d",
               g_copy_to_clipboard ? 1 : 0);
    // Ashita's Screenshot plugin answers /screenshot, which VanaCore's commands take first (addons.cpp)
    plugins::notice("screenshot", "VanaCore takes /screenshot and Print Screen itself (screenshots\\ beside VanaCore.exe), "
                                  "so this plugin's /screenshot doesn't run. You can unload Screenshot.");
}

void open_folder()
{
    if (g_folder.empty())
        return;
    CreateDirectoryW(g_folder.c_str(), nullptr); // so it opens before the first shot
    if (!shellopen::open(g_folder))
        report("Screenshot folder couldn't be opened: " + narrow(g_folder));
}

void reload(const wchar_t* ini)
{
    if (ini != nullptr && ini[0] != L'\0') {
        g_default_overlays = read_overlays(ini);
        g_copy_to_clipboard = read_clipboard(ini);
    }
}

void request(int overlays)
{
    // One press can arrive twice (the key's message and the key's state): one shot per press.
    const ULONGLONG now = GetTickCount64();
    if (g_pending >= 0 || now - g_last_request < 300)
        return;
    g_last_request = now;
    g_pending = overlays < 0 ? (g_default_overlays ? 1 : 0) : (overlays != 0 ? 1 : 0);
}

namespace {

// capture()'s requests, taken in before_overlay (without VanaCore's drawing) or after_overlay (with it)
struct CodeCapture {
    bool overlays = false;
    Captured done;
};
std::mutex g_captures_lock;
std::vector<CodeCapture> g_captures;
std::atomic<bool> g_capture_waiting{false};

// Each caller its frame: the last one takes the frame's pixels, the others a copy (12 MB each at 2560x1600: one that can't be
// had fails that caller). A caller running out of memory itself is logged, not let out into the game's Present.
void deliver(const std::vector<Captured*>& callers, bool ok, Frame& frame, const std::string& error)
{
    for (size_t i = 0; i < callers.size(); ++i) {
        bool each_ok = ok;
        std::string each_error = error;
        std::vector<unsigned char> pixels;
        try {
            if (i + 1 == callers.size())
                pixels = std::move(frame.pixels);
            else if (ok)
                pixels = frame.pixels;
        } catch (const std::bad_alloc&) {
            each_ok = false;
            each_error = kNoMemory;
        }
        try {
            (*callers[i])(each_ok, each_ok ? frame.width : 0, each_ok ? frame.height : 0, each_ok ? frame.stride : 0,
                          std::move(pixels), std::move(each_error));
        } catch (const std::bad_alloc&) {
            log::write(L"Screenshot: a caller ran out of memory with the picture");
        }
    }
}

void deliver(std::vector<CodeCapture>& due, bool ok, Frame& frame, const std::string& error)
{
    std::vector<Captured*> callers;
    callers.reserve(due.size());
    for (CodeCapture& each : due)
        callers.push_back(&each.done);
    deliver(callers, ok, frame, error);
}

// capture()'s requests with (or without) VanaCore's drawing, taken off the list
std::vector<CodeCapture> due_captures(bool overlays)
{
    std::vector<CodeCapture> due;
    if (!g_capture_waiting)
        return due;
    {
        const std::lock_guard lock(g_captures_lock);
        for (auto it = g_captures.begin(); it != g_captures.end();) {
            if (it->overlays == overlays) {
                due.push_back(std::move(*it));
                it = g_captures.erase(it);
            } else {
                ++it;
            }
        }
        g_capture_waiting = !g_captures.empty();
    }
    return due;
}

// The shots with VanaCore's drawing (Print Screen's, capture()'s overlays true), taken after it
void run_captures(void* device)
{
    std::vector<CodeCapture> due = due_captures(true);
    if (due.empty())
        return;
    Frame frame;
    std::string error;
    const bool ok = capture_frame(device, true, frame, error);
    if (!ok)
        log::write(L"Screenshot (asked by code): %hs", error.c_str());
    deliver(due, ok, frame, error);
}

// The shots without VanaCore's drawing (Print Screen's with /screenshot hide or overlays=0, capture()'s overlays false): the
// frame copied before VanaCore draws, held, then VanaCore's True Font text over the game's windows laid on it once that's
// drawn (game_text_drawn), as it's the game's own interface in another font, not an overlay: the chat log's lines, the
// menus', lists' and bars' text. VanaCore's layer holds that alone then: its label, the FPS counter and ImGui come after,
// addons' and plugins' text is in the frame after the copy. Given out without it at after_overlay if that never came (the
// interface hidden).
struct Held {
    bool active = false;
    bool file = false; // a PNG (Print Screen's)
    std::vector<CodeCapture> code;
    Frame frame;
    bool ok = false;
    std::string error;
};
Held g_held;

void hold(void* device)
{
    const bool file = g_pending == 0;
    if (file)
        g_pending = -1;
    std::vector<CodeCapture> code = due_captures(false);
    if (!file && code.empty())
        return;
    g_held = Held{};
    g_held.active = true, g_held.file = file, g_held.code = std::move(code);
    g_held.ok = capture_frame(device, false, g_held.frame, g_held.error);
}

void give_held(bool with_text)
{
    if (!g_held.active)
        return;
    Held held = std::move(g_held);
    g_held = Held{};
    if (held.ok && with_text) {
        try {
            add_ui_layer(held.frame);
        } catch (const std::bad_alloc&) {
            log::write(L"Screenshot: no memory for True Font's text over the picture: taken without it");
        }
    }
    if (!held.ok) {
        log::write(L"Screenshot: %hs", held.error.c_str());
        if (held.file)
            report("Screenshot failed: " + held.error);
    } else if (held.file) {
        if (held.code.empty()) {
            save(std::move(held.frame));
        } else {
            try {
                save(held.frame); // (a copy: the code's callers have the frame below)
            } catch (const std::bad_alloc&) {
                log::write(L"Screenshot: %hs", kNoMemory);
                report(std::string("Screenshot failed: ") + kNoMemory);
            }
        }
    }
    if (!held.code.empty())
        deliver(held.code, held.ok, held.frame, held.error);
}

// capture()'s requests for the scene without the game's interface (ui false). The renderer copies a frame's scene just before
// the interface is drawn (vanacore_gfx_scene_shot): asked for at one Present, taken while the next frame is drawn, read at that
// frame's Present. A screen with no 3D scene (the title's menus, a loading screen) never has one: given up after kSceneWait.
std::vector<Captured> g_scene_captures; // under g_captures_lock
std::atomic<bool> g_scene_waiting{false};
ULONGLONG g_scene_asked = 0;           // when the renderer was asked (the game's thread); 0: not yet
constexpr ULONGLONG kSceneWait = 3000; // milliseconds

// The renderer's copy into `frame`, once there is one. True when the wait is over: `ok` and `error` then say how.
bool take_scene(Frame& frame, bool& ok, std::string& error)
{
    ok = false;
    if (!graphics::active()) {
        error = "the scene without the game's interface needs renderer=d3d12 or d3d11";
        return true;
    }
    const ULONGLONG now = GetTickCount64();
    if (g_scene_asked == 0) {
        vanacore_gfx_scene_shot_want(1);
        g_scene_asked = now;
        return false;
    }
    uint32_t width = 0, height = 0, format = 0;
    if (!vanacore_gfx_scene_shot(&width, &height, &format, nullptr, 0)) {
        if (now - g_scene_asked < kSceneWait)
            return false;
        vanacore_gfx_scene_shot_want(0);
        g_scene_asked = 0;
        error = "no 3D scene was drawn in 3 seconds (a screen that is all interface?): take it with ui true";
        return true;
    }
    g_scene_asked = 0;
    const size_t pitch = static_cast<size_t>(width) * 4; // (two bytes a pixel in a 16-bit mode: room for either)
    std::vector<BYTE> rows(pitch * height, 0);
    vanacore_gfx_scene_shot(&width, &height, &format, rows.data(), static_cast<uint32_t>(pitch));
    ok = fill(frame, format, width, height, rows.data(), pitch, error);
    return true;
}

void run_scene_captures()
{
    if (!g_scene_waiting)
        return;
    Frame frame;
    std::string error;
    bool ok = false;
    try {
        if (!take_scene(frame, ok, error))
            return;
    } catch (const std::bad_alloc&) {
        frame = Frame{};
        ok = false;
        error = kNoMemory;
    }
    if (!ok)
        log::write(L"Screenshot (scene, asked by code): %hs", error.c_str());
    std::vector<Captured> due;
    {
        const std::lock_guard lock(g_captures_lock);
        due.swap(g_scene_captures);
        g_scene_waiting = false;
    }
    std::vector<Captured*> callers;
    callers.reserve(due.size());
    for (Captured& done : due)
        callers.push_back(&done);
    deliver(callers, ok, frame, error);
}

} // namespace

void capture(bool overlays, Captured done, bool ui)
{
    const std::lock_guard lock(g_captures_lock);
    if (ui) {
        g_captures.push_back({overlays, std::move(done)});
        g_capture_waiting = true;
    } else {
        g_scene_captures.push_back(std::move(done));
        g_scene_waiting = true;
    }
}

void before_overlay(void* device)
{
    run_scene_captures();
    hold(device);
}

void game_text_drawn()
{
    give_held(true);
}

void after_overlay(void* device)
{
    give_held(false); // (the interface hidden: no True Font text was drawn)
    run_captures(device);
    if (g_pending == 1) {
        g_pending = -1;
        take(device, true);
    }
}

void on_frame()
{
    std::deque<std::string> results;
    {
        const std::lock_guard lock(g_lock);
        results.swap(g_results);
    }
    for (const std::string& result : results)
        chat::write(chat::kDefaultMode, chat::header() + result, "VanaCore");
}

} // namespace vanacore::screenshot
