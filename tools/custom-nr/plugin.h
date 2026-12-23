#pragma once
#include <windows.h>
#include <d3d12.h>
#include <stdint.h>

// Windows x64, default packing. Borrowed pointers; only log() is valid from worker threads.
struct NrFrame {
    ID3D12GraphicsCommandList* commands; // open DIRECT list, owned and submitted by the host
    ID3D12Resource *color, *depth, *motion, *reactive; // NON_PIXEL_SHADER_RESOURCE; reactive optional
    ID3D12Resource* output; // UNORDERED_ACCESS, write all pixels, return all states as received
    uint32_t renderWidth, renderHeight, outputWidth, outputHeight;
    uint32_t generation; // discard history on change or reset
    int32_t reset;
    uint64_t frame;
    float jitterX, jitterY, motionScaleX, motionScaleY;
    int32_t depthInverted, nr, style, preset;
    float intensity, tone, structure, skin, mix, colour, brighten;
    int32_t autoMask;
};

using NrLog = void (*)(const char* message);
struct NrPlugin {
    void* context;
    HRESULT (*record)(void* context, const NrFrame* frame);
    void (*destroy)(void* context);
};

// The version is part of the export name. Return failure without leaving any live resources.
using NrCreate = HRESULT (*)(ID3D12Device* device, const wchar_t* directory, NrLog log, NrPlugin* plugin);
