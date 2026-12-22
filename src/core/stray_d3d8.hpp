#pragma once

namespace vanacore::stray_d3d8 {

// [graphics] d3d8.ignore (default 1; the VanaCore App's Settings > Graphics): a d3d8.dll in FFXI's folder (dgVoodoo's,
// say) isn't loaded. FFXiMain.dll names d3d8.dll in its imports and Windows looks in FFXiMain.dll's own folder first, so
// one there ran in the game whatever the renderer, with VanaCore's own Direct3D 8 too. With Windows' own loaded by its
// path beforehand, the import is given that one: Windows doesn't look for a DLL it has loaded already. The file is left
// where it is.
//
// With renderer=d3d8 the game draws with the d3d8.dll it's given, and DXVK's is still loaded then (dxvk.hpp).
// Call from VanaCoreInstall, before FFXiMain.dll loads. Read at start.
void install(const wchar_t* ini, const wchar_t* install_dir);

} // namespace vanacore::stray_d3d8
