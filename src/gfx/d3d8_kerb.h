/* VanaCore's kerbs: a row of kerb stones laid where a zone's paving changes from one kind to another (the big setts of Upper
 * Jeuno's squares meeting its strips of small ones), where the game puts the two textures edge to edge. From a texture pack
 * ([graphics] textures): kerbs_<zone>.bin, the kerbs as a triangle list in the world, each vertex as the zone's ground has
 * them (FVF 0x152: position, normal, the ground's baked colour there, uv; 36 bytes), after a 16-byte header ("KRB1", the
 * zone, the vertex count, the width); and the kerb's texture beside it, kerbs_<zone>.dds with its normal map (.n.dds) and
 * height map (.h.dds), the paving's own kinds (tools: ground-relief kerbs.py, kerb_tex.py).
 *
 * Drawn as the game would draw them: once a frame, right after the frame's first draw of paving with a height map (a
 * fixed-function draw, lit, MODULATE2X by the vertex colour), with that draw's state - its lights, material, fog and
 * stages - but the kerbs' vertices (from guest memory, as a DrawPrimitiveUP's), the world matrix the identity, stage 0 the
 * kerb's texture and ZBIAS a step nearer. So they go through all a paving draw does: the normal map, the parallax, the
 * sun's shadows. */

static int g_kerb_zone, g_kerb_have = -1;  /* the zone the player is in; the zone whose kerbs are held (-1: look again) */
static char* g_kerb_dir[8];
static int g_nkerb_dir;
/* Two sets of them a zone: the paving's kerbs (kerbs_<zone>.*) and a second kind with a texture of its own
 * (kerbs_<zone>_b.*: the threshold at the foot of a flight of steps, a strip of the steps' own stone set into the street -
 * ground-relief thresholds.py). Each from the first pack that has it; g_ks is the set at hand */
#define KERB_SETS 2
static int g_ks;
static uint32_t g_kerb_texs[KERB_SETS];    /* the kerb's texture, a texture object of our own (guest pointer) */
static uint32_t g_kerb_mems[KERB_SETS], g_kerb_caps[KERB_SETS], g_kerb_ns[KERB_SETS]; /* the vertices in guest memory, its size, how many */
static GfxTex *g_kerb_nrms[KERB_SETS], *g_kerb_hgts[KERB_SETS];
#define g_kerb_tex g_kerb_texs[g_ks]
#define g_kerb_mem g_kerb_mems[g_ks]
#define g_kerb_cap g_kerb_caps[g_ks]
#define g_kerb_n g_kerb_ns[g_ks]
#define g_kerb_nrm g_kerb_nrms[g_ks]
#define g_kerb_hgt g_kerb_hgts[g_ks]
static uint32_t g_kerb_frame, g_kerb_drawn_frame; /* Presents, and the one whose frame has its kerbs */
static int g_kerb_busy;

static void kerb_add_dir(const char* dir)
{
    if (g_nkerb_dir < (int)(sizeof g_kerb_dir / sizeof g_kerb_dir[0]))
    {
        size_t n = strlen(dir) + 1;
        g_kerb_dir[g_nkerb_dir] = (char*)malloc(n);
        memcpy(g_kerb_dir[g_nkerb_dir++], dir, n);
    }
}

static void kerb_set_zone(int zone)
{
    if (zone != g_kerb_zone)
        g_kerb_zone = zone, g_kerb_have = -1;
}

static void kerb_present(void) { ++g_kerb_frame; }

/* The kerbs are being drawn (kerb_after): the zone's ground, not a character's (d3d8.c is_character). A DrawPrimitiveUP's
 * vertices under the identity are what the characters are, and the kerbs were taken for one: they wrote the characters'
 * stencil bit, and the world drawn over them after - they go out with the frame's first paving - left it there, so a
 * balcony or a wall in front of a kerb took a character's snow, occlusion and reflections in the kerb's shape (the
 * "reflection of the kerb" seen through the world in San d'Oria, Whitegate and Port Bastok, 2026-12-08); and the kerbs
 * were lit by characters.brightness, brighter than the paving beside them */
static int kerb_drawing(void) { return g_kerb_busy; }

static void uvw_alt_lost(void); /* (a piece's own textures, below) */

/* The device lost: the texture object's colour went with the others' (d3d8_device_lost); its maps are ours */
static void kerb_lost(void)
{
    for (g_ks = 0; g_ks < KERB_SETS; ++g_ks)
    {
        gfx_tex_destroy(g_kerb_nrm), g_kerb_nrm = NULL;
        gfx_tex_destroy(g_kerb_hgt), g_kerb_hgt = NULL;
        Obj* o = obj(g_kerb_tex);
        if (o)
            o->nrm = o->hgt = NULL;
    }
    g_ks = 0;
    g_kerb_have = -1;
    uvw_alt_lost();
}

/* A kerb stone on its own is no kerb. Where a low stone ledge ends on the paving (the one Upper Jeuno's chain posts stand on),
 * the tool took the ledge's sloped end for a change of paving and laid one stone there, as wide as long, with the slope's normal:
 * a pale square on the ground by the posts, lit unlike the floor round it and its parallax swinging with the camera (2026-12-03;
 * 10 of them in kerbs_244.bin). Left out as the file is read: a group of at most two triangles, joined to nothing else (no vertex of
 * another kerb within 0.6 of the width), none of its vertices more than 1.6 widths from its first. v: n vertices of 9 floats (36
 * bytes), closed up in place; how many are left */
static const float* g_kerb_sort;

