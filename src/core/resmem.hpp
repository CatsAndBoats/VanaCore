#pragma once

// The memory the game keeps its loaded models, textures and animations in grows when it's full. The game makes it once,
// as it starts: 192 MB on any PC of today (the PC's memory less 64 MB, counting 256 MB of it at most), whatever is drawn.
// That is enough for its own 50 characters and its own textures. With more characters ([graphics] crowd) in HD textures
// it fills up, and a texture that finds no room crashes the game: every other kind of resource frees some old ones and
// tries again, but the game writes to the texture it didn't get (issue 97: 130 characters asked for, 112 shown, three HD
// packs, FFXiMain.dll+0x7141B on retail).
//
// So it's given more, 64 MB at a time, up to 256 MB, only when something hasn't fitted; and a texture that still doesn't
// fit frees old resources and tries again, as the others do.
namespace vanacore::resmem {

// Each frame, from overlay.cpp: hooks the game's allocator on the first one (the game's code is decrypted by then).
// Nothing after that.
void on_frame();

} // namespace vanacore::resmem
