#include "aliases.hpp"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <mutex>
#include <string>
#include <vector>

#include "binds.hpp"
#include "chat.hpp"
#include "commands.hpp"
#include "log.hpp"

namespace vanacore::aliases {
namespace {

struct Alias {
    std::string trigger; // as given (for listing)
    std::string key;     // lower case, without its slashes, for matching
    int slashes = 0;     // its leading slashes: 0, 1 or 2 (two or more)
    std::string command;
    bool console = false; // the command is in Windower's console form (console_form)
};

// How many aliases one line goes through at most (each alias once: one that leads back to itself stops there)
constexpr size_t kMaxDepth = 8;
// How many lines it becomes at most (aliases of several commands that are aliases of several more)
constexpr size_t kMaxLines = 64;

std::mutex g_lock;
std::vector<Alias> g_aliases; // in the order they were added
bool g_silent = true;         // aliases.silent
bool g_double = true;         // [client] doubleslash: //x and /x are triggers of their own
bool g_logged_double = false;

std::string lower(std::string_view text)
{
    std::string out(text);
    for (char& c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// An alias's key: its trigger without the leading slashes, lower case. /dt, //dt and dt are the one alias, and a
// line's first word is looked up the same way, so an alias added as "dt" runs when /dt is typed (Ashita's own help
// says "/alias <trigger> <command>", and a trigger given without its slash used to be listed but never run).
std::string key_of(std::string_view trigger)
{
    size_t at = 0;
    while (at < trigger.size() && trigger[at] == '/')
        ++at;
    return lower(trigger.substr(at));
}

int slashes_of(std::string_view word)
{
    return word.starts_with("//") ? 2 : word.starts_with('/') ? 1 : 0;
}

// Whether `word` (a line's first word, or a word of an alias's command) is `alias`'s trigger. With [client] doubleslash
// on, a trigger's slashes count, as in Windower and Ashita, where //dismount is the console's (an alias) and /dismount the
// game's: /alias //dismount /dismount makes //dismount run the game's /dismount, and /dismount stays the game's. A trigger
// given without a slash answers either. Off, /dt, //dt and dt are the one alias.
bool triggers(std::string_view word, const Alias& alias)
{
    if (key_of(word) != alias.key)
        return false;
    return !g_double || alias.slashes == 0 || alias.slashes == slashes_of(word);
}

// Whether adding or deleting `given` takes `other` off: the same trigger. One given without a slash answers /x and //x, so
// it takes both.
bool takes(const Alias& given, const Alias& other)
{
    return given.key == other.key && (!g_double || given.slashes == 0 || given.slashes == other.slashes);
}

// Whether `word` (a line's first word, or a trigger) is a command VanaCore takes itself that Ashita takes before it looks at
// its aliases. Ashita.dll's command handler tries its own table first (/bind, /unbind, /alias, /exec, /execstr, /wait...),
// and only a line none of them took is looked up as an alias, its plugins' commands (/addon is the Addons plugin's) before
// both. So an alias of such a name never runs there, and must not here: with /alias /bind /ma "Bind" <t> (a spell's name
// as a command), every "/bind F9 /mnk evatoggle" a LuAshitacast profile or statustimers ran went to the game as
// /ma "Bind" <t> F9 /mnk evatoggle, "A command error occurred", and no key was bound (issue 86). One switched off in
// Client > Commands is left to the alias, as it is to the addons.
bool own_command(std::string_view word)
{
    static constexpr std::string_view kOwn[] = {"bind",  "unbind", "alias", "exec", "execstr",   "wait",     "sleep",
                                                "pause", "copy",   "paste", "exit", "terminate", "fillmode", "addon"};
    const std::string key = key_of(word);
    return std::find(std::begin(kOwn), std::end(kOwn), key) != std::end(kOwn) && commands::on("/" + key);
}

void say(const std::string& text)
{
    chat::write(chat::kDefaultMode, chat::header() + text, "VanaCore");
}

void say_error(const std::string& text)
{
    say(chat::colour(chat::kError, text));
}

// The next word of `line` from `at` (spaces between), moving `at` past it
std::string next_word(std::string_view line, size_t& at)
{
    while (at < line.size() && (line[at] == ' ' || line[at] == '\t'))
        ++at;
    const size_t start = at;
    while (at < line.size() && line[at] != ' ' && line[at] != '\t')
        ++at;
    return std::string(line.substr(start, at - start));
}

// Whether an alias's command is Windower's: a console command, as every alias's is there (Hook.dll 0x10045C30 hands it,
// what was typed after it at its end, to its console again), so "input /attack" runs /attack and "sage queue" is Sage's.
// So is one added with Windower's own alias (//alias, which an addon's send_command, a script's "alias ..." and /console
// come as), and any that starts with input, which only Windower has. Another of /alias's that doesn't start with / is
// text to say, as on Ashita (/alias /brb be right back).
bool console_form(std::string_view command, bool windower)
{
    if (command.starts_with('@')) // (Windower's "at once": @input /ma ...)
        command.remove_prefix(1);
    return windower || lower(command.substr(0, 6)) == "input ";
}

std::string rest(std::string_view line, size_t at)
{
    while (at < line.size() && (line[at] == ' ' || line[at] == '\t'))
        ++at;
    size_t end = line.size();
    while (end > at && (line[end - 1] == ' ' || line[end - 1] == '\t' || line[end - 1] == '\r'))
        --end;
    return std::string(line.substr(at, end - at));
}

void list()
{
    const std::lock_guard lock(g_lock);
    if (g_aliases.empty()) {
        say("No aliases (/alias <trigger> <command>)");
        return;
    }
    say("Aliases:");
    for (const Alias& alias : g_aliases)
        say("  " + alias.trigger + ": " + alias.command);
}

// `windower`: added with Windower's alias (console_form)
void add(std::string_view line, size_t at, bool windower)
{
    Alias alias;
    alias.trigger = next_word(line, at);
    alias.command = rest(line, at);
    alias.console = console_form(alias.command, windower);
    if (alias.trigger.empty() || alias.command.empty()) {
        say_error("/alias " + (alias.trigger.empty() ? std::string("add") : alias.trigger) +
                  ": no command (/alias <trigger> <command>)");
        return;
    }
    alias.key = key_of(alias.trigger);
    alias.slashes = slashes_of(alias.trigger);
    if (alias.key.empty()) {
        say_error("/alias " + alias.trigger + ": no trigger (/alias <trigger> <command>)");
        return;
    }
    {
        const std::lock_guard lock(g_lock);
        std::erase_if(g_aliases, [&](const Alias& other) { return takes(alias, other); });
        g_aliases.push_back(alias);
    }
    log::write(L"Aliases: %hs runs \"%hs\"%hs", alias.trigger.c_str(), alias.command.c_str(),
               own_command(alias.trigger) ? " (never: that's a command of VanaCore's own, which comes first, as Ashita's does)" : "");
    if (!g_silent)
        say("Alias " + alias.trigger + " runs " + alias.command);
}

void remove(std::string_view line, size_t at)
{
    const std::string trigger = next_word(line, at);
    if (trigger.empty()) {
        say_error("/alias delete <trigger>");
        return;
    }
    Alias which;
    which.key = key_of(trigger);
    which.slashes = slashes_of(trigger);
    size_t removed = 0;
    {
        // that trigger (both, given without a slash), else (added with other slashes than these) every alias of its name
        const std::lock_guard lock(g_lock);
        removed = std::erase_if(g_aliases, [&](const Alias& other) { return takes(which, other); });
        if (removed == 0)
            removed = std::erase_if(g_aliases, [&](const Alias& other) { return other.key == which.key; });
    }
    log::write(L"Aliases: %hs %hs", trigger.c_str(), removed != 0 ? "removed" : "wasn't one");
    if (!g_silent)
        say(removed != 0 ? "Removed the alias " + trigger : trigger + " isn't an alias");
}

// The alias a line's first word is, or null; `at` after that word. A command's line only: an alias is a command's name,
// so plain chat ("dt incoming") is never expanded. Of two that answer it (x, then //x) the one added last. //x with no
// alias of its own runs /x's (a Windower bind's or console line, //x, for an alias imported or added as /x).
const Alias* alias_of(std::string_view line, size_t& at)
{
    const std::string word = next_word(line, at);
    if (word.empty() || word[0] != '/' || own_command(word))
        return nullptr;
    const auto find = [](const std::string& trigger) {
        return std::find_if(g_aliases.rbegin(), g_aliases.rend(), [&](const Alias& each) { return triggers(trigger, each); });
    };
    auto alias = find(word);
    if (alias == g_aliases.rend() && g_double && slashes_of(word) == 2)
        alias = find(word.substr(1));
    return alias != g_aliases.rend() ? &*alias : nullptr;
}

// An alias's command as the lines it runs: itself, or several split at each ;. One in Windower's console form is made the
// line it stands for, one command or several. A single one was run as it was written: with alias attack input /attack, the
// game's own Attack (its menu runs "/attack 17846286", the enemy's id, through the same command line) said "input /attack
// 17846286" in chat and nobody attacked.
std::vector<std::string> lines_of(const Alias& alias)
{
    if (!alias.console && alias.command.find(';') == std::string::npos)
        return {alias.command};
    std::vector<std::string> lines = binds::script_lines(alias.command);
    if (lines.empty())
        lines.push_back(alias.command);
    return lines;
}

// `line` as the lines it runs, put at the end of `out`: aliases in `used` (those it came from) aren't expanded again
void expand_line(const std::string& line, std::vector<const Alias*>& used, std::vector<std::string>& out)
{
    if (out.size() >= kMaxLines)
        return;
    size_t at = 0;
    const Alias* alias = alias_of(line, at);
    if (alias == nullptr || used.size() >= kMaxDepth || std::find(used.begin(), used.end(), alias) != used.end()) {
        out.push_back(line);
        return;
    }
    std::vector<std::string> lines = lines_of(*alias);
    lines.back() += line.substr(at);
    used.push_back(alias);
    for (const std::string& each : lines)
        expand_line(each, used, out);
    used.pop_back();
}

// Whether the line's first word starts with one slash (/dismount, not //dismount: Windower's form, always an alias's)
bool one_slash(std::string_view line)
{
    size_t at = 0;
    const std::string word = next_word(line, at);
    return word.size() > 1 && word[0] == '/' && word[1] != '/';
}

// Whether `alias`'s command, its aliases expanded, runs the alias's own trigger again: one of its words is /<trigger>
// (/alias /dismount /all /dismount, through /alias /all /send @all: /send @all /dismount)
bool runs_itself(const Alias& alias)
{
    std::vector<const Alias*> used{&alias};
    std::vector<std::string> lines;
    for (const std::string& each : lines_of(alias))
        expand_line(each, used, lines);
    for (const std::string& each : lines)
        for (size_t at = 0; at < each.size();) {
            const std::string word = next_word(each, at);
            if (word.size() > 1 && word[0] == '/' && triggers(word, alias))
                return true;
        }
    return false;
}

void clear()
{
    {
        const std::lock_guard lock(g_lock);
        g_aliases.clear();
    }
    log::write(L"Aliases: cleared");
    if (!g_silent)
        say("Cleared every alias");
}

} // namespace

void install(const wchar_t* ini)
{
    g_silent = GetPrivateProfileIntW(L"input", L"aliases.silent", 1, ini) != 0;
    log::write(L"Aliases: aliases.silent=%d", g_silent ? 1 : 0);
    reload(ini);
}

void reload(const wchar_t* ini)
{
    const bool on = GetPrivateProfileIntW(L"client", L"doubleslash", 1, ini) != 0;
    const std::lock_guard lock(g_lock);
    if (on == g_double && g_logged_double)
        return;
    g_double = on;
    g_logged_double = true;
    log::write(L"Aliases: doubleslash=%d (%ls)", on ? 1 : 0, on ? L"//x and /x are triggers of their own" : L"/x, //x and x are one");
}

bool command(std::string_view line)
{
    size_t at = 0;
    const std::string name = lower(next_word(line, at));
    // Windower's console takes an alias off with unalias <trigger> (Sage runs it as it unloads)
    if (name == "/unalias" || name == "//unalias") {
        remove(line, at);
        return true;
    }
    if (name != "/alias" && name != "//alias")
        return false;
    size_t after = at;
    const std::string sub = lower(next_word(line, after));
    if (sub.empty())
        say_error("/alias add <trigger> <command>, /alias <trigger> <command>, /alias delete <trigger>, /alias clear, /alias list");
    else if (sub == "add")
        add(line, after, name == "//alias");
    else if (sub == "del" || sub == "delete" || sub == "remove" || sub == "rem")
        remove(line, after);
    else if (sub == "clear")
        clear();
    else if (sub == "list")
        list();
    else
        add(line, at, name == "//alias");
    return true;
}

bool expand(std::string_view line, std::vector<std::string>& out, bool from_addon)
{
    const std::lock_guard lock(g_lock);
    out.clear();
    size_t at = 0;
    const Alias* alias = g_aliases.empty() ? nullptr : alias_of(line, at);
    if (alias == nullptr)
        return false;
    if (from_addon && one_slash(line) && runs_itself(*alias)) {
        static std::vector<std::string> logged;
        if (std::find(logged.begin(), logged.end(), alias->key) == logged.end() && logged.size() < 32) {
            logged.push_back(alias->key);
            log::write(L"Aliases: %hs from an addon or plugin goes to the game, not the alias again (its command \"%hs\" "
                       L"runs it; logged once)", alias->trigger.c_str(), alias->command.c_str());
        }
        return false;
    }
    std::vector<const Alias*> used;
    expand_line(std::string(line), used, out);
    if (out.size() > 1)
        for (std::string& each : out)
            if (at = 0; alias_of(each, at) != nullptr)
                each.insert(0, 1, kExpanded);
    return true;
}

bool silent()
{
    return g_silent;
}

void set_silent(bool silent)
{
    g_silent = silent;
}

} // namespace vanacore::aliases
