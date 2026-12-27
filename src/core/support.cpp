// Package Support Files (support.hpp), and the zip it's written as: deflate (fixed Huffman codes, LZ77 over a 32 KB window)
// and the zip's headers, straight to the file. (zipread.cpp reads zips; nothing else in VanaCore or its App writes one.)
#include "support.hpp"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <exception>
#include <regex>

#include "support_events.hpp"
#include "zipread.hpp" // (crc32)

namespace vanacore::support {

namespace {

constexpr unsigned long long kMostBytes = 256ull << 20; // a file bigger than this is passed over
constexpr std::size_t kPiece = 1 << 20; // what's read and packed at once
constexpr unsigned long long kRecent = 3ull * 24 * 60 * 60 * 10000000; // 3 days, in FILETIME's 100 ns
constexpr int kWindow = 32768, kHash = 1 << 15, kChain = 32, kLongest = 258; // deflate's window, its hash table, the chain tried, the longest match

// --- deflate -----------------------------------------------------------------------------------------------------------

class Bits {
public:
    explicit Bits(std::string& out) : out_(out) {}
    Bits(const Bits&) = delete;
    Bits& operator=(const Bits&) = delete;
    void put(std::uint32_t value, int count)
    {
        acc_ |= value << n_;
        n_ += count;
        for (; n_ >= 8; n_ -= 8, acc_ >>= 8)
            out_.push_back(static_cast<char>(acc_ & 0xFF));
    }
    // a Huffman code goes in most significant bit first
    void code(std::uint32_t code, int count)
    {
        std::uint32_t r = 0;
        for (int i = 0; i < count; ++i, code >>= 1)
            r = (r << 1) | (code & 1);
        put(r, count);
    }
    void flush()
    {
        if (n_ > 0)
            out_.push_back(static_cast<char>(acc_ & 0xFF));
        acc_ = 0, n_ = 0;
    }

private:
    std::string& out_;
    std::uint32_t acc_ = 0;
    int n_ = 0;
};

// the fixed codes' literal/length symbol
void symbol(Bits& bits, int s)
{
    if (s <= 143)
        bits.code(0x30 + s, 8);
    else if (s <= 255)
        bits.code(0x190 + s - 144, 9);
    else if (s <= 279)
        bits.code(s - 256, 7);
    else
        bits.code(0xC0 + s - 280, 8);
}

void match(Bits& bits, int length, int distance)
{
    static const int kLenBase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const int kLenExtra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const int kDistBase[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const int kDistExtra[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    int i = 0;
    while (i < 28 && kLenBase[i + 1] <= length)
        ++i;
    symbol(bits, 257 + i);
    if (kLenExtra[i] > 0)
        bits.put(length - kLenBase[i], kLenExtra[i]);
    int j = 0;
    while (j < 29 && kDistBase[j + 1] <= distance)
        ++j;
    bits.code(j, 5);
    if (kDistExtra[j] > 0)
        bits.put(distance - kDistBase[j], kDistExtra[j]);
}

// `data` as a block of raw deflate, `last` the entry's last: the fixed codes, greedy matches from hash chains (32 tried at
// most), none reaching back into the block before
void deflate(Bits& bits, const std::string& data, bool last)
{
    const auto* d = reinterpret_cast<const unsigned char*>(data.data());
    const std::size_t n = data.size();
    bits.put(last ? 1 : 0, 1);
    bits.put(1, 2); // fixed codes
    std::vector<int> head(kHash, -1), prev(kWindow, -1);
    const auto hash = [d](std::size_t i) { return ((d[i] << 10) ^ (d[i + 1] << 5) ^ d[i + 2]) & (kHash - 1); };
    const auto insert = [&](std::size_t i) {
        const int h = hash(i);
        prev[i & (kWindow - 1)] = head[h];
        head[h] = static_cast<int>(i);
    };
    std::size_t i = 0;
    while (i < n) {
        std::size_t best = 0, distance = 0;
        if (i + 3 <= n) {
            const std::size_t most = std::min<std::size_t>(kLongest, n - i);
            int p = head[hash(i)];
            for (int tries = kChain; p >= 0 && static_cast<std::size_t>(p) < i && i - p <= kWindow && tries > 0; --tries) {
                std::size_t len = 0;
                while (len < most && d[p + len] == d[i + len])
                    ++len;
                if (len > best) {
                    best = len, distance = i - p;
                    if (len == most)
                        break;
                }
                p = prev[p & (kWindow - 1)];
            }
            insert(i);
        }
        if (best >= 3) {
            match(bits, static_cast<int>(best), static_cast<int>(distance));
            for (std::size_t k = 1; k < best; ++k)
                if (i + k + 3 <= n)
                    insert(i + k);
            i += best;
        } else {
            symbol(bits, d[i++]);
        }
    }
    symbol(bits, 256); // the block's end
}

// --- the zip -----------------------------------------------------------------------------------------------------------

void u16(std::string& s, unsigned v)
{
    s.push_back(static_cast<char>(v & 0xFF)), s.push_back(static_cast<char>((v >> 8) & 0xFF));
}
void u32(std::string& s, std::uint32_t v)
{
    u16(s, v & 0xFFFF), u16(s, v >> 16);
}

std::string utf8(const std::wstring& w)
{
    if (w.empty())
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), size, nullptr, nullptr);
    return out;
}

std::wstring wide(const std::string& s, UINT page)
{
    if (s.empty())
        return {};
    const int size = MultiByteToWideChar(page, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(size, L'\0');
    MultiByteToWideChar(page, 0, s.data(), static_cast<int>(s.size()), out.data(), size);
    return out;
}

// A file open while in scope
class File {
public:
    // a new file to write, or one to read, which may be being written meanwhile
    enum class For { writing, reading };
    File(const std::wstring& path, For use)
        : file_(use == For::writing
                    ? CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)
                    : CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr))
    {
    }
    ~File()
    {
        if (open())
            CloseHandle(file_);
    }
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    bool open() const { return file_ != INVALID_HANDLE_VALUE; }
    HANDLE get() const { return file_; }

private:
    HANDLE file_;
};

// The zip, written as it's made: an entry is begin(), its bytes a piece at a time (put, the last one marked), then the next
class Zip {
public:
    explicit Zip(const std::wstring& path) : file_(path, File::For::writing) {}
    bool open() const { return file_.open(); }

