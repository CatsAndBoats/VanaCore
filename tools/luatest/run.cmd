@rem Tests the Lua VanaCore builds into VanaCore.Core.dll, with the same patched LuaJIT (build\obj\luajit\Release,
@rem made by a Release build of VanaCore.Core): Windower's pack (string.pack and string.unpack in
@rem src\core\lua\compat\windower.lua), byte for byte, and, given Windower's libraries, every packet its packets
@rem library knows built and parsed back; then Ashita's string.pack and string.unpack (src\core\lua\compat\ashita.lua)
@rem against what Ashita's own do; then https (LuaSec's ssl.https over WinHTTP, src\core\lua\compat\https.lua)
@rem with Ashita's LuaSocket and with Windower's, against real servers (needs a network); then LuaSec's ssl.wrap (TLS on the
@rem addon's own socket, src\core\lua_tls.cpp over build\obj\VanaCore.Tls\Release) and its certificates
@rem (src\core\lua_x509.cpp), the same way; then how an addon's require finds
@rem modules (the package.path code in src\core\lua_api.cpp, run against a made-up folder); then addons' settings
@rem (vana.settings and vana.json, src\core\lua\settings.lua with src\core\lua\vana.lua, in build\obj\luatest\settings_test);
@rem then vana.gamedata over the data in addons\vanacore\libs\gamedata, as CatsEyeXI and as retail; then /vana's presets (every
@rem setting saved and loaded: addons\vanacore\vana\vana.lua); then Lua 5.1 chunks for
@rem Windower addons (src\core\lua\compat\lua51.lua): lua51_test.lua's program, compiled by Windower's own Lua
@rem (plugins\LuaCore.dll of the Windower folder VANACORE_WINDOWER names; skipped without one) and run through lua51.lua,
@rem plain and stripped, must print what Windower's Lua prints from the source, line for line; and the same for 5.1's `arg`
@rem in functions that take `...` (arg_test.lua's program, from source in both).
@rem
@rem   run.cmd [Windower libs folder]   (default: build\Debug\addons\windower\libs, if it's there)
@echo off
setlocal
set "HERE=%~dp0"
set "ROOT=%HERE%..\..\"
set "LUAJIT=%ROOT%build\obj\luajit\Release"
set "TLS=%ROOT%build\obj\VanaCore.Tls\Release"
if not exist "%LUAJIT%\lua51.lib" (
    echo luatest: no %LUAJIT%\lua51.lib: build VanaCore.Core in Release first
    exit /b 1
)
if not exist "%TLS%\VanaCore.Tls.lib" (
    echo luatest: no %TLS%\VanaCore.Tls.lib: build VanaCore.Core in Release first
    exit /b 1
)
set "LIBS=%~1"
if "%LIBS%"=="" if exist "%ROOT%build\Debug\addons\windower\libs\packets.lua" set "LIBS=%ROOT%build\Debug\addons\windower\libs"

where cl >nul 2>nul
if not errorlevel 1 goto :have_compiler
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul
:have_compiler
set "OUT=%ROOT%build\obj\luatest"
if not exist "%OUT%" mkdir "%OUT%"
set "LUASOCKET=%ROOT%third_party\luasocket\src"
set "SOCKET="
for %%f in (auxiliar buffer compat except inet io luasocket mime options select tcp timeout udp wsocket) do call set "SOCKET=%%SOCKET%% "%%LUASOCKET%%\%%f.c""
if not exist "%OUT%\luarun" mkdir "%OUT%\luarun"
cl /nologo /MT /O1 /EHsc /std:c++20 /DLUASOCKET_API= /D_WINSOCK_DEPRECATED_NO_WARNINGS /D_CRT_SECURE_NO_WARNINGS /I "%LUAJIT%\src" /I "%LUASOCKET%" /I "%ROOT%src\shared" "%HERE%luarun.c" "%HERE%luarun_tls.cpp" "%ROOT%src\core\lua_tls.cpp" "%ROOT%src\core\lua_x509.cpp" %SOCKET% /Fo"%OUT%\luarun\\" /link "%LUAJIT%\lua51.lib" "%TLS%\VanaCore.Tls.lib" ws2_32.lib bcrypt.lib /OUT:"%OUT%\luarun.exe" >nul || exit /b 1

if defined LIBS (
    "%OUT%\luarun.exe" "%HERE%pack_test.lua" "%ROOT%src\core\lua\compat\windower.lua" "%LIBS%"
) else (
    "%OUT%\luarun.exe" "%HERE%pack_test.lua" "%ROOT%src\core\lua\compat\windower.lua"
)

"%OUT%\luarun.exe" "%HERE%ashita_pack_test.lua" "%ROOT%src\core\lua\compat\ashita.lua"

"%OUT%\luarun.exe" "%HERE%https_test.lua" "%ROOT%src\core\lua\compat\https.lua" "%ROOT%addons\vanacore\libs\ashita"
"%OUT%\luarun.exe" "%HERE%https_test.lua" "%ROOT%src\core\lua\compat\https.lua" "%ROOT%addons\vanacore\libs\windower\libs"

rem wrap_test checks certificates against Windows' root certificates (as XIHDUI gives them), and reads VanaCore's log line
set "LUARUN_CA=%OUT%\roots.pem"
set "LUARUN_LOG=%OUT%\wrap_test.log"
powershell -NoProfile -Command "$pem = Get-ChildItem Cert:\LocalMachine\Root | ForEach-Object { '-----BEGIN CERTIFICATE-----' + [char]10 + [Convert]::ToBase64String($_.RawData, 'InsertLineBreaks') + [char]10 + '-----END CERTIFICATE-----' + [char]10 }; [IO.File]::WriteAllText($env:LUARUN_CA, ($pem -join ''))" || set "LUARUN_CA="
"%OUT%\luarun.exe" "%HERE%wrap_test.lua" "%ROOT%src\core\lua\compat\https.lua" "%ROOT%addons\vanacore\libs\ashita"
"%OUT%\luarun.exe" "%HERE%wrap_test.lua" "%ROOT%src\core\lua\compat\https.lua" "%ROOT%addons\vanacore\libs\windower\libs"

"%OUT%\luarun.exe" "%HERE%require_test.lua" "%ROOT%src\core\lua_api.cpp" "%ROOT%src\core\lua\compat\ashita.lua"

"%OUT%\luarun.exe" "%HERE%settings_test.lua" "%ROOT%src\core\lua\vana.lua" "%ROOT%src\core\lua\settings.lua" "%OUT%\settings_test"

"%OUT%\luarun.exe" "%HERE%gamedata_test.lua" "%ROOT%src\core\lua\vana.lua" "%ROOT%addons\vanacore\libs\gamedata"

"%OUT%\luarun.exe" "%HERE%presets_test.lua" "%ROOT%." "%OUT%\presets_test"

if not defined VANACORE_WINDOWER (
    echo lua51: skipped, no VANACORE_WINDOWER ^(the Windower folder, for its LuaCore.dll^)
    goto :eof
)
set "WINLUA=%VANACORE_WINDOWER%\plugins\LuaCore.dll"
if not exist "%WINLUA%" (
    echo lua51: skipped, no %WINLUA%
    goto :eof
)
set "L51=%OUT%\lua51"
if not exist "%L51%" mkdir "%L51%"
cl /nologo /MT /O1 "%HERE%lua51ref.c" /Fo"%L51%\\" /link /OUT:"%L51%\lua51ref.exe" >nul || exit /b 1
"%OUT%\luarun.exe" "%HERE%lua51_test.lua" gen "%L51%" || exit /b 1
"%L51%\lua51ref.exe" "%WINLUA%" run "%L51%\cases.lua" > "%L51%\windower.txt"
"%L51%\lua51ref.exe" "%WINLUA%" compile "%L51%\cases.lua" "%L51%\cases.luac" || exit /b 1
"%OUT%\luarun.exe" "%HERE%lua51_test.lua" strip "%L51%\cases.luac" "%L51%\stripped.luac" || exit /b 1
"%OUT%\luarun.exe" "%HERE%lua51_test.lua" run "%ROOT%src\core\lua\compat\lua51.lua" "%L51%\cases.luac" > "%L51%\vanacore.txt"
"%OUT%\luarun.exe" "%HERE%lua51_test.lua" run "%ROOT%src\core\lua\compat\lua51.lua" "%L51%\stripped.luac" > "%L51%\stripped.txt"
fc /b "%L51%\windower.txt" "%L51%\vanacore.txt" >nul && fc /b "%L51%\windower.txt" "%L51%\stripped.txt" >nul
if errorlevel 1 (
    echo lua51: FAILED, %L51%\vanacore.txt or stripped.txt isn't windower.txt
    exit /b 1
)
echo lua51: Windower's Lua 5.1 chunks run as Windower runs them
"%OUT%\luarun.exe" "%HERE%arg_test.lua" gen "%L51%\arg.lua" || exit /b 1
"%L51%\lua51ref.exe" "%WINLUA%" run "%L51%\arg.lua" > "%L51%\arg_windower.txt"
"%OUT%\luarun.exe" "%HERE%arg_test.lua" run "%ROOT%src\core\lua\compat\windower.lua" "%L51%\arg.lua" > "%L51%\arg_vanacore.txt"
fc /b "%L51%\arg_windower.txt" "%L51%\arg_vanacore.txt" >nul
if errorlevel 1 (
    echo arg: FAILED, %L51%\arg_vanacore.txt isn't arg_windower.txt
    exit /b 1
)
echo arg: a function's arg is what it is in Windower
