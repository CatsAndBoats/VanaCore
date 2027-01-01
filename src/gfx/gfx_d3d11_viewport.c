/* Direct3D 11's side of the ImGui viewports (gfx_d3d11.c has the device and states, in gfx_d3d11_viewport.h's env):
 * one flip-model swap chain per window on the frame's device and immediate context, a two-shader pipeline (position +
 * colour + uv, texture times colour, straight alpha on the frame's blend state), a dynamic vertex and index buffer per
 * present. The immediate context orders it: no command lists, no fences. */
#include "gfx_d3d11_viewport.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define VP11_MAX 24
#define VP11_BUFFERS 3

typedef struct Vp11
{
    void* hwnd;
    IDXGISwapChain3* swap;
    UINT w, h;
    ID3D11RenderTargetView* rtv[VP11_BUFFERS];
} Vp11;

static Gfx11VpEnv g_env;
static Vp11 g_vp11[VP11_MAX];
static ID3D11VertexShader* g_vp11_vs;
static ID3D11PixelShader* g_vp11_ps;
static ID3D11InputLayout* g_vp11_ia;
static ID3D11Buffer *g_vp11_vb, *g_vp11_ib;
static uint32_t g_vp11_vcap, g_vp11_icap;
static int g_vp11_failed;

static const char g_vp11_hlsl[] =
    "struct VI { float2 pos : POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };\n"
    "struct VO { float4 pos : SV_Position; float2 uv : TEXCOORD0; float4 col : COLOR0; };\n"
    "VO vs_main(VI i) { VO o; o.pos = float4(i.pos, 0.0, 1.0); o.uv = i.uv; o.col = i.col; return o; }\n"
    "Texture2D tx : register(t4);\n"
    "SamplerState smp : register(s0);\n"
    "float4 ps_main(VO i) : SV_Target { return tx.Sample(smp, i.uv) * i.col; }\n";

void gfx11_vp_set_env(const Gfx11VpEnv* env) { g_env = *env; }

static int vp11_pipeline(void)
{
    if (g_vp11_vs && g_vp11_ps && g_vp11_ia)
        return 1;
    if (g_vp11_failed)
        return 0;
    ID3DBlob* v = g_env.compile(g_vp11_hlsl, "vs_main", "vs_5_0");
    ID3DBlob* f = v ? g_env.compile(g_vp11_hlsl, "ps_main", "ps_5_0") : NULL;
    if (!v || !f)
    {
        fprintf(stderr, "[recomp] gfx: viewport pipeline (Direct3D 11) didn't compile\n");
        if (v)
            ID3D10Blob_Release(v);
        if (f)
            ID3D10Blob_Release(f);
        g_vp11_failed = 1;
        return 0;
    }
    const HRESULT hv = ID3D11Device_CreateVertexShader(g_env.dev, ID3D10Blob_GetBufferPointer(v), ID3D10Blob_GetBufferSize(v), NULL, &g_vp11_vs);
    const HRESULT hp = SUCCEEDED(hv) ? ID3D11Device_CreatePixelShader(g_env.dev, ID3D10Blob_GetBufferPointer(f), ID3D10Blob_GetBufferSize(f), NULL, &g_vp11_ps) : hv;
    D3D11_INPUT_ELEMENT_DESC ia[3];
    memset(ia, 0, sizeof ia);
    ia[0].SemanticName = "POSITION", ia[0].Format = DXGI_FORMAT_R32G32_FLOAT, ia[0].AlignedByteOffset = 0;
    ia[1].SemanticName = "TEXCOORD", ia[1].Format = DXGI_FORMAT_R32G32_FLOAT, ia[1].AlignedByteOffset = 8;
    ia[2].SemanticName = "COLOR", ia[2].Format = DXGI_FORMAT_R32G32B32A32_FLOAT, ia[2].AlignedByteOffset = 16;
    const HRESULT hi = SUCCEEDED(hp) ? ID3D11Device_CreateInputLayout(g_env.dev, ia, 3, ID3D10Blob_GetBufferPointer(v), ID3D10Blob_GetBufferSize(v), &g_vp11_ia) : hp;
    ID3D10Blob_Release(v);
    ID3D10Blob_Release(f);
    if (FAILED(hv) || FAILED(hp) || FAILED(hi))
    {
        fprintf(stderr, "[recomp] gfx: viewport pipeline (Direct3D 11) failed (%08lx %08lx %08lx)\n", (unsigned long)hv, (unsigned long)hp, (unsigned long)hi);
        g_vp11_failed = 1;
        return 0;
    }
    return 1;
}

static void vp11_drop_views(Vp11* v)
{
    for (UINT i = 0; i < VP11_BUFFERS; ++i)
        if (v->rtv[i])
            ID3D11RenderTargetView_Release(v->rtv[i]), v->rtv[i] = NULL;
}

