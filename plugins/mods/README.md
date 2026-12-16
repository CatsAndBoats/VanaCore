# plugins/mods

Ashita plugins VanaCore itself ships and loads, each switched in the /vana window's Mods page. Unlike plugins\vanacore
(a distribution's), these are part of VanaCore's release and go wherever it goes.

## portfix.dll

voetre's portfix (https://github.com/voetre/portfix), fixes for graphics the PC port draws wrong: MIT, Copyright (c)
2026 voetre; its licence is LICENSE-portfix.txt here (shipped beside it and in licenses\) and in THIRD_PARTY_NOTICES.md. Built from VanaCore's fork, https://github.com/vekien/vana-portfix
(portfix 1.5.2 with its GitHub release check left out, its settings taken from VanaCore's load arguments and the
portfix_set / portfix_get / portfix_halomax exports, and the game's skinning call shared with VanaCore's cpu.skin),
with `ashita\build.bat` (Visual Studio 2022, x86). VanaCore loads it as /vana > Mods > Portfix says
(src\core\portfix.cpp).

To update it: build the fork (`ashita\build.bat`), copy `ashita\build\portfix.dll` here, and say which fork commit it
was built from below.

Built from: vekien/vana-portfix 93709dd (portfix 1.5.2), `ashita\build.bat`.
