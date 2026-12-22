/* Shiny gear ([graphics.effects] gear; Direct3D 12): a gloss and the world's own reflection on the gear the game gives its
 * reflection picture to (plate, helmets: gfx_gear.h has how they're told), in place of that picture. An include unit of
 * gfx_d3d12.c; it is no file of its own.
 *
 * gear_replay, once the scene is done: the characters' draws kept as casters (caster_new, Caster.chr) that have the
 * reflection stage are drawn again into a layer of the scene's size against its finished depth, each pixel its model's smooth
 * normal in view space and, in alpha, the strength the game's stage would add its picture by (GfxFsKey.nmap 8,
 * gfx_hlsl.c emit_fs_tail): plate has it, the cloth beside it on the same piece has 0. As vn_replay draws the smooth normals.
 * gear_lay, over the composite: fx_gear (gfx_d3d12_gear_hlsl.h) adds the gloss and the reflection where the layer has any, the
 * reflection from a layer of a share of the size (gear_res) that fx_gearr traces and fx_gearb blurs (gear_blur).
 * Nothing is drawn, copied or bound in a scene with no such gear in view. */
#pragma once

static FxTex g_gear_t; /* the layer: view normal, strength */
static FxTex g_gear_r[2]; /* the world's reflection at a share of its size each way (gear_res): traced and blurred ([1]: blurred across) */

static int gear_caster(const Caster* c)
{
    return c->chr && !c->dead && !c->sought && gear_keys(&c->lib.vs, &c->lib.fs);
}

/* gfx_draw, once the draw's caster is made: whether the draw left the game's picture out (gear_pipeline) */
static void gear_cut_note(Caster* rec)
{
    if (rec && g_gear_cut)
        rec->gear_cut = 1;
    g_gear_cut = 0;
}

/* a gear caster's pipeline into the layer: its own keys (its stages kept: the alpha test's, and the strength), its normal per
 * pixel as vn_replay's. NULL while it builds */
static ID3D12PipelineState* gear_layer_ps(const Caster* cs, const GfxTex* depth)
{
    if (cs->topo == D3D_PRIMITIVE_TOPOLOGY_POINTLIST || cs->topo == D3D_PRIMITIVE_TOPOLOGY_LINELIST || cs->topo == D3D_PRIMITIVE_TOPOLOGY_LINESTRIP)
        return NULL;
    PipeKey pk;
    memset(&pk, 0, sizeof pk);
    pk.lib = cs->lib;
    pk.lib.vs.shadow = 0, pk.lib.vs.motion = 0, pk.lib.vs.pixel = 1, pk.lib.vs.cpos = 0;
    GfxFsKey* fk = &pk.lib.fs;
    fk->nmap = 8, fk->gear_view = 0, fk->fog = 0, fk->pom = 0, fk->pom_shadow = 0, fk->wet = 0, fk->pool = 0, fk->hfog = 0;
    pk.color = (uint32_t)DXGI_FORMAT_R16G16B16A16_FLOAT, pk.dsv = (uint32_t)depth->dxfmt;
    pk.pipe.write_mask = 15;
    pk.depth.zenable = 1, pk.depth.zfunc = 4; /* D3DCMP_LESSEQUAL, no write: the scene's own depth decides */
    pk.cull = 1, pk.fill = 3;
    pk.topo = (uint8_t)D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    return pipeline_for(&pk, cs->vs, NULL);
}

/* bit 1: there is gear in the scene (its layer's pipelines asked for; gear_lay then has the next frame's draws leave the
 * game's picture out); bit 0: the layer has the draws that did */
