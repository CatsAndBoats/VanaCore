#pragma once

#include <string>
#include <string_view>
#include <vector>

// Ashita's aliases (/alias): a word that stands for a command. A line whose first word is an alias's trigger runs the
// alias's command instead, with the rest of the line after it: with /alias /rdm /lac fwd, "/rdm dt" runs "/lac fwd dt".
// LuAshitacast profiles make their toggles this way (/alias /dt /lac fwd dt). Typed lines, macros, binds, scripts and
// addons' commands are all expanded, before VanaCore, plugins, addons or the game see them, but for a line that is one of
// the commands Ashita takes itself before its aliases (/bind, /alias, /exec...: own_command), which is never an alias's.
// A command can be several,
// split at each ; as a bind's are (/alias /x /echo a; /wait 3; /echo b), as Windower's aliases can. One added with
// Windower's alias (//alias, an addon's send_command, a script's "alias attack input /attack") has its command in
// Windower's console form: input /attack runs /attack, sage queue is //sage queue. With [client]
// doubleslash on (the default; /vana > Client > Developer > Allow // commands), a trigger's slashes are part of it, as in
// Windower and Ashita: /alias //dismount /dismount runs for //dismount only, and its /dismount is the game's. A trigger
// added without a slash (dt) answers /dt and //dt, and //dt with no alias of its own runs /dt's. Off, /dt, //dt and dt
// are the one alias, and "/dt" runs it whichever way it was added.
namespace vanacore::aliases {

// [input] aliases.silent (1 by default, as Ashita's [ashita.misc] aliases.silent): /alias doesn't say what it did in the
// chat log (/alias list always lists; mistakes are always said). Then reload's.
void install(const wchar_t* ini);

// [client] doubleslash (1 by default), read again while the game runs
void reload(const wchar_t* ini);

// /alias and //alias: true if `line` is one of them (done).
//   /alias add <trigger> <command>   adds an alias (one with the same trigger is replaced)
//   /alias <trigger> <command>       the same
//   /alias (del | delete) <trigger>  takes an alias off (remove and rem too)
//   /alias clear                     takes every alias off
//   /alias list                      lists them
//   /unalias <trigger>               takes an alias off (Windower's console command)
bool command(std::string_view line);

// `line` with its first word put in place of an alias's command (an alias's command that starts with another alias is
// expanded too, but no alias twice): true if it was one, `out` the lines to run instead, in order (what followed the
// trigger is after the last). Triggers match whole words, in any case, their slashes as above; only a line that
// starts with / is looked at, so plain chat is left alone. Of several lines, one that still starts with an alias (one that
// leads back to itself) starts with kExpanded: it's to run as it is, without the mark, or it would never end.
//
// `from_addon`: the line is one an addon or plugin hands the game (chat::kFromAddon). Then a /<trigger> line (one slash) of
// an alias whose command runs that same trigger again isn't expanded: it's the game's command, which the alias's own
// command sent on. /alias /dismount /all /dismount (Windower's alias dismount all /dismount) makes /dismount
// /send @all /dismount, and Send's input /dismount, here and on every character it reaches, is the game's /dismount, not
// the alias again (which sent it round for ever, and nobody got off their mount). Typed, a macro's, the Mounts menu's or a
// bind's /dismount still runs the alias; //dismount always does.
constexpr char kExpanded = '\x01';
bool expand(std::string_view line, std::vector<std::string>& out, bool from_addon = false);

// IChatManager's GetSilentAliases / SetSilentAliases
bool silent();
void set_silent(bool silent);

} // namespace vanacore::aliases
