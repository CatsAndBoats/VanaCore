/* Direct3D 12's side of the ImGui viewports (gfx_d3d12.c has the device, queue and heaps, in gfx_d3d12_viewport.h's
 * env): one flip-model swap chain per window on the presenting queue, its own root signature and one pipeline
 * (position + colour + uv, texture and colour, straight alpha), an upload-heap vertex/index buffer per present in a
 * ring of three, each submission waited for before its slot is used again. */
#include "gfx_d3d12_viewport.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define FRAMES 3

static Gfx12VpEnv g_env;
void gfx12_vp_set_env(const Gfx12VpEnv* env) { g_env = *env; }

#define VP_MAX 24
#define VP_SLOTS 3

typedef struct VpSwap
{
    void* hwnd;
    IDXGISwapChain3* swap;
    UINT w, h;
    ID3D12Resource* buf[FRAMES];
    D3D12_RESOURCE_STATES state[FRAMES];
    int rtv[FRAMES];
} VpSwap;

typedef struct VpSlot
{
    ID3D12CommandAllocator* alloc;
    ID3D12Resource* vb; /* upload heap: vertices, then indices */
    uint8_t* cpu;
    D3D12_GPU_VIRTUAL_ADDRESS gpu;
    uint32_t cap;
    uint64_t done; /* g_pfence value after this slot's last present */
} VpSlot;

static VpSwap g_vps[VP_MAX];
static VpSlot g_vpslots[VP_SLOTS];
static int g_vp_next_slot;
static ID3D12GraphicsCommandList* g_vplist;
static ID3D12PipelineState* g_vp_pso;
static ID3D12RootSignature* g_vp_root;

static const char g_vp_hlsl[] =
    "cbuffer Bind : register(b1) { uint4 ti[2]; uint4 si[2]; };\n"
    "Texture2D tx2[] : register(t0, space1);\n"
    "SamplerState smp[] : register(s0);\n"
    "struct VI { float2 pos : POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };\n"
    "struct VO { float4 pos : SV_Position; float4 col : COLOR0; float2 uv : TEXCOORD0; };\n"
    "VO vp_vs(VI i) { VO o; o.pos = float4(i.pos, 0.0, 1.0); o.col = i.col; o.uv = i.uv; return o; }\n"
    "float4 vp_ps(VO i) : SV_Target { float4 c = tx2[ti[0].x].Sample(smp[si[0].x], i.uv); return float4(c.rgb * i.col.rgb, c.a * i.col.a); }\n";

