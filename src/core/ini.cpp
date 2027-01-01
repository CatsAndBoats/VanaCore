#include "ini.hpp"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cwchar>
#include <mutex>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <vanacore/files.hpp>
#include <vanacore/settings_file.hpp>

namespace vanacore::ini {
namespace {

using files::exists;
using settings_file::Encoding;

std::mutex g_mutex; // one write at a time (the game's thread, and the /vana window's)

// The session copy (bind): what the game reads, and the settings file it was taken from (`g_plain`: written plain)
std::wstring g_copy, g_file;
bool g_plain = false;

// The keys held in the copy (hold): lowered "section\nkey" -> the section and key as given
std::unordered_map<std::wstring, std::pair<std::wstring, std::wstring>> g_held;

std::wstring lowered(std::wstring path)
{
    for (wchar_t& c : path) {
        if (c == L'/')
            c = L'\\';
        else if (c >= L'A' && c <= L'Z')
            c = c - L'A' + L'a';
    }
    return path;
}

template <class Char>
using Text = std::basic_string<Char>;

// A line of the file: its text, and what ended it ("\r\n", "\n", or nothing for a last line without)
template <class Char>
struct Line {
    Text<Char> text;
    Text<Char> end;
};

template <class Char>
std::vector<Line<Char>> split(const Text<Char>& all)
{
    std::vector<Line<Char>> lines;
    for (size_t at = 0; at < all.size();) {
        Line<Char> line;
        const size_t newline = all.find(Char('\n'), at);
        if (newline == Text<Char>::npos) {
            line.text = all.substr(at);
            at = all.size();
        } else {
            size_t stop = newline;
            if (stop > at && all[stop - 1] == Char('\r'))
                --stop;
            line.text = all.substr(at, stop - at);
            line.end = all.substr(stop, newline + 1 - stop);
            at = newline + 1;
        }
        lines.push_back(std::move(line));
    }
    return lines;
}

template <class Char>
bool blank(Char c)
{
    return c == Char(' ') || c == Char('\t');
}

// Section and key names are compared as Windows' profile functions compare them: without case (they're
// ASCII in vanacore.ini)
template <class Char>
bool same(const Text<Char>& text, size_t from, size_t to, const std::wstring& name)
{
    if (to - from != name.size())
        return false;
    for (size_t i = 0; i < name.size(); ++i) {
        const wchar_t a = static_cast<wchar_t>(static_cast<std::make_unsigned_t<Char>>(text[from + i]));
        const wchar_t b = name[i];
        if ((a >= L'A' && a <= L'Z' ? a - L'A' + L'a' : a) != (b >= L'A' && b <= L'Z' ? b - L'A' + L'a' : b))
            return false;
    }
    return true;
}

// "[name]" (spaces allowed around): true, and where the name is
template <class Char>
bool header(const Text<Char>& text, size_t& from, size_t& to)
{
    size_t at = 0;
    while (at < text.size() && blank(text[at]))
        ++at;
    if (at >= text.size() || text[at] != Char('['))
        return false;
    const size_t close = text.find(Char(']'), at + 1);
    if (close == Text<Char>::npos)
        return false;
    from = at + 1, to = close;
    while (from < to && blank(text[from]))
        ++from;
    while (to > from && blank(text[to - 1]))
        --to;
    return true;
}

// A "key=value" line, or a commented one (";key=value"): where the key is, and where its value starts
// (after the = and the spaces after it) and ends (before a "; comment" after it, and the spaces before
// that). `semicolon` is where a commented line's ; is.
template <class Char>
struct Entry {
    bool commented = false;
    size_t semicolon = 0, key_from = 0, key_to = 0, value_from = 0, value_to = 0;
};

template <class Char>
bool entry(const Text<Char>& text, Entry<Char>& out)
{
    size_t at = 0;
    while (at < text.size() && blank(text[at]))
        ++at;
    out.commented = at < text.size() && text[at] == Char(';');
    if (out.commented) {
        out.semicolon = at++;
        while (at < text.size() && blank(text[at]))
            ++at;
    }
    const size_t equals = text.find(Char('='), at);
    if (at >= text.size() || text[at] == Char('[') || text[at] == Char(';') || equals == Text<Char>::npos)
        return false;
    out.key_from = at, out.key_to = equals;
    while (out.key_to > out.key_from && blank(text[out.key_to - 1]))
        --out.key_to;
    if (out.key_to == out.key_from)
        return false;
    out.value_from = equals + 1;
    while (out.value_from < text.size() && blank(text[out.value_from]))
        ++out.value_from;
    out.value_to = text.size();
    for (size_t i = out.value_from; i < text.size(); ++i) {
        if (text[i] == Char(';') && i > out.value_from && blank(text[i - 1])) {
            out.value_to = i;
            break;
        }
    }
    while (out.value_to > out.value_from && blank(text[out.value_to - 1]))
        --out.value_to;
    return true;
}

// Text as the file's lines have it: a UTF-16 file's are wchar_t, any other's its bytes (UTF-8 with its byte order mark, else
// the ANSI code page, as WritePrivateProfileStringW writes one)
template <class Char>
Text<Char> encode(const std::wstring& text, Encoding encoding)
{
    if constexpr (std::is_same_v<Char, wchar_t>)
        return text;
    else
        return settings_file::encode(text, encoding);
}

// A plain file's lines without their comments: every comment line out, and a "; comment" after a value. Whether it had any
template <class Char>
bool strip_comments(std::vector<Line<Char>>& lines)
{
    bool cleaned = false;
    std::vector<Line<Char>> kept;
    for (Line<Char>& line : lines) {
        size_t at = 0;
        while (at < line.text.size() && blank(line.text[at]))
            ++at;
        if (at < line.text.size() && line.text[at] == Char(';')) {
            cleaned = true;
            continue;
        }
        size_t from = 0, to = 0;
        Entry<Char> e{};
        if (!header(line.text, from, to) && entry(line.text, e)) {
            const Text<Char> bare = line.text.substr(e.key_from, e.key_to - e.key_from) + Char('=') +
                                    line.text.substr(e.value_from, e.value_to - e.value_from);
            if (bare != line.text) {
                line.text = bare;
                cleaned = true;
            }
        }
        kept.push_back(std::move(line));
    }
    lines = std::move(kept);
    return cleaned;
}

// Where a section is (the first of that name, as Windows reads it: its header's line, and the line after its last) and
// what it has of a key: its first line, and its first commented one. What isn't there is the number of lines
template <class Char>
struct Place {
    size_t start = 0, end = 0;
    size_t active = 0, commented = 0;
    size_t last_key = 0; // the section's last key's line, or its header's
    Entry<Char> active_entry{}, commented_entry{};
};

template <class Char>
Place<Char> find_key(const std::vector<Line<Char>>& lines, const std::wstring& section, const std::wstring& key)
{
    const size_t none = lines.size();
    Place<Char> at;
    at.start = at.end = at.active = at.commented = none;
    for (size_t i = 0; i < none; ++i) {
        size_t from = 0, to = 0;
        if (!header(lines[i].text, from, to))
            continue;
        if (at.start != none) {
            at.end = i;
            break;
        }
        if (same(lines[i].text, from, to, section))
            at.start = i;
    }
    at.last_key = at.start;
    for (size_t i = at.start + 1; i < at.end; ++i) {
        Entry<Char> e{};
        if (!entry(lines[i].text, e))
            continue;
        if (!e.commented)
            at.last_key = i;
        if (!same(lines[i].text, e.key_from, e.key_to, key))
            continue;
        if (!e.commented && at.active == none)
            at.active = i, at.active_entry = e;
        else if (e.commented && at.commented == none)
            at.commented = i, at.commented_entry = e;
    }
    return at;
}

// A key taken out, every copy of it (Windows would read the next): its lines gone from a plain file, else commented out
// where they are. False when it isn't there
template <class Char>
bool remove_key(std::vector<Line<Char>>& lines, const Place<Char>& at, const std::wstring& key, bool plain)
{
    if (at.active == lines.size())
        return false;
    for (size_t i = at.end; i-- > at.active;) {
        Entry<Char> e{};
        if (!entry(lines[i].text, e) || e.commented || !same(lines[i].text, e.key_from, e.key_to, key))
            continue;
        if (plain)
            lines.erase(lines.begin() + static_cast<std::ptrdiff_t>(i));
        else
            lines[i].text.insert(e.key_from, 1, Char(';'));
    }
    return true;
}

// One key set in `lines`; false when it's as asked already
template <class Char>
bool set_key(std::vector<Line<Char>>& lines, const Change& change, const Text<Char>& newline, bool plain, Encoding encoding)
{
    const Place<Char> at = find_key(lines, change.section, change.key);
    if (change.gone)
        return remove_key(lines, at, change.key, plain);
    const Text<Char> wanted = encode<Char>(change.value, encoding);
    const Text<Char> key_line = encode<Char>(change.key + L"=" + change.value, encoding);
    if (at.start == lines.size()) { // no such section: a new one at the end
        if (!lines.empty() && lines.back().end.empty())
            lines.back().end = newline;
        if (!lines.empty() && !lines.back().text.empty())
            lines.push_back({Text<Char>(), newline});
        lines.push_back({encode<Char>(L"[" + change.section + L"]", encoding), newline});
        lines.push_back({key_line, newline});
        return true;
    }
    if (at.active != lines.size()) {
        const Entry<Char>& e = at.active_entry;
        Text<Char>& text = lines[at.active].text;
        if (text.substr(e.value_from, e.value_to - e.value_from) == wanted)
            return false;
        text = text.substr(0, e.value_from) + wanted + text.substr(e.value_to);
        return true;
    }
    if (at.commented != lines.size()) { // the commented line made the key's, its comment after the value kept
        const Entry<Char>& e = at.commented_entry;
        Text<Char>& text = lines[at.commented].text;
        text = text.substr(0, e.semicolon) + text.substr(e.key_from, e.value_from - e.key_from) + wanted + text.substr(e.value_to);
        return true;
    }
    // after the section's last key
    if (lines[at.last_key].end.empty())
        lines[at.last_key].end = newline;
    lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(at.last_key) + 1, Line<Char>{key_line, newline});
    return true;
}

// The file's text with the keys set (see set), in one reading of its lines however many they are; false when there's
// nothing to change. `plain` (VanaCore's own files): no comments at all (every comment line, and a "; comment" after a
// value, goes as the file is written), a key's line is key=value, one that's gone has its line taken out.
template <class Char>
bool edit(Text<Char>& all, const std::vector<Change>& changes, bool plain, Encoding encoding)
{
    std::vector<Line<Char>> lines = split(all);
    Text<Char> newline;
    for (const Line<Char>& line : lines)
        if (!line.end.empty()) {
            newline = line.end;
            break;
        }
    if (newline.empty())
        newline = encode<Char>(L"\r\n", encoding);
    bool changed = plain && strip_comments(lines);
    for (const Change& change : changes)
        changed = set_key(lines, change, newline, plain, encoding) || changed;
    if (!changed)
        return false;
    all.clear();
    for (const Line<Char>& line : lines)
        all += line.text + line.end;
    return true;
}

// The file's bytes, none for one that isn't there: 0, or why not
DWORD read_file(const std::wstring& path, std::string& bytes)
{
    const DWORD error = settings_file::read(path, bytes);
    return error == ERROR_FILE_NOT_FOUND ? 0 : error;
}

// How a file is written. durable: on the disk before it's done. wait: for another program to be done with it, and with its
// lock; else one go and no sleep, for what's tried again later (the save during play, on the game's own frame)
struct How {
    bool durable = true, wait = true;
};

// The new contents whole, or written over the old where another program has the file open; not where the new ones couldn't be
// written (a full disk): the old would be left half written over. 0, or why not.
// The session copy isn't durable (a file of the session's own, gone when the game ends): the flush and ReplaceFile were some
// 32 of the 41 ms each change took, and a /vana slider dragged changes it every frame.
DWORD replace_file(const std::wstring& path, const std::string& bytes, How how)
{
    bool full = false;
    const DWORD error = settings_file::replace(path, bytes, L".writing", how.durable, full);
    return error == 0 || full ? error : settings_file::overwrite(path, bytes, how.durable, how.wait ? 100 : 20);
}

std::atomic<void (*)()> g_written{nullptr}; // on_write's

void written()
{
    if (const auto call = g_written.load())
        call();
}

DWORD write_file(const std::wstring& path, const std::string& bytes, How how = {})
{
    const DWORD error = replace_file(path, bytes, how);
    written();
    return error;
}

} // namespace

