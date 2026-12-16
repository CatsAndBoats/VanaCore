#include "dxvk.hpp"

#include <windows.h>
#include <intrin.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>

#include "d3d8.hpp"
#include "d3d9.hpp"
#include "graphics.hpp"
#include "imports.hpp"
#include "log.hpp"
#include "scan.hpp"
#include "x87.hpp"

// Ported from xiperf (github.com/xirefined/xiperf, src/glare.c, vblock.c, texpool.c and sbguard.c; Copyright (c) 2026
// xirefined, MIT License: THIRD_PARTY_NOTICES.md). The state-block guard and the texture pool share one AddRef/Release
// hook per kind of object here, and the guard leaves out what only Windows' own Direct3D 8 needed: these run on DXVK only.

namespace vanacore::dxvk {
namespace {

using d3d8::call;

// Direct3D 8 vtable slots used here
namespace vt {
constexpr int AddRef = 1;
constexpr int Release = 2;
constexpr int Reset = 14;
constexpr int CreateTexture = 20;
constexpr int CreateImageSurface = 27;
constexpr int CopyRects = 28;
constexpr int BeginStateBlock = 52;
constexpr int EndStateBlock = 53;
constexpr int ApplyStateBlock = 54;
constexpr int CaptureStateBlock = 55;
constexpr int DeleteStateBlock = 56;
constexpr int CreateStateBlock = 57;
constexpr int GetTexture = 60;
constexpr int SetTexture = 61;
constexpr int SetStreamSource = 83;
constexpr int GetStreamSource = 84;
constexpr int SetIndices = 85;
constexpr int GetIndices = 86;
// IDirect3DResource8 and what derives from it
constexpr int SetPriority = 7;
constexpr int GetType = 10;
constexpr int SetLOD = 11;        // textures
constexpr int GetLevelCount = 13; // textures
constexpr int GetLevelDesc = 14;  // textures (2D, cube and volume)
constexpr int BufferLock = 11;    // vertex buffers
constexpr int BufferGetDesc = 13; // vertex and index buffers
// IDirect3DSurface8
constexpr int SurfaceGetDesc = 8;
constexpr int SurfaceLockRect = 9;
constexpr int SurfaceUnlockRect = 10;
} // namespace vt

constexpr DWORD kTypeTexture = 3, kTypeVolumeTexture = 4, kTypeCubeTexture = 5, kTypeVertexBuffer = 6, kTypeIndexBuffer = 7;
constexpr DWORD kPoolDefault = 0, kPoolManaged = 1;
constexpr DWORD kUsageDynamic = 0x200;
constexpr DWORD kLockReadOnly = 0x10, kLockDiscard = 0x2000;
constexpr DWORD kStateBlockAll = 1;

bool g_active = false;
bool g_patched = false;    // the game's code looked for (and patched where found)
void* g_device = nullptr;  // the game's device
bool g_uncompressed = false; // [client] texture.uncompressed: the pool's smaller budget
ULONGLONG g_summary_at = 0;  // when the one summary line goes to the log

struct Counts {
    double probes = 0, probes_new = 0, actor_probes = 0, actors_shown = 0, probes_passed = 0;
    double vb_locks = 0, vb_fast = 0;
    double textures_made = 0, textures_reused = 0, textures_kept = 0, textures_let_go = 0, textures_others = 0;
    double held_taken = 0, slots_read = 0, blocks_unseen = 0;
};
Counts g_counts;

bool write_code(void* at, const void* bytes, std::size_t size)
{
    DWORD protect = 0;
    if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &protect))
        return false;
    std::memcpy(at, bytes, size);
    VirtualProtect(at, size, protect, &protect);
    FlushInstructionCache(GetCurrentProcess(), at, size);
    return true;
}

std::uintptr_t image_end(HMODULE module)
{
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    return base + nt->OptionalHeader.SizeOfImage;
}

// `pattern` in the game's code, when it's there exactly once (more than once: not sure which, so not taken)
std::uintptr_t find_once(HMODULE game, const char* pattern)
{
    const std::uintptr_t at = scan::find(game, pattern);
    if (at == 0)
        return 0;
    const std::uintptr_t end = image_end(game);
    return scan::find(at + 1, end - at - 1, pattern) == 0 ? at : 0;
}

// ---- 4. State blocks hold what they save -------------------------------------------------------------------------
//
// A Direct3D 8 state block saves the textures, vertex buffers and index buffer bound when it's made (CreateStateBlock
// with D3DSBT_ALL), recaptured or recorded, and binds them again when applied. Windows' Direct3D 8 holds a reference on
// each; DXVK's keeps plain pointers, so a block applied after the game let go of what it saved binds freed memory. Here
// each block holds a reference on each, swapped on a recapture and let go of on delete. The AddRef and Release of each
// kind of object held (its vtable) return the count less those holds, so the game's last Release says 0 as before.
//
// What a block saves comes from a mirror of what the setters bind; a slot not known (after a Reset, or a block applied
// whose content isn't known) is read back from the device only when a block saves it, and so are stream 0 and the index
// buffer always (the draws from user pointers unbind them). Before a Reset the holds on default-pool objects are let go of: the Reset fails while one
// is alive.

constexpr int kTextures = 8, kStreams = 16, kIndices = kTextures + kStreams, kSlots = kIndices + 1;
constexpr std::uint32_t kAll = (1u << kSlots) - 1;
// cppcheck-suppress intToPointerCast ; a mark, never followed
void* const kUnknown = reinterpret_cast<void*>(1); // a mirror slot not known
constexpr std::size_t kMaxHeld = 6144, kMaxBlocks = 512;

using Ref = ULONG(__stdcall*)(void*);
struct Kind {
    void** vtable = nullptr;
    Ref addref = nullptr; // what was in the vtable before
    Ref release = nullptr;
};
constexpr int kKinds = 6; // 2D, cube and volume textures, vertex and index buffers (and room for one more)
Kind g_kinds[kKinds];
int g_kind_count = 0;
std::unordered_map<void*, int> g_held; // object -> references the blocks hold on it

struct Block {
    bool exact = false;      // its content is known
    std::uint32_t mask = 0;  // the slots it saves
    std::uint32_t unknown = 0; // ... of them, those saved while not known (not held)
    void* held[kSlots] = {};
};
std::unordered_map<DWORD, Block> g_blocks;
Block g_recorded;          // the block being recorded
bool g_recording = false;
void* g_bound[kSlots];     // the mirror: what each slot binds (kUnknown if not known)

ULONG holds(void* object)
{
    if (g_held.empty())
        return 0;
    const auto it = g_held.find(object);
    return it == g_held.end() ? 0 : static_cast<ULONG>(it->second);
}

Kind* kind_of(void* object)
{
    void** const vtable = *static_cast<void***>(object);
    for (int i = 0; i < g_kind_count; ++i)
        if (g_kinds[i].vtable == vtable)
            return &g_kinds[i];
    return nullptr;
}