static int vp_pipeline(void)
{
    if (g_vp_pso)
        return 1;
    if (!g_vp_root)
    {
        /* its own root signature: the frame's has no ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT, and a pipeline with an input layout
         * needs one (b1: the 16 constants; two tables: the textures at space1 t0 and the samplers at space0 s0) */
        D3D12_DESCRIPTOR_RANGE tex2d = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, UINT_MAX, 0, 1, 0 };
        D3D12_DESCRIPTOR_RANGE samps = { D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, UINT_MAX, 0, 0, 0 };
        D3D12_ROOT_PARAMETER rp[3];
        memset(rp, 0, sizeof rp);
        rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        rp[0].Constants.ShaderRegister = 1, rp[0].Constants.Num32BitValues = 16;
        rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[1].DescriptorTable.NumDescriptorRanges = 1, rp[1].DescriptorTable.pDescriptorRanges = &tex2d;
        rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rp[2].DescriptorTable.NumDescriptorRanges = 1, rp[2].DescriptorTable.pDescriptorRanges = &samps;
        rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC rd = { 3, rp, 0, NULL, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT };
        ID3DBlob *blob = NULL, *err = NULL;
        if (FAILED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)))
            fprintf(stderr, "[recomp] gfx: viewport root signature: %s\n", err ? (const char*)ID3D10Blob_GetBufferPointer(err) : "?");
        else if (FAILED(ID3D12Device_CreateRootSignature(g_env.dev, 0, ID3D10Blob_GetBufferPointer(blob), ID3D10Blob_GetBufferSize(blob),
                     &IID_ID3D12RootSignature, (void**)&g_vp_root)))
            g_vp_root = NULL;
        if (blob)
            ID3D10Blob_Release(blob);
        if (err)
            ID3D10Blob_Release(err);
        if (!g_vp_root)
            return 0;
    }
    ID3DBlob* v = g_env.compile(g_vp_hlsl, "vp_vs", "vs_5_1");
    ID3DBlob* f = v ? g_env.compile(g_vp_hlsl, "vp_ps", "ps_5_1") : NULL;
    if (!v || !f)
    {
        if (v)
            ID3D10Blob_Release(v);
        if (f)
            ID3D10Blob_Release(f);
        fprintf(stderr, "[recomp] gfx: the viewport pipeline didn't build\n");
        return 0;
    }
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd;
    memset(&pd, 0, sizeof pd);
    static const D3D12_INPUT_ELEMENT_DESC layout[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, (UINT)offsetof(GfxVpVert, x), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, (UINT)offsetof(GfxVpVert, u), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, (UINT)offsetof(GfxVpVert, r), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
    };
    pd.InputLayout.pInputElementDescs = layout;
    pd.InputLayout.NumElements = 3;
    pd.pRootSignature = g_vp_root;
    pd.VS.pShaderBytecode = ID3D10Blob_GetBufferPointer(v), pd.VS.BytecodeLength = ID3D10Blob_GetBufferSize(v);
    pd.PS.pShaderBytecode = ID3D10Blob_GetBufferPointer(f), pd.PS.BytecodeLength = ID3D10Blob_GetBufferSize(f);
    D3D12_RENDER_TARGET_BLEND_DESC* c = &pd.BlendState.RenderTarget[0];
    c->RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    c->BlendEnable = TRUE;
    c->SrcBlend = D3D12_BLEND_SRC_ALPHA, c->DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    c->SrcBlendAlpha = D3D12_BLEND_ONE, c->DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
    c->BlendOp = c->BlendOpAlpha = D3D12_BLEND_OP_ADD;
    pd.SampleMask = UINT_MAX;
    pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pd.RasterizerState.DepthClipEnable = TRUE;
    pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pd.NumRenderTargets = 1;
    pd.RTVFormats[0] = DXGI_FORMAT_B8G8R8A8_UNORM;
    pd.SampleDesc.Count = 1;
    const HRESULT hr = ID3D12Device_CreateGraphicsPipelineState(g_env.dev, &pd, &IID_ID3D12PipelineState, (void**)&g_vp_pso);
    if (v)
        ID3D10Blob_Release(v);
    if (f)
        ID3D10Blob_Release(f);
    if (FAILED(hr))
    {
        fprintf(stderr, "[recomp] gfx: viewport pipeline: 0x%08X\n", (unsigned)hr);
        g_vp_pso = NULL;
    }
    return g_vp_pso != NULL;
}

static void vp_swap_release(VpSwap* v)
{
    for (int i = 0; i < FRAMES; ++i)
    {
        if (v->buf[i])
            ID3D12Resource_Release(v->buf[i]);
        v->buf[i] = NULL;
        if (v->rtv[i] >= 0)
            g_env.rtv_free(v->rtv[i]);
        v->rtv[i] = -1;
    }
    if (v->swap)
        IDXGISwapChain3_Release(v->swap), v->swap = NULL;
    v->w = v->h = 0;
}

void gfx12_vp_release_all(void)
{
    for (int i = 0; i < VP_MAX; ++i)
    {
        vp_swap_release(&g_vps[i]);
        g_vps[i].hwnd = NULL;
    }
    for (int i = 0; i < VP_SLOTS; ++i)
    {
        if (g_vpslots[i].alloc)
            ID3D12CommandAllocator_Release(g_vpslots[i].alloc), g_vpslots[i].alloc = NULL;
        if (g_vpslots[i].vb)
            ID3D12Resource_Release(g_vpslots[i].vb), g_vpslots[i].vb = NULL;
        g_vpslots[i].cpu = NULL, g_vpslots[i].gpu = 0, g_vpslots[i].cap = 0, g_vpslots[i].done = 0;
    }
    if (g_vplist)
        ID3D12GraphicsCommandList_Release(g_vplist), g_vplist = NULL;
    if (g_vp_pso)
        ID3D12PipelineState_Release(g_vp_pso), g_vp_pso = NULL;
    if (g_vp_root)
        ID3D12RootSignature_Release(g_vp_root), g_vp_root = NULL;
    g_vp_next_slot = 0;
}