namespace {

// A value as it's written: without a "; comment" after it (a ; with a space or tab before it, as entry() reads one),
// and the spaces before that
std::wstring bare(const std::wstring& value)
{
    std::wstring text = value;
    for (size_t i = 1; i < text.size(); ++i) {
        if (text[i] == L';' && (text[i - 1] == L' ' || text[i - 1] == L'\t')) {
            text.resize(i);
            break;
        }
    }
    while (!text.empty() && (text.back() == L' ' || text.back() == L'\t'))
        text.pop_back();
    return text;
}

// The keys set in one file, as the file's own encoding has it, in one read and one write (no lock of ours, no retries).
// 0, or why not
DWORD edit_file(const std::wstring& path, const std::vector<Change>& changes, bool plain, How how)
{
    std::string bytes;
    if (const DWORD error = read_file(path, bytes); error != 0)
        return error;
    const Encoding encoding = settings_file::encoding_of(bytes);
    const std::string mark = settings_file::mark_of(encoding); // (kept out of the way of the first line)
    if (encoding == Encoding::utf16) {
        std::wstring text = settings_file::decode(bytes);
        return edit(text, changes, plain, encoding) ? write_file(path, mark + settings_file::encode(text, encoding), how) : 0;
    }
    std::string text = bytes.substr(mark.size());
    return edit(text, changes, plain, encoding) ? write_file(path, mark + text, how) : 0;
}

// edit_file under the file's cross-process lock, and tried again (3 x 20 ms) while another program has the file
bool set_keys(const std::wstring& path, const std::vector<Change>& changes, bool plain, How how = {})
{
    for (int attempt = 0;; ++attempt) {
        DWORD error = ERROR_LOCK_FAILED;
        {
            const settings_file::Lock lock(path, how.wait ? 2000 : 0);
            if (lock.held())
                error = edit_file(path, changes, plain, how);
        }
        if (error == 0 || !how.wait || !settings_file::busy(error) || attempt >= 3)
            return error == 0;
        Sleep(20);
    }
}

// The copy's changes the file is still to get (the latest of each key, in the order they were first made), written once
// none has come for kSaveAfter: a /vana slider being dragged writes its key every frame
constexpr ULONGLONG kSaveAfter = 3000;
constexpr ULONGLONG kLastTries = 1500; // how long the end of the game goes on trying (run_bounded gives it all 3 seconds)
std::vector<Change> g_pending;
ULONGLONG g_save_at = 0;

std::wstring held_id(const std::wstring& section, const std::wstring& key)
{
    return lowered(section) + L'\n' + lowered(key);
}

void queue(Change change)
{
    // (the lengths first: a preset loaded queues a thousand and a half at once)
    for (Change& pending : g_pending)
        if (pending.key.size() == change.key.size() && pending.section.size() == change.section.size() &&
            lowered(pending.key) == lowered(change.key) && lowered(pending.section) == lowered(change.section)) {
            pending = std::move(change);
            return;
        }
    g_pending.push_back(std::move(change));
}

// The pending changes written to the file (g_mutex held): once their time has come, or `now`. Kept to try again later
// if the file can't be written (false); a file that isn't there is left that way. Waits for another program to be done with
// the file only with `now`: once their time has come it's the game's own frame that writes them, and another game or the App
// stopped with the file's lock froze it for 2 seconds, every 5.
bool save_pending(bool now)
{
    if (g_pending.empty() || (!now && GetTickCount64() < g_save_at))
        return true;
    if (!exists(g_file) || set_keys(g_file, g_pending, g_plain, {.wait = now})) {
        g_pending.clear();
        return true;
    }
    g_save_at = GetTickCount64() + kSaveAfter;
    return false;
}

} // namespace