static int kerb_x_cmp(const void* a, const void* b)
{
    const float x = g_kerb_sort[*(const uint32_t*)a * 9], y = g_kerb_sort[*(const uint32_t*)b * 9];
    return (x > y) - (x < y);
}

static uint32_t kerb_root(uint32_t* up, uint32_t i)
{
    while (up[i] != i)
        i = up[i] = up[up[i]];
    return i;
}

static uint32_t kerb_drop_stones(float* v, uint32_t n, float width)
{
    if (!(width > 0.0f) || n < 3)
        return n;
    uint32_t* up = (uint32_t*)malloc((size_t)n * 3 * sizeof *up);
    if (!up)
        return n;
    uint32_t *order = up + n, *cnt = order + n;
    for (uint32_t i = 0; i < n; ++i)
        up[i] = i - i % 3, order[i] = i, cnt[i] = 0; /* a triangle's three vertices: one group */
    g_kerb_sort = v;
    qsort(order, n, sizeof *order, kerb_x_cmp);
    const float eps = 0.6f * width, far2 = 1.6f * width * (1.6f * width);
    for (uint32_t a = 0; a < n; ++a) /* vertices near each other join their groups (along x, each against the few beside it) */
        for (uint32_t b = a + 1; b < n && v[order[b] * 9] - v[order[a] * 9] < eps; ++b)
        {
            const float *p = v + order[a] * 9, *q = v + order[b] * 9;
            if (fabsf(p[1] - q[1]) < eps && fabsf(p[2] - q[2]) < eps)
                up[kerb_root(up, order[a])] = kerb_root(up, order[b]);
        }
    for (uint32_t i = 0; i < n; ++i)
        cnt[kerb_root(up, i)]++, order[i] = UINT32_MAX; /* (order: now each group's first vertex) */
    for (uint32_t i = 0; i < n; ++i)
    {
        const uint32_t r = kerb_root(up, i);
        if (order[r] == UINT32_MAX)
            order[r] = i;
        const float *p = v + i * 9, *q = v + order[r] * 9;
        const float dx = p[0] - q[0], dy = p[1] - q[1], dz = p[2] - q[2];
        if (dx * dx + dy * dy + dz * dz > far2)
            cnt[r] = 7; /* longer than a stone: a kerb */
    }
    uint32_t kept = 0;
    for (uint32_t t = 0; t + 3 <= n; t += 3)
        if (cnt[kerb_root(up, t)] > 6)
        {
            memmove(v + kept * 9, v + t * 9, 3 * 36);
            kept += 3;
        }
    free(up);
    return kept;
}

/* The kerbs' sides. The file has their tops alone, each laid half over the line where the paving changes: on level paving that is
 * all there is to see, but along a raised slab (0.2 yalms over the street, all round Upper Jeuno) the outer half hung in the air
 * past the slab's own side with nothing under it, the floor there a sheet of paper (2026-12-28). So each kerb is a stone: its
 * open edges (no neighbour in the file has them: a kerb is two triangles one after the other) go down KERB_SIDE yalms, past a
 * slab's height; on level paving that is under the ground. in: n vertices of 9 floats; out: room for 7 n, the tops and then
 * the sides, each as its top's edge has it but facing out, the kerb's texture carried on down from past its worn edge.
 * How many vertices out has */
#define KERB_SIDE 0.25f

static int kerb_has(const float* tri, const float* p)
{
    for (int i = 0; i < 3; ++i)
        if (!memcmp(tri + i * 9, p, 3 * sizeof *p))
            return 1;
    return 0;
}

static uint32_t kerb_sides(float* out, const float* in, uint32_t n, float width)
{
    memcpy(out, in, (size_t)n * 36);
    uint32_t made = n;
    const float down = width > 0.0f ? KERB_SIDE / width : 0.5f; /* the texture is the kerb's width across */
    for (uint32_t i = 0; i < n; ++i)
    {
        const uint32_t t = i - i % 3;
        const float *a = in + i * 9, *b = in + (t + (i + 1) % 3) * 9, *c = in + (t + (i + 2) % 3) * 9;
        if ((t >= 3 && kerb_has(in + (t - 3) * 9, a) && kerb_has(in + (t - 3) * 9, b)) ||
            (t + 3 < n && kerb_has(in + (t + 3) * 9, a) && kerb_has(in + (t + 3) * 9, b)))
            continue; /* the line between a kerb's two triangles */
        float nx = b[2] - a[2], nz = a[0] - b[0];
        const float l = sqrtf(nx * nx + nz * nz);
        if (l < 1e-4f)
            continue;
        const float out_of = nx * (c[0] - a[0]) + nz * (c[2] - a[2]) > 0.0f ? -1.0f / l : 1.0f / l; /* away from its third corner */
        nx *= out_of, nz *= out_of;
        float q[4][9]; /* the edge's two ends, then those lowered (y counts down) */
        for (int k = 0; k < 4; ++k)
        {
            const float* e = k & 1 ? b : a;
            memcpy(q[k], e, sizeof q[k]);
            q[k][1] += k > 1 ? KERB_SIDE : 0.0f;
            q[k][3] = nx, q[k][4] = 0.0f, q[k][5] = nz;
            q[k][7] = e[7] + e[8] * 0.125f; /* (the texture is 8 kerb widths long: an end runs along it as a side does) */
            q[k][8] = 0.06f + (k > 1 ? down : 0.0f);
        }
        static const int corner[6] = { 0, 1, 2, 2, 1, 3 };
        for (int k = 0; k < 6; ++k)
            memcpy(out + made++ * 9, q[corner[k]], sizeof q[0]);
    }
    return made;
}