static void vp_swap_acquire(VpSwap* v)
{
    for (int i = 0; i < FRAMES; ++i)
    {
        IDXGISwapChain3_GetBuffer(v->swap, (UINT)i, &IID_ID3D12Resource, (void**)&v->buf[i]);
        v->state[i] = D3D12_RESOURCE_STATE_PRESENT;
        if (v->rtv[i] < 0)
            v->rtv[i] = g_env.rtv_alloc();
        ID3D12Device_CreateRenderTargetView(g_env.dev, v->buf[i], NULL, g_env.rtv_cpu(v->rtv[i]));
    }
}

int gfx12_vp_ready(void) { return (g_env.dev && g_env.root && g_env.factory && !g_env.lost) ? 1 : 0; }

void gfx12_vp_forget(void* hwnd)
{
    for (int i = 0; i < VP_MAX; ++i)
        if (g_vps[i].hwnd == hwnd)
        {
            g_env.idle();
            vp_swap_release(&g_vps[i]);
            g_vps[i].hwnd = NULL;
        }
}

static VpSwap* vp12_find(void* hwnd)
{
    for (int i = 0; i < VP_MAX; ++i)
        if (g_vps[i].hwnd && !IsWindow((HWND)g_vps[i].hwnd))
            vp_swap_release(&g_vps[i]), g_vps[i].hwnd = NULL;
    for (int i = 0; i < VP_MAX; ++i)
        if (g_vps[i].hwnd == hwnd)
            return &g_vps[i];
    for (int i = 0; i < VP_MAX; ++i)
        if (!g_vps[i].hwnd) {
            VpSwap* v = &g_vps[i];
            memset(v, 0, sizeof *v);
            for (int k = 0; k < FRAMES; ++k)
                v->rtv[k] = -1;
            v->hwnd = hwnd;
            return v;
        }
    return NULL;
}

static int vp12_swap(VpSwap* v, uint32_t w, uint32_t h)
{
    if (!v->swap) {
        DXGI_SWAP_CHAIN_DESC1 sd;
        memset(&sd, 0, sizeof sd);
        sd.Width = w, sd.Height = h;
        sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = FRAMES;
        sd.Scaling = DXGI_SCALING_STRETCH;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        IDXGISwapChain1* sc1 = NULL;
        if (FAILED(IDXGIFactory4_CreateSwapChainForHwnd(g_env.factory, (IUnknown*)g_env.queue, (HWND)v->hwnd, &sd, NULL, NULL, &sc1))) {
            v->hwnd = NULL;
            return 0;
        }
        IDXGISwapChain1_QueryInterface(sc1, &IID_IDXGISwapChain3, (void**)&v->swap);
        IDXGISwapChain1_Release(sc1);
        IDXGIFactory4_MakeWindowAssociation(g_env.factory, (HWND)v->hwnd, DXGI_MWA_NO_ALT_ENTER);
        if (!v->swap) {
            v->hwnd = NULL;
            return 0;
        }
        v->w = w, v->h = h;
        vp_swap_acquire(v);
        return 1;
    }
    if (v->w == w && v->h == h)
        return 1;
    g_env.idle();
    for (int i = 0; i < FRAMES; ++i)
        if (v->buf[i])
            ID3D12Resource_Release(v->buf[i]), v->buf[i] = NULL;
    if (FAILED(IDXGISwapChain3_ResizeBuffers(v->swap, FRAMES, w, h, DXGI_FORMAT_B8G8R8A8_UNORM, 0))) {
        vp_swap_release(v);
        v->hwnd = NULL;
        return 0;
    }
    v->w = w, v->h = h;
    vp_swap_acquire(v);
    return 1;
}

