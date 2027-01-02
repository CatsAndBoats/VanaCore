#include "pollist.hpp"

#include <atomic>
#include <cstdint>
#include <cwchar>

#include "log.hpp"
#include "scan.hpp"

namespace vanacore::pollist {
namespace {

// app.dll's one way to open a file of its own (+0x2FC0DA): CreateFileW(path, access, FILE_SHARE_READ, 0, disposition, 0, 0),
// through a pointer app.dll fills itself. Its modes: 1 reads a file that's there, 5 reads and writes one (made if it isn't
// there), 2 makes an empty one over whatever is there. The pointer's address is the call's operand, the last 4 bytes.
constexpr char kOpen[] = "50 50 56 50 6A 01 57 8D 85 ?? ?? ?? ?? 50 FF 15 ?? ?? ?? ??";
constexpr std::ptrdiff_t kOpenAt = 16;

// PlayOnline has the file open for a few milliseconds at a time
constexpr ULONGLONG kWaitMs = 3000;
constexpr DWORD kStepMs = 5;
constexpr int kMaxLines = 20; // in the log, a start

using CreateFileFn = decltype(&::CreateFileW);
CreateFileFn* g_slot = nullptr; // app.dll's pointer, called through each time (app.dll fills it on its first use)
CreateFileFn g_call = nullptr;  // what the patched call reads: open_file

// The files: one bit each in g_unread, set while the file is there but couldn't be read
constexpr const wchar_t* kFiles[] = {L"login_w.bin", L"noramim.bin"};
std::atomic<unsigned> g_unread{0};
std::atomic<int> g_lines{0};

unsigned file_bit(const wchar_t* path)
{
    if (path == nullptr)
        return 0;
    const wchar_t* slash = wcsrchr(path, L'\\');
    const wchar_t* name = slash != nullptr ? slash + 1 : path;
    for (unsigned i = 0; i < ARRAYSIZE(kFiles); ++i)
        if (_wcsicmp(name, kFiles[i]) == 0)
            return 1u << i;
    return 0;
}

bool may_log()
{
    return g_lines.fetch_add(1, std::memory_order_relaxed) < kMaxLines;
}

HANDLE WINAPI open_file(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition, DWORD flags,
                        HANDLE templ)
{
    const unsigned bit = file_bit(path);
    if (bit == 0)
        return (*g_slot)(path, access, share, security, disposition, flags, templ);

    const bool writes = (access & GENERIC_WRITE) != 0;
    if (writes && (g_unread.load() & bit) != 0) {
        // It's there and couldn't be read, so what PlayOnline would write is an empty list
        if (may_log())
            log::write(L"PlayOnline: its saved logins couldn't be read, so they aren't written over");
        SetLastError(ERROR_SHARING_VIOLATION);
        return INVALID_HANDLE_VALUE;
    }

    const ULONGLONG start = GetTickCount64();
    HANDLE file = INVALID_HANDLE_VALUE;
    DWORD error = 0;
    bool waited = false;
    for (;;) {
        file = (*g_slot)(path, access, share, security, disposition, flags, templ);
        error = GetLastError();
        if (file != INVALID_HANDLE_VALUE || error != ERROR_SHARING_VIOLATION || GetTickCount64() - start >= kWaitMs)
            break;
        waited = true;
        Sleep(kStepMs);
    }
    if (!writes) {
        const bool unread = file == INVALID_HANDLE_VALUE && error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND;
        if (unread)
            g_unread.fetch_or(bit);
        else
            g_unread.fetch_and(~bit);
    }
    if ((waited || (file == INVALID_HANDLE_VALUE && error != ERROR_FILE_NOT_FOUND)) && may_log())
        log::write(L"PlayOnline: its saved logins were in use by another program when it went to %ls them: %ls after %llu ms (%lu)",
                   writes ? L"write" : L"read", file != INVALID_HANDLE_VALUE ? L"opened" : L"not opened",
                   GetTickCount64() - start, file != INVALID_HANDLE_VALUE ? 0ul : error);
    SetLastError(error);
    return file;
}

} // namespace

void on_app(HMODULE module)
{
    const std::uintptr_t site = scan::find(module, kOpen);
    if (site == 0) {
        log::write(L"PlayOnline: app.dll's file open wasn't found; several PlayOnlines starting at once can lose the saved logins");
        return;
    }
    g_slot = scan::operand<CreateFileFn*>(site, kOpenAt);
    g_call = &open_file;
    CreateFileFn* const ours = &g_call;
    if (!scan::write_code(site + kOpenAt, &ours, sizeof(ours)))
        log::write(L"PlayOnline: app.dll's file open couldn't be patched; several PlayOnlines starting at once can lose the saved "
                   L"logins");
}

} // namespace vanacore::pollist