/* The kerbs into guest memory for kerb_after's draws, with their sides (kerb_sides): how many vertices, 0 with no memory for them */
static uint32_t kerb_store(const float* v, uint32_t n, float width)
{
    float* all = (float*)malloc((size_t)n * 7 * 36);
    if (!all)
        return 0;
    n = kerb_sides(all, v, n, width);
    if (n * 36 > g_kerb_cap)
    {
        if (g_kerb_mem)
            gheap_free(g_kerb_mem);
        g_kerb_mem = gheap_alloc(n * 36, 1);
        g_kerb_cap = g_kerb_mem ? n * 36 : 0;
    }
    if (g_kerb_mem)
        memcpy(GUEST_PTR(g_kerb_mem), all, (size_t)n * 36);
    free(all);
    return g_kerb_mem ? n : 0;
}

/* The zone's kerbs of the set at hand (g_ks; suffix "" or "_b") from the first pack that has them, or none */
static void kerb_load_set(const char* suffix)
{
    g_kerb_n = 0;
    Obj* o = obj(g_kerb_tex);
    if (o)
    {
        gfx_tex_destroy(o->gpu), o->gpu = NULL;
        o->nrm = o->hgt = NULL;
    }
    gfx_tex_destroy(g_kerb_nrm), g_kerb_nrm = NULL;
    gfx_tex_destroy(g_kerb_hgt), g_kerb_hgt = NULL;
    if (!g_kerb_zone)
        return;
    for (int i = 0; i < g_nkerb_dir; ++i)
    {
        char p[1100];
        snprintf(p, sizeof p, "%s%ckerbs_%d%s.bin", g_kerb_dir[i], plat_path_sep, g_kerb_zone, suffix);
        size_t size = 0;
        unsigned char* f = plat_read_file(p, &size);
        if (!f)
            continue;
        uint32_t n = size >= 16 ? (uint32_t)f[8] | f[9] << 8 | f[10] << 16 | (uint32_t)f[11] << 24 : 0;
        if (size < 16 || memcmp(f, "KRB1", 4) || n % 3 || 16 + (size_t)n * 36 > size || !n)
        {
            rt_log("[recomp] kerbs: %s is not a kerbs file\n", p);
            free(f);
            continue;
        }
        float width = 0.0f;
        memcpy(&width, f + 12, sizeof width);
        const uint32_t all = n;
        void* verts = f + 16; /* (its vertices, 9 floats each) */
        n = kerb_drop_stones(verts, n, width);
        if (n != all)
            rt_log("[recomp] kerbs: zone %d, %u triangles of lone stones left out of %s\n", g_kerb_zone, (all - n) / 3, p);
        const uint32_t kept = n;
        n = n ? kerb_store(verts, n, width) : 0;
        free(f);
        if (!n)
        {
            if (kept) /* (none held: the next zone asks again) */
                rt_log("[recomp] kerbs: no memory for %s's %u vertices\n", p, kept);
            return;
        }
        snprintf(p, sizeof p, "%s%ckerbs_%d%s.dds", g_kerb_dir[i], plat_path_sep, g_kerb_zone, suffix);
        GfxTex* col = load_dds(p);
        if (!col)
            return;
        snprintf(p, sizeof p, "%s%ckerbs_%d%s.n.dds", g_kerb_dir[i], plat_path_sep, g_kerb_zone, suffix);
        g_kerb_nrm = load_dds(p);
        snprintf(p, sizeof p, "%s%ckerbs_%d%s.h.dds", g_kerb_dir[i], plat_path_sep, g_kerb_zone, suffix);
        g_kerb_hgt = g_kerb_nrm ? load_dds(p) : NULL;
        if (!g_kerb_tex)
            g_kerb_tex = obj_new(O_TEXTURE);
        o = obj(g_kerb_tex);
        o->gpu = col, o->repl = NULL, o->nrm = g_kerb_nrm, o->hgt = g_kerb_hgt;
        o->format = FMT_DXT5, o->width = o->height = 256, o->levels = 1, o->dirty = 0;
        g_kerb_n = n;
        rt_log("[recomp] kerbs%s: zone %d, %u vertices from %s (normal map %s, height map %s)\n", suffix, g_kerb_zone, n, g_kerb_dir[i],
            g_kerb_nrm ? "yes" : "no", g_kerb_hgt ? "yes" : "no");
        return;
    }
}

static void kerb_load(void)
{
    g_kerb_have = g_kerb_zone;
    for (g_ks = 0; g_ks < KERB_SETS; ++g_ks)
        kerb_load_set(g_ks ? "_b" : "");
    g_ks = 0;
}

static void draw(uint32_t prim, uint32_t count, uint32_t start, uint32_t indices, uint32_t index_size, uint32_t up_data,
    uint32_t up_stride);

