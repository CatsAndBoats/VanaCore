// graphics.cpp's: Stone Relief ([graphics] relief) and its own textures (relief_pack.hpp). Included in its unnamed namespace.

bool g_relief_read = false; // its textures are VanaCore's Direct3D 8's: they count while relief is on (d3d8_relief.h)

void relief_give(const std::wstring& folder)
{
    if (folder.empty())
        return;
    g_relief_read = true;
    vanacore_gfx_relief_pack(narrow(folder, CP_ACP).c_str());
}

// [graphics] relief=0|1 (Stone Relief, experimental): its own pack's textures, a texture pack's paving given depth (the parallax,
// from its .h.dds height maps, with [graphics.effects] pom), kerbs where one paving meets another (kerbs_<zone>.bin) and its paving
// laid by the world (<hash>_<w>x<h>.uv) - all of them off by default; other packs' textures and normal maps show either way
void read_relief(When when)
{
    const bool relief = flag(L"relief", false);
    static bool said = false;
    if (relief != said && when != When::Quiet)
        log::write(relief ? L"Graphics: stone relief on (relief)" : L"Graphics: stone relief off (relief)");
    // turned on while the game runs, its textures not read at the start: read now, on a thread (relief_take)
    if (relief && !said && !g_relief_read && when != When::Startup && when != When::Device && (g_d3d12 || g_d3d11))
        relief_pack::start(g_dir);
    said = relief;
    vanacore_gfx_set_relief(relief ? 1 : 0);
}

// At the start, with relief on: before the device is made
void relief_at_start()
{
    if (flag(L"relief", false))
        relief_give(relief_pack::folder(g_dir));
}

// Every frame: the textures relief_pack::start was asked for, once they're unpacked
void relief_take()
{
    std::wstring folder;
    if (relief_pack::take(folder) && !g_relief_read)
        relief_give(folder);
}
