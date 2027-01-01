/* A ground mesh read from the game's own copy of its draw: vertex_at, normal_at, mesh_checksum, index_at and capture_mesh. grass.c
 * includes this just after pool_room, after g, GMesh, GTri, GrassSrc and TRIMAX, whose names it uses. It is no file of its own. */
#pragma once

/* vertex v of the draw's own copy: position, texture coordinate, colour */
static int vertex_at(const GfxDraw* d, uint32_t v, float p[3], float uv[2], uint32_t* col)
{
    const GfxElem* ep = &d->vs.el[GFX_R_POSITION];
    if (!ep->used || ep->type < GFX_FLOAT3 || ep->type > GFX_FLOAT4 || !d->cpu[ep->stream])
        return 0;
    {
        const uint32_t stride = (uint32_t)d->u.stride[ep->stream], at = v * stride + (uint32_t)d->u.offset[GFX_R_POSITION];
        if (!stride || at + 12 > d->cpu_size[ep->stream])
            return 0;
        memcpy(p, (const uint8_t*)d->cpu[ep->stream] + at, 12);
    }
    uv[0] = uv[1] = 0.0f;
    const GfxElem* et = &d->vs.el[GFX_R_TEXCOORD0];
    if (et->used && et->type >= GFX_FLOAT2 && et->type <= GFX_FLOAT4 && d->cpu[et->stream])
    {
        const uint32_t stride = (uint32_t)d->u.stride[et->stream], at = v * stride + (uint32_t)d->u.offset[GFX_R_TEXCOORD0];
        if (stride && at + 8 <= d->cpu_size[et->stream])
            memcpy(uv, (const uint8_t*)d->cpu[et->stream] + at, 8);
    }
    *col = 0xFF808080u;
    const GfxElem* ec = &d->vs.el[GFX_R_DIFFUSE];
    if (ec->used && ec->type == GFX_D3DCOLOR && d->cpu[ec->stream])
    {
        const uint32_t stride = (uint32_t)d->u.stride[ec->stream], at = v * stride + (uint32_t)d->u.offset[GFX_R_DIFFUSE];
        if (stride && at + 4 <= d->cpu_size[ec->stream])
            memcpy(col, (const uint8_t*)d->cpu[ec->stream] + at, 4);
    }
    return 1;
}

/* vertex v's normal of the draw's own copy, 0 if its vertices carry none */
static int normal_at(const GfxDraw* d, uint32_t v, float n[3])
{
    const GfxElem* en = &d->vs.el[GFX_R_NORMAL];
    if (!en->used || en->type < GFX_FLOAT3 || en->type > GFX_FLOAT4 || !d->cpu[en->stream])
        return 0;
    const uint32_t stride = (uint32_t)d->u.stride[en->stream], at = v * stride + (uint32_t)d->u.offset[GFX_R_NORMAL];
    if (!stride || at + 12 > d->cpu_size[en->stream])
        return 0;
    memcpy(n, (const uint8_t*)d->cpu[en->stream] + at, 12);
    return n[0] == n[0] && n[1] == n[1] && n[2] == n[2]; /* not NaN */
}

static uint32_t mesh_checksum(const GfxDraw* d, const GrassSrc* s)
{
    const GfxElem* ep = &d->vs.el[GFX_R_POSITION];
    uint32_t h = 2166136261u ^ s->nverts;
    const uint8_t* p = (const uint8_t*)d->cpu[ep->stream];
    uint32_t n = d->cpu_size[ep->stream];
    n = n > 96 ? 96 : n;
    for (uint32_t i = 0; i < n; ++i)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

static uint32_t index_at(const GrassSrc* s, uint32_t i)
{
    return s->index_size == 4 ? ((const uint32_t*)s->indices)[i] : ((const uint16_t*)s->indices)[i];
}

/* mesh m from its draw: its bounds and count of triangles, and with `keep` its triangles into g.tris (GMesh.read). Out of room it's
 * left unread, and room is made at the next frame's start (grass_room.h models_drop) */
static void capture_mesh(const GfxDraw* d, const GrassSrc* s, GMesh* m, int keep)
{
    m->first = g.ntris, m->n = 0, m->read = 0;
    for (int j = 0; j < 3; ++j)
        m->lo[j] = 1e30f, m->hi[j] = -1e30f;
    for (uint32_t t = 0; t < s->count; ++t)
    {
        uint32_t i[3];
        if (s->prim == GFX_TRIANGLELIST)
            i[0] = 3 * t, i[1] = 3 * t + 1, i[2] = 3 * t + 2;
        else
            i[0] = t, i[1] = t + 1, i[2] = t + 2;
        GTri tri;
        int ok = 1, hasn = 1;
        tri.n[0] = tri.n[1] = tri.n[2] = 0.0f;
        for (int k = 0; k < 3 && ok; ++k)
        {
            uint32_t v = s->indices ? index_at(s, i[k]) - s->index_lo : i[k];
            ok = v < s->nverts && vertex_at(d, v, tri.p[k], tri.uv[k], &tri.c[k]);
            float nv[3];
            if (ok && hasn && normal_at(d, v, nv))
                tri.n[0] += nv[0], tri.n[1] += nv[1], tri.n[2] += nv[2];
            else
                hasn = 0;
        }
        tri.hasn = (uint8_t)hasn;
        if (!ok)
            continue;
        const float ax = tri.p[1][0] - tri.p[0][0], ay = tri.p[1][1] - tri.p[0][1], az = tri.p[1][2] - tri.p[0][2];
        const float bx = tri.p[2][0] - tri.p[0][0], by = tri.p[2][1] - tri.p[0][1], bz = tri.p[2][2] - tri.p[0][2];
        const float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
        if (nx * nx + ny * ny + nz * nz < 1e-12f)
            continue;
        if (keep && (g.ntris >= TRIMAX || !pool_room((void**)&g.tris, &g.captris, g.ntris + 1, sizeof(GTri))))
            keep = 0, g.unread = 1, g.ntris = m->first;
        if (keep)
            g.tris[g.ntris++] = tri;
        ++m->n;
        for (int k = 0; k < 3; ++k)
            for (int j = 0; j < 3; ++j)
                m->lo[j] = tri.p[k][j] < m->lo[j] ? tri.p[k][j] : m->lo[j], m->hi[j] = tri.p[k][j] > m->hi[j] ? tri.p[k][j] : m->hi[j];
    }
    m->read = (uint8_t)(keep != 0);
    if (!m->n)
        m->bad = 1, m->retry = g.scene + 600;
}