    // an entry's name (forward slashes) and when it was written
    void begin(const std::wstring& name, FILETIME written)
    {
        entry_ = {};
        entry_.path = utf8(name);
        entry_.at = size_;
        FILETIME local{};
        if (FileTimeToLocalFileTime(&written, &local))
            FileTimeToDosDateTime(&local, &entry_.date, &entry_.time);
        write(header(false)); // (its sizes and checksum put in by put's last)
    }

    void put(const std::string& data, bool last)
    {
        entry_.crc = vanacore::zipread::crc32(data.data(), data.size(), entry_.crc);
        entry_.size += static_cast<std::uint32_t>(data.size());
        deflate(bits_, data, last);
        if (last)
            bits_.flush();
        entry_.packed += static_cast<std::uint32_t>(packed_.size());
        write(packed_);
        packed_.clear();
        if (!last)
            return;
        LARGE_INTEGER start{}, end{};
        start.QuadPart = entry_.at, end.QuadPart = size_;
        const std::string head = header(false);
        ok_ = ok_ && SetFilePointerEx(file_.get(), start, nullptr, FILE_BEGIN);
        write(head);
        size_ -= static_cast<std::uint32_t>(head.size());
        ok_ = ok_ && SetFilePointerEx(file_.get(), end, nullptr, FILE_BEGIN);
        central_ += header(true);
        ++count_;
    }

    // The list of what's in it, at its end. False when any of it couldn't be written.
    bool finish()
    {
        std::string end;
        u32(end, 0x06054B50);
        u16(end, 0), u16(end, 0), u16(end, count_), u16(end, count_);
        u32(end, static_cast<std::uint32_t>(central_.size())), u32(end, size_);
        u16(end, 0);
        write(central_);
        write(end);
        return ok_;
    }

private:
    struct Entry {
        std::string path;
        std::uint32_t at = 0, crc = 0, packed = 0, size = 0;
        WORD date = 0x21, time = 0; // (1 Jan 1980)
    };

    std::string header(bool central) const
    {
        std::string s;
        u32(s, central ? 0x02014B50 : 0x04034B50);
        if (central)
            u16(s, 20); // made by: 2.0, DOS
        u16(s, 20);     // needs 2.0
        u16(s, 0x0800); // the name's UTF-8
        u16(s, 8);      // deflated
        u16(s, entry_.time), u16(s, entry_.date);
        u32(s, entry_.crc), u32(s, entry_.packed), u32(s, entry_.size);
        u16(s, static_cast<unsigned>(entry_.path.size())), u16(s, 0);
        if (central) {
            u16(s, 0), u16(s, 0), u16(s, 0);  // comment, disk, internal attributes
            u32(s, 0), u32(s, entry_.at);     // external attributes, the local header
        }
        return s + entry_.path;
    }