ULONG release_of(int kind, void* object); // below, with the texture pool

template <int K>
ULONG __stdcall kind_addref(void* object)
{
    const ULONG count = g_kinds[K].addref(object);
    const ULONG held = holds(object);
    return count > held ? count - held : 0;
}

template <int K>
ULONG __stdcall kind_release(void* object)
{
    return release_of(K, object);
}

const Ref kAddRefs[kKinds] = {&kind_addref<0>, &kind_addref<1>, &kind_addref<2>,
                              &kind_addref<3>, &kind_addref<4>, &kind_addref<5>};
const Ref kReleases[kKinds] = {&kind_release<0>, &kind_release<1>, &kind_release<2>,
                               &kind_release<3>, &kind_release<4>, &kind_release<5>};

// The object's kind, its AddRef and Release hooked the first time one is seen; nullptr if there's no room for another
Kind* hooked(void* object)
{
    if (Kind* kind = kind_of(object))
        return kind;
    if (g_kind_count >= kKinds)
        return nullptr;
    const int index = g_kind_count;
    Kind& kind = g_kinds[index];
    kind.vtable = *static_cast<void***>(object);
    if (!imports::hook_vtable(object, vt::AddRef, reinterpret_cast<void*>(kAddRefs[index]),
                              reinterpret_cast<void**>(&kind.addref))) {
        kind = {};
        return nullptr;
    }
    if (!imports::hook_vtable(object, vt::Release, reinterpret_cast<void*>(kReleases[index]),
                              reinterpret_cast<void**>(&kind.release))) {
        write_code(&kind.vtable[vt::AddRef], &kind.addref, sizeof(void*));
        kind = {};
        return nullptr;
    }
    ++g_kind_count;
    return &kind;
}

void pool_forget(void* texture); // below

// A reference held on `object` (alive: bound, or held already); the object, or nullptr when it couldn't be held
void* hold(void* object)
{
    if (object == nullptr || object == kUnknown || g_held.size() >= kMaxHeld)
        return nullptr;
    Kind* kind = hooked(object);
    if (kind == nullptr)
        return nullptr;
    kind->addref(object); // under the kind's hook: the count the game sees doesn't move
    ++g_held[object];
    ++g_counts.held_taken;
    return object;
}

void unhold(void* object)
{
    if (object == nullptr)
        return;
    const auto it = g_held.find(object);
    Kind* kind = kind_of(object);
    if (it == g_held.end() || kind == nullptr)
        return;
    if (--it->second == 0)
        g_held.erase(it); // first: the pool below sees it no longer held
    if (kind->release(object) == 0)
        pool_forget(object);
}

void drop(Block& block)
{
    for (void*& held : block.held) {
        unhold(held);
        held = nullptr;
    }
    block.mask = block.unknown = 0;
}

Block* new_block(DWORD token)
{
    const auto found = g_blocks.find(token);
    if (found != g_blocks.end()) {
        drop(found->second);
        return &found->second;
    }
    if (g_blocks.size() >= kMaxBlocks)
        return nullptr;
    return &g_blocks[token];
}

void forget_mirror()
{
    for (void*& slot : g_bound)
        slot = kUnknown;
}

// A mirror slot not known, read back from the device (stays not known if that fails)
void read_slot(void* device, int slot)
{
    ++g_counts.slots_read;
    void* object = nullptr;
    HRESULT result = E_FAIL;
    if (slot < kTextures) {
        result = call(device, vt::GetTexture, static_cast<DWORD>(slot), &object);
    } else if (slot < kIndices) {
        UINT stride = 0;
        result = call(device, vt::GetStreamSource, static_cast<UINT>(slot - kTextures), &object, &stride);
    } else {
        UINT base = 0;
        result = call(device, vt::GetIndices, &object, &base);
    }
    g_bound[slot] = SUCCEEDED(result) ? object : kUnknown;
    if (object != nullptr)
        call<ULONG>(object, vt::Release); // the Get's reference (it's still bound)
}

// The slots in `mask` saved from the mirror into `block`, what it held there before let go of
void save(void* device, Block& block, std::uint32_t mask)
{
    for (int slot = 0; slot < kSlots; ++slot) {
        if ((mask & (1u << slot)) == 0)
            continue;
        void* const old = block.held[slot];
        if (g_bound[slot] == kUnknown || slot == kTextures || slot == kIndices) // (stream 0, indices: a draw from user
            read_slot(device, slot);                                            // pointers may have unbound them)
        void* const now = g_bound[slot];
        block.held[slot] = now == kUnknown ? nullptr : hold(now);
        if (now == kUnknown)
            block.unknown |= 1u << slot;
        else
            block.unknown &= ~(1u << slot);
        unhold(old);
    }
    block.mask |= mask;
}

void bind(int slot, void* object)
{
    if (g_recording) { // recorded, not bound: the block being recorded holds it
        void* const old = g_recorded.held[slot];
        g_recorded.held[slot] = hold(object);
        g_recorded.mask |= 1u << slot;
        unhold(old);
        return;
    }
    g_bound[slot] = object;
}

// The object (a texture, vertex or index buffer) is in the default pool
bool default_pool(void* object)
{
    DWORD desc[8] = {}; // every one of these descriptions has its pool fourth
    HRESULT result = E_FAIL;
    switch (call<DWORD>(object, vt::GetType)) {
    case kTypeTexture:
    case kTypeCubeTexture:
    case kTypeVolumeTexture:
        result = call(object, vt::GetLevelDesc, 0u, desc);
        break;
    case kTypeVertexBuffer:
    case kTypeIndexBuffer:
        result = call(object, vt::BufferGetDesc, desc);
        break;
    default:
        return false;
    }
    return SUCCEEDED(result) && desc[3] == kPoolDefault;
}

void let_go_default(Block& block)
{
    for (int slot = 0; slot < kSlots; ++slot) {
        if (block.held[slot] != nullptr && default_pool(block.held[slot])) {
            unhold(block.held[slot]);
            block.held[slot] = nullptr;
            block.unknown |= 1u << slot;
        }
    }
}

// The device's hooks (the call before them in each slot kept)
using SetTexture = HRESULT(__stdcall*)(void*, DWORD, void*);
using SetStreamSource = HRESULT(__stdcall*)(void*, UINT, void*, UINT);
using SetIndices = HRESULT(__stdcall*)(void*, void*, UINT);
using Begin = HRESULT(__stdcall*)(void*);
using End = HRESULT(__stdcall*)(void*, DWORD*);
using Token = HRESULT(__stdcall*)(void*, DWORD);
using Create = HRESULT(__stdcall*)(void*, DWORD, DWORD*);
using Reset = HRESULT(__stdcall*)(void*, void*);
using CreateTexture = HRESULT(__stdcall*)(void*, UINT, UINT, UINT, DWORD, DWORD, DWORD, void**);