bool set(const std::wstring& path, const std::vector<Change>& asked)
{
    if (path.empty())
        return false;
    std::vector<Change> changes;
    for (const Change& change : asked)
        if (!change.section.empty() && !change.key.empty())
            changes.push_back({change.section, change.key, change.gone ? std::wstring() : bare(change.value), change.gone});
    if (changes.empty())
        return true;
    std::lock_guard lock(g_mutex);
    if (g_copy.empty() || lowered(path) != lowered(g_copy))
        return set_keys(path, changes, false);
    // The session copy: the copy now (what the game reads), and the file later, these keys only (it keeps whatever else was
    // changed in it, and the copy takes none of that): kSaveAfter after the last change, so a slider dragged writes it
    // once. A file that isn't there is left that way, not made out of one key.
    if (!set_keys(g_copy, changes, true, {.durable = false}))
        return false;
    if (exists(g_file)) {
        for (Change& change : changes)
            if (!session_only(change.section, change.key) && !g_held.contains(held_id(change.section, change.key)))
                queue(std::move(change));
        g_save_at = GetTickCount64() + kSaveAfter;
    }
    return true;
}

bool set(const std::wstring& path, const wchar_t* section, const wchar_t* key, const wchar_t* value)
{
    if (section == nullptr || key == nullptr)
        return false;
    return set(path, std::vector<Change>{{section, key, value != nullptr ? value : L"", value == nullptr}});
}

