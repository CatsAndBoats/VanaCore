#include "cmdhelp.hpp"

#include <cctype>
#include <string>
#include <vector>

#include "chat.hpp"
#include "commands.hpp"

namespace vanacore::cmdhelp {
namespace {

// One line of a command's list: what follows the command, and what it does
struct Line {
    const char* args;
    const char* what;
};

// A command's list. `names`: the command and its other names, a space between. `addon`: an addon of VanaCore's that
// answers it, without which it isn't there to help with. `unless`: an addon that answers it in VanaCore's place, with its
// own help (VanaCam's /photo help). `doubled`: only as //name (Windower's //lua).
struct Entry {
    const char* names = nullptr;
    std::vector<Line> lines;
    const char* addon = nullptr;
    const char* unless = nullptr;
    bool doubled = false;
};

// Every command VanaCore answers (src/core/addons.cpp's vanacore_command, console.cpp, binds.cpp, aliases.cpp, chat_raw.h;
// vana.lua's OWN_COMMANDS) and its own addons'. A command added to VanaCore goes here too, and in data.lua's COMMANDS.
const std::vector<Entry>& entries()
{
    static const std::vector<Entry> kEntries = {
        {"screenshot",
         {{"", "save a screenshot, as Print Screen does"},
          {" hide", "save one without VanaCore's own windows and text"},
          {" show", "save one with them"},
          {" open", "open the screenshots folder"}}},
        {"copy", {{"", "copy what's typed in the chat line to the clipboard"}}},
        {"paste", {{"", "type the clipboard into the chat line"}}},
        {"cancel",
         {{" <status name or id>", "take an effect off you (/cancel invisible, /cancel 69)"},
          {"", "list the effects on you now, with their ids"}}},
        {"freecam photo",
         {{"", "turn the free camera on or off: W A S D fly, drag the mouse to look"},
          {" on|off", "turn it on or off"},
          {" float [on|off]", "the camera glides and turns with some lag"},
          {" window", "open or close the camera window: keyframes and sequences"},
          {" open|close", "open or close it"},
          {" key", "add a keyframe where the camera is"},
          {" play|stop|rewind", "play, stop or rewind the sequence"},
          {" seq <name or number>", "pick a sequence"},
          {" weather <name|off>", "show a weather on your screen only (alone: the names)"},
          {" time <hour|off>", "show an hour of the day on your screen only (/freecam time dusk)"}},
         nullptr,
         "vanacam"},
        {"freelook",
         {{"", "the camera turns without turning your character, or back"}, {" on|off", "turn it on or off"}}},
        {"fillmode",
         {{"", "switch the world between wireframe and solid"},
          {" solid|wireframe|point", "draw the world that way (DirectX 11 and 12; menus stay solid)"}}},
        {"exit", {{"", "close the game, as /shutdown does"}}},
        {"terminate", {{"", "end the game at once, without /shutdown"}}},
        {"execstr",
         {{" <commands>", "run the line as a script, its commands split at ;"},
          {" \"<commands>\" <args>", "the same, %1% in it the first word after the quotes"}}},
        {"wait sleep pause", {{" <seconds>", "in a script or a key bind, wait before the next command"}}},
        {"abtest",
         {{" <setting>=<a>,<b> [seconds] [rounds]", "flip a graphics setting between two values and compare their FPS"},
          {" stop", "end the test and put the setting back"},
          {"", "the test running, and how to start one"}}},
        {"camtrace", {{"", "write the camera's recent walls and lock to vanacore.log, for camera bug reports"}}},
        {"console",
         {{"", "open or close the console: what addons and plugins print, and their errors"},
          {" on|off", "open or close it"},
          {" <addon or plugin>", "show only its lines"},
          {" all", "show every line again"},
          {" clear", "empty it"},
          {" <command>", "run it as Windower does (/console send @all /sit), with that switched on in Client > Commands"}}},
        {"lua",
         {{" load|unload|reload <addon>", "as /addon load, unload and reload (l, u and r for short)"},
          {" list", "the addons loaded"}},
         nullptr,
         nullptr,
         true},
        {"hud",
         {{"", "open or close the HUD Manager"},
          {" <window>", "open it at that window's settings (/hud chat, /hud party)"},
          {" addons", "open it at the addons' windows"},
          {" <addon>", "open it at that addon's window"}}},
        {"debug", {{"", "open or close the Debug window: debug views, DLSS crash tests, frame recording"}}},
        {"gamepad gamepads",
         {{"", "open the VanaCore window at Client > Gamepads"},
          {" test", "open or close the Gamepad Test window"},
          {" record", "start or stop the Gamepad Test's recording"}}},
        {"addons",
         {{"", "open the VanaCore window at the Addons page"},
          {" preset <number or name> [on|off]", "switch an addon preset on or off; alone, open the Presets page"}}},
        {"plugins", {{"", "open the VanaCore window at the Plugins page"}}},
        {"pivot", {{"", "open the VanaCore window at the Pivot page: the DAT overlays and their order"}}},
        {"api apiexplorer",
         {{"", "show or hide the API Explorer (loaded the first time)"}, {" show|hide", "show it or hide it"}}},
        {"addon",
         {{" load <name> [vanacore|ashita|windower]", "load an addon; the last word picks which kind"},
          {" unload <name>", "unload it"},
          {" reload <name>", "unload it and load it again"},
          {" list", "the addons loaded"},
          {" unloadall", "unload every addon but VanaCore's own"},
          {" kill <name>", "unload it without letting it save or tidy up first"},
          {" exec <name> <lua>", "run a line of Lua inside that addon"},
          {" info <name>", "its version, author, memory and state"},
          {" link <name>", "open its homepage"},
          {" silent [0|1]", "no \"Loaded:\" line in the chat log as addons load"}}},
        {"plugin",
         {{" load <name> [ashita|windower]", "load a plugin; the last word picks which kind"},
          {" unload <name>", "unload it"},
          {" reload <name>", "unload it and load it again"},
          {" list", "the plugins loaded"}}},
        {"exec", {{" <script> [args]", "run scripts\\<script>.txt; %1% in it is the first argument"}}},
        {"bind",
         {{" <key> <command>", "run the command when the key is pressed (/bind ^f9 /vana toggle shadows)"},
          {" up <key> <command>", "run it when the key is let go"},
          {"", "list the keys bound"},
          {" ^ ! + @ #", "before the key: Ctrl, Alt, Shift, Windows, Menu (/bind !1 ...)"},
          {" $ %", "before the key: only with the chat line open ($) or closed (%)"}}},
        {"unbind", {{" <key>", "take the bind off that key, as /bind wrote it (/unbind ^f9)"}}},
        {"unbindall", {{"", "take every key bind off"}}},
        {"alias",
         {{" <name> <command>", "a name of your own for a command (/alias /ss /screenshot)"},
          {" add <name> <command>", "the same"},
          {" delete <name>", "take an alias off"},
          {" list", "the aliases"},
          {" clear", "take every alias off"}}},
        {"unalias", {{" <name>", "take an alias off (as /alias delete)"}}},
        {"raw", {{" <command>", "send the command to the game as it is, past every addon and plugin"}}},
        {"setkey",
         {{" <key>", "hold the key down in the game (Windower's names: enter, f1, numpadenter, lctrl ...)"},
          {" <key> up", "let it go"}}},
        {"keyboard_blockinput",
         {{" 1|0", "keep your keyboard from the game, or give it back; only /setkey's keys reach it"},
          {"", "switch it"}}},
        {"mouse_blockinput", {{" 1|0", "keep your mouse from the game, or give it back"}, {"", "switch it"}}},
        {"keybinds",
         {{"", "open or close the key binds window"}, {" new", "open it at a new bind"}, {" close", "close it"}},
         "keybinds"},
        {"loadscreen",
         {{"", "open the VanaCore window at the Loading Screen settings"},
          {" preview", "show the loading screen as a zone change would"},
          {" preview logout", "show a logout's fade to black"}},
         "loadscreen"},
        {"sendkey",
         {{" bind <from> <to> [block]", "hold a key while a button or key is held (/sendkey bind pad:rb f13); "
                                         "block keeps the button from the game"},
          {" learn <to> [block]", "the same, with the next button or key you press"},
          {" unbind <from>", "take a bind off"},
          {" list", "the binds"},
          {" clear", "take every bind off"},
          {" test <to>", "press the key for half a second"},
          {" names", "the names of the buttons and keys"}},
         "sendkey"},
        {"scale",
         {{"", "open or close the Actor Scale window"},
          {" <0.1-10>", "draw your target this many times its size"},
          {" up|down", "a step bigger or smaller"},
          {" reset", "your target back to its own size"},
          {" resetall", "everything back to its own size"},
          {" list", "what's scaled"}},
         "actorscale"},
    };
    return kEntries;
}

std::string lower(std::string_view text)
{
    std::string out(text);
    for (char& c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// The words of `line`, at most three (a third means it isn't "/name help")
std::vector<std::string> words(std::string_view line)
{
    std::vector<std::string> out;
    size_t at = 0;
    while (at < line.size() && out.size() < 3) {
        while (at < line.size() && std::isspace(static_cast<unsigned char>(line[at])))
            ++at;
        const size_t start = at;
        while (at < line.size() && !std::isspace(static_cast<unsigned char>(line[at])))
            ++at;
        if (at > start)
            out.emplace_back(line.substr(start, at - start));
    }
    return out;
}

// Whether `name` is one of `names` (a space between each)
bool named(const char* names, const std::string& name)
{
    std::string_view list(names);
    while (!list.empty()) {
        const size_t space = list.find(' ');
        if (list.substr(0, space) == name)
            return true;
        list = space == std::string_view::npos ? std::string_view() : list.substr(space + 1);
    }
    return false;
}

void print(const Entry& entry, const std::string& command)
{
    std::string text = chat::header() + command + " commands:";
    for (const Line& line : entry.lines)
        text += "\n  " + chat::colour(6, command + line.args) + " - " + line.what;
    text += "\n  " + chat::colour(6, command + " help") + " - this list";
    chat::write(chat::kDefaultMode, text, "VanaCore");
}

} // namespace

bool command(std::string_view line, Has has)
{
    const std::vector<std::string> parts = words(line);
    if (parts.size() != 2 || parts[0].size() < 2 || parts[0][0] != '/')
        return false;
    const std::string asked = lower(parts[1]);
    if (asked != "help" && asked != "?")
        return false;
    const bool doubled = parts[0].starts_with("//");
    std::string name = lower(parts[0]);
    name.erase(0, name.find_first_not_of('/'));
    if (name.empty() || !commands::on(parts[0]))
        return false;
    for (const Entry& entry : entries()) {
        if (!named(entry.names, name) || (entry.doubled && !doubled))
            continue;
        if ((entry.addon != nullptr && (has == nullptr || !has(entry.addon))) ||
            (entry.unless != nullptr && has != nullptr && has(entry.unless)))
            return false;
        print(entry, (entry.doubled ? "//" : "/") + name);
        return true;
    }
    return false;
}

} // namespace vanacore::cmdhelp
