// Part of layout.cpp. config\layout.json and config\imgui.ini are every running game's: two characters played at once each
// read them as they start. Each game writes only what changed in it, into the file as it is then. It used to write all it had
// read at its start, so a window moved or scaled in one game was put back by the other's next save, for both of them.

// One game at a time in a file of config\.
class SharedLock {
public:
    SharedLock() : mutex_(CreateMutexW(nullptr, FALSE, L"Local\\VanaCore.layout"))
    {
        if (mutex_ != nullptr) {
            const DWORD waited = WaitForSingleObject(mutex_, 500);
            held_ = waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED;
        }
    }
    ~SharedLock()
    {
        if (held_)
            ReleaseMutex(mutex_);
        if (mutex_ != nullptr)
            CloseHandle(mutex_);
    }
    SharedLock(const SharedLock&) = delete;
    SharedLock& operator=(const SharedLock&) = delete;

private:
    HANDLE mutex_ = nullptr;
    bool held_ = false;
};

enum class Read : unsigned char { Ok, Missing, Refused };

// A whole file, open to the other games' writes meanwhile; tried a few times when it's refused.
Read read_shared(const std::wstring& path, std::string& text)
{
    text.clear();
    for (int tries = 0; tries < 5; ++tries) {
        if (tries > 0)
            Sleep(5);
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            const DWORD error = GetLastError();
            if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
                return Read::Missing;
            continue;
        }
        char buffer[4096];
        DWORD got = 0;
        bool ok = false;
        do {
            ok = ReadFile(file, buffer, sizeof buffer, &got, nullptr) != 0;
            text.append(buffer, ok ? got : 0);
        } while (ok && got > 0);
        CloseHandle(file);
        if (ok)
            return Read::Ok;
        text.clear();
    }
    return Read::Refused;
}

// ---- layout.json: the windows changed here since it was last written ----

using Lines = std::map<std::string, json::Value>; // by window name

// What of a window changed: whose it is, its place, its scale, its lock and pointer. Only that is written: another game may
// have changed the rest since this one read it (a window scaled there, then moved here, went back to its old scale).
enum Part : unsigned { kOwner = 1, kPlace = 2, kScale = 4, kFlags = 8, kWhole = 15 };

// The names changed here, and the parts of each
std::map<std::string, unsigned> g_touched;

// layout.json's windows. False: it isn't JSON.
bool layout_lines(const std::string& text, Lines& lines, std::string& error)
{
    json::Value root;
    if (!json::parse(text, root, error))
        return false;
    if (const json::Value* windows = root.find("windows"); windows != nullptr && windows->is_object())
        for (const auto& [name, value] : windows->object)
            if (value.is_object() && !name.empty())
                lines[name] = value;
    return true;
}

// `part` of a window's line `from` put in `to` (what isn't in `from`: a flag that's off, taken out)
void merge_part(json::Value& to, const json::Value& from, unsigned part)
{
    struct Key {
        const char* name;
        unsigned part;
    };
    constexpr Key kKeys[] = {{"owner", kOwner}, {"x", kPlace},     {"y", kPlace},     {"placed", kPlace}, {"dx", kPlace},
                             {"dy", kPlace},    {"objects", kPlace}, {"scale", kScale}, {"locked", kFlags}, {"no_pointer", kFlags}};
    for (const Key& key : kKeys) {
        if ((key.part & part) == 0)
            continue;
        if (const json::Value* value = from.find(key.name); value != nullptr)
            to[key.name] = *value;
        else
            std::erase_if(to.object, [&](const auto& has) { return has.first == key.name; });
    }
}

// What this game changed (`touched`) put into the file's windows (`lines`), from its own (`mine`)
void merge_lines(Lines& lines, const Lines& mine, const std::map<std::string, unsigned>& touched)
{
    for (const auto& [name, parts] : touched) {
        const auto own = mine.find(name);
        const auto there = lines.find(name);
        if (own == mine.end())
            lines.erase(name); // reset here
        else if (there != lines.end())
            merge_part(there->second, own->second, parts);
        else
            lines[name] = own->second;
    }
}

// ---- imgui.ini: where ImGui's windows are ----

// A window's lines in imgui.ini, by its "[Window][name]"
using Blocks = std::map<std::string, std::string>;

// The [Window] blocks of imgui.ini, each with the lines under its heading; `order`: their headings as they come, those it
// has already left out
Blocks window_blocks(const std::string& text, std::vector<std::string>* order = nullptr)
{
    Blocks blocks;
    std::string* block = nullptr;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size());
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.rfind("[Window][", 0) == 0) {
            const auto [found, added] = blocks.emplace(line, std::string());
            block = added ? &found->second : nullptr;
            if (added && order != nullptr && std::find(order->begin(), order->end(), line) == order->end())
                order->push_back(line);
        } else if (!line.empty() && line.front() == '[') {
            block = nullptr;
        } else if (block != nullptr && !line.empty()) {
            *block += line + "\n";
        }
    }
    return blocks;
}

// The same place and size, give or take the pixel an own addon's window is rounded by between the interface's pixels and the
// game's (a 0 or 1, Collapsed's, is as it is)
bool same_block(const std::string& a, const std::string& b)
{
    const char *x = a.c_str(), *y = b.c_str();
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    const auto number = [&](const char* at) { return digit(*at) || (*at == '-' && digit(at[1])); };
    while (*x != 0 && *y != 0) {
        if (number(x) && number(y)) {
            char *x_end = nullptr, *y_end = nullptr;
            const long p = std::strtol(x, &x_end, 10), q = std::strtol(y, &y_end, 10);
            if (std::labs(p - q) > 1 || (p != q && std::labs(p) <= 1 && std::labs(q) <= 1))
                return false;
            x = x_end, y = y_end;
        } else if (*x++ != *y++) {
            return false;
        }
    }
    return *x == *y;
}

// What to write: this game's windows (`mine`, as ImGui writes them), one it hasn't changed since `base` as the file has it
// now, and the file's others. `base` is then what this game has.
std::string merge_blocks(const std::string& file, const std::string& mine, Blocks& base)
{
    std::vector<std::string> order;
    Blocks now = window_blocks(mine, &order);
    const Blocks there = window_blocks(file, &order);
    std::string out;
    for (const std::string& name : order) {
        const auto own = std::as_const(now).find(name), other = there.find(name), was = std::as_const(base).find(name);
        const bool unchanged = own != now.end() && was != base.end() && same_block(own->second, was->second);
        const bool theirs = own == now.end() || (unchanged && other != there.end() && !other->second.empty());
        out += name + "\n" + (theirs ? other->second : own->second) + "\n";
    }
    base = std::move(now);
    return out;
}

std::wstring g_ini; // config\imgui.ini
Blocks g_ini_base;  // this game's windows as it last read or wrote them there
