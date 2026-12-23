#include "plugin.h"
#include "../../src/dlss/dlss_ipc.h"
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <share.h>
#include <stdexcept>
#include <string>

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

namespace {
struct Close { void operator()(HANDLE h) const { CloseHandle(h); } };
using Handle = std::unique_ptr<void, Close>;
FILE* logfile = nullptr;

void report(const char* text) {
    if (logfile) {
        fprintf(logfile, "[CustomNR] %s\n", text);
        fflush(logfile);
    }
}

void check(HRESULT hr, const char* operation) {
    if (SUCCEEDED(hr)) return;
    char message[256];
    snprintf(message, sizeof message, "%s (0x%08lX)", operation, static_cast<unsigned long>(hr));
    throw std::runtime_error(message);
}

fs::path directory() {
    wchar_t path[32768];
    DWORD n = GetModuleFileNameW(nullptr, path, _countof(path));
    if (!n || n == _countof(path)) throw std::runtime_error("Cannot locate CustomNR.exe");
    return fs::path(path).parent_path();
}

struct Plugin {
    HMODULE dll = nullptr;
    NrPlugin api{};
    bool sample = false;

    void load(ID3D12Device* device) {
        auto dir = directory();
        sample = !fs::exists(dir / L"CustomNR.dll");
        auto file = dir / (sample ? L"SampleNR.dll" : L"CustomNR.dll");
        report(sample ? "Loading SampleNR.dll" : "Loading CustomNR.dll");
        dll = LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dll) check(HRESULT_FROM_WIN32(GetLastError()), "Loading the x64 graphics plug-in");
        auto entry = GetProcAddress(dll, "NrCreateV1");
        if (!entry) throw std::runtime_error("Graphics plug-in must export NrCreateV1");
        NrCreate create;
        static_assert(sizeof create == sizeof entry);
        memcpy(&create, &entry, sizeof create);
        check(create(device, dir.c_str(), report, &api), "Starting the graphics plug-in");
        if (!api.record || !api.destroy) throw std::runtime_error("Incomplete NrCreateV1 callbacks");
    }
    ~Plugin() {
        if (api.destroy) api.destroy(api.context);
        if (dll) FreeLibrary(dll);
    }
};

void transition(ID3D12GraphicsCommandList* cmd, ID3D12Resource* resource,
                D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition = {resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
    cmd->ResourceBarrier(1, &barrier);
}

struct Renderer {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> cmd;
    ComPtr<ID3D12Fence> local, shared;
    Handle completed{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
    UINT64 submitted = 0;
    ComPtr<ID3D12Resource> color, depth, motion, reactive, output;
    Plugin plugin;

    void start(const LUID* luid) {
        if (!completed) throw std::runtime_error("Cannot create GPU completion event");
        ComPtr<IDXGIFactory4> factory;
        check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "Creating DXGI factory");
        ComPtr<IDXGIAdapter1> adapter;
        if (luid) check(factory->EnumAdapterByLuid(*luid, IID_PPV_ARGS(&adapter)), "Finding game adapter");
        HRESULT hr = D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device));
        if (FAILED(hr) && !luid) {
            report("Using WARP for offline check");
            check(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)), "Finding WARP");
            hr = D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device));
        }
        check(hr, "Creating D3D12 device");
        D3D12_COMMAND_QUEUE_DESC desc{};
        check(device->CreateCommandQueue(&desc, IID_PPV_ARGS(&queue)), "Creating direct queue");
        check(device->CreateCommandAllocator(desc.Type, IID_PPV_ARGS(&allocator)), "Creating allocator");
        check(device->CreateCommandList(0, desc.Type, allocator.Get(), nullptr, IID_PPV_ARGS(&cmd)), "Creating list");
        check(cmd->Close(), "Closing new list");
        check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&local)), "Creating local fence");
        plugin.load(device.Get());
    }

    // One frame in flight. Wait on our own fence, never on a value the game can signal independently.
    void retire() {
        if (!submitted) return;
        if (local->GetCompletedValue() < submitted) {
            check(local->SetEventOnCompletion(submitted, completed.get()), "Arming GPU completion");
            if (WaitForSingleObject(completed.get(), 5000) != WAIT_OBJECT_0)
                throw std::runtime_error("GPU completion timed out");
        }
        if (local->GetCompletedValue() == UINT64_MAX) check(device->GetDeviceRemovedReason(), "D3D12 device removed");
    }

    void begin() {
        retire();
        check(allocator->Reset(), "Resetting allocator");
        check(cmd->Reset(allocator.Get(), nullptr), "Resetting list");
    }

    void submit(UINT64 frame = 0) {
        check(cmd->Close(), "Closing command list");
        if (frame && shared) check(queue->Wait(shared.Get(), frame), "Waiting for game inputs");
        ID3D12CommandList* lists[] = {cmd.Get()};
        queue->ExecuteCommandLists(1, lists);
        check(queue->Signal(local.Get(), ++submitted), "Signaling local completion");
        if (frame && shared) check(queue->Signal(shared.Get(), frame + 1), "Returning frame to game");
    }

    template<class T> void take(uint64_t value, ComPtr<T>& target) {
        Handle handle(reinterpret_cast<HANDLE>(value));
        check(device->OpenSharedHandle(handle.get(), IID_PPV_ARGS(target.ReleaseAndGetAddressOf())), "Opening shared GPU resource");
    }

    void bind(VanaDlssShared& s) {
        const auto generation = s.generation;
        retire();
        take(s.color, color);
        take(s.depth, depth);
        take(s.motion, motion);
        take(s.output, output);
        if (!s.cpu_sync) take(s.fence, shared);
        reactive.Reset();
        if (s.reactive) take(s.reactive, reactive);
        // nr_fx_ok stays off: the game composites its own effects into color.
        if (s.fx) CloseHandle(reinterpret_cast<HANDLE>(s.fx));
        if (s.tc) CloseHandle(reinterpret_cast<HANDLE>(s.tc));
        s.nr_w = s.nr ? s.in_w : 0;
        s.nr_h = s.nr ? s.in_h : 0;
        MemoryBarrier();
        s.made = generation;
    }

    void draw(const VanaDlssShared& s, UINT64 frame) {
        begin();
        NrFrame f = {cmd.Get(), color.Get(), depth.Get(), motion.Get(), reactive.Get(), output.Get(),
                     s.render_w, s.render_h, s.out_w, s.out_h, s.made, s.reset, frame,
                     s.jitter_x, s.jitter_y, s.motion_scale_x, s.motion_scale_y, s.depth_inverted,
                     s.nr, s.nr_style, s.nr_preset, s.nr_intensity, s.nr_tone, s.nr_structure,
                     s.nr_skin, s.nr_mix, s.nr_colour, s.nr_brighten, s.nr_auto_mask};
        constexpr auto common = D3D12_RESOURCE_STATE_COMMON;
        constexpr auto read = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        constexpr auto write = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        ID3D12Resource* inputs[] = {f.color, f.depth, f.motion, f.reactive};
        for (auto* r : inputs) if (r) transition(cmd.Get(), r, common, read);
        transition(cmd.Get(), f.output, common, write);
        check(plugin.api.record(plugin.api.context, &f), "Recording custom shader");
        transition(cmd.Get(), f.output, write, common);
        for (auto* r : inputs) if (r) transition(cmd.Get(), r, read, common);
        submit(frame);
    }
};