SetTexture g_set_texture = nullptr;
SetStreamSource g_set_stream_source = nullptr;
SetIndices g_set_indices = nullptr;
Begin g_begin = nullptr;
End g_end = nullptr;
Token g_apply = nullptr;
Token g_capture = nullptr;
Token g_delete = nullptr;
Create g_create = nullptr;
Reset g_reset = nullptr;
CreateTexture g_create_texture = nullptr;

HRESULT __stdcall set_texture(void* device, DWORD stage, void* texture)
{
    const HRESULT result = g_set_texture(device, stage, texture);
    if (SUCCEEDED(result) && stage < kTextures)
        bind(static_cast<int>(stage), texture);
    return result;
}

HRESULT __stdcall set_stream_source(void* device, UINT stream, void* buffer, UINT stride)
{
    const HRESULT result = g_set_stream_source(device, stream, buffer, stride);
    if (SUCCEEDED(result) && stream < kStreams)
        bind(kTextures + static_cast<int>(stream), buffer);
    return result;
}

HRESULT __stdcall set_indices(void* device, void* buffer, UINT base)
{
    const HRESULT result = g_set_indices(device, buffer, base);
    if (SUCCEEDED(result))
        bind(kIndices, buffer);
    return result;
}

HRESULT __stdcall begin_block(void* device)
{
    const HRESULT result = g_begin(device);
    if (SUCCEEDED(result)) {
        drop(g_recorded);
        g_recording = true;
    }
    return result;
}

HRESULT __stdcall end_block(void* device, DWORD* token)
{
    const HRESULT result = g_end(device, token);
    if (!g_recording)
        return result;
    g_recording = false;
    Block* block = SUCCEEDED(result) && token != nullptr ? new_block(*token) : nullptr;
    if (block != nullptr) {
        *block = g_recorded; // its holds move to the block
        block->exact = true;
        g_recorded = {};
    } else {
        drop(g_recorded);
    }
    return result;
}

HRESULT __stdcall apply_block(void* device, DWORD token)
{
    const HRESULT result = g_apply(device, token);
    if (FAILED(result) || g_recording)
        return result;
    const auto it = g_blocks.find(token);
    if (it == g_blocks.end() || !it->second.exact) {
        if (it == g_blocks.end())
            ++g_counts.blocks_unseen;
        forget_mirror(); // what it bound isn't known
        return result;
    }
    const Block& block = it->second;
    for (int slot = 0; slot < kSlots; ++slot)
        if ((block.mask & (1u << slot)) != 0)
            g_bound[slot] = (block.unknown & (1u << slot)) != 0 ? kUnknown : block.held[slot];
    return result;
}

HRESULT __stdcall capture_block(void* device, DWORD token)
{
    const HRESULT result = g_capture(device, token);
    if (FAILED(result))
        return result;
    const auto it = g_blocks.find(token);
    if (it != g_blocks.end()) {
        save(device, it->second, it->second.mask);
    } else if (Block* block = new_block(token)) { // made before the hooks: what it saves isn't known, all held
        save(device, *block, kAll);
        block->exact = false;
    }
    return result;
}

HRESULT __stdcall delete_block(void* device, DWORD token)
{
    const HRESULT result = g_delete(device, token);
    const auto it = g_blocks.find(token);
    if (SUCCEEDED(result) && it != g_blocks.end()) {
        drop(it->second);
        g_blocks.erase(it);
    }
    return result;
}

HRESULT __stdcall create_block(void* device, DWORD type, DWORD* token)
{
    const HRESULT result = g_create(device, type, token);
    if (FAILED(result) || token == nullptr)
        return result;
    if (Block* block = new_block(*token)) {
        block->exact = true;
        if (type == kStateBlockAll) // (the other kinds save no resources)
            save(device, *block, kAll);
    }
    return result;
}

HRESULT __stdcall reset(void* device, void* params)
{
    if (!g_held.empty()) { // a hold on a default-pool object would make the Reset fail
        for (auto& [token, block] : g_blocks)
            let_go_default(block);
        let_go_default(g_recorded);
    }
    const HRESULT result = g_reset(device, params);
    forget_mirror();
    return result;
}

// ---- 3. Textures reused ------------------------------------------------------------------------------------------
//
// Walking into new areas the game makes textures as models and gear load (D3DX's CreateTexture) and lets go of others;
// DXVK waits about 6 ms on the first texture made anew in a frame. A texture the game asked for, of a kind worth keeping
// (managed, no usage, 32 to 512 a side), is noted; when the game lets go of its last reference it's kept instead (the
// game is told 0), at most kPerKind of a kind and the budget in all, and handed back on the next request of that kind
// (its level of detail and priority set back to 0). D3DX writes every level of a new texture before using it, so what it
// held never shows. Only the game's own requests (from FFXiMain.dll's code, or through a hook that passes the call on):
// another caller may not write every level. A texture a state block holds is neither kept nor handed back.

constexpr int kPoolKinds = 32, kPerKind = 48;
constexpr std::uint32_t kBudget = 48u << 20, kBudgetPlain = 24u << 20;
constexpr double kSpaceFull = 0.80;
constexpr std::size_t kMaxNoted = 6144;
constexpr int kStackWords = 4096; // looked through for the call a hook passed on

struct PoolKind {
    UINT width = 0, height = 0, levels_asked = 0, levels = 0;
    DWORD format = 0;
    std::uint32_t bytes = 0;
    int count = 0;
    void* textures[kPerKind] = {};
};
PoolKind g_pool[kPoolKinds];
int g_pool_kinds = 0;
std::unordered_map<void*, int> g_noted; // textures made for the game, of a kind kept -> the kind
void** g_texture_vtable = nullptr;
void* g_pool_device = nullptr;
std::uint32_t g_pool_bytes = 0;
std::uintptr_t g_game_lo = 0, g_game_hi = 0; // FFXiMain.dll's image

std::uint32_t budget()
{
    return g_uncompressed ? kBudgetPlain : kBudget;
}

// The address space more than kSpaceFull used (asked of Windows at most once a second)
bool space_low()
{
    static ULONGLONG asked = 0;
    static bool low = false;
    const ULONGLONG now = GetTickCount64();
    if (asked == 0 || now - asked >= 1000) {
        asked = now;
        MEMORYSTATUSEX memory{};
        memory.dwLength = sizeof memory;
        if (GlobalMemoryStatusEx(&memory) && memory.ullTotalVirtual != 0)
            low = static_cast<double>(memory.ullTotalVirtual - memory.ullAvailVirtual) >
                  kSpaceFull * static_cast<double>(memory.ullTotalVirtual);
    }
    return low;
}