static int gear_replay(const GfxTex* color, GfxTex* depth, const GfxScene* s)
{
    if (!gear_wanted() || !depth || depth->use != GFX_USE_DEPTH)
        return 0;
    uint32_t seen = 0, cut = 0;
    for (uint32_t i = 0; i < g_ncasters; ++i)
    {
        Caster* cs = &g_casters[i];
        if (!gear_caster(cs))
            continue;
        cs->gear_ps = gear_layer_ps(cs, depth);
        seen++, cut += cs->gear_cut && cs->gear_ps;
    }
    if (!cut || !fx_tex(&g_gear_t, DXGI_FORMAT_R16G16B16A16_FLOAT, color->w, color->h))
        return seen ? 2 : 0;
    ID3D12GraphicsCommandList* l = list();
    fx_state(&g_gear_t, D3D12_RESOURCE_STATE_RENDER_TARGET);
    const float zero[4] = { 0, 0, 0, 0 };
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = heap_cpu(&g_rtv, g_gear_t.rtv), dsv = target_view(depth, 0, 0);
    ID3D12GraphicsCommandList_ClearRenderTargetView(l, rtv, zero, 0, NULL);
    tex_state(depth, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    ID3D12GraphicsCommandList_OMSetRenderTargets(l, 1, &rtv, FALSE, &dsv);
    D3D12_RECT sc = { 0, 0, (LONG)color->w, (LONG)color->h };
    ID3D12GraphicsCommandList_RSSetScissorRects(l, 1, &sc);
    scene_viewport(s, color);
    g_targets_bound = 0;
    drawn_forget();
    D3D12_GPU_VIRTUAL_ADDRESS bound_vb[GFX_NSTREAMS];
    memset(bound_vb, 0, sizeof bound_vb);
    D3D12_INDEX_BUFFER_VIEW bound_ib;
    memset(&bound_ib, 0, sizeof bound_ib);
    for (uint32_t i = 0; i < g_ncasters; ++i)
    {
        Caster* cs = &g_casters[i];
        if (!gear_caster(cs) || !cs->gear_cut || !cs->gear_ps)
            continue;
        for (int t = 0; t < 8; ++t)
            if (cs->tex[t])
                tex_state(cs->tex[t], D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(l, ROOT_BIND, 16, cs->bind, 0);
        set_pso(cs->gear_ps);
        set_topology((D3D12_PRIMITIVE_TOPOLOGY)cs->topo);
        ID3D12GraphicsCommandList_SetGraphicsRootConstantBufferView(l, ROOT_U, cs->ub);
        for (int j = 0; j <= GFX_NSTREAMS; ++j)
            if (cs->buf[j])
                buf_state(cs->buf[j], BUF_READ);
        for (int st = 0; st < GFX_NSTREAMS; ++st)
            if (cs->vb[st] != bound_vb[st])
                ID3D12GraphicsCommandList_SetGraphicsRootShaderResourceView(l, ROOT_STREAM0 + st, cs->vb[st]), bound_vb[st] = cs->vb[st];
        DrawNote* dn = dred_draw(l, "shiny gear's normal and strength (the scene's caster again)", cs->n);
        if (dn)
            dn->start = cs->ibv.BufferLocation ? 0 : cs->vstart, dn->flags = cs->ibv.BufferLocation ? DN_INDEXED : 0;
        if (cs->ibv.BufferLocation)
        {
            if (memcmp(&cs->ibv, &bound_ib, sizeof bound_ib))
                ID3D12GraphicsCommandList_IASetIndexBuffer(l, &cs->ibv), bound_ib = cs->ibv;
            ID3D12GraphicsCommandList_DrawIndexedInstanced(l, cs->n, 1, 0, 0, 0);
        }
        else
            ID3D12GraphicsCommandList_DrawInstanced(l, cs->n, 1, cs->vstart, 0);
    }
    g_targets_bound = 0; /* the game's next draw binds its own again */
    drawn_forget();
    return 3;
}

/* The part of the scene the gear is in: round the balls (caster_ball) of the draws in the layer, `pad` pixels more each side;
 * all of it when one has no ball, or the camera is in or beside it. 0: none of it is on the screen. gear_lay's passes are kept
 * to it: over the whole scene they were 1.1 ms of a 3072x3072 scene's frame and 0.4 of a 1920x1080 one's, whatever the gear's
 * size on the screen (RTX 5070 Ti laptop, 2026-12-12; in /vana stats as the composite's "The rest" until it had its own part) */
static int gear_rect(const GfxTex* color, const GfxScene* s, const float vp[4], float pad, D3D12_RECT* rc)
{
    const float w = (float)color->w, h = (float)color->h;
    float x0 = w, y0 = h, x1 = 0.0f, y1 = 0.0f;
    for (uint32_t i = 0; i < g_ncasters; ++i)
    {
        const Caster* c = &g_casters[i];
        if (!gear_caster(c) || !c->gear_cut || !c->gear_ps)
            continue;
        const float r = c->ball_r, z = c->ball[3]; /* (clip w: how far in front of the camera its centre is) */
        if (!c->has_ball || !(z - r > 0.1f))
        {
            x0 = y0 = 0.0f, x1 = w, y1 = h;
            break;
        }
        /* a point of the ball is at most r off its centre across and r nearer: the most its place on the screen differs by */
        const float nx = c->ball[0] / z, ny = c->ball[1] / z;
        const float ex = r * (fabsf(s->proj[0]) + fabsf(nx)) / (z - r), ey = r * (fabsf(s->proj[5]) + fabsf(ny)) / (z - r);
        x0 = fminf(x0, vp[0] + (0.5f + 0.5f * (nx - ex)) * vp[2]), x1 = fmaxf(x1, vp[0] + (0.5f + 0.5f * (nx + ex)) * vp[2]);
        y0 = fminf(y0, vp[1] + (0.5f - 0.5f * (ny + ey)) * vp[3]), y1 = fmaxf(y1, vp[1] + (0.5f - 0.5f * (ny - ey)) * vp[3]);
    }
    x0 = fmaxf(floorf(x0 - pad), 0.0f), y0 = fmaxf(floorf(y0 - pad), 0.0f);
    x1 = fminf(ceilf(x1 + pad), w), y1 = fminf(ceilf(y1 + pad), h);
    if (!(x0 < x1 && y0 < y1))
        return 0;
    rc->left = (LONG)x0, rc->top = (LONG)y0, rc->right = (LONG)x1, rc->bottom = (LONG)y1;
    return 1;
}

/* fx_gear over the scene (`gear`: gear_replay's bits): a copy of the scene to read, the occlusion's
 * target for the sun's shadows, the sky as fx_ssr has it, the zone's meshes' tree where one is built (none: the gloss alone).
 * The scene target is noted for the game's draws of the next frame, which leave their own reflection picture out where this
 * lays the shine (gear_view_key) */
static void gear_lay(GfxTex* color, const GfxTex* depth, FxTex* ao, int fmt, const FxU* u, const float vp[4], const GfxScene* s, int gear)
{
    ID3D12PipelineState* p = fmt >= 0 ? g_fx.by_fmt[fmt].gear : NULL;
    if (!(gear & 2) || !p || !ao || !ao->res || ao->srv < 0 || !fx_tex(&g_fx.src, color->dxfmt, color->w, color->h))
        return;
    g_gear_rt = color, g_gear_at = g_serial; /* (gear in the scene and all it takes to lay the shine: the next frame's draws) */
    if (!(gear & 1) || g_gear_t.srv < 0)
        return;
    /* the passes' part of the scene, and of the reflection's layer: as much wider than the gear as the blur reaches, so what
     * the layer still holds outside it from frames before is never read for a pixel of gear */
    const float res = fminf(fmaxf(g_fxs.gear_res, 0.25f), 1.0f), blur = floorf(fminf(fmaxf(g_fxs.gear_blur, 0.0f), 12.0f) + 0.5f);
    D3D12_RECT part, lpart;
    if (!gear_rect(color, s, vp, (blur + 2.0f) / res + 2.0f, &part))
        return;
    ID3D12GraphicsCommandList* l = list();
    D3D12_TEXTURE_COPY_LOCATION to, from;
    memset(&to, 0, sizeof to);
    memset(&from, 0, sizeof from);
    from.pResource = color->res, from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, from.SubresourceIndex = 0;
    to.pResource = g_fx.src.res, to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, to.SubresourceIndex = 0;
    tex_state(color, D3D12_RESOURCE_STATE_COPY_SOURCE);
    fx_state(&g_fx.src, D3D12_RESOURCE_STATE_COPY_DEST);
    ID3D12GraphicsCommandList_CopyTextureRegion(l, &to, 0, 0, 0, &from, NULL);
    fx_state(&g_fx.src, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    fx_state(&g_gear_t, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    fx_state(ao, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    int32_t in[5] = { depth->srv, g_fx.src.srv, g_gear_t.srv, ao->srv, g_fx.src.srv };
    int sky_ok = 0;
    if (g_rt_sky)
    {
        FxTex* sky = g_skymap_ok ? &g_skymap[g_skymap_i] : &g_fx.sky[g_fx.sky_i];
        if (sky->res && sky->srv >= 0)
            fx_state(sky, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE), in[4] = sky->srv, sky_ok = 1;
    }
    static FxU gu; /* (the uniforms are large: not on the stack twice) */
    gu = *u;
    gu.rtx[0] = fminf(fmaxf(g_fxs.gear, 0.0f), 2.0f);
    gu.rtx[1] = g_rtx.bvh[1] ? fminf(fmaxf(g_fxs.gear_reflect, 0.0f), 2.0f) : 0.0f; /* (no tree of the zone's meshes: the gloss alone) */
    gu.rtx[3] = fminf(fmaxf(g_fxs.gear_depth, 0.0f), 2.0f);
    /* the world's reflection in a layer of a share of the size each way (gear_res, 25 to 100%; half by default), then blurred
     * across and down (gear_blur: the radius in the layer's texels, 0 to 12; 0 none): a ray a pixel at the scene's size was
     * crisper than polished metal is, and four times the rays of half. Without the layer, the gloss alone. The passes read
     * their own number in u.rtx.x: fx_gearr the scene's pixels a texel, fx_gearb the radius; fx_gear the former in u.rtx.z */
    const DXGI_FORMAT rf = DXGI_FORMAT_R16G16B16A16_FLOAT;
    const uint32_t hw = (uint32_t)ceilf((float)color->w * res), hh = (uint32_t)ceilf((float)color->h * res);
    int32_t gin[6] = { in[0], in[1], in[2], in[3], in[4], -1 };
    if (gu.rtx[1] > 0.0f && g_fx.pso[FX_GEARR] && g_fx.pso[FX_GEARB] && hw && hh && fx_tex(&g_gear_r[0], rf, hw, hh) &&
        (blur < 1.0f || fx_tex(&g_gear_r[1], rf, hw, hh)) && rt_bind_view(l, s->view, s->ambient, sky_ok, 1, 1))
    {
        const float strength = gu.rtx[0];
        gu.rtx[0] = 1.0f / res;
        lpart.left = (LONG)floorf((float)part.left * res), lpart.top = (LONG)floorf((float)part.top * res);
        lpart.right = min((LONG)ceilf((float)part.right * res), (LONG)hw), lpart.bottom = min((LONG)ceilf((float)part.bottom * res), (LONG)hh);
        g_fx_sc = &lpart;
        fx_pass(&g_gear_r[0], FX_GEARR, &gu, gin, 5, 0, 0);
        if (blur >= 1.0f)
        {
            gu.rtx[0] = blur;
            fx_pass(&g_gear_r[1], FX_GEARB, &gu, &g_gear_r[0].srv, 1, 1, 0);
            fx_pass(&g_gear_r[0], FX_GEARB, &gu, &g_gear_r[1].srv, 1, 0, 1);
        }
        g_fx_sc = NULL;
        gu.rtx[0] = strength, gu.rtx[2] = 1.0f / res;
        gin[5] = g_gear_r[0].srv;
    }
    else
        gu.rtx[1] = 0.0f;
    tex_state(color, D3D12_RESOURCE_STATE_RENDER_TARGET);
    g_fx_sc = &part;
    fx_draw(target_view(color, 0, 0), color->w, color->h, p, vp, &gu, gin, 6, 0, 0);
    g_fx_sc = NULL;
}
