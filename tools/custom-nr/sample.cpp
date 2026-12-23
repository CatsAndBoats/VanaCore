#include "plugin.h"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <condition_variable>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>

using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

namespace {
struct Look {
    ID3D12Device* device;
    NrLog log;
    fs::path directory;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12DescriptorHeap> heap;
    ComPtr<ID3D12PipelineState> active, pending;
    std::thread worker;
    std::mutex lock;
    std::condition_variable wake;
    bool stop = false;

    Look(ID3D12Device* d, NrLog l, const wchar_t* dir) : device(d), log(l), directory(dir) {}
    ~Look() {
        if (!worker.joinable()) return;
        {
            std::lock_guard guard(lock);
            stop = true;
        }
        wake.notify_one();
        worker.join();
    }

    HRESULT bindings() {
        D3D12_DESCRIPTOR_HEAP_DESC hd = {D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 4,
                                         D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
        HRESULT hr = device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap));
        if (FAILED(hr)) return hr;
        D3D12_DESCRIPTOR_RANGE ranges[] = {{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 3, 0, 0, 0},
                                           {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, 0, 3}};
        D3D12_ROOT_PARAMETER params[2]{};
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[0].DescriptorTable = {2, ranges};
        params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[1].Constants = {0, 0, 8};
        D3D12_STATIC_SAMPLER_DESC sampler{};
        sampler.Filter = D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        sampler.MaxAnisotropy = 1;
        D3D12_ROOT_SIGNATURE_DESC desc = {2, params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE};
        ComPtr<ID3DBlob> blob, error;
        hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &error);
        if (error) log(static_cast<const char*>(error->GetBufferPointer()));
        if (FAILED(hr)) return hr;
        return device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root));
    }

    HRESULT compile(const fs::path& file, ComPtr<ID3D12PipelineState>& result) {
        ComPtr<ID3DBlob> shader, error;
        HRESULT hr = D3DCompileFromFile(file.c_str(), nullptr, nullptr, "main", "cs_5_0",
                                        D3DCOMPILE_ENABLE_STRICTNESS, 0, &shader, &error);
        if (error) log(static_cast<const char*>(error->GetBufferPointer()));
        if (FAILED(hr)) return hr;
        D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = root.Get();
        desc.CS = {shader->GetBufferPointer(), shader->GetBufferSize()};
        hr = device->CreateComputePipelineState(&desc, IID_PPV_ARGS(&result));
        if (SUCCEEDED(hr)) log(file.filename() == L"Look.hlsl" ? "Loaded Look.hlsl" : "Loaded Example.hlsl");
        return hr;
    }

    using Revision = std::pair<fs::path, fs::file_time_type>;
    Revision revision() const {
        std::error_code ec;
        auto file = directory / L"Look.hlsl";
        if (!fs::exists(file, ec)) file = directory / L"Example.hlsl";
        return {file, fs::last_write_time(file, ec)};
    }

    void watch(Revision last) {
        for (;;) {
            std::unique_lock guard(lock);
            if (wake.wait_for(guard, std::chrono::milliseconds(400), [&] { return stop; })) return;
            guard.unlock();
            auto current = revision();
            if (current == last) continue;
            last = current;
            ComPtr<ID3D12PipelineState> next;
            if (FAILED(compile(current.first, next))) {
                log("Shader edit skipped; keeping the previous look.");
                continue;
            }
            guard.lock();
            pending = std::move(next);
        }
    }

    HRESULT draw(const NrFrame& f) {
        // The host retires the previous dispatch before record. Only now can its PSO and descriptors be reused.
        {
            std::lock_guard guard(lock);
            if (pending) active = std::move(pending);
        }
        auto cpu = heap->GetCPUDescriptorHandleForHeapStart();
        const UINT step = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        for (auto* texture : {f.color, f.depth, f.motion}) {
            device->CreateShaderResourceView(texture, nullptr, cpu);
            cpu.ptr += step;
        }
        device->CreateUnorderedAccessView(f.output, nullptr, nullptr, cpu);
        auto* cmd = f.commands;
        ID3D12DescriptorHeap* heaps[] = {heap.Get()};
        cmd->SetDescriptorHeaps(1, heaps);
        cmd->SetComputeRootSignature(root.Get());
        cmd->SetPipelineState(active.Get());
        cmd->SetComputeRootDescriptorTable(0, heap->GetGPUDescriptorHandleForHeapStart());
        struct { UINT w, h, ow, oh; float intensity, jx, jy; UINT reset; } constants = {
            f.renderWidth, f.renderHeight, f.outputWidth, f.outputHeight,
            f.nr ? f.intensity * f.mix : 1.f, f.jitterX, f.jitterY, UINT(f.reset)};
        cmd->SetComputeRoot32BitConstants(1, 8, &constants, 0);
        cmd->Dispatch((f.outputWidth + 7) / 8, (f.outputHeight + 7) / 8, 1);
        return S_OK;
    }
};
}

extern "C" __declspec(dllexport) HRESULT NrCreateV1(ID3D12Device* device, const wchar_t* directory, NrLog log, NrPlugin* out) {
    try {
        auto look = std::make_unique<Look>(device, log, directory);
        HRESULT hr = look->bindings();
        if (FAILED(hr)) return hr;
        auto current = look->revision();
        hr = look->compile(current.first, look->active);
        if (FAILED(hr)) return hr;
        look->worker = std::thread(&Look::watch, look.get(), current);
        *out = {look.release(),
                [](void* p, const NrFrame* frame) { return static_cast<Look*>(p)->draw(*frame); },
                [](void* p) { delete static_cast<Look*>(p); }};
        return S_OK;
    } catch (...) {
        return E_FAIL;
    }
}