    void write(const std::string& data)
    {
        DWORD wrote = 0;
        ok_ = ok_ && WriteFile(file_.get(), data.data(), static_cast<DWORD>(data.size()), &wrote, nullptr) && wrote == data.size();
        size_ += static_cast<std::uint32_t>(data.size());
    }

    File file_;
    Entry entry_;
    std::string packed_, central_;
    Bits bits_{packed_};
    std::uint32_t size_ = 0; // written so far
    unsigned count_ = 0;
    bool ok_ = true;
};

// --- what goes in ------------------------------------------------------------------------------------------------------

// A file to put in, open while the game may still be writing it; not open when it can't be read or is too big
struct Source {
    explicit Source(const std::wstring& path) : file(path, File::For::reading)
    {
        LARGE_INTEGER bytes{};
        ok = file.open() && GetFileSizeEx(file.get(), &bytes) && static_cast<unsigned long long>(bytes.QuadPart) <= kMostBytes &&
             GetFileTime(file.get(), nullptr, nullptr, &written);
        left = ok ? static_cast<std::size_t>(bytes.QuadPart) : 0;
    }
    // its next piece, `most` bytes at most; what it had when it was opened, however much is added meanwhile
    void read(std::string& piece, std::size_t most)
    {
        piece.assign(std::min(left, most), '\0');
        DWORD got = 0;
        if (!piece.empty() && !ReadFile(file.get(), piece.data(), static_cast<DWORD>(piece.size()), &got, nullptr))
            got = 0;
        left = got < piece.size() ? 0 : left - got;
        piece.resize(got);
    }