bool save(bool now)
{
    std::lock_guard lock(g_mutex);
    return save_pending(now);
}

bool waiting()
{
    std::lock_guard lock(g_mutex);
    return !g_pending.empty();
}

void bind(const std::wstring& copy, const std::wstring& file, bool plain)
{
    std::lock_guard lock(g_mutex);
    g_copy = copy, g_file = file, g_plain = plain;
    g_pending.clear();
    g_held.clear();
}

bool hold(const std::vector<Change>& asked)
{
    std::lock_guard lock(g_mutex);
    if (g_copy.empty())
        return false;
    std::vector<Change> changes;
    for (const Change& change : asked) {
        if (change.section.empty() || change.key.empty())
            continue;
        changes.push_back({change.section, change.key, change.gone ? std::wstring() : bare(change.value), change.gone});
    }
    if (!changes.empty() && !set_keys(g_copy, changes, true, {.durable = false}))
        return false;
    for (const Change& change : changes) // (held once they are: a key held that isn't there would never be saved again)
        g_held.emplace(held_id(change.section, change.key), std::make_pair(change.section, change.key));
    return true;
}

int release()
{
    std::lock_guard lock(g_mutex);
    if (g_held.empty() || g_copy.empty())
        return 0;
    std::vector<Value> file;
    if (!load(g_file, file))
        return -1;
    // each as the file has it, or is to get it (changed just before it was held, and not saved yet)
    std::unordered_map<std::wstring, Change> by_id;
    for (const Value& value : file)
        by_id.emplace(held_id(value.section, value.key), Change{value.section, value.key, bare(value.value), false});
    for (const Change& change : g_pending)
        by_id.insert_or_assign(held_id(change.section, change.key), change);
    std::vector<Change> changes;
    for (const auto& [id, names] : g_held) {
        const auto found = by_id.find(id);
        changes.push_back(found != by_id.end() ? found->second : Change{names.first, names.second, std::wstring(), true});
    }
    if (!set_keys(g_copy, changes, true, {.durable = false}))
        return -1;
    const int count = static_cast<int>(g_held.size());
    g_held.clear();
    return count;
}

