/* Windower's own Lua 5.1 (its plugins\LuaCore.dll), for lua51_test.lua: compiles a Lua file to a 5.1 chunk as luac
   does (lua_dump), or runs a file, source or chunk, printing what it prints.

     lua51ref <LuaCore.dll> compile in.lua out.luac
     lua51ref <LuaCore.dll> run file [args...] */
#include <stdio.h>
#include <string.h>
#include <windows.h>

typedef struct lua_State lua_State;
typedef int (*lua_Writer)(lua_State* L, const void* p, size_t sz, void* ud);

static lua_State* (*p_newstate)(void);
static void (*p_openlibs)(lua_State*);
static int (*p_loadfile)(lua_State*, const char*);
static int (*p_pcall)(lua_State*, int, int, int);
static int (*p_dump)(lua_State*, lua_Writer, void*);
static const char* (*p_tolstring)(lua_State*, int, size_t*);
static void (*p_pushstring)(lua_State*, const char*);
static void (*p_close)(lua_State*);

static int writer(lua_State* L, const void* p, size_t sz, void* ud)
{
    (void)L;
    return fwrite(p, 1, sz, (FILE*)ud) == sz ? 0 : 1;
}

static FARPROC need(HMODULE dll, const char* name)
{
    FARPROC found = GetProcAddress(dll, name);
    if (found == NULL) {
        printf("lua51ref: no %s in LuaCore.dll\n", name);
        ExitProcess(2);
    }
    return found;
}

int main(int argc, char** argv)
{
    if (argc < 4) {
        printf("lua51ref <LuaCore.dll> compile in.lua out.luac | run file [args]\n");
        return 2;
    }
    HMODULE dll = LoadLibraryA(argv[1]);
    if (dll == NULL) {
        printf("lua51ref: couldn't load %s (error %lu)\n", argv[1], GetLastError());
        return 2;
    }
    *(FARPROC*)&p_newstate = need(dll, "luaL_newstate");
    *(FARPROC*)&p_openlibs = need(dll, "luaL_openlibs");
    *(FARPROC*)&p_loadfile = need(dll, "luaL_loadfile");
    *(FARPROC*)&p_pcall = need(dll, "lua_pcall");
    *(FARPROC*)&p_dump = need(dll, "lua_dump");
    *(FARPROC*)&p_tolstring = need(dll, "lua_tolstring");
    *(FARPROC*)&p_pushstring = need(dll, "lua_pushstring");
    *(FARPROC*)&p_close = need(dll, "lua_close");

    lua_State* L = p_newstate();
    p_openlibs(L);
    if (p_loadfile(L, argv[3]) != 0) {
        printf("%s\n", p_tolstring(L, -1, NULL));
        return 1;
    }
    int failed = 0;
    if (strcmp(argv[2], "compile") == 0 && argc >= 5) {
        FILE* out = fopen(argv[4], "wb");
        failed = out == NULL || p_dump(L, writer, out) != 0;
        if (out != NULL)
            fclose(out);
    } else {
        for (int i = 4; i < argc; ++i)
            p_pushstring(L, argv[i]);
        fflush(stdout);
        failed = p_pcall(L, argc - 4, 0, 0) != 0;
        if (failed)
            printf("%s\n", p_tolstring(L, -1, NULL));
    }
    fflush(stdout);
    p_close(L);
    return failed ? 1 : 0;
}
