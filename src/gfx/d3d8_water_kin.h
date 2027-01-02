/* d3d8_water_kin.h: an include unit of d3d8_water.h (in its scope: WaterBake, obj, g_dev, texture_hash). The rest of a river whose
 * collision has its water in places only. Lufaise Meadows' is laid as eight see-through sheets of one picture at one height, and under
 * two of them the collision has no water, as no one walks there: those two stayed the game's between VanaCore's, in another shade up to
 * a straight edge across the river (issue 114). So a sheet no floor tells is water with the picture and the height of one that was
 * told: one surface goes on. */
#define KIN_SHEETS 16
#define KIN_ACROSS 24.0f /* yalms each way, at the least: a river's sheet, not a skirt along its banks or a pool beside it */
#define KIN_LEVEL 0.1f
static struct { uint64_t picture; float y; } g_kin[KIN_SHEETS];
static uint32_t g_kin_n; /* ... this zone's; a sheet that wasn't water is looked at again when there are more (WaterBake.kin) */

/* the picture of a sheet that can be one's kin, lo to hi; 0: none */
static uint64_t kin_picture(const GfxDraw* d, const float lo[3], const float hi[3])
{
    if (!d->pipe.blend || d->pipe.dst == 2 || hi[1] - lo[1] > KIN_LEVEL || hi[0] - lo[0] < KIN_ACROSS || hi[2] - lo[2] < KIN_ACROSS)
        return 0;
    Obj* t = obj(g_dev.cur.tex[0]);
    return t ? texture_hash(t) : 0;
}

/* whether the sheet is kin of one that is water; `told`: it is one itself, and kept for the others */
static int water_kin(const GfxDraw* d, const float lo[3], const float hi[3], int told)
{
    const uint64_t picture = kin_picture(d, lo, hi);
    for (uint32_t i = 0; picture && i < g_kin_n; ++i)
        if (g_kin[i].picture == picture && fabsf(g_kin[i].y - hi[1]) <= KIN_LEVEL)
            return 1;
    if (picture && told && g_kin_n < KIN_SHEETS)
        g_kin[g_kin_n].picture = picture, g_kin[g_kin_n++].y = hi[1];
    return 0;
}

/* what a flat sheet is (bake_build; size: bake_sheet_size's): 1 water, its floors say so; 2 water, one surface with a sheet that is; 3 a
 * deep lake's; 0 none */
enum { SHEET_NONE, SHEET_TOLD, SHEET_KIN, SHEET_LAKE };
static int bake_sheet_kind(const WaterBake* b, const GfxDraw* d, uint32_t nverts, const float* W, const float lo[3], const float hi[3], int size)
{
    if (!size || (!b->seed && bake_scraps(d, b->prim, b->count, nverts, W, hi[0] - lo[0], hi[2] - lo[2])))
        return SHEET_NONE;
    const int told = bake_whole(d, b->prim, b->count, nverts, W, hi[1], size == 2);
    if (b->seed)
        return told ? SHEET_TOLD : SHEET_NONE;
    if (water_kin(d, lo, hi, told))
        return SHEET_KIN;
    return told ? SHEET_TOLD : deep_lake(d, lo, hi) ? SHEET_LAKE : SHEET_NONE;
}
