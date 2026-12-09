#include "polnet.hpp"

#include <windows.h>

#include <iphlpapi.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "imports.hpp"
#include "log.hpp"

namespace vanacore::polnet {
namespace {

using GetIfTableFn = DWORD(WINAPI*)(PMIB_IFTABLE table, PULONG size, BOOL order);

constexpr DWORD kEvery = 500; // ms between the thread's reads: the window shows its numbers about once a second
constexpr DWORD kIdle = 5000; // ms without a call from the game before the thread stops

decltype(&::GetProcAddress) g_get_proc = nullptr;
std::atomic<GetIfTableFn> g_real{nullptr};
std::atomic<bool> g_logged{false};

// Under g_lock
SRWLOCK g_lock = SRWLOCK_INIT;
std::vector<std::uint8_t> g_copy; // the table as Windows last gave it, its own size
bool g_have = false;              // g_copy is a table read in g_order
BOOL g_order = FALSE;             // the sort order the game asks for
DWORD g_last_call = 0;            // GetTickCount of the game's last call
bool g_running = false;           // the thread is reading

class Locked {
public:
    Locked() { AcquireSRWLockExclusive(&g_lock); }
    ~Locked() { ReleaseSRWLockExclusive(&g_lock); }
    Locked(const Locked&) = delete;
    Locked& operator=(const Locked&) = delete;
};

// Windows' table in `order`, trimmed to its own size; empty if Windows has none to give
std::vector<std::uint8_t> read(BOOL order, ULONG size)
{
    std::vector<std::uint8_t> table;
    for (int tries = 0; tries < 3; ++tries) {
        table.resize(size);
        ULONG got = size;
        const DWORD result = g_real.load()(reinterpret_cast<PMIB_IFTABLE>(table.data()), &got, order);
        if (result == ERROR_INSUFFICIENT_BUFFER) {
            size = got + 1024;
            continue;
        }
        if (result != NO_ERROR)
            break;
        const auto* rows = reinterpret_cast<const MIB_IFTABLE*>(table.data());
        const std::size_t need = offsetof(MIB_IFTABLE, table) + static_cast<std::size_t>(rows->dwNumEntries) * sizeof(MIB_IFROW);
        table.resize(need <= table.size() ? need : table.size());
        return table;
    }
    return {};
}

DWORD WINAPI refresh(void*)
{
    ULONG size = 4096;
    for (;;) {
        BOOL order = FALSE;
        {
            const Locked lock;
            if (GetTickCount() - g_last_call > kIdle) {
                g_running = false;
                g_have = false;
                g_copy.clear();
                return 0;
            }
            order = g_order;
        }
        std::vector<std::uint8_t> table = read(order, size);
        if (!table.empty())
            size = static_cast<ULONG>(table.size()) + 1024;
        {
            const Locked lock;
            if (order == g_order) { // (the game asked for another order meanwhile: read again)
                g_have = !table.empty();
                g_copy.swap(table);
            }
        }
        Sleep(kEvery);
    }
}

// What polcore calls for GetIfTable
DWORD WINAPI get_if_table(PMIB_IFTABLE table, PULONG size, BOOL order)
{
    if (size != nullptr) {
        bool start = false;
        {
            const Locked lock;
            g_last_call = GetTickCount();
            if (g_have && order == g_order) {
                const auto need = static_cast<ULONG>(g_copy.size());
                if (table == nullptr || *size < need) {
                    *size = need;
                    return ERROR_INSUFFICIENT_BUFFER;
                }
                std::memcpy(table, g_copy.data(), need);
                *size = need;
                return NO_ERROR;
            }
            if (order != g_order) {
                g_order = order;
                g_have = false;
            }
            start = !g_running;
            g_running = true;
        }
        if (start) {
            if (HANDLE thread = CreateThread(nullptr, 0, &refresh, nullptr, 0, nullptr)) {
                CloseHandle(thread);
            } else {
                const Locked lock;
                g_running = false;
            }
        }
    }
    return g_real.load()(table, size, order);
}

FARPROC WINAPI get_proc_address(HMODULE module, LPCSTR name)
{
    const FARPROC found = g_get_proc(module, name);
    // (a name, not an ordinal: an ordinal's high word is 0)
    if (found == nullptr || (reinterpret_cast<std::uintptr_t>(name) >> 16) == 0 || std::strcmp(name, "GetIfTable") != 0)
        return found;
    g_real = reinterpret_cast<GetIfTableFn>(found);
    if (!g_logged.exchange(true))
        log::write(L"PlayOnline: the Network window's byte counts (GetIfTable) are read every %u ms off the game's thread",
                   static_cast<unsigned>(kEvery));
    return reinterpret_cast<FARPROC>(&get_if_table);
}

// polcore.dll (or polcoreEU.dll) as it loads, before its DllMain
void on_polcore(HMODULE module)
{
    if (!imports::hook(module, "KERNEL32.dll", "GetProcAddress", &get_proc_address, g_get_proc))
        log::write(L"PlayOnline: polcore's GetProcAddress couldn't be hooked; the Network window's byte counts are read on the "
                   L"game's thread");
}

} // namespace

void install()
{
    imports::when_loaded(L"polcore.dll", &on_polcore);
    imports::when_loaded(L"polcoreEU.dll", &on_polcore);
}

} // namespace vanacore::polnet
