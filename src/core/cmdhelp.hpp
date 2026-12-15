#pragma once

#include <string_view>

// "/<command> help" (or "?") for VanaCore's own commands: every option and argument the command takes, listed in the chat
// log as /vana help lists /vana's. /vana and /ambient list their own (vana.lua, vana\zonelight.lua).
namespace vanacore::cmdhelp {

// Whether an addon is there for a command that's its own (/keybinds, /sendkey), or "vanacam" for VanaCam's install.
using Has = bool (*)(std::string_view addon);

// True if `line` is "/<command> help" for one of VanaCore's commands, switched on (Client > Commands): its list is printed.
// False for anything else, a command switched off, or one whose addon isn't loaded, which then go on as ever.
bool command(std::string_view line, Has has);

} // namespace vanacore::cmdhelp
