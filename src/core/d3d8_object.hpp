#pragma once

namespace vanacore::d3d8 {

// Windows' IDirect3D8 (`real`, whose reference is taken over) in an object of VanaCore's own, for the game to hold: each
// call goes to `real`. Windower's Hook.dll gives the game its own too (Direct3D8Wrapper), and code written for Windower
// counts on it: Sage's d3d8scene.dll looks through the game's objects for a texture of d3d8.dll's, takes the first thing
// whose vtable is in d3d8.dll for one, and calls its slot 3. That's GetDevice of a texture, but RegisterSoftwareDevice of
// d3d8.dll's own IDirect3D8, which runs what it's given as code: the game crashed.
void* wrap_direct3d(void* real);

} // namespace vanacore::d3d8