bool held(const std::wstring& section, const std::wstring& key)
{
    std::lock_guard lock(g_mutex);
    return g_held.contains(held_id(section, key));
}

bool load(const std::wstring& path, std::vector<Value>& values)
{
    values.clear();
    std::string bytes;
    if (read_file(path, bytes) != 0)
        return false;
    const std::wstring all = settings_file::decode(bytes);
    std::unordered_set<std::wstring> sections, keys; // lowered, as seen: the first of each is Windows'
    std::wstring section, lowered_section;
    bool reading = false; // in the first [section] of its name
    for (const Line<wchar_t>& line : split(all)) {
        size_t from = 0, to = 0;
        if (header(line.text, from, to)) {
            section = line.text.substr(from, to - from);
            lowered_section = lowered(section);
            reading = sections.insert(lowered_section).second;
            continue;
        }
        Entry<wchar_t> e{};
        if (!reading || !entry(line.text, e) || e.commented)
            continue;
        std::wstring key = line.text.substr(e.key_from, e.key_to - e.key_from);
        if (!keys.insert(lowered_section + L'\n' + lowered(key)).second)
            continue;
        values.push_back({section, std::move(key), line.text.substr(e.value_from, e.value_to - e.value_from)});
    }
    return true;
}

bool store(const std::wstring& path, const std::vector<Value>& values, bool create)
{
    if (path.empty())
        return false;
    // the sections in the order they first come, each with its keys (the first of each)
    std::vector<std::pair<std::wstring, std::vector<const Value*>>> sections;
    std::unordered_map<std::wstring, size_t> section_at; // lowered name -> its place in `sections`
    std::unordered_set<std::wstring> keys;
    for (const Value& value : values) {
        if (value.section.empty() || value.key.empty())
            continue;
        const std::wstring name = lowered(value.section);
        if (!keys.insert(name + L'\n' + lowered(value.key)).second)
            continue;
        const auto [at, added] = section_at.emplace(name, sections.size());
        if (added)
            sections.push_back({value.section, {}});
        sections[at->second].second.push_back(&value);
    }
    std::wstring text;
    for (const auto& [name, entries] : sections) {
        if (!text.empty())
            text += L"\r\n";
        text += L"[" + name + L"]\r\n";
        for (const Value* value : entries)
            text += value->key + L"=" + bare(value->value) + L"\r\n";
    }
    const std::string bytes = settings_file::mark_of(Encoding::utf16) + settings_file::encode(text, Encoding::utf16);

    std::lock_guard lock(g_mutex);
    for (int attempt = 0;; ++attempt) {
        DWORD error = ERROR_LOCK_FAILED;
        {
            const settings_file::Lock file_lock(path);
            if (file_lock.held()) {
                bool made = false;
                error = create ? settings_file::make(path, bytes, CREATE_NEW, true, made) : write_file(path, bytes);
                if (error == 0 && create)
                    written();
            }
        }
        if (error == 0 || !settings_file::busy(error) || attempt >= 3)
            return error == 0;
        Sleep(20);
    }
}

