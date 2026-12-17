#pragma once

// Smooth timing: the game at its normal speed above 60 FPS. The engine is TrueFPS's (SQLCommit, MIT:
// https://github.com/SQLCommit/TrueFPS, third_party\truefps), driven by VanaCore in place of its Ashita plugin.
//
// FFXI counts time in 60ths of a second, at least one a frame, so above 60 FPS everything it times runs fast. TrueFPS
// takes the game's frame timer onto QueryPerformanceCounter, and its step accessor (the 60ths a frame stands for), which
// about 80 of the game's routines read, answers each by where it was called from: whole 60ths carried over frames for
// any routine not known to take less, the frame's real fraction for those that do (motion, the camera's loops, actors'
// headings and paths, effects), and its own counters (the chat cursor, menu cursors, the connection and shutdown waits)
// kept on the clock. framerate.cpp decides when it runs ([client] fps.max above 60 or 0, with framepacing.smooth) and
// holds the frame rate itself; the game is uncapped (divisor 0) while it runs.

#include <cstdint>

namespace vanacore::smoothfps {

// Once a frame on the game's thread, just before Present. `wanted`: framerate.cpp asks for smooth timing and nothing
// else has the game's timing code (framepacing.cpp's patches are out). The first time it's wanted the game's code is
// looked for (logged); while wanted it's patched in and kept on the clock, and when not, every change is taken out and
// the game's own timer is back. `speed`: the cutscene speed-up framerate.cpp asks for ([client] cutscene.speed, 1 to 10,
// while the player is in an event; 1 is none), TrueFPS's: on the smooth clock the game's time runs that many times
// faster while the client's own event flag is up too, with the frame rate as it is. Held at 1x while one of the
// event's menus (a question, an item to hand over) has focus, as TrueFPS's default pause list has it.
void frame(bool wanted, int speed);

// The game's timing is on the smooth clock this frame: the divisor should be 0.
bool running();

// False once the game's code wasn't found or couldn't be patched: smooth timing is off for the session, and
// framerate.cpp falls back to 60 FPS.
bool usable();

// Any of the game's code or its timer is VanaCore's smooth timing's now (the TrueFPS plugin must not load over it).
bool in_use();

// The 60ths this frame stands for, for VanaCore's own code that reads the game's step accessor (camera.cpp's zoom): on the
// smooth clock the accessor answers a caller it doesn't know with whole 60ths carried over frames (0 on most frames above
// 60 FPS, 1 on the rest), so what eases by it moves on some frames and stands still on others. Then this is the frame's
// real fraction, as the game's camera loops get it; else `game`, what the accessor said.
float frame_ticks(float game);

// For VanaCore's code that points one of the game's float operands at its own value (camera.cpp's zoom): `at` is the
// 4-byte address after the instruction's two opcode bytes `op`. Smooth timing may have that instruction replaced by a
// call to its own code (the camera's push-out, `fmul [-0.125]`); then the operand lives on in its saved copy of the
// game's bytes, which it reads its factor from and writes back when its call comes out. Writing the code there would
// break its call: these go through the saved copy instead.
// The operand the game's instruction at `at` has (the saved copy's while smooth timing's call is in). False if the code
// there isn't `op` and smooth timing's call isn't either (another patch has it).
bool operand(uintptr_t at, const uint8_t op[2], uint32_t& out);
// The operand at `at` from `from` to `to`, in the code or, while smooth timing's call is in, in its saved copy. False,
// nothing changed, if the instruction isn't `op` with `from`.
bool swap_operand(uintptr_t at, const uint8_t op[2], uint32_t from, uint32_t to);

// For VanaCore's code that takes one of the game's calls (E8) at `at` for its own (camera_walls.h's checks), which smooth
// timing may have too (the camera's ray out from the character, "camera obstruction test"). Whichever went in second wrote
// over the other: the camera's ended smooth timing's camera contact, and with fps.max then lowered to 60 its patches never
// counted as all out, so frame pacing stayed out with them. With these both run: smooth timing's goes on to the camera's.
// Where the game's call goes, without smooth timing's own in between.
uintptr_t call_target(uintptr_t at);
// The call at `at` from `from` to `to`: in the code or, while smooth timing's call is in, where that goes on to. Right
// whether smooth timing looked for the game's code before or after. False, nothing changed, if the call doesn't go to `from`.
bool swap_call(uintptr_t at, uintptr_t from, uintptr_t to);

} // namespace vanacore::smoothfps