/* After each draw (draw_packet): the first relief paving of the frame brings the kerbs */
static void kerb_after(const GfxDraw* d)
{
    if (!g_relief || g_kerb_busy || g_kerb_drawn_frame == g_kerb_frame || !g_kerb_zone)
        return;
    if (g_kerb_have != g_kerb_zone)
        kerb_load();
    if ((!g_kerb_ns[0] && !g_kerb_ns[1]) || !d->fs.pom || d->fs.prog || d->vs.prog || d->vs.rhw || !d->vs.nlights || d->pipe.blend)
        return;
    g_kerb_drawn_frame = g_kerb_frame;
    g_kerb_busy = 1;
    State* s = &g_dev.cur;
    uint32_t vs = s->vs, tex0 = s->tex[0], tex1 = s->tex[1], zbias = s->rs[47], cop1 = s->tss[1][1], cull = s->rs[22];
    uint32_t tci0 = s->tss[0][11], ttf0 = s->tss[0][24];
    float world[16];
    memcpy(world, s->xf[24], sizeof world);
    static const float ident[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    memcpy(s->xf[24], ident, sizeof ident);
    s->vs = 0x152; /* XYZ | NORMAL | DIFFUSE | TEX1 */
    s->tex[1] = 0, s->tss[1][1] = 1; /* stage 1 off */
    s->tss[0][11] = 0, s->tss[0][24] = 0; /* the kerbs' own coordinates as they are: not the paving's texture matrix (scrolled, scaled) */
    s->rs[47] = zbias + 1;
    s->rs[22] = 1; /* CULLMODE none: either side up */
    for (int k = 0; k < KERB_SETS; ++k) /* each set with its own texture */
        if (g_kerb_ns[k])
        {
            s->tex[0] = g_kerb_texs[k];
            draw(4 /* TRIANGLELIST */, g_kerb_ns[k] / 3, 0, 0, 0, g_kerb_mems[k], 36);
        }
    memcpy(s->xf[24], world, sizeof world);
    s->vs = vs, s->tex[0] = tex0, s->tex[1] = tex1, s->rs[47] = zbias, s->tss[1][1] = cop1, s->rs[22] = cull;
    s->tss[0][11] = tci0, s->tss[0][24] = ttf0;
    g_kerb_busy = 0;
}

/* --- world mappings: a paving laid by the world position instead of the game's own coordinates ---------------------------
 * The game lays a texture on each piece of a zone's floor by that piece's own coordinates, shifted, turned, mirrored or
 * scaled piece by piece (Upper Jeuno's big setts at four sizes, 8 to 31 yalms a repeat): with art of plain rows of stones
 * the joins read as stones sliced through. A pack's <hash>_<w>x<h>.uv gives, per zone, one map of the world to the texture -
 * lines of "zone a b c d": u = a x + b z, v = c x + d z (yalms) - and a fixed-function draw of that texture in that zone has
 * stage 0's coordinates made from its position instead (VanaCore's texture coordinate mode 8: the mesh's position through a
 * texture matrix of the piece's world matrix, then the map). Tools: ground-relief uv_maps.py (what the game's maps are). */
typedef struct UvwEntry
{
    uint64_t hash;
    uint32_t w, h, n;
    int zone[8];
    float m[8][4];
    float rect[8][4]; /* a line's rectangle of the texture (u0 v0 du dv; du 0: the whole of it, 0 0 1 1): the map then in its repeats */
    int flatfade;     /* "flatfade": the game's see-through passes of it drawn without the relief (normal and height maps) */
    int paper;        /* "paper": the game's see-through passes of it whole where the texture is (a notice pinned to a wall, which
                       * the game blends two thirds solid: the wall's joints showed through the sheet) - GfxFsKey.paper */
    int solid;        /* "solid": the game's see-through passes of it drawn opaque - laid by the world, the same stones as below */
    int glass;        /* "glass": its height map's red marks window panes (gfx_hlsl.c emit_glass): the sky and the sun in them */
    int keepfine;     /* "keepfine": a floor piece the game lays finer than this map by half again or more (a doorstep's small
                       * slabs on a street of big ones) keeps the game's coordinates - gfx_hlsl.c's floor test */
    int fixedwalls;   /* "fixedwalls": its walls at its zone line's own scale, not the game's for each wall (gfx_hlsl.c) */
    /* "at <zone> <x> <y> <z> <radius> <tag>": the piece of that zone placed within <radius> of that point (its world matrix's
     * origin) is drawn with <hash>_<w>x<h>.<tag>.dds and its .n.dds and .h.dds in place of the texture's own, on the game's
     * coordinates. The game builds a guidestone from the same slab texture as the floor it stands on; this gives the
     * guidestone a stone of its own (Jeuno's, 2027-01-01).
     * "... <tag> <height> <tag2>": and what of the piece stands above that height (the world's y, which counts down: above is
     * less) with <tag2>'s textures - a guidestone's cross of a paler stone than its base. The game lays the base and the cross
     * on the same part of the texture, so no one picture can tell them apart: the piece is drawn twice, each time cut at that
     * height by a clip plane (relief_build_draw, alt_after) */
    struct UvwAlt
    {
        int zone;
        float at[3], r;
        char tag[16], tag2[16];
        float split;
        int two;
        GfxTex *col, *nrm, *hgt, *col2, *nrm2, *hgt2;
        int tried;
    } alt[8];
    uint32_t nalt;
    char base[1040]; /* the .uv file's path without its extension */
} UvwEntry;
static UvwEntry* g_uvw;
static uint32_t g_nuvw;

static void uvw_add(const char* path, uint64_t hash, uint32_t w, uint32_t h)
{
    FILE* f = fopen(path, "r");
    if (!f)
        return;
    UvwEntry e = { hash, w, h, 0, { 0 }, { { 0 } }, { { 0 } }, 0, 0, 0, 0, 0, 0 };
    int z;
    float a, b, c, d, r[4];
    char line[256];
    /* "zone a b c d", or "zone a b c d u0 v0 du dv": that rectangle of the texture alone (an atlas's floor), laid by the world */
    /* ... and "flatfade": where the game lays it as a see-through layer over another floor, faded by its vertices' alpha, that
     * layer drawn flat. Delkfutt's hex ring fades into the plain marble in half its wedges, that layer laid unlike the solid
     * wedges beside it (drawn opaque, its stones overlapped theirs, 2026-11-27); carved, the fade read as ghostly outlines */
    while (e.n < 8 && fgets(line, sizeof line, f))
    {
        if (!strncmp(line, "flatfade", 8))
        {
            e.flatfade = 1;
            continue;
        }
        /* "fixedwalls": the game lays a brick texture 8 yalms a repeat on one wall and 32 or 100 on the next (Jeuno's brick_m,
         * brick_f), bricks four and twelve times the size; with it every wall of the texture takes the zone line's scale */
        if (!strncmp(line, "glass", 5))
        {
            e.glass = 1;
            continue;
        }
        if (!strncmp(line, "fixedwalls", 10))
        {
            e.fixedwalls = 1;
            continue;
        }
        if (!strncmp(line, "keepfine", 8))
        {
            e.keepfine = 1;
            continue;
        }
        if (!strncmp(line, "at ", 3))
        {
            struct UvwAlt piece = { 0 };
            const int got = sscanf(line, "at %d %f %f %f %f %15s %f %15s", &piece.zone, &piece.at[0], &piece.at[1], &piece.at[2],
                &piece.r, piece.tag, &piece.split, piece.tag2);
            piece.two = got == 8;
            if (e.nalt < sizeof e.alt / sizeof e.alt[0] && (got == 6 || got == 8) && piece.r > 0.0f)
                e.alt[e.nalt++] = piece;
            continue;
        }
        if (!strncmp(line, "paper", 5))
        {
            e.paper = 1;
            continue;
        }
        if (!strncmp(line, "solid", 5)) /* (laid by the world, its faded layer the same stones as the solid one: whole) */
        {
            e.solid = 1;
            continue;
        }
        const int got = sscanf(line, "%d %f %f %f %f %f %f %f %f", &z, &a, &b, &c, &d, &r[0], &r[1], &r[2], &r[3]);
        if (got != 5 && got != 9)
            continue;
        e.zone[e.n] = z, e.m[e.n][0] = a, e.m[e.n][1] = b, e.m[e.n][2] = c, e.m[e.n][3] = d;
        if (got == 9 && r[2] > 0.0f && r[3] > 0.0f)
            memcpy(e.rect[e.n], r, sizeof r);
        e.n++;
    }
    fclose(f);
    if (!e.n && !e.flatfade && !e.solid && !e.glass && !e.paper && !e.nalt)
        return;
    snprintf(e.base, sizeof e.base, "%s", path);
    char* dot = strrchr(e.base, '.');
    if (dot)
        *dot = 0;
    UvwEntry* grown = (UvwEntry*)realloc(g_uvw, (g_nuvw + 1) * sizeof *g_uvw);
    if (!grown)
        return;
    g_uvw = grown;
    g_uvw[g_nuvw++] = e;
    rt_log("[recomp] textures: %ux%u %016llx laid by the world in %u zone%s%s (%s)\n", w, h, (unsigned long long)hash, e.n,
        e.n == 1 ? "" : "s", e.flatfade ? ", flat where faded" : e.solid ? ", solid" : e.glass ? ", glass" : e.paper ? ", paper" : "", path);
}

static void uvw_upload(Obj* t, uint64_t hash)
{
    t->uvw = NULL;
    for (uint32_t i = 0; i < g_nuvw && hash; ++i)
        if (g_uvw[i].hash == hash && g_uvw[i].w == t->width && g_uvw[i].h == t->height)
            t->uvw = &g_uvw[i];
}

/* texture_replacement: a texture of this size may have a world mapping, so it's hashed (a .uv alone, no replacement or maps) */
static int uvw_sized(uint32_t w, uint32_t h)
{
    for (uint32_t i = 0; i < g_nuvw; ++i)
        if (g_uvw[i].w == w && g_uvw[i].h == h)
            return 1;
    return 0;
}

/* Whether an entry's solid and flatfade hold in this zone: one of its zones, or every zone when it lists none */
static int uvw_in_zone(const UvwEntry* e, int zone)
{
    if (!e->n)
        return 1;
    for (uint32_t i = 0; i < e->n; ++i)
        if (e->zone[i] == zone)
            return 1;
    return 0;
}

static int inv4(const float* m, float* o)
{
    float a[4][8];
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 8; ++c)
            a[r][c] = c < 4 ? m[r * 4 + c] : (c - 4 == r ? 1.0f : 0.0f);
    for (int c = 0; c < 4; ++c)
    {
        int p = c;
        for (int r = c + 1; r < 4; ++r)
            if (fabsf(a[r][c]) > fabsf(a[p][c]))
                p = r;
        if (fabsf(a[p][c]) < 1e-12f)
            return 0;
        for (int k = 0; k < 8; ++k)
        {
            float t = a[c][k];
            a[c][k] = a[p][k], a[p][k] = t;
        }
        float iv = 1.0f / a[c][c];
        for (int k = 0; k < 8; ++k)
            a[c][k] *= iv;
        for (int r = 0; r < 4; ++r)
            if (r != c && a[r][c] != 0.0f)
            {
                float f = a[r][c];
                for (int k = 0; k < 8; ++k)
                    a[r][k] -= f * a[c][k];
            }
    }
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            o[r * 4 + c] = a[r][c + 4];
    return 1;
}