std::vector<Change> drop_copy()
{
    std::lock_guard lock(g_mutex);
    if (g_copy.empty())
        return {};
    // the last chance to save them: whatever has the file (a virus scan, a backup, an editor) is given a little longer
    const ULONGLONG until = GetTickCount64() + kLastTries;
    while (!save_pending(true) && GetTickCount64() < until)
        Sleep(50);
    std::vector<Change> unsaved = std::move(g_pending);
    DeleteFileW(g_copy.c_str());
    DeleteFileW((g_copy + L".writing").c_str());
    written();
    g_copy.clear(), g_file.clear();
    g_pending.clear();
    g_held.clear();
    return unsaved;
}

void on_write(void (*callback)())
{
    g_written.store(callback);
}

bool session_only(const std::wstring& section, const std::wstring& key)
{
    const std::wstring s = lowered(section), k = lowered(key);
    return (s == L"graphics.effects" && (k == L"debug" || k == L"sun_gate" || k == L"normalmap_view")) ||
           (s == L"graphics" && (k == L"grass.rings.show" || k == L"grass.cover.show" || k == L"collision.show" || k == L"collision.camera" || k == L"rain.freeze" ||
                                    k == L"weather.preview" || k == L"weather.held" || k == L"sky.clouds.held" || k == L"weather.snow.now" ||
                                    k.rfind(L"weather.roll.", 0) == 0));
}

} // namespace vanacore::ini
