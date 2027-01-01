/* Stone Relief's own texture pack ([graphics] relief; VanaCore's relief_pack.cpp unpacks it), read and dropped while the game
 * runs. Its entries stand in the packs' lists like any other's, ahead of them, and count only while relief is on
 * (relief_off): each time that changes, or the pack is read, every texture the game holds is asked again what it's drawn with,
 * from the pixels it uploaded, so the game's own paving is back at the next draw and nothing has to be loaded again. */

/* The textures' replacements, maps and world mappings found again. One with an upload still to come is asked then
 * (texture_for_draw); until then it has none, its old ones possibly in a list that moved */
static void textures_again(void)
{
    for (uint32_t i = 1; i < g_nobjs; ++i)
    {
        Obj* t = OBJ_AT(i);
        const Obj* s = t->kind == O_TEXTURE && t->nsubs ? obj(t->subs[0]) : NULL;
        if (!s || !s->mem || gpu_owned(s))
            continue;
        t->repl = t->nrm = t->hgt = NULL, t->repl_entry = NULL, t->uvw = NULL;
        if (!t->gpu || s->dirty)
            continue;
        g_repl_hash = 0;
        t->repl = texture_replacement(t, s, &t->repl_pad, &t->repl_pad_min, &t->repl_entry, &t->nrm, &t->hgt, &t->fwd);
        uvw_upload(t, g_repl_hash);
    }
}

void d3d8_set_relief(int on)
{
    if (g_relief == (on != 0))
        return;
    g_relief = on != 0;
    textures_again();
}

/* A list's entries from `was` on moved to its front, in their order */
static void pack_front(void* list, size_t each, size_t was, size_t n)
{
    const size_t head = was * each, tail = (n - was) * each;
    uint8_t* kept = head && tail ? (uint8_t*)malloc(tail) : NULL;
    if (!kept)
        return;
    memcpy(kept, (uint8_t*)list + head, tail);
    memmove((uint8_t*)list + tail, list, head);
    memcpy(list, kept, tail);
    free(kept);
}

void d3d8_relief_pack(const char* dir)
{
    const uint32_t packs = g_npack, maps = g_nnrm, laid = g_nuvw;
    const int kerbs = g_nkerb_dir;
    g_relief_reading = 1;
    d3d8_texture_pack(dir);
    g_relief_reading = 0;
    pack_front(g_pack, sizeof *g_pack, packs, g_npack);
    pack_front(g_nrm, sizeof *g_nrm, maps, g_nnrm);
    pack_front(g_uvw, sizeof *g_uvw, laid, g_nuvw);
    pack_front(g_kerb_dir, sizeof *g_kerb_dir, (size_t)kerbs, (size_t)g_nkerb_dir);
    g_kerb_have = -1; /* the zone's kerbs looked for again */
    textures_again();
}
