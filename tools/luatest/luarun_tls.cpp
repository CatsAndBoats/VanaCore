// luarun's 'vanacore.tls' (LuaSec's connection for ssl.wrap, src\core\lua_tls.cpp), as VanaCore.Core.dll preloads it
#include "../../src/core/log.hpp"
#include "../../src/core/lua_tls.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>

extern "C" int luarun_tls(lua_State* L)
{
    return vanacore::lua_tls::open(L);
}

// VanaCore's log, for what lua_tls.cpp writes there: each line to the file LUARUN_LOG names (wrap_test.lua reads it back)
namespace vanacore::log {
void write(const wchar_t* format, ...)
{
    wchar_t* path = nullptr;
    size_t length = 0;
    if (_wdupenv_s(&path, &length, L"LUARUN_LOG") != 0 || path == nullptr)
        return;
    FILE* file = nullptr;
    if (_wfopen_s(&file, path, L"a") == 0 && file != nullptr) {
        va_list args;
        va_start(args, format);
        std::vfwprintf(file, format, args);
        va_end(args);
        std::fputwc(L'\n', file);
        std::fclose(file);
    }
    std::free(path);
}
} // namespace vanacore::log
