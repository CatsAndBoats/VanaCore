// Ashita's "/raw <command>", and aliases (chat.cpp): chat.cpp includes this inside its anonymous namespace, after g_parse and
// g_commands and before parse_input; it is no file of its own.

// A line for the game itself. "/macro set <n>" and "/macro book <n>" bring up another macro page: the number key still held
// from the macro that says so isn't a press of the new page's macro.
int to_game(const char* line, int mode)
{
    const char* at = line;
    while (at != nullptr && (*at == ' ' || *at == '\t'))
        ++at;
    if (at != nullptr && _strnicmp(at, "/macro ", 7) == 0)
        input::hide_held_numbers();
    return g_parse(line, mode);
}

// Ashita's "/raw <command>": the command goes to the game as it is, past every plugin and addon (Shorthand sends
// "/raw /ma "Cure IV" <stpc>" for a macro's /ma). The game has no /raw of its own: its command lookup fails on it, so
// sub-target tags never open their cursor. Returns the command after "/raw ", or null when the line isn't one.
const char* raw_command(const char* line)
{
    if (line == nullptr)
        return nullptr;
    while (*line == ' ' || *line == '\t')
        ++line;
    constexpr char kRaw[] = "/raw";
    constexpr size_t kLength = sizeof kRaw - 1;
    if (_strnicmp(line, kRaw, kLength) != 0 || (line[kLength] != ' ' && line[kLength] != '\t'))
        return nullptr;
    line += kLength;
    while (*line == ' ' || *line == '\t')
        ++line;
    // "/raw help" is VanaCore's list of /raw's options (cmdhelp.cpp), not "help" sent to the game
    size_t length = std::strlen(line);
    while (length > 0 && (line[length - 1] == ' ' || line[length - 1] == '\t'))
        --length;
    if ((length == 4 && _strnicmp(line, "help", 4) == 0) || (length == 1 && *line == '?'))
        return nullptr;
    return *line != '\0' ? line : nullptr;
}

// A line the command handler took. A plugin that takes a game line only to send it on changed queues its copy as
// "/raw <line>", typed, for the next frame (Shorthand's QueueCommand(1, "/raw /ma \"Cure\" <stpc>") for a macro's /ma,
// /ws, /ja, /item, /ra, /attack, /target). For a macro's line (mode 2) or a sub-target pick (3-7) that copy is wrong
// twice over: the macro doesn't wait at its <st> line, since the cursor only opens a frame later, and a typed <stpc>
// while a cursor is up prints "You cannot perform that action on the selected sub-target." where a macro's is ignored
// (RogueBren, 2026-11-18). So the one typed /raw line queued while the handler had such a line runs now, in its place
// and mode. Anything else (no copy, more than one line queued, a typed line) stays as queued.
int handled_line(size_t queued_before, int mode)
{
    const int kind = mode & 0xFF;
    if (kind < 2 || kind > 7 || g_commands.size() != queued_before + 1 || (g_commands.back().first & ~kFromAddon) != 1 ||
        raw_command(g_commands.back().second.c_str()) == nullptr)
        return 0;
    const std::string copy = std::move(g_commands.back().second);
    g_commands.pop_back();
    static bool logged = false;
    if (!logged) {
        logged = true;
        log::write(L"Chat: a plugin's /raw copy of a macro or sub-target line runs in its place, mode %d (logged once)", kind);
    }
    return to_game(raw_command(copy.c_str()), mode);
}

// A line that's an alias (/alias): `line` is then the command in its place, kept in `expanded`. One of several commands
// (/alias /x /echo a; /wait 3; /echo b) is run as a bind is, from the next frame on: true, there's nothing left to do here.
bool expand_alias(const char*& line, std::string& expanded)
{
    if (*line == aliases::kExpanded) {
        ++line;
        return false;
    }
    std::vector<std::string> lines;
    if (!aliases::expand(line, lines, g_from_addon))
        return false;
    if (lines.size() > 1) {
        addons::run_commands(lines);
        return true;
    }
    expanded = std::move(lines.front());
    line = expanded.c_str();
    return false;
}

// Windower's "/console <command>" (console::windower_line): `line` is then "//<command>", kept in `expanded`, in the same
// place (a macro's next line comes after it) and typed or injected as it was. Its first word can be an alias, as Windower's
// aliases are console commands. True when there's nothing left to do here (several commands, run as a bind's are, or none).
bool console_line(const char*& line, std::string& expanded)
{
    std::vector<std::string> lines;
    if (!console::windower_line(line, lines))
        return false;
    if (lines.size() != 1) {
        addons::run_commands(lines, !g_injecting);
        return true;
    }
    const std::string command = std::move(lines.front());
    line = command.c_str();
    if (expand_alias(line, expanded))
        return true;
    if (line == command.c_str()) {
        expanded = command;
        line = expanded.c_str();
    }
    return false;
}
