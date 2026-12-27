// The support files' windows-events.txt (support_events.hpp), read with Windows' event log API (wevtapi.dll, loaded when
// it's asked for: the game has no other use for it).
#include "support_events.hpp"

#include <windows.h>
#include <winevt.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cwchar>
#include <exception>
#include <iterator>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace vanacore::support {

namespace {

constexpr unsigned kDays = 7;
constexpr std::chrono::seconds kPatience{5};  // the longest the support files wait for Windows
constexpr std::size_t kMostEvents = 2000;     // read from a log, the newest
constexpr unsigned kMostLines = 40;           // of one kind of event, the newest
constexpr const wchar_t* kLogs[] = {L"System", L"Application"};
constexpr std::size_t kLogCount = std::size(kLogs);

// --- an event's fields ---------------------------------------------------------------------------------------------------

// What's between `open` and `close` in an event's XML, from `at`
std::wstring between(const std::wstring& xml, const std::wstring& open, wchar_t close, std::size_t at = 0)
{
    const std::size_t start = xml.find(open, at);
    if (start == std::wstring::npos)
        return {};
    const std::size_t from = start + open.size(), end = xml.find(close, from);
    return end == std::wstring::npos ? std::wstring() : xml.substr(from, end - from);
}

// A field's text as it goes in the file: the XML's escapes undone, no control or direction marks (6008's date has them),
// a path only its file's name, and not too long
std::wstring clean(std::wstring text)
{
    static constexpr std::pair<const wchar_t*, wchar_t> kEscapes[] = {
        {L"&lt;", L'<'}, {L"&gt;", L'>'}, {L"&quot;", L'"'}, {L"&apos;", L'\''}, {L"&amp;", L'&'}};
    for (const auto& [escape, c] : kEscapes)
        for (std::size_t at = 0; (at = text.find(escape, at)) != std::wstring::npos; ++at)
            text.replace(at, std::wcslen(escape), 1, c);
    text.erase(std::remove_if(text.begin(), text.end(), [](wchar_t c) { return c < 0x20 || c == 0x7F || (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E); }),
               text.end());
    if (text.find(L":\\") != std::wstring::npos)
        text.erase(0, text.find_last_of(L'\\') + 1);
    return text.substr(0, 120);
}

// The event's <Data> named `name`
std::wstring named(const std::wstring& xml, const wchar_t* name)
{
    return clean(between(xml, L"<Data Name='" + std::wstring(name) + L"'>", L'<'));
}

// The event's <Data> number `n`, from 0: older sources don't name theirs
std::wstring numbered(const std::wstring& xml, int n)
{
    std::size_t at = 0;
    for (;; ++at) {
        at = xml.find(L"<Data", at);
        if (at == std::wstring::npos)
            return {};
        const wchar_t after = at + 5 < xml.size() ? xml[at + 5] : L'\0';
        if ((after == L' ' || after == L'>' || after == L'/') && n-- == 0)
            break;
    }
    const std::size_t end = xml.find(L'>', at);
    if (end == std::wstring::npos || xml[end - 1] == L'/') // (<Data/>: empty)
        return {};
    return clean(between(xml, L">", L'<', end));
}

bool set(const std::wstring& value)
{
    return !value.empty() && value != L"0" && value != L"false";
}

// --- what's looked for ---------------------------------------------------------------------------------------------------

// A line's text for events that say more than their id does; empty leaves the event out

std::wstring unclean(const std::wstring& xml)
{
    const std::wstring stop = named(xml, L"BugcheckCode");
    if (set(stop)) {
        wchar_t text[96];
        swprintf_s(text, L"The PC started again after a blue screen (stop code 0x%lX)", std::wcstoul(stop.c_str(), nullptr, 10));
        return text;
    }
    if (set(named(xml, L"PowerButtonTimestamp")) || set(named(xml, L"LongPowerButtonPressDetected")))
        return L"The PC started again after being switched off with its power button, without Windows shutting down";
    return L"The PC started again without Windows having shut down: it lost power, froze or was reset";
}

std::wstring unexpected(const std::wstring& xml)
{
    return L"The PC had stopped unexpectedly, at " + numbered(xml, 0) + L" on " + numbered(xml, 1);
}

std::wstring blue_screen(const std::wstring& xml)
{
    const std::wstring code = numbered(xml, 0);
    return L"Blue screen, stop code " + code.substr(0, code.find(L' '));
}

std::wstring power_source(const std::wstring& xml)
{
    return set(named(xml, L"AcOnline")) ? L"The PC went onto mains power" : L"The PC went onto battery power";
}

std::wstring driver_reset(const std::wstring& xml)
{
    return L"The graphics driver (" + numbered(xml, 0) + L") stopped responding and recovered";
}

std::wstring nvidia(const std::wstring& xml)
{
    return L"NVIDIA driver error: " + numbered(xml, 1);
}

// The PCI Express device a hardware error was on, its maker and model (PCI\VEN_10DE&DEV_2684&SUBSYS_...)
std::wstring pci_device(const std::wstring& xml)
{
    const std::wstring name = named(xml, L"PrimaryDeviceName");
    const std::size_t at = name.find(L"VEN_");
    return at == std::wstring::npos ? std::wstring() : L" (" + name.substr(at, name.find(L"&SUBSYS") - at) + L")";
}

std::wstring pci_fatal(const std::wstring& xml)
{
    return L"Hardware error on a PCI Express device" + pci_device(xml);
}

std::wstring pci_corrected(const std::wstring& xml)
{
    return L"Hardware error on a PCI Express device, corrected" + pci_device(xml);
}

// The game's programs and VanaCore's: no other program's crash goes in
bool ours(const std::wstring& program)
{
    static constexpr const wchar_t* kStarts[] = {L"vanacore", L"ffxi", L"final fantasy xi", L"pol.exe", L"polboot.exe", L"xiloader.exe"};
    return std::any_of(std::begin(kStarts), std::end(kStarts),
                       [&](const wchar_t* start) { return _wcsnicmp(program.c_str(), start, std::wcslen(start)) == 0; });
}

std::wstring crashed(const std::wstring& xml)
{
    const std::wstring program = numbered(xml, 0);
    return ours(program) ? program + L" crashed: 0x" + numbered(xml, 6) + L" in " + numbered(xml, 3) + L"+0x" + numbered(xml, 7) : std::wstring();
}

std::wstring hung(const std::wstring& xml)
{
    const std::wstring program = numbered(xml, 0);
    return ours(program) ? program + L" stopped responding and was closed" : std::wstring();
}

// An event: its log (kLogs' number), source and id, and its line: `text`, or what `tell` makes of it
struct Kind {
    std::size_t log = 0;
    const wchar_t* source = nullptr;
    unsigned id = 0;
    const wchar_t* text = nullptr;
    std::wstring (*tell)(const std::wstring& xml) = nullptr;
};
// (a source's kinds together: query makes one filter of them)
constexpr Kind kKinds[] = {
    {0, L"Microsoft-Windows-Kernel-Power", 41, nullptr, unclean},
    {0, L"Microsoft-Windows-Kernel-Power", 42, L"The PC went to sleep"},
    {0, L"Microsoft-Windows-Kernel-Power", 86, L"The PC shut down because it was too hot"},
    {0, L"Microsoft-Windows-Kernel-Power", 88, L"The PC hibernated because it was too hot"},
    {0, L"Microsoft-Windows-Kernel-Power", 105, nullptr, power_source},
    {0, L"Microsoft-Windows-Kernel-Power", 107, L"The PC woke up"},
    {0, L"Microsoft-Windows-Kernel-Power", 142, L"The PC stopped responding and its hardware reset it"},
    {0, L"Microsoft-Windows-Kernel-Power", 506, L"The PC went to sleep (modern standby)"},
    {0, L"Microsoft-Windows-Kernel-Power", 507, L"The PC woke up (modern standby)"},
    {0, L"Microsoft-Windows-Kernel-General", 12, L"Windows started"},
    {0, L"Microsoft-Windows-Kernel-General", 13, L"Windows shut down"},
    {0, L"EventLog", 6008, nullptr, unexpected},
    {0, L"Microsoft-Windows-WER-SystemErrorReporting", 1001, nullptr, blue_screen},
    {0, L"Display", 4101, nullptr, driver_reset},
    {0, L"nvlddmkm", 13, nullptr, nvidia},
    {0, L"nvlddmkm", 14, nullptr, nvidia},
    {0, L"nvlddmkm", 153, nullptr, nvidia},
    {0, L"Microsoft-Windows-WHEA-Logger", 1, L"Hardware error"},
    {0, L"Microsoft-Windows-WHEA-Logger", 2, L"Hardware error, corrected"},
    {0, L"Microsoft-Windows-WHEA-Logger", 16, nullptr, pci_fatal},
    {0, L"Microsoft-Windows-WHEA-Logger", 17, nullptr, pci_corrected},
    {0, L"Microsoft-Windows-WHEA-Logger", 18, L"Hardware error in the processor"},
    {0, L"Microsoft-Windows-WHEA-Logger", 19, L"Hardware error in the processor, corrected"},
    {0, L"Microsoft-Windows-WHEA-Logger", 20, L"Hardware error in the processor's northbridge"},
    {0, L"Microsoft-Windows-WHEA-Logger", 46, L"Hardware error in the memory"},
    {0, L"Microsoft-Windows-WHEA-Logger", 47, L"Hardware error in the memory, corrected"},
    {0, L"Microsoft-Windows-Kernel-Processor-Power", 37, L"The PC's firmware slowed the processor down (heat or power limits can)"},
    {0, L"Microsoft-Windows-Resource-Exhaustion-Detector", 2004, L"Windows ran low on memory"},
    {0, L"disk", 7, L"Disk error: a bad block"},
    {0, L"disk", 11, L"Disk error: its controller"},
    {0, L"disk", 51, L"Disk error while Windows was using it as memory"},
    {0, L"disk", 52, L"A disk says it's about to fail"},
    {0, L"disk", 153, L"A disk was slow to answer and was asked again"},
    {0, L"disk", 154, L"Disk error: its hardware"},
    {0, L"disk", 157, L"A disk was unplugged or stopped answering"},
    {0, L"storahci", 129, L"A disk stopped answering and was reset"},
    {0, L"stornvme", 129, L"A disk stopped answering and was reset"},
    {0, L"Ntfs", 55, L"Damaged files or folders found on a disk"},
    {0, L"Microsoft-Windows-Ntfs", 55, L"Damaged files or folders found on a disk"},
    {1, L"Application Error", 1000, nullptr, crashed},
    {1, L"Application Hang", 1002, nullptr, hung},
};

// The filter for the log's kinds, a <Select> a source
std::wstring query(std::size_t log)
{
    std::wstring out = L"<QueryList><Query Id=\"0\">", ids;
    for (std::size_t i = 0; i < std::size(kKinds); ++i) {
        const Kind& kind = kKinds[i];
        if (kind.log != log)
            continue;
        ids += (ids.empty() ? L"EventID=" : L" or EventID=") + std::to_wstring(kind.id);
        if (i + 1 < std::size(kKinds) && std::wcscmp(kKinds[i + 1].source, kind.source) == 0)
            continue;
        out += std::wstring(L"<Select Path=\"") + kLogs[log] + L"\">*[System[Provider[@Name='" + kind.source + L"'] and (" + ids +
               L") and TimeCreated[timediff(@SystemTime) &lt;= " + std::to_wstring(kDays * 24ull * 60 * 60 * 1000) + L"]]]</Select>";
        ids.clear();
    }
    return out + L"</Query></QueryList>";
}

// --- reading -------------------------------------------------------------------------------------------------------------

struct Event {
    SYSTEMTIME at{}; // local time
    const Kind* kind = nullptr;
    std::wstring text;
};

// What the reading thread has found, shared with the one waiting for it, which may give up first
struct Found {
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<Event> events;
    DWORD errors[kLogCount] = {}; // (a log that couldn't be read)
    bool cut[kLogCount] = {};     // (one with more than kMostEvents)
    std::size_t done = 0;         // logs read, in kLogs' order
    bool abandoned = false;
};

struct Api {
    decltype(&EvtQuery) query = nullptr;
    decltype(&EvtNext) next = nullptr;
    decltype(&EvtRender) render = nullptr;
    decltype(&EvtClose) close = nullptr;