// `value` (from a stack) points just past a call instruction
bool looks_like_return(std::uint32_t value)
{
    const auto* code = reinterpret_cast<const std::uint8_t*>(static_cast<std::uintptr_t>(value));
    if (value < 0x10000 || IsBadReadPtr(code - 7, 7))
        return false;
    return code[-5] == 0xE8 || (code[-6] == 0xFF && (code[-5] & 0x38) == 0x10) ||
           (code[-3] == 0xFF && (code[-2] & 0x38) == 0x10) || (code[-2] == 0xFF && (code[-1] & 0x38) == 0x10) ||
           (code[-7] == 0xFF && (code[-6] & 0x38) == 0x10);
}

// 2 the game's code, 1 code that passes the call on (VanaCore's own, a loader's layer), 0 any other
int code_kind(std::uint32_t address)
{
    address = x87::caller(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(address))); // (a converted copy's is the game's)
    static std::uint32_t cached[16] = {};
    static std::uint8_t kinds[16] = {};
    if (address - g_game_lo < g_game_hi - g_game_lo)
        return 2;
    const unsigned at = (address >> 2) & 15;
    if (cached[at] == address)
        return kinds[at];
    int kind = 0;
    HMODULE self = nullptr, module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&code_kind), &self);
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(static_cast<std::uintptr_t>(address)), &module) &&
        module != nullptr) {
        wchar_t path[MAX_PATH] = {};
        const DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
        const wchar_t* name = path + length;
        while (name > path && name[-1] != L'\\' && name[-1] != L'/')
            --name;
        kind = module == self || GetProcAddress(module, "xi_chain_next") != nullptr ||
                       (length != 0 && (_wcsicmp(name, L"Ashita.dll") == 0 || _wcsicmp(name, L"Hook.dll") == 0))
                   ? 1
                   : 0;
    }
    cached[at] = address;
    kinds[at] = static_cast<std::uint8_t>(kind);
    return kind;
}

// Did the game ask for this texture? `args`: the hook's own arguments (device, width, height, levels, usage, format,
// pool, out), its return address just below them. Through a hook that passes the call on, the return address of the
// call that reached it is looked for up the stack: one after a call, with the request's six arguments above it.
__declspec(noinline) bool from_game(const std::uint32_t* args)
{
    int kind = code_kind(args[-1]);
    if (kind != 1)
        return kind == 2;
    const auto top = reinterpret_cast<std::uintptr_t>(reinterpret_cast<NT_TIB*>(NtCurrentTeb())->StackBase);
    const std::uint32_t* at = args + 8;
    const std::uint32_t* end = at + kStackWords;
    if (reinterpret_cast<std::uintptr_t>(end) > top - 32)
        end = reinterpret_cast<const std::uint32_t*>(top - 32);
    for (; at < end; ++at) { // at[0] a return address, at[1] the object called, at[2..7] the request
        int same = 0;
        for (int i = 1; i <= 6; ++i)
            same += at[i + 1] == args[i] ? 1 : 0;
        if (same < 6 || !looks_like_return(at[0]))
            continue;
        kind = code_kind(at[0]);
        if (kind != 1)
            return kind == 2;
        at += 8;
    }
    return false;
}

std::uint32_t texture_bytes(UINT width, UINT height, UINT levels, DWORD format)
{
    const auto fourcc = [](char last) { return static_cast<DWORD>('D' | ('X' << 8) | ('T' << 16) | (last << 24)); };
    const bool dxt = format == fourcc('2') || format == fourcc('3') || format == fourcc('4') || format == fourcc('5');
    const DWORD dxt1 = fourcc('1');
    const std::uint64_t bits = format == dxt1 ? 4 : dxt ? 8 : (format == d3d8::kFormatA8R8G8B8 || format == d3d8::kFormatX8R8G8B8) ? 32 : 16;
    std::uint64_t bytes = 0;
    for (UINT i = 0; i < levels && (width != 0 || height != 0); ++i) {
        bytes += static_cast<std::uint64_t>(width != 0 ? width : 1) * (height != 0 ? height : 1) * bits / 8;
        width >>= 1;
        height >>= 1;
    }
    return static_cast<std::uint32_t>(bytes);
}

// The kind a request is: -2 never one kept, -1 none yet (or no room for another), else its index
int pool_kind(UINT width, UINT height, UINT levels, DWORD usage, DWORD format, DWORD pool, bool add)
{
    if (pool != kPoolManaged || usage != 0 || width < 32 || height < 32 || width > 512 || height > 512)
        return -2;
    for (int i = 0; i < g_pool_kinds; ++i) {
        const PoolKind& kind = g_pool[i];
        if (kind.width == width && kind.height == height && kind.levels_asked == levels && kind.format == format)
            return i;
    }
    if (!add || g_pool_kinds >= kPoolKinds)
        return -1;
    PoolKind& kind = g_pool[g_pool_kinds];
    kind = {};
    kind.width = width;
    kind.height = height;
    kind.levels_asked = levels;
    kind.format = format;
    return g_pool_kinds++;
}

// Still the texture its kind says (an address noted once may be another texture's later)
bool matches(void* texture, const PoolKind& kind)
{
    d3d8::SurfaceDesc desc{};
    if (FAILED(call(texture, vt::GetLevelDesc, 0u, &desc)))
        return false;
    return desc.width == kind.width && desc.height == kind.height && desc.format == kind.format &&
           desc.pool == kPoolManaged && desc.usage == 0 && call<DWORD>(texture, vt::GetLevelCount) == kind.levels;
}

void pool_forget(void* texture)
{
    if (!g_noted.empty())
        g_noted.erase(texture);
}

// A kept texture let go of for good
void pool_free(void* texture)
{
    g_noted.erase(texture);
    if (Kind* kind = kind_of(texture))
        kind->release(texture);
    ++g_counts.textures_let_go;
}

void pool_trim(std::uint32_t limit)
{
    for (int i = 0; i < g_pool_kinds && g_pool_bytes > limit; ++i) {
        PoolKind& kind = g_pool[i];
        while (kind.count > 0 && g_pool_bytes > limit) {
            g_pool_bytes -= kind.bytes;
            pool_free(kind.textures[--kind.count]);
        }
    }
}

// The game's last Release of a noted texture: kept (true) when there's room
bool pool_keep(void* texture, int index)
{
    PoolKind& kind = g_pool[index];
    if (kind.count >= kPerKind || g_pool_bytes + kind.bytes > budget() || space_low() || !matches(texture, kind))
        return false;
    kind.textures[kind.count++] = texture; // still alive: the reference the game let go of is the pool's now
    g_pool_bytes += kind.bytes;
    ++g_counts.textures_kept;
    return true;
}

