/* Shiny gear, debug view 37 (/vana debug > View > Shiny gear): the picture in grey, yellow where the game's own
 * reflection is on a character's gear, by its strength. The game adds its reflection picture at stage 1 by the alpha
 * left in CURRENT (MODULATEALPHA_ADDCOLOR), so that alpha is the strength: plate has it, the cloth beside it on the
 * same piece doesn't. Material signal identified by XIris (KraturLabs/XIris, 67f9c83, src/native/pipeline.cpp:770-785).
 * Read from VanaCore's translated stage cascade, so texture alpha, modifiers and CURRENT vs TEMP behave as drawn.
 * It shows where the shine is; it adds no reflection. */
#pragma once

/* the game's reflection stage in a draw's key: MODULATEALPHA_ADDCOLOR(CURRENT, TEXTURE) -> CURRENT. Stale stages, unbound
 * pictures and writes to TEMP aren't the authored reflection in the final colour */
static int gear_stage(const GfxFsKey* k)
{
    const GfxStage* s = &k->st[1];
    return !k->prog && k->nstages >= 2 && s->cop == 18 && s->ca1 == 1 && s->ca2 == 2 && s->tex && s->result != 5;
}

/* Shiny gear ([graphics.effects] gear; gfx_d3d12_gear.h): a draw VanaCore lays its own shine on, by the keys the game drew it
 * with: a character's, lit by its normals, with the reflection stage */
static int gear_wanted(void)
{
    return g_dev && g_fxs.fx != 0.0f && g_fxs.gear > 0.0f && g_fxs.light != 0.0f;
}
static int gear_keys(const GfxVsKey* vk, const GfxFsKey* fk)
{
    return !vk->rhw && !vk->prog && vk->lighting && !vk->flat && vk->el[GFX_R_NORMAL].used && gear_stage(fk);
}

/* the scene target the shine was laid on (gear_lay), and the frame it was: the game's draws into it the frame after leave
 * their own reflection picture out (gear_view 3). Not the same frame's (a draw after the effects gets no shine laid on it),
 * nor one not kept as a caster (gear_replay couldn't draw its layer) */
static GfxTex* g_gear_rt;
static uint64_t g_gear_at;

/* GfxFsKey.gear_view for a draw: 0 as drawn (a replay pass, the interface, a shader's draw). Render visual 37: 1 in grey;
 * 2 a character's draw with the reflection stage: grey, yellow by the alpha going into stage 1. 3: shiny gear's draw, the
 * game's reflection picture left out */
static uint8_t gear_view_key(const GfxDraw* d, int replay)
{
    if (replay || d->fs.prog || d->vs.prog || d->vs.rhw)
        return 0;
    if ((int)g_fxs.debug == 37)
        return d->is_char && gear_stage(&d->fs) ? 2 : 1;
    /* (nor a glowing body's draw into the depth alone, d3d8_glow_depth.h: the one seen kept the game's picture) */
    return d->is_char && d->caster && d->pipe.write_mask && g_gear_rt && g_rt == g_gear_rt && g_gear_at + 1 == g_serial && gear_wanted() && gear_keys(&d->vs, &d->fs) ? 3 : 0;
}

/* pipeline()'s pipeline for a key. A shiny gear's draw whose pipeline without the game's picture is still building is drawn
 * with the picture meanwhile, as before; g_gear_cut: this draw left it out, which its caster notes (gear_cut_note: the draw's
 * caster is made after its pipeline is had), so gear_replay lays VanaCore's shine on those draws alone */
static int g_gear_cut;
static ID3D12PipelineState* gear_pipeline(PipeKey* k, const GfxDraw* d)
{
    ID3D12PipelineState* p = pipeline_for(k, d->vs_tokens, d->ps_tokens);
    g_gear_cut = p && k->lib.fs.gear_view == 3;
    if (!p && k->lib.fs.gear_view == 3)
        k->lib.fs.gear_view = 0, p = pipeline_for(k, d->vs_tokens, d->ps_tokens);
    return p;
}