static void vp11_views(Vp11* v)
{
    for (UINT i = 0; i < VP11_BUFFERS; ++i)
    {
        ID3D11Texture2D* back = NULL;
        if (SUCCEEDED(IDXGISwapChain3_GetBuffer(v->swap, i, &IID_ID3D11Texture2D, (void**)&back)) && back != NULL)
        {
            ID3D11Device_CreateRenderTargetView(g_env.dev, (ID3D11Resource*)back, NULL, &v->rtv[i]);
            ID3D11Texture2D_Release(back);
        }
    }
}

static void vp11_release(Vp11* v)
{
    vp11_drop_views(v);
    if (v->swap)
        IDXGISwapChain3_Release(v->swap), v->swap = NULL;
    v->w = v->h = 0;
}

int gfx11_vp_ready(void) { return (g_env.dev && g_env.ctx && g_env.factory) ? 1 : 0; }

void gfx11_vp_forget(void* hwnd)
{
    for (int i = 0; i < VP11_MAX; ++i)
        if (g_vp11[i].hwnd == hwnd)
        {
            vp11_release(&g_vp11[i]);
            g_vp11[i].hwnd = NULL;
        }
}

static Vp11* vp11_find(void* hwnd)
{
    for (int i = 0; i < VP11_MAX; ++i)
        if (g_vp11[i].hwnd && !IsWindow((HWND)g_vp11[i].hwnd))
        {
            vp11_release(&g_vp11[i]);
            g_vp11[i].hwnd = NULL;
        }
    for (int i = 0; i < VP11_MAX; ++i)
        if (g_vp11[i].hwnd == hwnd)
            return &g_vp11[i];
    for (int i = 0; i < VP11_MAX; ++i)
        if (!g_vp11[i].hwnd)
        {
            memset(&g_vp11[i], 0, sizeof g_vp11[i]);
            g_vp11[i].hwnd = hwnd;
            return &g_vp11[i];
        }
    return NULL;
}

static int vp11_swap(Vp11* v, uint32_t w, uint32_t h)
{
    if (!v->swap)
    {
        DXGI_SWAP_CHAIN_DESC1 sd;
        memset(&sd, 0, sizeof sd);
        sd.Width = w, sd.Height = h;
        sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = VP11_BUFFERS;
        sd.Scaling = DXGI_SCALING_STRETCH;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        IDXGISwapChain1* sc1 = NULL;
        if (FAILED(IDXGIFactory2_CreateSwapChainForHwnd(g_env.factory, (IUnknown*)g_env.dev, (HWND)v->hwnd, &sd, NULL, NULL, &sc1)))
        {
            fprintf(stderr, "[recomp] gfx: viewport swap chain (Direct3D 11) failed\n");
            v->hwnd = NULL;
            return 0;
        }
        IDXGISwapChain1_QueryInterface(sc1, &IID_IDXGISwapChain3, (void**)&v->swap);
        IDXGISwapChain1_Release(sc1);
        IDXGIFactory2_MakeWindowAssociation(g_env.factory, (HWND)v->hwnd, DXGI_MWA_NO_ALT_ENTER);
        if (!v->swap)
        {
            v->hwnd = NULL;
            return 0;
        }
        v->w = w, v->h = h;
        vp11_views(v);
        return 1;
    }
    if (v->w == w && v->h == h)
        return 1;
    ID3D11RenderTargetView* none = NULL;
    ID3D11DeviceContext_OMSetRenderTargets(g_env.ctx, 1, &none, NULL);
    vp11_drop_views(v);
    if (FAILED(IDXGISwapChain3_ResizeBuffers(v->swap, 0, w, h, DXGI_FORMAT_UNKNOWN, 0)))
    {
        vp11_release(v);
        v->hwnd = NULL;
        return 0;
    }
    v->w = w, v->h = h;
    vp11_views(v);
    return 1;
}