void* pool_take(void* device, int index)
{
    if (device != g_pool_device) { // another device: what's kept is the old one's
        pool_trim(0);
        g_pool_device = device;
    }
    if (g_pool_bytes != 0 && (space_low() || g_pool_bytes > budget()))
        pool_trim(space_low() ? 0 : budget());
    PoolKind& kind = g_pool[index];
    while (kind.count > 0) {
        void* const texture = kind.textures[--kind.count];
        g_pool_bytes -= kind.bytes;
        if (holds(texture) != 0 || !matches(texture, kind)) {
            pool_free(texture);
            continue;
        }
        call<DWORD>(texture, vt::SetLOD, 0u);
        call<DWORD>(texture, vt::SetPriority, 0u);
        if (g_noted.size() < kMaxNoted)
            g_noted[texture] = index;
        ++g_counts.textures_reused;
        return texture; // its one reference the game's again
    }
    return nullptr;
}

void pool_note(void* texture, int index)
{
    if (g_texture_vtable == nullptr) {
        if (hooked(texture) == nullptr)
            return;
        g_texture_vtable = *static_cast<void***>(texture);
    }
    if (*static_cast<void***>(texture) != g_texture_vtable)
        return;
    PoolKind& kind = g_pool[index];
    if (kind.levels == 0) {
        kind.levels = call<DWORD>(texture, vt::GetLevelCount);
        kind.bytes = texture_bytes(kind.width, kind.height, kind.levels, kind.format);
    }
    if (g_noted.size() >= kMaxNoted)
        g_noted.clear(); // full of stale addresses: those just go as before
    g_noted[texture] = index;
}

HRESULT __stdcall create_texture(void* device, UINT width, UINT height, UINT levels, DWORD usage, DWORD format, DWORD pool,
                                 void** out)
{
    if (out == nullptr)
        return g_create_texture(device, width, height, levels, usage, format, pool, out);
    int index = -1;
    if (pool_kind(width, height, levels, usage, format, pool, false) != -2) {
        const auto* args = static_cast<const std::uint32_t*>(_AddressOfReturnAddress()) + 1;
        if (from_game(args))
            index = pool_kind(width, height, levels, usage, format, pool, true);
        else
            ++g_counts.textures_others;
    }
    if (index >= 0) {
        if (void* texture = pool_take(device, index)) {
            *out = texture;
            return S_OK;
        }
    }
    const HRESULT result = g_create_texture(device, width, height, levels, usage, format, pool, out);
    if (FAILED(result) || *out == nullptr)
        return result;
    ++g_counts.textures_made;
    if (index >= 0)
        pool_note(*out, index);
    return result;
}

// Every Release of a kind held or pooled: the game's last Release of a noted texture keeps it in the pool when there's
// room; the count returned is less the blocks' holds
ULONG release_of(int index, void* object)
{
    const Kind& kind = g_kinds[index];
    const ULONG held = holds(object);
    if (held == 0 && kind.vtable == g_texture_vtable && !g_noted.empty()) {
        const auto it = g_noted.find(object);
        if (it != g_noted.end()) {
            const ULONG count = kind.addref(object); // 2 when this Release is the last
            kind.release(object);
            if (count == 2) {
                if (pool_keep(object, it->second))
                    return 0;
                g_noted.erase(it);
                ++g_counts.textures_let_go;
            }
        }
    }
    const ULONG count = kind.release(object);
    if (count == 0)
        pool_forget(object);
    return count > held ? count - held : 0;
}

// ---- 1. The 16x16 visibility read-back ---------------------------------------------------------------------------
//
// For a light's glare, a character and a door, the game (FFXiMain 2026-10-05: 0x1006C8B0) draws a 16x16 sample, copies
// it to a system-memory surface (CopyRects) and locks it at once to count its bright texels: the lock waits for
// everything queued before it. The three calls go here instead, with the same arguments: the copy goes to a surface of
// VanaCore's own, read kLag frames later, and the lock hands the game that probe's own sample from then (the probe object
// is in ebp at the copy: kept per object, never by order, or they flicker). A new effect gets a blank sample, a new
// character's or door's (their calls noted through the two call sites below) a full one, so it's drawn at once.

constexpr int kLag = 3, kMaxProbes = 160;
constexpr std::size_t kMaxLights = 512;
// The copy, the lock, the loop counting bright texels and the unlock ("??": the rects' addresses)
constexpr char kProbe[] =
    "6A 00 52 8B 80 BC 0E 00 00 8B 54 24 14 6A 01 68 ?? ?? ?? ?? 8B 08 52 50 FF 51 70 8B 44 24 0C 50 8B 08 FF 51 08 "
    "8B 7D 04 6A 10 8D 44 24 18 68 ?? ?? ?? ?? 8B 17 50 57 FF 52 24 85 C0 75 4A 8B 4C 24 14 C7 44 24 0C 08 00 00 00 53 8D 14 09 "
    "89 54 24 14 8B 54 24 1C 8D 4A 40 8B C2 3B D1 73 11 8B 18 83 C0 08 81 E3 80 00 00 00 03 F3 3B C1 72 EF 8B 4C 24 14 8B 44 "
    "24 10 03 D1 48 89 44 24 10 75 D5 8B 07 57 FF 50 28";
struct Site {
    std::uint32_t at; // from where kProbe starts
    std::uint8_t size;
    std::uint8_t original[7];
};
constexpr Site kCopySite = {0x14, 7, {0x8B, 0x08, 0x52, 0x50, 0xFF, 0x51, 0x70}};   // mov ecx,[eax]; push edx; push eax; call [ecx+70h]
constexpr Site kLockSite = {0x33, 7, {0x8B, 0x17, 0x50, 0x57, 0xFF, 0x52, 0x24}};   // mov edx,[edi]; push eax; push edi; call [edx+24h]
constexpr Site kUnlockSite = {0x81, 6, {0x8B, 0x07, 0x57, 0xFF, 0x50, 0x28}};       // mov eax,[edi]; push edi; call [eax+28h]
// The calls that check a character (its OnDraw) and a door: lea ecx,[esi+probe]; call <the check>
constexpr const char* kActorCalls[2] = {
    "8D 8E F0 08 00 00 E8 ?? ?? ?? ?? 3B C5 89 86 F4 09 00 00", // characters: cmp eax,ebp; mov [esi+9F4h],eax
    "8D 8E 8C 08 00 00 E8 ?? ?? ?? ?? 85 C0 0F 84",             // doors: test eax,eax; je
};

struct Light {
    unsigned used = 0;
    DWORD format = 0; // 0: no sample yet
    int bpp = 0;
    std::uint8_t data[16 * 16 * 4] = {};
};
std::unordered_map<const void*, Light> g_lights;
Light* g_current = nullptr;   // the probe the game is copying, locking and unlocking now
void* g_stage[kLag + 1][kMaxProbes] = {};
const void* g_stage_key[kLag + 1][kMaxProbes] = {};
int g_staged[kLag + 1] = {};
int g_stage_at = 0, g_probe_index = 0;
unsigned g_probe_frame = 0;
void* g_probe_device = nullptr;

