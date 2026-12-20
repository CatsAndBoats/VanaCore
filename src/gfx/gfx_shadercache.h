/* The compiled shaders kept on disk: where (shader_cache_init), read back (shader_cache_read) and written
 * (shader_cache_write), for compile(), the build that skips reading them (Recompile shaders: compile_ex's SHADER_FRESH,
 * g_compile_fresh_tid). An include unit of gfx_d3d12.c and gfx_d3d11.c, each with statics of its own: it uses that file's
 * fnv and g_failures and the SHADER_FLAGS defined before it (D3DCompile's), and is no file of its own. */
#pragma once

/* Compiled shaders kept on disk (FFXI_CACHE_DIR, or %LOCALAPPDATA%/FFXI, in shaders/): D3DCompile takes most of a second
 * for the scene effects' or a big pipeline's, and every launch made them again - the effects came on seconds into the
 * first zone, and a pipeline new to the session left its draws out for a frame or two. Wine's own compiler takes
 * many minutes over the effects', and Direct3D 11, which is what draws there, kept none until 2026-12-14: every launch
 * ran without the effects until they were compiled again. Each by a hash of its source,
 * entry point, target and flags; written to a file of its own, then renamed, so a reader never sees half of one. */
static char g_shader_dir[900];

static void shader_cache_init(void)
{
    const char* dir = getenv("FFXI_CACHE_DIR");
    char base[800];
    if (dir && *dir)
        snprintf(base, sizeof base, "%s", dir);
    else if (getenv("LOCALAPPDATA"))
        snprintf(base, sizeof base, "%s\\FFXI", getenv("LOCALAPPDATA"));
    else
        return;
    CreateDirectoryA(base, NULL);
    snprintf(g_shader_dir, sizeof g_shader_dir, "%s\\shaders", base);
    CreateDirectoryA(g_shader_dir, NULL);
}

static ID3DBlob* shader_cache_read(const char* path)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return NULL;
    ID3DBlob* b = NULL;
    DWORD size = GetFileSize(f, NULL), got = 0;
    if (size >= 32 && size < (16u << 20) && SUCCEEDED(D3DCreateBlob(size, &b)))
    {
        uint8_t* p = (uint8_t*)ID3D10Blob_GetBufferPointer(b);
        uint32_t total = 0;
        if (!ReadFile(f, p, size, &got, NULL) || got != size || memcmp(p, "DXBC", 4) || (memcpy(&total, p + 24, 4), total != size))
        {
            ID3D10Blob_Release(b);
            b = NULL;
        }
    }
    CloseHandle(f);
    return b;
}

/* the thread of a scene effects' build that Recompile shaders asked for (fx_build, from g_fx_fresh), 0 none: its shaders
 * are compiled by D3DCompile and not read back from the cache (they're written to it again), else the rebuild had nothing
 * to do but load the same files - the effects off for a frame and nothing compiled */
static volatile DWORD g_compile_fresh_tid;

static void shader_cache_write(const char* path, ID3DBlob* code)
{
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.%lu.tmp", path, (unsigned long)GetCurrentThreadId());
    HANDLE f = CreateFileA(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    DWORD put = 0, size = (DWORD)ID3D10Blob_GetBufferSize(code);
    int ok = WriteFile(f, ID3D10Blob_GetBufferPointer(code), size, &put, NULL) && put == size;
    CloseHandle(f);
    if (!ok || !MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING))
        DeleteFileA(tmp);
}

/* compile_ex's mode, also an effects build's ctx for fx_compile_one (gfx_fx_compile_all): 0 the disk's if it has one, else
 * D3DCompile; SHADER_FRESH compiled by D3DCompile, not read back from the cache (Recompile shaders); SHADER_DISK the disk's
 * or none, never compiled (gfx_fx_build_begin: the scene effects' under Wine's own compiler) */
enum { SHADER_FRESH = 1, SHADER_DISK = 2 };

static ID3DBlob* compile_ex(const char* src, const char* entry, const char* target, int mode)
{
    const int fresh = mode == SHADER_FRESH;
    char cached[1024] = "";
    if (g_shader_dir[0])
    {
        const UINT flags = SHADER_FLAGS;
        uint64_t h = fnv(src, strlen(src));
        h ^= fnv(entry, strlen(entry)) * 0x9E3779B97F4A7C15ull;
        h ^= (fnv(target, strlen(target)) + flags) * 0xC2B2AE3D27D4EB4Full;
        snprintf(cached, sizeof cached, "%s\\%016llx.dxbc", g_shader_dir, (unsigned long long)h);
        ID3DBlob* b = fresh ? NULL : shader_cache_read(cached);
        if (b)
            return b;
    }
    if (mode == SHADER_DISK)
        return NULL;
    ID3DBlob *code = NULL, *err = NULL;
    HRESULT hr = D3DCompile(src, strlen(src), NULL, NULL, NULL, entry, target, SHADER_FLAGS, 0, &code, &err);
    if (FAILED(hr))
    {
        InterlockedIncrement(&g_failures);
        fprintf(stderr, "[recomp] gfx: HLSL compile failed (%s): %s\n%s\n", entry, err ? (const char*)ID3D10Blob_GetBufferPointer(err) : "?",
            src);
        code = NULL;
    }
    if (err)
        ID3D10Blob_Release(err);
    if (code && cached[0])
        shader_cache_write(cached, code);
    return code;
}

static ID3DBlob* compile(const char* src, const char* entry, const char* target)
{
    return compile_ex(src, entry, target, g_compile_fresh_tid == GetCurrentThreadId() ? SHADER_FRESH : 0);
}