static void mul4(const float* a, const float* b, float* o)
{
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            o[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] + a[r * 4 + 3] * b[12 + c];
}

static int g_uvw_on, g_uvw_stage, g_uvw_force;
static uint32_t g_uvw_tci, g_uvw_ttf, g_uvw_tci2, g_uvw_ttf2;
static float g_uvw_xf[16], g_uvw_xf2[16];

static void uvw_begin(void)
{
    g_uvw_on = 0;
    State* s = &g_dev.cur;
    if (!g_relief || s->vs != 0x152 || !g_kerb_zone) /* the zone's own fixed-function ground: XYZ | NORMAL | DIFFUSE | TEX1 */
        return;
    const Obj* o = obj(s->tex[0]);
    if (!o || o->kind != O_TEXTURE || !o->uvw)
        return;
    /* a line for the whole texture is its whole rectangle: laid by the world on the floor alone, as an atlas's rectangle is
     * (gfx_hlsl.c's floor test). Laid by it everywhere, a wall of the same texture ran in streaks straight down, the texture's
     * row at its height smeared over it (Ru'Lude Gardens' brick walls under the stairs, 2026-11-29) */
    static const float whole[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
    const float* m = NULL;
    const float* rect = NULL;
    for (uint32_t i = 0; i < o->uvw->n && !m; ++i)
        if (o->uvw->zone[i] == g_kerb_zone)
            m = o->uvw->m[i], rect = o->uvw->rect[i][2] > 0.0f ? o->uvw->rect[i] : whole;
    if (!m)
        return;
    /* row vectors, as D3D: the mesh's [x y z 1] * world * W = [u v 0 1]. From the vertex's own position through the piece's world
     * matrix (texture coordinate mode 8, gfx_hlsl.c): through the camera's (camera space and the view's inverse, as D3D's
     * CAMERASPACEPOSITION), Metalworks' floor slid along as the player walked (2026-11-26) */
    const float W[16] = { m[0], m[2], 0, 0, 0, 0, 0, 0, m[1], m[3], 0, 0, 0, 0, 0, 1 };
    /* the world: the piece's world matrix - or, for a draw through another view than the scene's (the game's drop shadow under
     * a character: the floor under it drawn again round the camera, the view's translation in its world matrix instead), its
     * world and view and the scene view's inverse. Taken as it was, the patch of floor under the player slid along with them
     * (Metalworks' corridor, 2026-11-26) */
    float Wp[16], T[16];
    memcpy(Wp, s->xf[24], sizeof Wp);
    const float* Vs = g_scene.cam && g_scene.s.view[15] != 0.0f ? g_scene.s.view : NULL;
    g_uvw_force = 0;
    /* ... told by its view having no translation while the scene's has (not by the two differing): the scene's view is the
     * frame's first fogged world draw's, the frame before's until then, so pieces drawn before it - the floor under the player,
     * Garlaige - differed from it whenever the camera moved, were "corrected" by the camera's motion since the frame before,
     * and slid off their neighbours' joints while it turned, back in line when it stopped (2026-11-27) */
    const float* V = s->xf[2];
    if (Vs && fabsf(V[12]) + fabsf(V[13]) + fabsf(V[14]) < 1e-4f && fabsf(Vs[12]) + fabsf(Vs[13]) + fabsf(Vs[14]) > 1e-3f)
    {
        g_uvw_force = 1; /* (the drop shadow: a quad round the character, its own 0 to 1 coordinates on the floor's texture) */
        float wv[16], ivs[16];
        if (!inv4(Vs, ivs))
            return;
        mul4(s->xf[24], s->xf[2], wv);
        mul4(wv, ivs, Wp);
    }
    mul4(Wp, W, T);
    /* an atlas's rectangle (GfxFsKey.uvrect): the world's coordinates go out in stage 1's slot (off in these draws) and the pixel
     * function takes them where the game's fall in the rectangle - stage 0 keeps the game's, for the rest of the atlas */
    /* ... in the first coordinate slot the draw leaves unused (its stages in use, up to the first disabled one) and the next: the
     * game's drop shadow under a character draws the floor again with stage 1 its shadow's texture */
    int st = 0;
    if (rect)
    {
        int nst = 0;
        while (nst < 8 && s->tss[nst][1] != 1)
            nst++;
        st = nst < 1 ? 1 : nst;
        if (st + 1 > 7)
            return;
        float R[16] = { 0 };
        R[12] = rect[2], R[13] = rect[3]; /* the next slot: the rectangle's size, whatever the position */
        /* ... and in its z the world's height, in the map's units (its scale, sqrt |det|): the floor test's normal (gfx_hlsl.c).
         * From the world's x and z alone a wall a hair off plumb passed as a floor seen square on, laid by the world in streaks
         * or flickering pixel by pixel between the two (Ru'Lude's cliff wall, 0.0002 off plumb, 2026-12-09) */
        /* ... "fixedwalls": the slot's w 2 and over, walls at the map's own scale - the height in v's (a texture twice as wide
         * as high has two: u's over v's rides in w past the 2, for the run along the wall) */
        const float su = sqrtf(m[0] * m[0] + m[1] * m[1]), sv = sqrtf(m[2] * m[2] + m[3] * m[3]);
        const int fixedw = o->uvw->fixedwalls && su > 0.0f && sv > 0.0f;
        /* ... "keepfine": 1.25 (not with fixedwalls, whose walls and tops are at the map's scale whatever the game's) */
        R[15] = fixedw ? 2.0f + su / sv : o->uvw->keepfine ? 1.25f : 1.0f;
        const float sc = fixedw ? sv : sqrtf(fabsf(m[0] * m[3] - m[1] * m[2]));
        R[2] = Wp[1] * sc, R[6] = Wp[5] * sc, R[10] = Wp[9] * sc, R[14] = Wp[13] * sc;
        T[14] = rect[0], T[15] = rect[1];                /* this one's zw: its corner */
        g_uvw_tci2 = s->tss[st + 1][11], g_uvw_ttf2 = s->tss[st + 1][24];
        memcpy(g_uvw_xf2, s->xf[16 + st + 1], sizeof g_uvw_xf2);
        s->tss[st + 1][11] = 0x80000u, s->tss[st + 1][24] = 4;
        memcpy(s->xf[16 + st + 1], R, sizeof R);
    }
    g_uvw_stage = st;
    g_uvw_tci = s->tss[st][11], g_uvw_ttf = s->tss[st][24];
    memcpy(g_uvw_xf, s->xf[16 + st], sizeof g_uvw_xf);
    s->tss[st][11] = 0x80000u;      /* VanaCore's mode 8: the mesh's own position (gfx_hlsl.c) */
    s->tss[st][24] = rect ? 4 : 2;  /* D3DTTFF_COUNT2, or 4: the rectangle's corner in zw */
    memcpy(s->xf[16 + st], T, sizeof T);
    g_uvw_on = 1;
}

/* the state back as the game set it; d, the draw build_draw just made of it (NULL: none was made) */
static void uvw_end(GfxDraw* d)
{
    if (!g_uvw_on)
        return;
    State* s = &g_dev.cur;
    const int st = g_uvw_stage;
    s->tss[st][11] = g_uvw_tci, s->tss[st][24] = g_uvw_ttf;
    memcpy(s->xf[16 + st], g_uvw_xf, sizeof g_uvw_xf);
    if (st > 0)
    {
        s->tss[st + 1][11] = g_uvw_tci2, s->tss[st + 1][24] = g_uvw_ttf2;
        memcpy(s->xf[16 + st + 1], g_uvw_xf2, sizeof g_uvw_xf2);
    }
    g_uvw_on = 0;
    /* (the game's drop shadows - the floor patch under a character, or under a larger thing as at Whitegate's gates - were drawn
     * with a plain white texture here, against a copy of the stones that drifted while the camera turned; that drift was the
     * stale scene view, fixed in uvw_begin, and the white turned the larger shadows into pale slabs on the ground, 2026-11-27.
     * They are world-laid through their own view now, the same stones as the floor under them, shaded) */
    if (st > 0 && d && !d->vs.prog && !d->fs.prog) /* the rectangle: its two slots made though no stage reads them (build_draw
                                                   * copied their texture matrices, u.texm) */
    {
        if (d->vs.ntex < st + 2)
            d->vs.ntex = (uint8_t)(st + 2);
        d->vs.tci[st] = d->vs.tci[st + 1] = 0x80;
        d->vs.ttf[st] = d->vs.ttf[st + 1] = 4;
        /* the drop shadow's quad under a character (through another view than the scene's): its coordinates are its own, 0 to 1
         * over its square, not the floor's - the whole of it takes the rectangle, not where its coordinates fall (0x80) */
        d->fs.uvrect = (uint8_t)(st | (g_uvw_force ? 0x80 : 0));
    }
}

static int g_alt_pass; /* 2: alt_after is drawing a two-stone piece's upper part */
static int g_alt_two;  /* the draw just built is a two-stone piece's lower part: alt_after draws the upper */

/* A pack's own texture for the piece being drawn ("at" lines): the entry, its textures read at its first draw, or NULL */
static struct UvwAlt* uvw_alt(const Obj* t0)
{
    if (!t0 || t0->kind != O_TEXTURE || !t0->uvw || !t0->uvw->nalt)
        return NULL;
    UvwEntry* e = (UvwEntry*)t0->uvw; /* (ours: g_uvw's) */
    const float* w = g_dev.cur.xf[24];
    for (uint32_t i = 0; i < e->nalt; ++i)
    {
        struct UvwAlt* a = &e->alt[i];
        if (a->zone != g_kerb_zone || fabsf(w[12] - a->at[0]) > a->r || fabsf(w[13] - a->at[1]) > a->r || fabsf(w[14] - a->at[2]) > a->r)
            continue;
        if (!a->tried)
        {
            char p[1100];
            a->tried = 1;
            snprintf(p, sizeof p, "%s.%s.dds", e->base, a->tag);
            a->col = load_dds(p);
            snprintf(p, sizeof p, "%s.%s.n.dds", e->base, a->tag);
            a->nrm = a->col ? load_dds(p) : NULL;
            snprintf(p, sizeof p, "%s.%s.h.dds", e->base, a->tag);
            a->hgt = a->nrm ? load_dds(p) : NULL;
            if (a->two && a->col)
            {
                snprintf(p, sizeof p, "%s.%s.dds", e->base, a->tag2);
                a->col2 = load_dds(p);
                snprintf(p, sizeof p, "%s.%s.n.dds", e->base, a->tag2);
                a->nrm2 = a->col2 ? load_dds(p) : NULL;
                snprintf(p, sizeof p, "%s.%s.h.dds", e->base, a->tag2);
                a->hgt2 = a->nrm2 ? load_dds(p) : NULL;
                if (!a->col2)
                    a->two = 0; /* (its second texture isn't there: the whole piece with the first) */
            }
            rt_log("[recomp] textures: %016llx's piece at %.1f %.1f %.1f in zone %d: %s.%s.dds %s (normal map %s, height map %s)\n",
                (unsigned long long)e->hash, a->at[0], a->at[1], a->at[2], a->zone, e->base, a->tag, a->col ? "read" : "not there",
                a->nrm ? "yes" : "no", a->hgt ? "yes" : "no");
        }
        return a->col ? a : NULL;
    }
    return NULL;
}

/* After a draw (draw_packet): a two-stone piece's upper part, the same draw again with the other stone and the other side of
 * the cut (relief_build_draw) */
static void alt_after(uint32_t prim, uint32_t count, uint32_t start, uint32_t indices, uint32_t index_size, uint32_t up_data,
    uint32_t up_stride)
{
    if (!g_alt_two || g_alt_pass || g_kerb_busy)
        return;
    g_alt_two = 0;
    g_alt_pass = 2;
    draw(prim, count, start, indices, index_size, up_data, up_stride);
    g_alt_pass = 0;
    g_alt_two = 0;
}

/* The device lost: the pieces' own textures go, to be read again */
static void uvw_alt_lost(void)
{
    for (uint32_t i = 0; i < g_nuvw; ++i)
        for (uint32_t k = 0; k < g_uvw[i].nalt; ++k)
        {
            struct UvwAlt* a = &g_uvw[i].alt[k];
            gfx_tex_destroy(a->col), gfx_tex_destroy(a->nrm), gfx_tex_destroy(a->hgt);
            gfx_tex_destroy(a->col2), gfx_tex_destroy(a->nrm2), gfx_tex_destroy(a->hgt2);
            a->col = a->nrm = a->hgt = a->col2 = a->nrm2 = a->hgt2 = NULL, a->tried = 0;
        }
}

/* build_draw for a draw packet, with Stone Relief's part (draw_packet): a paving's world mapping round it (uvw_begin, uvw_end),
 * and a texture the pack says is solid (UvwEntry.solid: the game's see-through pass of it drawn opaque) or flat where faded
 * (UvwEntry.flatfade: that pass without its normal and height maps). Whether a draw was made */
static int relief_build_draw(GfxDraw* d)
{
    const Obj* t0 = g_relief ? obj(g_dev.cur.tex[0]) : NULL;
    const UvwEntry* uw = t0 && t0->kind == O_TEXTURE && t0->uvw && uvw_in_zone(t0->uvw, g_kerb_zone) ? t0->uvw : NULL;
    const uint32_t blend0 = g_dev.cur.rs[27];
    const int solid = uw && uw->solid && blend0;
    if (solid)
        g_dev.cur.rs[27] = 0; /* ALPHABLENDENABLE */
    /* a piece with a texture of its own keeps the game's coordinates for it (a guidestone's slabs are fitted to its shape) */
    struct UvwAlt* alt = g_relief ? uvw_alt(t0) : NULL;
    /* a piece of two stones: this draw its part below the height (its base), alt_after's second draw the part above. A clip
     * plane of the world's (Direct3D 8 keeps a plane's positive side; y counts down), set for this draw alone */
    const int two = alt && alt->two && g_dev.cur.vs == 0x152;
    const uint32_t clipping = g_dev.cur.rs[136], planes = g_dev.cur.rs[152];
    float plane0[4];
    g_alt_two = 0;
    if (two)
    {
        memcpy(plane0, g_dev.cur.clip[0], sizeof plane0);
        const float up = g_alt_pass == 2 ? -1.0f : 1.0f;
        const float cut[4] = { 0.0f, up, 0.0f, -up * alt->split };
        memcpy(g_dev.cur.clip[0], cut, sizeof cut);
        g_dev.cur.rs[136] = 1, g_dev.cur.rs[152] = planes | 1;
    }
    if (alt)
        g_uvw_on = 0;
    else
        uvw_begin();
    const int built = build_draw(d);
    uvw_end(built ? d : NULL);
    if (two)
    {
        memcpy(g_dev.cur.clip[0], plane0, sizeof plane0);
        g_dev.cur.rs[136] = clipping, g_dev.cur.rs[152] = planes;
        g_alt_two = built && g_alt_pass != 2;
    }
    if (built && alt && !d->fs.prog)
    {
        const int top = two && g_alt_pass == 2;
        GfxTex *col = top ? alt->col2 : alt->col, *nrm = top ? alt->nrm2 : alt->nrm, *hgt = top ? alt->hgt2 : alt->hgt;
        d->tex[0] = col;
        if (d->tex[7])
            d->tex[7] = nrm ? nrm : d->tex[7];
        if (d->tex[6])
            d->tex[6] = hgt ? hgt : d->tex[6];
    }
    if (solid)
        g_dev.cur.rs[27] = blend0;
    if (built && uw && uw->flatfade && d->pipe.blend && !d->fs.prog)
    {
        d->tex[6] = d->tex[7] = NULL;
        d->fs.st[6].tex = d->fs.st[7].tex = 0;
        d->fs.nmap = 0, d->fs.pom = 0;
    }
    /* a pack's paper: its see-through draws whole where the texture is (gfx_hlsl.c emit_fs_tail) */
    if (built && uw && uw->paper && d->pipe.blend && !d->fs.prog)
        d->fs.paper = 1;
    /* a pack's window panes: the height map (stage 6) is there, its red the glass */
    if (built && t0 && t0->kind == O_TEXTURE && t0->uvw && t0->uvw->glass && d->fs.st[6].tex && !d->fs.prog)
    {
        d->fs.glass = 1;
        /* the view it is drawn with, for the rays of what it mirrors (Direct3D 12): in texture matrix 4, where its stages and
         * the late draws' height fog leave it free */
        if (!d->fs.st[4].tex && !d->fs.hfog && !d->fs.water)
            memcpy(d->u.texm[4], g_dev.cur.xf[2], sizeof d->u.texm[4]), d->fs.glass = 2;
    }
    return built;
}
