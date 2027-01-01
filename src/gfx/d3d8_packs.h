/* A texture pack's files as they're used (d3d8.c d3d8_texture_pack lists them): a DDS read into a texture, and what a texture
 * the game uploaded is drawn with in place of its own (texture_for_draw, d3d8_relief.h textures_again). */

/* A DDS file's texture: DXT1/3/5 only, every level in the file. NULL if it is not one. */
static GfxTex* load_dds(const char* path)
{
    size_t size = 0;
    unsigned char* f = plat_read_file(path, &size);
    GfxTex* t = NULL;
    uint32_t fmt = 0, w = 0, h = 0, levels = 0;
    if (f && size >= 128 && !memcmp(f, "DDS ", 4) && (f[80] & 4))
    {
        h = (uint32_t)f[12] | f[13] << 8 | f[14] << 16 | (uint32_t)f[15] << 24;
        w = (uint32_t)f[16] | f[17] << 8 | f[18] << 16 | (uint32_t)f[19] << 24;
        levels = (uint32_t)f[28] | f[29] << 8;
        fmt = FOURCC(f[84], f[85], f[86], f[87]);
    }
    uint32_t blk = fmt_block(fmt);
    if (blk && w && h && w <= 16384 && h <= 16384)
    {
        levels = levels ? levels : 1;
        size_t off = 128, need = 0;
        for (uint32_t l = 0; l < levels; ++l)
            need += (size_t)((((w >> l) ? (w >> l) : 1) + 3) / 4) * ((((h >> l) ? (h >> l) : 1) + 3) / 4) * blk;
        if (off + need <= size && (t = gfx_tex_create(GFX_TEX_2D, fmt, w, h, levels, GFX_USE_SAMPLE)))
            for (uint32_t l = 0; l < levels; ++l)
            {
                uint32_t lw = (w >> l) ? (w >> l) : 1, lh = (h >> l) ? (h >> l) : 1;
                gfx_tex_upload(t, 0, l, f + off, (lw + 3) / 4 * blk);
                off += (size_t)((lw + 3) / 4) * ((lh + 3) / 4) * blk;
            }
    }
    if (!t)
        rt_log("[recomp] textures: %s is not a DXT1/3/5 DDS with its levels; not used\n", path);
    free(f);
    return t;
}

/* The replacement for a texture whose first level was just uploaded, or NULL; *pad its entry's, *fwd its kForward steps. */
static GfxTex* texture_replacement(const Obj* t, const Obj* level0, uint32_t* pad, uint32_t* pad_min, const PackEntry** entry,
    GfxTex** nrm, GfxTex** hgt, uint8_t* fwd)
{
    *pad = *pad_min = 0, *entry = NULL, *nrm = *hgt = NULL, *fwd = 0;
    if (g_texlog < 0)
        g_texlog = getenv("FFXI_TEXLOG") && getenv("FFXI_TEXLOG")[0] == '1';
    if (t->kind != O_TEXTURE)
        return NULL;
    int sized = g_texlog;
    for (uint32_t i = 0; i < g_npack && !sized; ++i)
        sized = g_pack[i].w == t->width && g_pack[i].h == t->height && !relief_off(g_pack[i].relief);
    for (uint32_t i = 0; i < g_nnrm && !sized; ++i)
        sized = g_nrm[i].w == t->width && g_nrm[i].h == t->height && !relief_off(g_nrm[i].relief);
    for (size_t i = 0; i < sizeof kForward / sizeof kForward[0] && !sized; ++i)
        sized = kForward[i].w == t->width && kForward[i].h == t->height;
    if (!sized)
        sized = uvw_sized(t->width, t->height); /* a world mapping alone (.uv): hashed for uvw_upload */
    if (!sized)
        return NULL;
    uint32_t pitch = fmt_pitch(level0->format, level0->width), blk = fmt_block(level0->format);
    size_t n = (size_t)pitch * (blk ? (level0->height + 3) / 4 : level0->height);
    const uint8_t* p = GUEST_PTR(level0->mem);
    uint64_t hash = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; ++i)
        hash = (hash ^ p[i]) * 0x100000001b3ull;
    g_repl_hash = hash;
    for (size_t i = 0; i < sizeof kForward / sizeof kForward[0]; ++i)
        if (kForward[i].hash == hash && kForward[i].w == t->width && kForward[i].h == t->height)
        {
            *fwd = (uint8_t)kForward[i].steps;
            rt_log("[recomp] textures: %ux%u %016llx drawn %u ZBIAS steps nearer\n", t->width, t->height, (unsigned long long)hash,
                kForward[i].steps);
        }
    for (uint32_t i = 0; i < g_nnrm && normal_map_mode(); ++i)
    {
        NormEntry* e = &g_nrm[i];
        GfxTex** slot = e->height ? hgt : nrm; /* (a normal map and a height map: both) */
        if (*slot || e->hash != hash || e->w != t->width || e->h != t->height || relief_off(e->relief))
            continue; /* the first pack's that loads, as the replacements below: a later pack's never over it */
        if (!e->tried)
        {
            e->tried = 1;
            e->tex = load_dds(e->path);
            if (e->tex)
                rt_log("[recomp] textures: %ux%u %016llx has the %s map %s\n", t->width, t->height, (unsigned long long)hash,
                    e->height ? "height" : "normal", e->path);
        }
        *slot = e->tex;
        if (*nrm && *hgt)
            break;
    }
    for (uint32_t i = 0; i < g_npack; ++i)
    {
        PackEntry* e = &g_pack[i];
        if (e->hash != hash || e->w != t->width || e->h != t->height || relief_off(e->relief))
            continue;
        if (!e->tried)
        {
            e->tried = 1;
            e->tex = load_dds(e->path);
            if (e->tex)
                rt_log("[recomp] textures: %ux%u %016llx replaced by %s\n", t->width, t->height, (unsigned long long)hash, e->path);
        }
        *pad = e->pad, *pad_min = e->pad_min, *entry = e;
        return e->tex;
    }
    if (g_texlog)
        rt_log("[recomp] textures: %ux%u format %08x hash %016llx texture %08x (no replacement)\n", t->width, t->height,
            t->format, (unsigned long long)hash, t->guest);
    if (g_texlog && getenv("FFXI_TEXDUMP")) /* ... and the level itself, to make a replacement from */
    {
        char dp[512];
        snprintf(dp, sizeof dp, "%s/%016llx.bin", getenv("FFXI_TEXDUMP"), (unsigned long long)hash);
        FILE* df = fopen(dp, "rb");
        if (df) /* dumped already */
            fclose(df);
        else if ((df = fopen(dp, "wb")) != NULL)
        {
            fwrite(p, 1, n, df), fclose(df);
            snprintf(dp, sizeof dp, "%s/index.txt", getenv("FFXI_TEXDUMP"));
            if ((df = fopen(dp, "a")) != NULL)
                fprintf(df, "%016llx %ux%u %08x\n", (unsigned long long)hash, t->width, t->height, t->format), fclose(df);
        }
    }
    return NULL;
}