// Noted by the entry stubs (from registers), read in the calls they go on to
const void* volatile g_probe_key = nullptr;  // ebp at the copy: the probe's object
const void* volatile g_actor_probe = nullptr; // ecx at a character's or door's check
void* g_probe_check = nullptr; // the game's check the two calls went to
void* g_copy_target = nullptr; // probe_copy

int bytes_per_pixel(DWORD format)
{
    if (format == d3d8::kFormatA8R8G8B8 || format == d3d8::kFormatX8R8G8B8)
        return 4;
    if (format == d3d8::kFormatR5G6B5 || format == d3d8::kFormatX1R5G5B5 || format == d3d8::kFormatA1R5G5B5 ||
        format == d3d8::kFormatA4R4G4B4)
        return 2;
    return 0;
}

// A probe's entry (add: made, in place of the one unused longest when full)
Light* find_light(const void* key, bool add)
{
    if (key == nullptr)
        return nullptr;
    const auto it = g_lights.find(key);
    if (it != g_lights.end())
        return &it->second;
    if (!add)
        return nullptr;
    if (g_lights.size() >= kMaxLights) {
        auto oldest = g_lights.begin();
        for (auto at = g_lights.begin(); at != g_lights.end(); ++at)
            if (at->second.used < oldest->second.used)
                oldest = at;
        g_lights.erase(oldest);
    }
    Light& light = g_lights[key];
    light.used = g_probe_frame;
    return &light;
}

void drop_stages()
{
    for (auto& frame : g_stage)
        for (void*& surface : frame)
            if (surface != nullptr) {
                call<ULONG>(surface, vt::Release);
                surface = nullptr;
            }
    for (int& staged : g_staged)
        staged = 0;
    g_probe_index = 0;
    g_lights.clear();
    g_current = nullptr;
}

HRESULT __stdcall probe_copy(void* device, void* source, const RECT* rect, UINT count, void* target, const POINT* points)
{
    g_current = nullptr;
    const void* const key = g_probe_key;
    const bool actor = key != nullptr && key == g_actor_probe;
    g_actor_probe = nullptr;
    d3d8::SurfaceDesc from{}, to{};
    int bpp = 0;
    const bool fits = count == 1 && rect != nullptr && points == nullptr && source != nullptr && target != nullptr &&
                      rect->left == 0 && rect->top == 0 && rect->right == 16 && rect->bottom == 16 &&
                      SUCCEEDED(call(source, vt::SurfaceGetDesc, &from)) && SUCCEEDED(call(target, vt::SurfaceGetDesc, &to)) &&
                      to.width == 16 && to.height == 16 && to.format == from.format &&
                      (bpp = bytes_per_pixel(to.format)) != 0 && g_probe_index < kMaxProbes;
    if (!fits) {
        ++g_counts.probes_passed;
        return call(device, vt::CopyRects, source, rect, count, target, points);
    }
    if (device != g_probe_device) {
        drop_stages();
        g_probe_device = device;
    }
    const int index = g_probe_index++;
    ++g_counts.probes;
    void*& stage = g_stage[g_stage_at][index];
    d3d8::SurfaceDesc staged{};
    if (stage != nullptr && (FAILED(call(stage, vt::SurfaceGetDesc, &staged)) || staged.format != to.format)) {
        call<ULONG>(stage, vt::Release);
        stage = nullptr;
    }
    if (stage == nullptr && FAILED(call(device, vt::CreateImageSurface, 16u, 16u, to.format, &stage)))
        stage = nullptr;
    const bool queued =
        stage != nullptr && SUCCEEDED(call(device, vt::CopyRects, source, rect, 1u, stage, static_cast<const POINT*>(nullptr)));
    g_stage_key[g_stage_at][index] = queued ? key : nullptr;
    if (queued)
        g_staged[g_stage_at] = index + 1;
    Light* light = find_light(key, false);
    if (light == nullptr || light->format != to.format) {
        // new: a blank sample until its own comes back (a character's or door's a full one: drawn at once)
        if (!queued || (light = find_light(key, true)) == nullptr)
            return call(device, vt::CopyRects, source, rect, count, target, points);
        std::memset(light->data, actor ? 0xFF : 0, sizeof light->data);
        light->format = to.format;
        light->bpp = bpp;
        ++g_counts.probes_new;
        if (actor)
            ++g_counts.actors_shown;
    }
    if (actor)
        ++g_counts.actor_probes;
    light->used = g_probe_frame;
    g_current = light;
    return S_OK;
}

HRESULT __stdcall probe_lock(void* surface, d3d8::LockedRect* locked, const RECT* rect, DWORD flags)
{
    // cppcheck-suppress constVariablePointer ; locked->bits, which the game may write to, is its data
    Light* const light = g_current;
    if (light == nullptr || locked == nullptr ||
        (rect != nullptr && (rect->left < 0 || rect->top < 0 || rect->right > 16 || rect->bottom > 16))) {
        g_current = nullptr; // the real lock, so the real unlock after it
        return call(surface, vt::SurfaceLockRect, locked, rect, flags);
    }
    locked->pitch = 16 * light->bpp;
    locked->bits = light->data + (rect != nullptr ? rect->top * locked->pitch + rect->left * light->bpp : 0);
    return S_OK;
}

HRESULT __stdcall probe_unlock(void* surface)
{
    if (g_current != nullptr) {
        g_current = nullptr;
        return S_OK;
    }
    return call(surface, vt::SurfaceUnlockRect);
}

// In place of CopyRects at the game's copy: the probe's object (ebp) noted, then probe_copy
__declspec(naked) void probe_copy_entry()
{
    __asm {
        mov g_probe_key, ebp
        jmp dword ptr [g_copy_target]
    }
}

// In place of the check's address in the character's and door's calls: the probe object (ecx) noted, then the check
__declspec(naked) void probe_actor_entry()
{
    __asm {
        mov g_actor_probe, ecx
        jmp dword ptr [g_probe_check]
    }
}

// Each frame: the samples copied kLag frames ago taken in; their surfaces reused for this frame's
void probe_frame()
{
    ++g_probe_frame;
    const int frame = (g_stage_at + 1) % (kLag + 1);
    for (int i = 0; i < g_staged[frame]; ++i) {
        void* const stage = g_stage[frame][i];
        const void* const key = g_stage_key[frame][i];
        d3d8::SurfaceDesc desc{};
        d3d8::LockedRect locked{};
        if (stage == nullptr || key == nullptr || FAILED(call(stage, vt::SurfaceGetDesc, &desc)))
            continue;
        const int bpp = bytes_per_pixel(desc.format);
        Light* const light = bpp != 0 ? find_light(key, true) : nullptr;
        if (light == nullptr || FAILED(call(stage, vt::SurfaceLockRect, &locked, static_cast<const RECT*>(nullptr), kLockReadOnly)))
            continue;
        for (int y = 0; y < 16; ++y)
            std::memcpy(light->data + y * 16 * bpp, static_cast<const std::uint8_t*>(locked.bits) + y * locked.pitch, 16 * bpp);
        call(stage, vt::SurfaceUnlockRect);
        light->format = desc.format;
        light->bpp = bpp;
        light->used = g_probe_frame;
    }
    g_staged[frame] = 0;
    g_stage_at = frame;
    g_probe_index = 0;
}