    bool load()
    {
        wchar_t folder[MAX_PATH] = {};
        const UINT length = GetSystemDirectoryW(folder, MAX_PATH);
        const HMODULE dll = length > 0 && length < MAX_PATH ? LoadLibraryW((std::wstring(folder) + L"\\wevtapi.dll").c_str()) : nullptr;
        if (dll == nullptr)
            return false;
        return find(dll, "EvtQuery", query) && find(dll, "EvtNext", next) && find(dll, "EvtRender", render) && find(dll, "EvtClose", close);
    }

private:
    template <typename Function>
    static bool find(HMODULE dll, const char* name, Function& out)
    {
        out = reinterpret_cast<Function>(GetProcAddress(dll, name));
        return out != nullptr;
    }
};

// An event log handle, closed at the scope's end
class Handle {
public:
    Handle(const Api& api, EVT_HANDLE handle) : api_(api), handle_(handle) {}
    ~Handle()
    {
        if (handle_ != nullptr)
            api_.close(handle_);
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    EVT_HANDLE get() const { return handle_; }

private:
    const Api& api_;
    EVT_HANDLE handle_;
};

std::wstring xml_of(const Api& api, EVT_HANDLE event)
{
    DWORD bytes = 0, count = 0;
    api.render(nullptr, event, EvtRenderEventXml, 0, nullptr, &bytes, &count);
    std::wstring xml(bytes / sizeof(wchar_t) + 1, L'\0');
    if (bytes == 0 || !api.render(nullptr, event, EvtRenderEventXml, bytes, xml.data(), &bytes, &count))
        return {};
    xml.resize(std::wcslen(xml.c_str()));
    return xml;
}

// SystemTime='2026-12-27T05:27:13.6384726Z', as local time
bool local_time(const std::wstring& xml, SYSTEMTIME& out)
{
    SYSTEMTIME utc{};
    return swscanf_s(between(xml, L"SystemTime='", L'\'').c_str(), L"%4hu-%2hu-%2huT%2hu:%2hu:%2hu", &utc.wYear, &utc.wMonth, &utc.wDay, &utc.wHour,
                     &utc.wMinute, &utc.wSecond) == 6 &&
           SystemTimeToTzSpecificLocalTime(nullptr, &utc, &out);
}

// False when the event isn't one to show
bool understand(std::size_t log, const std::wstring& xml, Event& out)
{
    const std::wstring source = between(xml, L"<Provider Name='", L'\'');
    const std::size_t id_at = xml.find(L"<EventID"); // (<EventID Qualifiers='49156'>7</EventID>)
    if (id_at == std::wstring::npos)
        return false;
    const unsigned id = std::wcstoul(between(xml, L">", L'<', id_at).c_str(), nullptr, 10);
    const Kind* const kind = std::find_if(std::begin(kKinds), std::end(kKinds), [&](const Kind& k) {
        return k.log == log && k.id == id && _wcsicmp(k.source, source.c_str()) == 0;
    });
    if (kind == std::end(kKinds) || !local_time(xml, out.at))
        return false;
    out.kind = kind;
    out.text = kind->tell != nullptr ? kind->tell(xml) : kind->text;
    return !out.text.empty();
}

// One log's events put in `found`; 0 or Windows' error
DWORD read_log(const Api& api, std::size_t log, Found& found)
{
    const Handle results(api, api.query(nullptr, nullptr, query(log).c_str(), EvtQueryChannelPath | EvtQueryReverseDirection));
    if (results.get() == nullptr)
        return GetLastError();
    for (std::size_t read = 0;;) {
        EVT_HANDLE next[32] = {};
        DWORD got = 0;
        const DWORD patience = static_cast<DWORD>(std::chrono::milliseconds(kPatience).count());
        if (!api.next(results.get(), static_cast<DWORD>(std::size(next)), next, patience, 0, &got)) {
            const DWORD error = GetLastError();
            return error == ERROR_NO_MORE_ITEMS ? 0 : error;
        }
        std::vector<Event> events;
        for (DWORD i = 0; i < got; ++i) {
            const Handle each(api, next[i]);
            Event event;
            if (understand(log, xml_of(api, each.get()), event))
                events.push_back(std::move(event));
        }
        read += got;
        const std::lock_guard lock(found.mutex);
        found.events.insert(found.events.end(), events.begin(), events.end());
        found.cut[log] = read >= kMostEvents;
        if (found.abandoned || found.cut[log])
            return 0;
    }
}

void read(const std::shared_ptr<Found>& found)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Api api;
    const bool loaded = api.load();
    for (std::size_t log = 0; log < kLogCount; ++log) {
        DWORD error = ERROR_MOD_NOT_FOUND;
        try {
            if (loaded)
                error = read_log(api, log, *found);
        } catch (const std::exception&) {
            error = ERROR_NOT_ENOUGH_MEMORY;
        }
        const std::lock_guard lock(found->mutex);
        found->errors[log] = error;
        ++found->done;
        found->changed.notify_all();
        if (found->abandoned)
            return;
    }
}

// --- the file ------------------------------------------------------------------------------------------------------------

std::string utf8(const std::wstring& text)
{
    if (text.empty())
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

std::wstring stamp(const SYSTEMTIME& t)
{
    wchar_t text[32];
    swprintf_s(text, L"%04u-%02u-%02u %02u:%02u:%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return text;
}

struct Line {
    const Event* event = nullptr;
    std::wstring at;
    unsigned times = 0;
};

// The events a line each, newest first: the same again within its minute counted on the one line (a processor's slowdown is
// logged for each core, a driver's reset many times over)
std::vector<Line> lines_of(const std::vector<Event>& events)
{
    constexpr std::size_t kMinute = 16; // (a stamp's length without its seconds)
    std::vector<Line> lines;
    for (const Event& event : events)
        lines.push_back({&event, stamp(event.at), 1});
    std::stable_sort(lines.begin(), lines.end(), [](const Line& a, const Line& b) { return a.at > b.at; });
    std::vector<Line> out;
    for (const Line& line : lines) {
        auto same = out.rbegin();
        while (same != out.rend() && same->at.compare(0, kMinute, line.at, 0, kMinute) == 0 &&
               (same->event->kind != line.event->kind || same->event->text != line.event->text))
            ++same;
        if (same != out.rend() && same->at.compare(0, kMinute, line.at, 0, kMinute) == 0)
            ++same->times;
        else
            out.push_back(line);
    }
    return out;
}

std::wstring write_up(const Found& found)
{
    std::wstring out = L"What Windows' own logs say of the last " + std::to_wstring(kDays) +
                       L" days that can explain a crash, a freeze or a log that just stops.\r\n"
                       L"Newest first, in this PC's local time. In brackets: Windows' source and event id.\r\n\r\n";
    for (std::size_t log = 0; log < kLogCount; ++log) {
        const std::wstring name = std::wstring(L"Windows' ") + kLogs[log] + L" log";
        if (log >= found.done)
            out += name + L" took too long to read: some of it may be missing here.\r\n";
        else if (found.errors[log] != 0)
            out += name + L" couldn't be read (Windows error " + std::to_wstring(found.errors[log]) + L").\r\n";
        else if (found.cut[log])
            out += name + L" had too much to list: only the newest is here.\r\n";
    }
    const std::vector<Line> lines = lines_of(found.events);
    if (lines.empty())
        out += L"Nothing was found.\r\n";
    unsigned shown[std::size(kKinds)] = {}, left_out = 0;
    for (const Line& line : lines) {
        const Kind& kind = *line.event->kind;
        if (++shown[&kind - kKinds] > kMostLines) {
            ++left_out;
            continue;
        }
        out += line.at + L"  " + line.event->text + (line.times > 1 ? L" (" + std::to_wstring(line.times) + L" times)" : L"") + L"  [" + kind.source +
               L" " + std::to_wstring(kind.id) + L"]\r\n";
    }
    if (left_out > 0)
        out += L"\r\n" + std::to_wstring(left_out) + L" older lines left out: at most " + std::to_wstring(kMostLines) + L" of each kind are listed.\r\n";
    return out;
}

} // namespace

std::string windows_events()
{
    try {
        const auto found = std::make_shared<Found>();
        std::thread(read, found).detach(); // (left to end by itself if Windows doesn't answer)
        std::unique_lock lock(found->mutex);
        found->changed.wait_for(lock, kPatience, [&] { return found->done == kLogCount; });
        found->abandoned = true;
        return utf8(write_up(*found));
    } catch (const std::exception&) { // (no thread, no memory)
        return "Windows' logs couldn't be read: Windows was out of memory or threads.\r\n";
    }
}

} // namespace vanacore::support
