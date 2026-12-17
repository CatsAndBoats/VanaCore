/* CreateStateBlock's block: d3d8.c includes this, after state_copy and Block. It is no file of its own. d3d8.c makes one of the
 * device's state, d3d8_fe.h one of its copy of it (fe_new_block). */
#pragma once

/* A state block of the type (D3DSBT_ALL 1, PIXELSTATE 2, VERTEXSTATE 3) holding cur; NULL without the memory. The pixel and vertex
 * sets here are the categories, not D3D's exact render-state lists: rendering state that would be
 * captured by one or the other is captured by both. */
static Block* block_made(const State* cur, uint32_t type)
{
    Block* b = (Block*)calloc(1, sizeof(Block));
    if (!b)
        return NULL;
    /* state_copy stops at the high-water marks (g_xf_top, g_light_top, g_vsc_top): past them the block
     * starts as the device is (identity transforms, lights off, zero constants), so one applied after
     * the game first sets such an entry puts its default back, not zeros */
    memcpy(b->s.xf, cur->xf, sizeof b->s.xf);
    memcpy(b->s.light, cur->light, sizeof b->s.light);
    memcpy(b->s.vsc, cur->vsc, sizeof b->s.vsc);
    Mask* m = &b->m;
    memset(m->rs, 1, sizeof m->rs);
    memset(m->tss, 1, sizeof m->tss);
    if (type == 1 || type == 2)
    {
        m->ps = 1;
        memset(m->psc, 1, sizeof m->psc);
    }
    if (type == 1 || type == 3)
    {
        m->vs = 1;
        memset(m->vsc, 1, sizeof m->vsc);
        memset(m->light, 1, sizeof m->light);
        memset(m->lighten, 1, sizeof m->lighten);
    }
    if (type == 1)
    {
        memset(m->tex, 1, sizeof m->tex);
        memset(m->xf, 1, sizeof m->xf);
        memset(m->clip, 1, sizeof m->clip);
        memset(m->stream, 1, sizeof m->stream);
        m->vp = m->mat = m->ib = 1;
    }
    state_copy(&b->s, cur, m);
    return b;
}
