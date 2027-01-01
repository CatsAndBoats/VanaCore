#pragma once

/* Direct3D 12's side of the ImGui viewports (gfx_d3d12_viewport.c): the swap chains, pipeline and upload buffers of
 * the windows the second screen opens after the game (gui.cpp). gfx_d3d12.c hands it the device, queue, heaps and
 * shader compiler. */
#define COBJMACROS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>

#include <stdint.h>

#include "gfx.h"

typedef struct Gfx12VpEnv
{
    ID3D12Device* dev;
    IDXGIFactory4* factory;
    ID3D12RootSignature* root;
    int lost;
    ID3D12CommandQueue* queue;
    ID3D12Fence* fence;
    uint64_t fence_value;
    ID3D12Fence* pfence;
    void* srv_heap;
    void* samp_heap;
    D3D12_GPU_DESCRIPTOR_HANDLE srv_gpu;
    D3D12_GPU_DESCRIPTOR_HANDLE samp_gpu;
    uint32_t present_samp;
    ID3DBlob* (*compile)(const char* src, const char* entry, const char* target);
    int (*wait_fence)(uint64_t value, unsigned long ms);
    void (*idle)(void);
    void (*gpu_log)(const char* line);
    int (*gpu_lost)(const char* where, void (*out)(const char* line));
    int (*tex_srv)(const GfxTex* t);
    int32_t (*rtv_alloc)(void);
    void (*rtv_free)(int32_t slot);
    D3D12_CPU_DESCRIPTOR_HANDLE (*rtv_cpu)(int32_t slot);
    uint64_t (*submit)(ID3D12GraphicsCommandList* list);
} Gfx12VpEnv;

void gfx12_vp_set_env(const Gfx12VpEnv* env);
int gfx12_vp_ready(void);
void gfx12_vp_release_all(void);
void gfx12_vp_forget(void* hwnd);
void gfx12_vp_present(const GfxVpDraw* d, void* hwnd, uint32_t w, uint32_t h);