// The call at `site` made a direct call to `function`: its pushes kept, the vtable load dropped
bool patch_call(std::uint8_t* base, const Site& site, void* function)
{
    std::uint8_t* const at = base + site.at;
    if (std::memcmp(at, site.original, site.size) != 0)
        return false;
    std::uint8_t code[8] = {};
    const int pushes = site.size - 2 - 3; // 2: mov reg,[obj]; 3: call [reg+x]
    std::memcpy(code, site.original + 2, pushes);
    code[pushes] = 0xE8;
    const auto rel = static_cast<std::int32_t>(static_cast<std::uint8_t*>(function) - (at + site.size));
    std::memcpy(code + pushes + 1, &rel, 4);
    return write_code(at, code, site.size);
}

// The character's and door's calls pointed at probe_actor_entry: each only when found once and calling the same check
int patch_actor_calls(HMODULE game)
{
    int patched = 0;
    for (const char* pattern : kActorCalls) {
        const std::uintptr_t site = find_once(game, pattern);
        if (site == 0)
            continue;
        auto* const rel = reinterpret_cast<std::uint8_t*>(site + 7);
        std::int32_t offset = 0;
        std::memcpy(&offset, rel, 4);
        void* const check = rel + 4 + offset;
        if (g_probe_check != nullptr && check != g_probe_check)
            continue;
        g_probe_check = check;
        const auto mine = static_cast<std::int32_t>(reinterpret_cast<std::uint8_t*>(&probe_actor_entry) - (rel + 4));
        if (write_code(rel, &mine, 4))
            ++patched;
    }
    return patched;
}

bool patch_probe(HMODULE game, int& actors)
{
    auto* const base = reinterpret_cast<std::uint8_t*>(find_once(game, kProbe));
    if (base == nullptr)
        return false;
    g_copy_target = reinterpret_cast<void*>(&probe_copy);
    // the copy last: until it's in, the lock and unlock pass every call on
    if (!patch_call(base, kLockSite, reinterpret_cast<void*>(&probe_lock)) ||
        !patch_call(base, kUnlockSite, reinterpret_cast<void*>(&probe_unlock)) ||
        !patch_call(base, kCopySite, reinterpret_cast<void*>(&probe_copy_entry)))
        return false;
    actors = patch_actor_calls(game);
    return true;
}

// ---- 2. The model vertex cache's lock ----------------------------------------------------------------------------
//
// The game (FFXiMain 2026-10-05: 0x1002CE20) builds a model's geometry into a dynamic vertex buffer used as a vertex
// cache and locks the whole of it from 0 with flags 0, which waits until the GPU has finished every draw from it. It also
// writes every vertex into a copy in system memory ([esi+0x7A]) at the same index. When the buffer is dynamic in the
// default pool and the lock is from 0 with flags 0 for the game's vertex count, it's locked with D3DLOCK_DISCARD and the
// game's copy put in before the game writes, so the vertices it reuses are there.

// mov eax,[esi+4Ch]; lea ecx,[esp+28h]; push ebx; push ecx; mov ecx,[esi+58h] before the lock, the lock at +12
// (mov edx,[eax]; shl ecx,3; push ecx; push ebx; push eax; call [edx+2Ch]), then test eax,eax; jz; push ebx; call edi
constexpr char kVertexLock[] = "8B 46 4C 8D 4C 24 28 53 51 8B 4E 58 8B 10 C1 E1 03 51 53 50 FF 52 2C 85 C0 74 05 53 FF D7 EB";
constexpr std::ptrdiff_t kVertexLockAt = 12;
constexpr std::uint8_t kVertexLockOriginal[11] = {0x8B, 0x10, 0xC1, 0xE1, 0x03, 0x51, 0x53, 0x50, 0xFF, 0x52, 0x2C};

const std::uint8_t* volatile g_vertex_owner = nullptr; // esi at the game's lock
void* g_vertex_target = nullptr;                      // vertex_lock

HRESULT __stdcall vertex_lock(void* buffer, UINT offset, UINT size, BYTE** data, DWORD flags)
{
    const std::uint8_t* const owner = g_vertex_owner;
    ++g_counts.vb_locks;
    DWORD desc[6] = {}; // D3DVERTEXBUFFER_DESC: format, type, usage, pool, size, FVF
    if (offset != 0 || flags != 0 || data == nullptr || owner == nullptr || FAILED(call(buffer, vt::BufferGetDesc, desc)) ||
        (desc[2] & kUsageDynamic) == 0 || desc[3] != kPoolDefault)
        return call(buffer, vt::BufferLock, offset, size, data, flags);
    const void* copy = nullptr;
    std::uint32_t vertices = 0;
    std::memcpy(&copy, owner + 0x7A, sizeof copy);
    std::memcpy(&vertices, owner + 0x58, sizeof vertices);
    if (size == 0 || size > desc[4] || size != vertices * 8 || copy == nullptr || IsBadReadPtr(copy, size))
        return call(buffer, vt::BufferLock, offset, size, data, flags);
    const HRESULT result = call(buffer, vt::BufferLock, 0u, size, data, kLockDiscard);
    if (FAILED(result) || *data == nullptr)
        return call(buffer, vt::BufferLock, offset, size, data, flags);
    std::memcpy(*data, copy, size);
    ++g_counts.vb_fast;
    return result;
}

// In place of the lock's call: the game's object (esi) noted, then vertex_lock
__declspec(naked) void vertex_lock_entry()
{
    __asm {
        mov g_vertex_owner, esi
        jmp dword ptr [g_vertex_target]
    }
}

bool patch_vertex_lock(HMODULE game)
{
    const std::uintptr_t found = find_once(game, kVertexLock);
    if (found == 0)
        return false;
    auto* const at = reinterpret_cast<std::uint8_t*>(found + kVertexLockAt);
    if (std::memcmp(at, kVertexLockOriginal, sizeof kVertexLockOriginal) != 0)
        return false;
    g_vertex_target = reinterpret_cast<void*>(&vertex_lock);
    std::uint8_t code[11] = {0xC1, 0xE1, 0x03, 0x51, 0x53, 0x50, 0xE8}; // shl ecx,3; push ecx; push ebx; push eax; call
    const auto rel = static_cast<std::int32_t>(reinterpret_cast<std::uint8_t*>(&vertex_lock_entry) - (at + sizeof code));
    std::memcpy(code + 7, &rel, 4);
    return write_code(at, code, sizeof code);
}

// ---- Setting up --------------------------------------------------------------------------------------------------

