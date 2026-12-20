#pragma once

struct lua_State;

// [discord]: Discord Rich Presence, the character, its jobs and its zone on the player's Discord profile (from XI on
// Anything, rubymatrix/xi-on-anything, host/discord.c). No SDK: the Discord app listens on \\.\pipe\discord-ipc-0 to 9
// for frames of a u32 opcode, a u32 length and JSON. Opcode 0 is the handshake ({"v":1,"client_id":...}), 1 a command
// (SET_ACTIVITY here) or Discord's answer, 2 a close. A thread of its own talks to Discord, so the game's thread never
// waits on the pipe: it looks for Discord every 15 s, and sends an activity only when it changes, at most every 5 s
// (Discord takes about 5 in 20 s). With several games on this PC only one sends an activity, the others none: the
// Main's ([characters] main) while it's logged in, else another character's (the game that came first), else a game
// at the character select. The Main logging back in takes it back.
namespace vanacore::discord {

// `ini` (vanacore.ini): [discord] enabled, title, line1, line1.second, line2, line2.second, text, app and app.id, read
// now, and again by reload whenever vanacore.ini changes. enabled is on by default; 0 clears the activity and lets go of
// Discord. title, line1 and line2 are the activity's three lines, each a piece (none, name, jobs, jobs.short, zone, party,
// server, or text: the player's own), the lines two side by side. app picks the Discord application the
// profile shows as the game: vanacore (VanaCore's, with its logo, named "VanaCore - FFXI"), catseyexi (CatsEyeXI's) or
// custom (app.id's); without it, VanaCore's for PlayOnline as installed (client::retail), else CatsEyeXI's. Another
// application picked clears the activity and connects again as it.
void install(const wchar_t* ini);
void reload(const wchar_t* ini);

// Once a frame on the game's thread: every 2 s while Discord is connected, the character, its jobs and its zone handed
// to the thread (every 15 s while it isn't, only who is logged in, for the start time). Nothing with enabled=0.
void on_frame();

// vana.discord (the table on the stack is vana): preview() -> { title, line1, line2 = what the profile shows now, each nil
// for none (title for an application whose name isn't known: app=custom), app = 'vanacore', 'catseyexi' or 'custom',
// start = what the time counts from (Unix seconds), state = 'off' (enabled=0), 'searching' (Discord isn't there), 'shown'
// or 'other' (another game on this PC has the profile) }. The game's thread.
void add_lua(lua_State* L);

} // namespace vanacore::discord
