#pragma once

/* Direct3D 11's side of the ImGui viewports (gfx_d3d11_viewport.c): the swap chains, shaders and buffers of the
 * windows the second screen opens after the game (gui.cpp). gfx_d3d11.c hands it the device, context and states. */
#define COBJMACROS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <d3d11_1.h>
#include <d3d11_4.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>

#include <stdint.h>

#include "gfx.h"

typedef struct Gfx11VpEnv
{
    ID3D11Device* dev;
    ID3D11DeviceContext* ctx;
    IDXGIFactory2* factory;
    ID3D11RasterizerState* raster_scissor;
    ID3D11DepthStencilState* depth_off;
    ID3D11BlendState* blend_alpha;
    ID3D11SamplerState* linear;
    int tex_slot;
    void (*bound_forget)(void);
    int (*removed)(void);
    int* targets_bound;
    ID3DBlob* (*compile)(const char* src, const char* entry, const char* target);
    ID3D11ShaderResourceView* (*tex_srv)(const GfxTex* t);
} Gfx11VpEnv;

void gfx11_vp_set_env(const Gfx11VpEnv* env);
int gfx11_vp_ready(void);
void gfx11_vp_forget(void* hwnd);
void gfx11_vp_present(const GfxVpDraw* d, void* hwnd, uint32_t w, uint32_t h);
