/* The game's XInput check, asked once per controller product: is_xinput_device, hook_is_xinput and searched_by_game.
 * FFXiMain.dll's IsXInputDevice (a WMI query over every PnP device) found in its search callback and hooked with a cache.
 * recount_xinput: the game's count of the XInput controllers a search lists, started afresh for each search.
 * input.cpp includes this inside its namespace just before the controller search (enum_devices), which calls
 * hook_is_xinput at the game's own first search. It is no file of its own. */
#pragma once

// ---- The game's XInput check ------------------------------------------------------------------
// FFXiMain's "is this DirectInput controller an XInput one" (FUN_10008990 in the 2025-12-26 client: Microsoft's
// IsXInputDevice sample, a WMI query over every PnP device), which the search callback (FUN_100057d0) runs for each
// controller listed while the XInput switch is on. Its answer for a product is kept: it runs once per product.
// __cdecl, the product GUID (DIDEVICEINSTANCE::guidProduct). Found from the callback's two calls to it, which must agree,
// and checked by its first bytes: the calls are at the same place in retail's 2026-09 and 2026-11 clients, the function
// itself 0x120 on (FUN_10008AB0).
constexpr BYTE kIsXInputHead[] = {0x81, 0xEC, 0x84, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56, 0x57, 0x33, 0xDB,
                                  0xB9, 0x13, 0x00, 0x00, 0x00};
constexpr DWORD kIsXInputCalls[] = {0x580D, 0x587A};
constexpr size_t kIsXInputPrologue = 6; // SUB ESP,0x84
using IsXInputFn = BOOL(__cdecl*)(const GUID*);
IsXInputFn g_is_xinput = nullptr; // the game's, through the trampoline
std::atomic<bool> g_is_xinput_tried{false};
std::mutex g_xinput_answers_lock;
std::vector<std::pair<GUID, BOOL>> g_xinput_answers;

BOOL __cdecl is_xinput_device(const GUID* product)
{
    if (product == nullptr)
        return g_is_xinput(product);
    {
        const std::lock_guard lock(g_xinput_answers_lock);
        for (const auto& [known, answer] : g_xinput_answers)
            if (IsEqualGUID(known, *product))
                return answer;
    }
    const BOOL answer = g_is_xinput(product);
    const std::lock_guard lock(g_xinput_answers_lock);
    g_xinput_answers.emplace_back(*product, answer);
    return answer;
}

// The game's IsXInputDevice, or nullptr if the code isn't the one VanaCore knows.
BYTE* find_is_xinput(BYTE* game)
{
    __try {
        BYTE* target = nullptr;
        for (const DWORD call : kIsXInputCalls) {
            LONG offset = 0;
            std::memcpy(&offset, game + call + 1, sizeof offset);
            BYTE* const called = game + call + 5 + offset;
            if (game[call] != 0xE8 || (target != nullptr && called != target))
                return nullptr;
            target = called;
        }
        return std::memcmp(target, kIsXInputHead, sizeof kIsXInputHead) == 0 ? target : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// From the game's first controller search, on its thread: nothing runs the check meanwhile.
void hook_is_xinput()
{
    BYTE* game = reinterpret_cast<BYTE*>(GetModuleHandleW(L"FFXiMain.dll"));
    BYTE* const check = game != nullptr ? find_is_xinput(game) : nullptr;
    if (check == nullptr) {
        log::write(L"Input: this client's XInput check isn't the one VanaCore knows; each controller search still asks WMI");
        return;
    }
    if (!imports::detour(reinterpret_cast<IsXInputFn>(check), kIsXInputPrologue, &is_xinput_device,
                         g_is_xinput)) {
        log::write(L"Input: the game's XInput check couldn't be hooked; each controller search still asks WMI");
        return;
    }
    log::write(L"Input: the game's XInput check (a slow WMI query) runs once per controller product");
}

// A controller search the game made (its callback is in FFXiMain.dll). In retail PlayOnline searches first, before
// FFXiMain.dll loads: the XInput check is looked for at the game's own first search, not then, where it was never found.
bool searched_by_game(LPDIENUMDEVICESCALLBACKA callback)
{
    HMODULE module = nullptr;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    return game != nullptr &&
           GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(callback), &module) &&
           module == game;
}

// The slot the game asks XInput for is its count of the XInput controllers its search listed up to the picked one (the pad
// object's 0xC9C, -1 before the first). It starts the count again only when its pad settings change, not when it searches
// again for a picked controller that isn't there yet: each of those searches (one every 90 frames) counted another XInput
// pad on, so the picked one was read from a slot that isn't its own once it was plugged in. Set back before every search
// the game makes. The object is found in the search callback's own code (FUN_100057d0), its bytes checked first.
// Automatic sets the count to 0 itself.
void recount_xinput(LPDIENUMDEVICESCALLBACKA callback)
{
    constexpr BYTE kPadObject[] = {0x8B, 0x0D};                         // MOV ECX,[the pad object's pointer]
    constexpr BYTE kCountClear[] = {0x89, 0x81, 0x9C, 0x0C, 0x00, 0x00}; // MOV [ECX+0xC9C],EAX
    constexpr BYTE kCountOn[] = {0xFF, 0x80, 0x9C, 0x0C, 0x00, 0x00};    // INC [EAX+0xC9C]
    __try {
        const auto* code = reinterpret_cast<const BYTE*>(callback);
        if (std::memcmp(code + 0x1D, kPadObject, sizeof kPadObject) != 0 ||
            std::memcmp(code + 0x23, kCountClear, sizeof kCountClear) != 0 ||
            std::memcmp(code + 0xBD, kCountOn, sizeof kCountOn) != 0)
            return;
        BYTE* const* object = nullptr;
        std::memcpy(&object, code + 0x1F, sizeof object);
        if (*object != nullptr)
            *reinterpret_cast<int*>(*object + 0xC9C) = -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}