static VpSlot* vp12_prepare(void)
{
    VpSlot* s = &g_vpslots[g_vp_next_slot];
    g_vp_next_slot = (g_vp_next_slot + 1) % VP_SLOTS;
    if (!s->alloc && FAILED(ID3D12Device_CreateCommandAllocator(g_env.dev, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void**)&s->alloc)))
        return NULL;
    if (!g_vplist) {
        if (FAILED(ID3D12Device_CreateCommandList(g_env.dev, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, s->alloc, NULL, &IID_ID3D12GraphicsCommandList, (void**)&g_vplist))) {
            g_vplist = NULL;
            return NULL;
        }
        ID3D12GraphicsCommandList_Close(g_vplist);
    }
    g_env.wait_fence(s->done, 1000);
    ID3D12CommandAllocator_Reset(s->alloc);
    if (FAILED(ID3D12GraphicsCommandList_Reset(g_vplist, s->alloc, NULL)))
        return NULL;
    return s;
}

typedef struct Vp12Geo { uint32_t vb_bytes, ib_bytes, v_at; } Vp12Geo;

static int vp12_upload(VpSlot* s, const GfxVpDraw* d, Vp12Geo* o)
{
    const uint32_t vb_bytes = d->nverts * (uint32_t)sizeof(GfxVpVert);
    const uint32_t ib_bytes = d->nindices * 2u;
    const uint32_t v_at = (vb_bytes + 511u) & ~511u;
    const uint32_t need = v_at + ib_bytes;
    o->vb_bytes = vb_bytes, o->ib_bytes = ib_bytes, o->v_at = v_at;
    if (need && need > s->cap) {
        if (s->vb)
            ID3D12Resource_Release(s->vb), s->vb = NULL;
        s->cpu = NULL, s->gpu = 0, s->cap = (need + 65535u) & ~65535u;
        D3D12_RESOURCE_DESC rd;
        memset(&rd, 0, sizeof rd);
        rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER, rd.Width = s->cap, rd.Height = 1, rd.DepthOrArraySize = 1, rd.MipLevels = 1;
        rd.Format = DXGI_FORMAT_UNKNOWN, rd.SampleDesc.Count = 1, rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_HEAP_PROPERTIES hp;
        memset(&hp, 0, sizeof hp);
        hp.Type = D3D12_HEAP_TYPE_UPLOAD;
        if (FAILED(ID3D12Device_CreateCommittedResource(g_env.dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_GENERIC_READ, NULL, &IID_ID3D12Resource, (void**)&s->vb)) || !s->vb) {
            s->vb = NULL, s->cap = 0;
            ID3D12GraphicsCommandList_Close(g_vplist);
            return 0;
        }
        void* p = NULL;
        D3D12_RANGE range = { 0, 0 };
        if (FAILED(ID3D12Resource_Map(s->vb, 0, &range, &p)) || !p) {
            ID3D12Resource_Release(s->vb), s->vb = NULL, s->cap = 0;
            ID3D12GraphicsCommandList_Close(g_vplist);
            return 0;
        }
        s->cpu = (uint8_t*)p, s->gpu = ID3D12Resource_GetGPUVirtualAddress(s->vb);
    }
    if (need && s->cpu) {
        if (vb_bytes && d->verts)
            memcpy(s->cpu, d->verts, vb_bytes);
        if (ib_bytes && d->indices)
            memcpy(s->cpu + v_at, d->indices, ib_bytes);
    }
    return 1;
}