void state(VanaDlssShared& s, HANDLE ready, int value, const char* message) {
    snprintf(s.message, sizeof s.message, "%s", message);
    MemoryBarrier();
    s.state = value;
    SetEvent(ready);
    report(message);
}

int serve(DWORD pid) {
    std::wstring base = VANA_DLSS_MAP + std::to_wstring(pid);
    Handle game(OpenProcess(SYNCHRONIZE, FALSE, pid));
    Handle mapping(OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, base.c_str()));
    if (!game || !mapping) throw std::runtime_error("Cannot open game or IPC mapping");
    std::unique_ptr<void, decltype(&UnmapViewOfFile)> view(
        MapViewOfFile(mapping.get(), FILE_MAP_ALL_ACCESS, 0, 0, sizeof(VanaDlssShared)), UnmapViewOfFile);
    if (!view) throw std::runtime_error("Cannot map IPC block");
    auto& s = *static_cast<VanaDlssShared*>(view.get());
    if (s.version != VANA_DLSS_VERSION || s.game_pid != pid) throw std::runtime_error("IPC version or PID mismatch");
    Handle ready(OpenEventW(EVENT_MODIFY_STATE, FALSE, (base + L".ready").c_str()));
    Handle go(OpenEventW(SYNCHRONIZE, FALSE, (base + L".go").c_str()));
    Handle done(s.cpu_sync ? OpenEventW(EVENT_MODIFY_STATE, FALSE, (base + L".done").c_str()) : nullptr);
    if (!ready || !go || (s.cpu_sync && !done)) throw std::runtime_error("Cannot open frame events");
    s.helper_pid = GetCurrentProcessId();
    Renderer renderer;
    try {
        LUID luid{s.luid_low, s.luid_high};
        strcpy_s(s.doing, "starting CustomNR");
        renderer.start(&luid);
        s.fg_available = s.fg_count_max = 0;
        s.fg_fsr_available = 0;
        strcpy_s(s.fg_message, "CustomNR does not generate frames");
        strcpy_s(s.fg_fsr_message, s.fg_message);
        s.nr_fx_ok = 0;
        s.nr_available = s.upscaler == VANA_UPSCALER_DLSS;
        if (!s.nr_available) strcpy_s(s.nr_message, "NR controls use the DLSS slot");
        strcpy_s(s.sr_version, "CustomNR");
        state(s, ready.get(), VANA_DLSS_READY, "CustomNR ready");
        HANDLE waits[] = {game.get(), go.get()};
        while (!s.quit) {
            const DWORD r = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
            if (r == WAIT_OBJECT_0 || s.quit) break;
            if (r != WAIT_OBJECT_0 + 1) throw std::runtime_error("Frame wait failed");
            if (s.made != s.generation) {
                strcpy_s(s.doing, "opening CustomNR textures");
                renderer.bind(s);
            }
            const UINT64 frame = s.frame;
            if (!s.made || frame <= s.done) continue;
            s.doing_frame = frame;
            strcpy_s(s.doing, "running CustomNR");
            renderer.draw(s, frame);
            if (done) renderer.retire();
            s.done = frame;
            if (done) SetEvent(done.get());
            s.doing_frame = 0;
        }
        renderer.retire();
        return 0;
    } catch (const std::exception& e) {
        state(s, ready.get(), VANA_DLSS_FAILED, e.what());
        return 1;
    }
}

#include "check.inl"
}

int wmain(int argc, wchar_t** argv) {
    logfile = stderr;
    try {
        if (argc == 2 && !wcscmp(argv[1], L"--check")) return offlineCheck();
        wchar_t* end = nullptr;
        DWORD pid = argc == 3 ? wcstoul(argv[1], &end, 10) : 0;
        if (!pid || *end) throw std::runtime_error("Usage: CustomNR.exe --check | <game pid> <log path>");
        logfile = *argv[2] ? _wfsopen(argv[2], L"a", _SH_DENYNO) : nullptr;
        return serve(pid);
    } catch (const std::exception& e) {
        report(e.what());
        return 1;
    }
}