static int vp11_upload(const GfxVpDraw* d)
{
    const uint32_t vb_bytes = d->nverts * (uint32_t)sizeof(GfxVpVert);
    const uint32_t ib_bytes = d->nindices * 2u;
    if (vb_bytes > g_vp11_vcap)
    {
        if (g_vp11_vb)
            ID3D11Buffer_Release(g_vp11_vb), g_vp11_vb = NULL;
        g_vp11_vcap = (vb_bytes + 65535u) & ~65535u;
        D3D11_BUFFER_DESC bd;
        memset(&bd, 0, sizeof bd);
        bd.ByteWidth = g_vp11_vcap, bd.Usage = D3D11_USAGE_DYNAMIC, bd.BindFlags = D3D11_BIND_VERTEX_BUFFER, bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(ID3D11Device_CreateBuffer(g_env.dev, &bd, NULL, &g_vp11_vb)))
            g_vp11_vb = NULL, g_vp11_vcap = 0;
    }
    if (ib_bytes > g_vp11_icap)
    {
        if (g_vp11_ib)
            ID3D11Buffer_Release(g_vp11_ib), g_vp11_ib = NULL;
        g_vp11_icap = (ib_bytes + 65535u) & ~65535u;
        D3D11_BUFFER_DESC bd;
        memset(&bd, 0, sizeof bd);
        bd.ByteWidth = g_vp11_icap, bd.Usage = D3D11_USAGE_DYNAMIC, bd.BindFlags = D3D11_BIND_INDEX_BUFFER, bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(ID3D11Device_CreateBuffer(g_env.dev, &bd, NULL, &g_vp11_ib)))
            g_vp11_ib = NULL, g_vp11_icap = 0;
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (vb_bytes && g_vp11_vb && SUCCEEDED(ID3D11DeviceContext_Map(g_env.ctx, (ID3D11Resource*)g_vp11_vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
    {
        memcpy(m.pData, d->verts, vb_bytes);
        ID3D11DeviceContext_Unmap(g_env.ctx, (ID3D11Resource*)g_vp11_vb, 0);
    }
    if (ib_bytes && g_vp11_ib && SUCCEEDED(ID3D11DeviceContext_Map(g_env.ctx, (ID3D11Resource*)g_vp11_ib, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
    {
        memcpy(m.pData, d->indices, ib_bytes);
        ID3D11DeviceContext_Unmap(g_env.ctx, (ID3D11Resource*)g_vp11_ib, 0);
    }
    return vb_bytes && ib_bytes && g_vp11_vb && g_vp11_ib && g_vp11_ia && vb_bytes <= g_vp11_vcap && ib_bytes <= g_vp11_icap;
}

static void vp11_draw(const GfxVpDraw* d, Vp11* v, UINT bb, int drawable, uint32_t w, uint32_t h)
{
    ID3D11DeviceContext_OMSetRenderTargets(g_env.ctx, 1, &v->rtv[bb], NULL);
    D3D11_VIEWPORT vw = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
    ID3D11DeviceContext_RSSetViewports(g_env.ctx, 1, &vw);
    D3D11_RECT full = { 0, 0, (LONG)w, (LONG)h };
    ID3D11DeviceContext_RSSetScissorRects(g_env.ctx, 1, &full);
    ID3D11DeviceContext_RSSetState(g_env.ctx, g_env.raster_scissor);
    ID3D11DeviceContext_OMSetDepthStencilState(g_env.ctx, g_env.depth_off, 0);
    static const float factor[4] = { 1, 1, 1, 1 };
    ID3D11DeviceContext_OMSetBlendState(g_env.ctx, g_env.blend_alpha, factor, 0xFFFFFFFFu);
    ID3D11DeviceContext_ClearRenderTargetView(g_env.ctx, v->rtv[bb], d->clear);
    if (!drawable || !d->ncmds)
        return;
    ID3D11DeviceContext_IASetInputLayout(g_env.ctx, g_vp11_ia);
    ID3D11DeviceContext_IASetPrimitiveTopology(g_env.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    UINT stride = (UINT)sizeof(GfxVpVert), offset = 0;
    ID3D11DeviceContext_IASetVertexBuffers(g_env.ctx, 0, 1, &g_vp11_vb, &stride, &offset);
    ID3D11DeviceContext_IASetIndexBuffer(g_env.ctx, g_vp11_ib, DXGI_FORMAT_R16_UINT, 0);
    ID3D11DeviceContext_VSSetShader(g_env.ctx, g_vp11_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(g_env.ctx, g_vp11_ps, NULL, 0);
    ID3D11SamplerState* smp = g_env.linear;
    ID3D11DeviceContext_PSSetSamplers(g_env.ctx, 0, 1, &smp);
    for (uint32_t k = 0; k < d->ncmds; ++k)
    {
        const GfxVpCmd* c = &d->cmds[k];
        ID3D11ShaderResourceView* srv = g_env.tex_srv(c->tex);
        if (srv == NULL || c->elem_count == 0)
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
        D3D11_RECT sc = { c0, c1, c2, c3 };
        ID3D11DeviceContext_RSSetScissorRects(g_env.ctx, 1, &sc);
        ID3D11DeviceContext_PSSetShaderResources(g_env.ctx, g_env.tex_slot, 1, &srv);
        ID3D11DeviceContext_DrawIndexed(g_env.ctx, c->elem_count, c->idx_offset, (INT)c->vtx_offset);
    }
    ID3D11ShaderResourceView* none = NULL;
    ID3D11DeviceContext_PSSetShaderResources(g_env.ctx, g_env.tex_slot, 1, &none);
}

void gfx11_vp_present(const GfxVpDraw* d, void* hwnd, uint32_t w, uint32_t h)
{
    if (!gfx11_vp_ready() || hwnd == NULL || w == 0 || h == 0 || d == NULL)
        return;
    Vp11* v = vp11_find(hwnd);
    if (v == NULL || !vp11_pipeline() || !vp11_swap(v, w, h))
        return;
    const int drawable = vp11_upload(d);
    const UINT bb = IDXGISwapChain3_GetCurrentBackBufferIndex(v->swap);
    if (v->rtv[bb] != NULL)
        vp11_draw(d, v, bb, drawable, w, h);
    g_env.bound_forget();
    *g_env.targets_bound = 0;
    const HRESULT hr = IDXGISwapChain3_Present(v->swap, 0, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
        g_env.removed();
}