static void vp12_record(VpSwap* v, VpSlot* s, const GfxVpDraw* d, uint32_t w, uint32_t h, const Vp12Geo* geo, UINT bi)
{
    ID3D12GraphicsCommandList* l = g_vplist;
    ID3D12DescriptorHeap* heaps[2] = {(ID3D12DescriptorHeap*)g_env.srv_heap, (ID3D12DescriptorHeap*)g_env.samp_heap};
    ID3D12GraphicsCommandList_SetDescriptorHeaps(l, 2, heaps);
    ID3D12GraphicsCommandList_SetGraphicsRootSignature(l, g_vp_root);
    ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(l, 1, g_env.srv_gpu);
    ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(l, 2, g_env.samp_gpu);
    {
        D3D12_RESOURCE_BARRIER b;
        memset(&b, 0, sizeof b);
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = v->buf[bi];
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = v->state[bi];
        b.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        ID3D12GraphicsCommandList_ResourceBarrier(l, 1, &b);
        v->state[bi] = D3D12_RESOURCE_STATE_RENDER_TARGET;
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_env.rtv_cpu(v->rtv[bi]);
    ID3D12GraphicsCommandList_OMSetRenderTargets(l, 1, &rtv, FALSE, NULL);
    D3D12_VIEWPORT vw = { 0, 0, (float)w, (float)h, 0, 1 };
    D3D12_RECT full = { 0, 0, (LONG)w, (LONG)h };
    ID3D12GraphicsCommandList_RSSetViewports(l, 1, &vw);
    ID3D12GraphicsCommandList_RSSetScissorRects(l, 1, &full);
    ID3D12GraphicsCommandList_ClearRenderTargetView(l, rtv, d->clear, 0, NULL);
    if (!(d->nverts && d->nindices && d->ncmds && s->vb && s->cpu))
        return;
    ID3D12GraphicsCommandList_SetPipelineState(l, g_vp_pso);
    ID3D12GraphicsCommandList_IASetPrimitiveTopology(l, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D12_VERTEX_BUFFER_VIEW vb;
    vb.BufferLocation = s->gpu, vb.SizeInBytes = geo->vb_bytes, vb.StrideInBytes = (UINT)sizeof(GfxVpVert);
    ID3D12GraphicsCommandList_IASetVertexBuffers(l, 0, 1, &vb);
    D3D12_INDEX_BUFFER_VIEW ib;
    ib.BufferLocation = s->gpu + geo->v_at, ib.SizeInBytes = geo->ib_bytes, ib.Format = DXGI_FORMAT_R16_UINT;
    ID3D12GraphicsCommandList_IASetIndexBuffer(l, &ib);
    for (uint32_t k = 0; k < d->ncmds; ++k) {
        const GfxVpCmd* c = &d->cmds[k];
        const int srv = g_env.tex_srv(c->tex);
        if (srv < 0 || c->elem_count == 0)
            continue;
        LONG c0 = (LONG)floorf(c->clip[0]), c1 = (LONG)floorf(c->clip[1]), c2 = (LONG)ceilf(c->clip[2]), c3 = (LONG)ceilf(c->clip[3]);
        if (c0 < 0)
            c0 = 0;
        if (c1 < 0)
            c1 = 0;
        if (c2 > (LONG)w)
            c2 = (LONG)w;
        if (c3 > (LONG)h)
            c3 = (LONG)h;
        if (c2 <= c0 || c3 <= c1)
            continue;
        D3D12_RECT sc = { c0, c1, c2, c3 };
        ID3D12GraphicsCommandList_RSSetScissorRects(l, 1, &sc);
        uint32_t bind[16];
        memset(bind, 0, sizeof bind);
        bind[0] = (uint32_t)srv;
        bind[8] = g_env.present_samp;
        ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(l, 0, 16, bind, 0);
        ID3D12GraphicsCommandList_DrawIndexedInstanced(l, c->elem_count, 1, c->idx_offset, (INT)c->vtx_offset, 0);
    }
}

static void vp12_finish(VpSwap* v, VpSlot* s, UINT bi)
{
    {
        D3D12_RESOURCE_BARRIER b;
        memset(&b, 0, sizeof b);
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = v->buf[bi];
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        b.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        ID3D12GraphicsCommandList_ResourceBarrier(g_vplist, 1, &b);
        v->state[bi] = D3D12_RESOURCE_STATE_PRESENT;
    }
    if (FAILED(ID3D12GraphicsCommandList_Close(g_vplist)))
        return;
    s->done = g_env.submit(g_vplist);
    const HRESULT hr = IDXGISwapChain3_Present(v->swap, 0, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
        g_env.gpu_lost("at an ImGui viewport's Present", g_env.gpu_log);
}

void gfx12_vp_present(const GfxVpDraw* d, void* hwnd, uint32_t w, uint32_t h)
{
    if (!gfx12_vp_ready() || hwnd == NULL || w == 0 || h == 0 || d == NULL)
        return;
    VpSwap* v = vp12_find(hwnd);
    if (v == NULL || !vp_pipeline() || !vp12_swap(v, w, h))
        return;
    VpSlot* s = vp12_prepare();
    if (s == NULL)
        return;
    Vp12Geo geo = {0, 0, 0};
    if (!vp12_upload(s, d, &geo))
        return;
    const UINT bi = IDXGISwapChain3_GetCurrentBackBufferIndex(v->swap);
    vp12_record(v, s, d, w, h, &geo, bi);
    vp12_finish(v, s, bi);
}