// The game's device is DXVK's: its code in a d3d8.dll, with DXVK's d3d9.dll under it and Vulkan loaded
bool is_dxvk(void* device, std::wstring& d3d8_path)
{
    const void* const code = (*static_cast<void***>(device))[0];
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCWSTR>(code), &module) ||
        module == nullptr)
        return false;
    wchar_t path[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
    const wchar_t* name = path + length;
    while (name > path && name[-1] != L'\\' && name[-1] != L'/')
        --name;
    d3d8_path = path;
    return _wcsicmp(name, L"d3d8.dll") == 0 && GetModuleHandleW(L"d3d9.dll") != nullptr &&
           GetModuleHandleW(L"vulkan-1.dll") != nullptr;
}

// renderer=d3d9 (VanaCore's Direct3D 8 on Direct3D 9) with DXVK's d3d9.dll: the game's read-back and vertex cache lock
// wait there too (the translation's CopyRects is GetRenderTargetData, its locks Direct3D 9's). Only the game's code is
// patched: the translation's state blocks are Direct3D 9's, which hold what they save, and its textures stay as made.
// True when this is the case (handled: on, or off by the setting).
bool on_d3d9(const wchar_t* ini)
{
    if (!graphics::d3d9_active())
        return false;
    const std::wstring library = d3d9::library();
    if (library.empty() || GetModuleHandleW(L"vulkan-1.dll") == nullptr)
        return true; // Windows' own Direct3D 9 (or another): nothing waits there
    if (GetPrivateProfileIntW(L"graphics", L"dxvk.fixes", 1, ini) == 0) {
        log::write(L"DXVK: renderer=d3d9 is on DXVK's Direct3D 9 (%ls); its waits left as they are ([graphics] dxvk.fixes=0)",
                   library.c_str());
        return true;
    }
    g_active = true;
    log::write(L"DXVK: renderer=d3d9 is on DXVK's Direct3D 9 (%ls): the game's read-back and vertex cache lock are changed "
               L"below ([graphics] dxvk.fixes=1)",
               library.c_str());
    return true;
}

bool hook_device(void* device)
{
    bool hooked = true;
    hooked &= imports::hook_vtable(device, vt::SetTexture, &set_texture, g_set_texture);
    hooked &= imports::hook_vtable(device, vt::SetStreamSource, &set_stream_source, g_set_stream_source);
    hooked &= imports::hook_vtable(device, vt::SetIndices, &set_indices, g_set_indices);
    hooked &= imports::hook_vtable(device, vt::BeginStateBlock, &begin_block, g_begin);
    hooked &= imports::hook_vtable(device, vt::EndStateBlock, &end_block, g_end);
    hooked &= imports::hook_vtable(device, vt::ApplyStateBlock, &apply_block, g_apply);
    hooked &= imports::hook_vtable(device, vt::CaptureStateBlock, &capture_block, g_capture);
    hooked &= imports::hook_vtable(device, vt::DeleteStateBlock, &delete_block, g_delete);
    hooked &= imports::hook_vtable(device, vt::CreateStateBlock, &create_block, g_create);
    hooked &= imports::hook_vtable(device, vt::Reset, &reset, g_reset);
    hooked &= imports::hook_vtable(device, vt::CreateTexture, &create_texture, g_create_texture);
    return hooked;
}

void patch_game()
{
    g_patched = true;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    const auto base = reinterpret_cast<std::uintptr_t>(game);
    int actors = 0;
    const bool probe = patch_probe(game, actors);
    const bool vertices = patch_vertex_lock(game);
    log::write(L"DXVK: the game's 16x16 read-back %ls (character and door checks: %d of 2), its vertex cache's lock %ls "
               L"(FFXiMain.dll at 0x%08X)",
               probe ? L"answered from 3 frames back" : L"not found in this FFXiMain.dll: it waits as before", actors,
               vertices ? L"made with DISCARD" : L"not found in this FFXiMain.dll: it waits as before",
               static_cast<unsigned>(base));
    g_summary_at = GetTickCount64() + 120000;
}

void log_summary()
{
    g_summary_at = 0;
    const Counts& c = g_counts;
    log::write(L"DXVK: after 2 minutes: %.0f read-backs answered without waiting (%.0f new, %.0f character or door checks, "
               L"%.0f passed on); %.0f of %.0f vertex cache locks made with DISCARD; textures %.0f made, %.0f handed back, "
               L"%.0f kept, %.0f let go of, %.1f MB kept now (%.0f not the game's); state blocks %zu, %zu objects held "
               L"(%.0f slots read back, %.0f applies of a block not seen made)",
               c.probes, c.probes_new, c.actor_probes, c.probes_passed, c.vb_fast, c.vb_locks, c.textures_made,
               c.textures_reused, c.textures_kept, c.textures_let_go, g_pool_bytes / 1048576.0, c.textures_others,
               g_blocks.size(), g_held.size(), c.slots_read, c.blocks_unseen);
}

} // namespace

void reload(const wchar_t* ini)
{
    g_uncompressed = GetPrivateProfileIntW(L"client", L"texture.uncompressed", 0, ini) != 0;
}

void on_device(void* device, const wchar_t* ini)
{
    if (device == nullptr)
        return;
    if (g_active) {
        if (device != g_device) { // the game made its device again: the old one's blocks are gone with it
            for (auto& [token, block] : g_blocks)
                drop(block);
            g_blocks.clear();
            drop(g_recorded);
            g_recording = false;
            forget_mirror();
            g_device = device;
        }
        return;
    }
    if (on_d3d9(ini))
        return;
    std::wstring d3d8_path;
    if (!is_dxvk(device, d3d8_path))
        return;
    if (GetPrivateProfileIntW(L"graphics", L"dxvk.fixes", 1, ini) == 0) {
        log::write(L"DXVK: the game's Direct3D 8 is DXVK's (%ls); its waits left as they are ([graphics] dxvk.fixes=0)",
                   d3d8_path.c_str());
        return;
    }
    reload(ini);
    if (const HMODULE game = GetModuleHandleW(L"FFXiMain.dll")) {
        g_game_lo = reinterpret_cast<std::uintptr_t>(game);
        g_game_hi = image_end(game);
    }
    forget_mirror();
    const bool hooked = hook_device(device);
    g_device = device;
    g_active = true;
    log::write(L"DXVK: the game's Direct3D 8 is DXVK's (%ls): state blocks hold what they save and textures are reused "
               L"([graphics] dxvk.fixes=1)%ls",
               d3d8_path.c_str(), hooked ? L"" : L"; some of the device's calls were hooked already by another program");
}

void on_frame()
{
    if (!g_active)
        return;
    if (!g_patched)
        patch_game();
    if (g_copy_target != nullptr)
        probe_frame();
    if (g_summary_at != 0 && GetTickCount64() >= g_summary_at)
        log_summary();
}

bool active()
{
    return g_active;
}

} // namespace vanacore::dxvk