    File file;
    FILETIME written{};
    std::size_t left = 0;
    bool ok = false;
};

void add(Zip& zip, const std::wstring& name, Source& source)
{
    zip.begin(name, source.written);
    std::string piece;
    do {
        source.read(piece, kPiece);
        zip.put(piece, source.left == 0);
    } while (source.left > 0);
}

bool ends_with(const std::wstring& s, const wchar_t* tail)
{
    const std::size_t n = wcslen(tail);
    return s.size() >= n && _wcsicmp(s.c_str() + s.size() - n, tail) == 0;
}

bool recent(FILETIME written)
{
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    const auto value = [](FILETIME t) { return (static_cast<unsigned long long>(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    return value(now) < value(written) + kRecent;
}

// The files in `folder` (not its folders), their names
std::vector<std::wstring> files_in(const std::wstring& folder)
{
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW found{};
    const HANDLE find = FindFirstFileW((folder + L"\\*").c_str(), &found);
    if (find == INVALID_HANDLE_VALUE)
        return out;
    do {
        if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            out.push_back(found.cFileName);
    } while (FindNextFileW(find, &found));
    FindClose(find);
    std::sort(out.begin(), out.end());
    return out;
}

// A settings file's text without its login lines (user, username, pass, password: commented out or not), as UTF-8
// (vanacore.ini is UTF-16; an account's file is plain)
std::string without_logins(const std::string& bytes)
{
    std::wstring text;
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF && static_cast<unsigned char>(bytes[1]) == 0xFE)
        text.assign(reinterpret_cast<const wchar_t*>(bytes.data() + 2), (bytes.size() - 2) / 2);
    else
        text = wide(bytes.compare(0, 3, "\xEF\xBB\xBF") == 0 ? bytes.substr(3) : bytes, CP_UTF8);
    static const std::wregex kLogin(L"^\\s*[;#]*\\s*(user(name)?|pass(word)?)\\s*=", std::regex::icase);
    std::wstring out;
    std::size_t at = 0;
    while (at < text.size()) {
        std::size_t end = text.find(L'\n', at);
        if (end == std::wstring::npos)
            end = text.size();
        std::wstring line = text.substr(at, end - at);
        if (!line.empty() && line.back() == L'\r')
            line.pop_back();
        if (!std::regex_search(line, kLogin))
            out += line + L"\n";
        at = end + 1;
    }
    return utf8(out);
}

std::vector<std::wstring> folders_in(const std::wstring& folder)
{
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW found{};
    const HANDLE find = FindFirstFileW((folder + L"\\*").c_str(), &found);
    if (find == INVALID_HANDLE_VALUE)
        return out;
    do {
        if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 && found.cFileName[0] != L'.')
            out.push_back(found.cFileName);
    } while (FindNextFileW(find, &found));
    FindClose(find);
    std::sort(out.begin(), out.end());
    return out;
}

void add_logs(Zip& zip, const std::wstring& dir)
{
    // logs\: the .log files always, the stats .csv/.txt files from the last 3 days, never the chat logs (chatlog.*:
    // everything said in game, tells too)
    for (const std::wstring& name : files_in(dir + L"\\logs")) {
        const bool log = ends_with(name, L".log"), stats = ends_with(name, L".csv") || ends_with(name, L".txt");
        if (_wcsnicmp(name.c_str(), L"chatlog.", 8) == 0 || (!log && !stats))
            continue;
        Source source(dir + L"\\logs\\" + name);
        if (source.ok && (log || recent(source.written)))
            add(zip, L"vanacore/logs/" + name, source);
    }
}

void add_scripts(Zip& zip, const std::wstring& dir)
{
    for (const std::wstring& name : files_in(dir + L"\\scripts")) {
        if (!ends_with(name, L".txt"))
            continue;
        Source source(dir + L"\\scripts\\" + name);
        if (source.ok)
            add(zip, L"vanacore/scripts/" + name, source);
    }
}

// The settings files, by their place in VanaCore's folder (a private server's is servers\<id>\vanacore.ini)
void add_settings(Zip& zip, const std::wstring& dir, const std::vector<std::wstring>& settings)
{
    std::vector<std::wstring> done;
    for (const std::wstring& file : settings) {
        std::wstring name = file.size() > dir.size() + 1 && _wcsnicmp(file.c_str(), (dir + L"\\").c_str(), dir.size() + 1) == 0
                                ? file.substr(dir.size() + 1)
                                : file.substr(file.find_last_of(L"\\/") + 1);
        std::replace(name.begin(), name.end(), L'\\', L'/');
        if (std::any_of(done.begin(), done.end(), [&](const std::wstring& d) { return _wcsicmp(d.c_str(), name.c_str()) == 0; }))
            continue;
        Source source(file);
        if (!source.ok)
            continue;
        done.push_back(name);
        std::string text;
        source.read(text, source.left); // (whole: a settings file is small)
        zip.begin(L"vanacore/" + name, source.written);
        zip.put(without_logins(text), true);
    }
}

void add_events(Zip& zip)
{
    const std::string text = windows_events();
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    zip.begin(L"vanacore/windows-events.txt", now);
    zip.put(text, true);
}

// The settings files in `folder`, after `out`'s
void settings_of(const std::wstring& folder, std::vector<std::wstring>& out)
{
    static constexpr const wchar_t* kNot[] = {L"vanacore.example.ini", L"vanacore.presets.ini", L"vanacore.hudpresets.ini"};
    for (const std::wstring& name : files_in(folder))
        if (_wcsnicmp(name.c_str(), L"vanacore", 8) == 0 && ends_with(name, L".ini") &&
            std::none_of(std::begin(kNot), std::end(kNot), [&](const wchar_t* each) { return _wcsicmp(name.c_str(), each) == 0; }))
            out.push_back(folder + L"\\" + name);
}

} // namespace

std::vector<std::wstring> settings_in(const std::wstring& dir)
{
    std::vector<std::wstring> out;
    settings_of(dir, out);
    for (const std::wstring& server : folders_in(dir + L"\\servers"))
        settings_of(dir + L"\\servers\\" + server, out);
    return out;
}

bool events_wanted(const std::wstring& ini)
{
    return GetPrivateProfileIntW(L"logging", L"support.events", 1, ini.c_str()) != 0;
}

bool package(const std::wstring& dir, const std::vector<std::wstring>& settings, bool events, const std::wstring& zip, std::wstring& error)
{
    CreateDirectoryW(zip.substr(0, zip.find_last_of(L'\\')).c_str(), nullptr);
    const std::wstring part = zip + L".part"; // (put in the last one's place when it's whole)
    bool whole = false;
    try {
        Zip out(part);
        if (!out.open()) {
            error = L"Couldn't write " + zip + L" (Windows error " + std::to_wstring(GetLastError()) + L")";
            return false;
        }
        add_logs(out, dir);
        add_scripts(out, dir);
        add_settings(out, dir, settings);
        if (events)
            add_events(out);
        whole = out.finish();
        if (!whole)
            error = L"Couldn't write " + zip + L": is the disk full?";
    } catch (const std::exception&) {
        error = L"Couldn't make " + zip + L": there wasn't enough memory";
    }
    if (whole && !MoveFileExW(part.c_str(), zip.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        error = L"Couldn't write " + zip + L" (Windows error " + std::to_wstring(GetLastError()) + L"): is it open somewhere?";
        whole = false;
    }
    if (!whole)
        DeleteFileW(part.c_str());
    return whole;
}

} // namespace vanacore::support
