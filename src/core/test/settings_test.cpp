// settings.cpp / ini.cpp: the game's session copy of its settings file (VanaCore.exe's --ini, the launcher's for the
// account, else vanacore.ini). Touches temp files only (TMP/TEMP are pointed at a folder of its own), never the game, a
// vanacore.ini of anyone's or the GPU.
//
//   VanaCore.SettingsTest.exe        exit code 0: every check passed

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include <vanacore/settings_file.hpp>

#include "../ini.hpp"
#include "../settings.hpp"

namespace vanacore::log {
// settings.cpp's log lines, to the console here
void write(const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    wprintf(L"    log: ");
    vwprintf(format, args);
    wprintf(L"\n");
    va_end(args);
}
} // namespace vanacore::log

namespace {

int g_failed = 0;

void check(bool ok, const char* what)
{
    printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++g_failed;
}

std::string read_bytes(const std::wstring& path)
{
    std::string bytes;
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return bytes;
    char buffer[4096];
    DWORD read = 0;
    while (ReadFile(file, buffer, sizeof(buffer), &read, nullptr) && read != 0)
        bytes.append(buffer, read);
    CloseHandle(file);
    return bytes;
}

// a UTF-16 file's text (after its byte order mark)
std::wstring read_text(const std::wstring& path)
{
    const std::string bytes = read_bytes(path);
    if (bytes.size() < 2)
        return std::wstring();
    std::wstring text((bytes.size() - 2) / 2, L'\0');
    memcpy(text.data(), bytes.data() + 2, text.size() * 2);
    return text;
}

// What an external editor does: the whole file at once, UTF-16 with its byte order mark as the launcher writes it
void write_utf16(const std::wstring& path, const std::wstring& text)
{
    std::string bytes("\xFF\xFE", 2);
    bytes.append(reinterpret_cast<const char*>(text.data()), text.size() * 2);
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        printf("FAIL: couldn't write a test file\n");
        ++g_failed;
        return;
    }
    DWORD written = 0;
    WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(file);
}

std::wstring value(const std::wstring& path, const wchar_t* section, const wchar_t* key)
{
    wchar_t text[256] = {};
    GetPrivateProfileStringW(section, key, L"<none>", text, 256, path.c_str());
    return text;
}

bool exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool bom(const std::wstring& path)
{
    const std::string bytes = read_bytes(path);
    return bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF && static_cast<unsigned char>(bytes[1]) == 0xFE;
}

// no comment anywhere: no ; in the file at all (none of these tests' values has one)
bool plain(const std::wstring& path)
{
    const std::wstring text = read_text(path);
    return !text.empty() && text.find(L';') == std::wstring::npos;
}

// Many keys in one call (a preset loaded) leave the file as one call each does
void many_at_once(const std::wstring& folder)
{
    namespace ini = vanacore::ini;
    const std::wstring laid_out = L"; a note\r\n[graphics]\r\neffects = 1 ; on\r\n;shadows=2\r\nbloom=3\r\n\r\n[client]\r\nchat.x=5\r\n";
    const std::vector<ini::Change> many = {{L"graphics", L"effects", L"0"}, {L"graphics", L"shadows", L"1"},
                                           {L"graphics", L"bloom", L"", true}, {L"graphics", L"fog", L"4"},
                                           {L"client", L"chat.x", L"6"}, {L"client", L"chat.x", L"7"}, {L"vana", L"preset", L"A"},
                                           {L"client", L"none", L"", true}};
    const std::wstring once = folder + L"\\once.ini", each = folder + L"\\each.ini";
    write_utf16(once, laid_out);
    write_utf16(each, laid_out);
    bool written = ini::set(once, many);
    for (const ini::Change& change : many)
        written = ini::set(each, change.section.c_str(), change.key.c_str(), change.gone ? nullptr : change.value.c_str()) && written;
    check(written && read_text(once) == read_text(each) && value(once, L"client", L"chat.x") == L"7" &&
              value(once, L"graphics", L"bloom") == L"<none>" && value(once, L"vana", L"preset") == L"A",
          "many keys set at once are as each set alone");
    DeleteFileW(once.c_str());
    DeleteFileW(each.c_str());
}

// settings::tick looks once a second
void next_look()
{
    Sleep(1100);
    vanacore::settings::tick();
}

} // namespace

// 9. the settings file can't be written: read-only, or another program has it open
void refused(const std::wstring& mine, const std::wstring& shared)
{
    namespace settings = vanacore::settings;
    namespace ini = vanacore::ini;
    const auto held = [&] { return CreateFileW(mine.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); };

    write_utf16(mine, L"[graphics]\r\nbloom=1\r\n");
    std::wstring copy = settings::install(mine, shared);
    check(ini::set(copy, L"graphics", L"bloom", L"2"), "a change made while another program has the file");
    HANDLE other = held();
    check(!ini::save(true) && ini::waiting(), "it can't be saved: kept to try again");
    check(!settings::reload(), "reload is refused meanwhile");
    check(value(copy, L"graphics", L"bloom") == L"2", "and the game keeps the change");
    CloseHandle(other);
    check(settings::reload() && value(copy, L"graphics", L"bloom") == L"2" && value(mine, L"graphics", L"bloom") == L"2",
          "with the file free, reload saves it first");

    check(ini::set(copy, L"graphics", L"bloom", L"3"), "a change just before the game ends, the file held for half a second more");
    other = held();
    std::thread release([&] { Sleep(600); CloseHandle(other); });
    settings::shutdown();
    release.join();
    check(value(mine, L"graphics", L"bloom") == L"3" && !exists(copy), "it's saved once the file is free");

    copy = settings::install(mine, shared);
    SetFileAttributesW(mine.c_str(), FILE_ATTRIBUTE_READONLY);
    check(ini::set(copy, L"graphics", L"bloom", L"4"), "a change with the file read-only");
    std::wstring told;
    int times = 0;
    for (const ULONGLONG until = GetTickCount64() + 22000; GetTickCount64() < until; Sleep(100)) {
        settings::tick();
        if (const std::wstring name = settings::unsaved(); !name.empty())
            told = name, ++times;
    }
    check(times == 1 && told == mine.substr(mine.find_last_of(L'\\') + 1), "the player is to be told, once, with the file's name");
    const ULONGLONG at = GetTickCount64();
    settings::shutdown();
    check(GetTickCount64() - at < 2500 && !exists(copy), "the game ends all the same, in under 2.5 seconds");
    check(value(mine, L"graphics", L"bloom") == L"3", "a read-only file stays as it was");
    SetFileAttributesW(mine.c_str(), FILE_ATTRIBUTE_NORMAL);

    copy = settings::install(mine, shared);
    check(ini::set(copy, L"graphics", L"bloom", L"5"), "a change with the file deleted");
    DeleteFileW(mine.c_str());
    settings::shutdown();
    check(!exists(mine), "a deleted settings file stays deleted");
}

// 10. a settings file that isn't UTF-16: what's written is in the file's own encoding, every other byte as it was
void encodings(const std::wstring& path)
{
    namespace ini = vanacore::ini;
    const auto put = [&](const std::string& bytes) {
        const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD written = 0;
        WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
        CloseHandle(file);
    };
    const std::vector<ini::Change> changes{{L"client", L"folder", L"caf\u00e9"}, {L"client", L"name", L"\u6771\u4eac"}, {L"new", L"key", L"\u00e9"}};
    put("\xEF\xBB\xBF[client]\n; \xC3\xBC note\nfolder=x\n;name=y\n");
    check(ini::set(path, changes), "a UTF-8 file (with its byte order mark) changed");
    check(read_bytes(path) == "\xEF\xBB\xBF[client]\n; \xC3\xBC note\nfolder=caf\xC3\xA9\nname=\xE6\x9D\xB1\xE4\xBA\xAC\n\n[new]\nkey=\xC3\xA9\n",
          "what's written is UTF-8, the rest as it was");
    std::vector<ini::Value> values;
    check(ini::load(path, values) && values.size() == 3 && values[0].value == L"caf\u00e9" && values[1].value == L"\u6771\u4eac", "and is read back");
    put("[client]\r\n; \xFC\x81 note\r\nfolder=x");
    check(ini::set(path, {{L"client", L"folder", L"y"}, {L"client", L"other", L"1"}}), "a file without a mark changed");
    check(read_bytes(path) == "[client]\r\n; \xFC\x81 note\r\nfolder=y\r\nother=1\r\n", "the rest of it is as it was, byte for byte");
    DeleteFileW(path.c_str());
}

// 11. a zone's own lighting: keys held in the copy, and put back, with the copy or the file not to be had meanwhile
void holding(const std::wstring& mine, const std::wstring& shared)
{
    namespace settings = vanacore::settings;
    namespace ini = vanacore::ini;
    const auto open = [](const std::wstring& path, DWORD share) { return CreateFileW(path.c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, 0, nullptr); };
    const std::vector<ini::Change> zone{{L"graphics", L"night", L"9"}, {L"graphics", L"haze", L"8"}, {L"graphics", L"moon", L"", true}};

    write_utf16(mine, L"[graphics]\r\nnight=1\r\nmoon=2\r\n");
    const std::wstring copy = settings::install(mine, shared);
    const auto is = [&](const wchar_t* night, const wchar_t* haze, const wchar_t* moon) {
        return value(copy, L"graphics", L"night") == night && value(copy, L"graphics", L"haze") == haze && value(copy, L"graphics", L"moon") == moon;
    };
    check(ini::release() == 0, "nothing held: none put back");
    HANDLE other = open(copy, FILE_SHARE_READ);
    check(!ini::hold(zone), "a zone's lighting can't be held while the copy can't be written");
    CloseHandle(other);
    check(is(L"1", L"<none>", L"2") && !ini::held(L"graphics", L"night"), "and none of it is");
    check(ini::set(copy, L"graphics", L"night", L"3"), "so a change to one of its keys");
    check(ini::save(true) && value(mine, L"graphics", L"night") == L"3", "is saved as any other");

    check(ini::hold(zone) && is(L"9", L"8", L"<none>") && ini::held(L"Graphics", L"NIGHT"), "held all at once");
    check(ini::set(copy, L"graphics", L"night", L"7") && ini::save(true) && value(mine, L"graphics", L"night") == L"3", "a change meanwhile is the zone's alone");
    other = open(mine, 0);
    check(ini::release() == -1 && is(L"7", L"8", L"<none>") && ini::held(L"graphics", L"night"), "the file can't be read: they stay held, as they are");
    CloseHandle(other);
    other = open(copy, FILE_SHARE_READ);
    check(ini::release() == -1 && ini::held(L"graphics", L"haze"), "the copy can't be written: held still");
    CloseHandle(other);
    check(ini::release() == 3 && is(L"3", L"<none>", L"2") && !ini::held(L"graphics", L"night"), "then put back as the file has them");
    check(ini::release() == 0, "once");

    check(ini::set(copy, L"graphics", L"night", L"4") && ini::set(copy, L"graphics", L"moon", nullptr) && ini::hold(zone), "held with a change not saved yet");
    other = open(mine, FILE_SHARE_READ);
    check(ini::release() == 3 && is(L"4", L"<none>", L"<none>"), "put back as the file is to get them, the file held or not");
    CloseHandle(other);
    check(ini::save(true) && value(mine, L"graphics", L"night") == L"4" && value(mine, L"graphics", L"moon") == L"<none>", "and it gets them");
    settings::shutdown();
}

// 12. the save during play doesn't keep a frame waiting, whatever has the file
void no_frame_waits(const std::wstring& mine, const std::wstring& shared)
{
    namespace settings = vanacore::settings;
    namespace ini = vanacore::ini;
    write_utf16(mine, L"[graphics]\r\nbloom=1\r\n");
    const std::wstring copy = settings::install(mine, shared);
    // the longest settings::tick of `for_ms`
    const auto longest = [](DWORD for_ms) {
        ULONGLONG most = 0;
        for (const ULONGLONG until = GetTickCount64() + for_ms; GetTickCount64() < until; Sleep(10)) {
            const ULONGLONG at = GetTickCount64();
            settings::tick();
            most = (std::max)(most, GetTickCount64() - at);
        }
        return most;
    };
    std::atomic<int> step{0};
    std::thread another([&] { // (a mutex is a thread's: another thread is another program)
        const vanacore::settings_file::Lock lock(mine);
        step = lock.held() ? 1 : -1;
        while (step != 2)
            Sleep(5);
    });
    while (step == 0)
        Sleep(5);
    check(step == 1 && ini::set(copy, L"graphics", L"bloom", L"2"), "a change while another program stopped with the file's lock");
    ULONGLONG most = longest(3800);
    printf("  (the longest frame: %llu ms)\n", most);
    check(most < 100 && ini::waiting() && value(mine, L"graphics", L"bloom") == L"1", "no frame waits for it, and nothing is written without it");
    check(ini::set(copy, L"graphics", L"bloom", L"3") && ini::set(mine, L"graphics", L"other", L"1") == false, "changed again meanwhile");
    step = 2;
    another.join();
    check(ini::set(mine, L"graphics", L"other", L"1"), "another key changed in the file by something else");
    longest(3800);
    check(!ini::waiting() && value(mine, L"graphics", L"bloom") == L"3" && value(mine, L"graphics", L"other") == L"1", "the lock free, both are in the file");

    const HANDLE file = CreateFileW(mine.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    OVERLAPPED whole{};
    LockFileEx(file, LOCKFILE_EXCLUSIVE_LOCK, 0, MAXDWORD, MAXDWORD, &whole);
    check(ini::set(copy, L"graphics", L"bloom", L"4"), "a change while another program has the file's contents locked");
    most = longest(3800);
    printf("  (the longest frame: %llu ms)\n", most);
    check(most < 100 && ini::waiting(), "no frame waits for that either");
    CloseHandle(file);
    longest(3800);
    check(!ini::waiting() && value(mine, L"graphics", L"bloom") == L"4", "then it's saved");
    settings::shutdown();
}

int main()
{
    namespace settings = vanacore::settings;
    namespace ini = vanacore::ini;

    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring base = std::wstring(temp) + L"VanaCoreSettingsTest." + std::to_wstring(GetCurrentProcessId());
    const std::wstring tmp = base + L"\\tmp";
    CreateDirectoryW(base.c_str(), nullptr);
    CreateDirectoryW(tmp.c_str(), nullptr);
    SetEnvironmentVariableW(L"TMP", tmp.c_str());
    SetEnvironmentVariableW(L"TEMP", tmp.c_str());

    // vanacore.ini as the launcher writes it: comments, a commented-out default, a comment after a value, the credentials
    const std::wstring file = base + L"\\vanacore.ini";
    write_utf16(file, L"; VanaCore's settings\r\n[client]\r\n;ini.upstream=0\r\npol=C:\\Games\\POL\r\nchat.color=#112233\r\n\r\n"
                      L"[server]\r\nuser=someone\r\npassword=secret\r\n\r\n[graphics]\r\n; the master switch\r\n"
                      L"effects=1 ; on by default\r\nrenderer=d3d12\r\n");

    // a copy of a process that ended, left behind
    const std::wstring folder = tmp + L"\\VanaCore";
    CreateDirectoryW(folder.c_str(), nullptr);
    const std::wstring stale = folder + L"\\vanacore.2147483000.ini";
    write_utf16(stale, L"[x]\r\n");
    const std::wstring other = folder + L"\\notes.ini";
    write_utf16(other, L"[x]\r\n");

    // 1. vanacore.ini (no --ini): the copy is made, plain, with the file's settings
    const std::wstring copy = settings::install(file, file);
    check(copy != file, "install returns a path of its own");
    check(copy == folder + L"\\vanacore." + std::to_wstring(GetCurrentProcessId()) + L".ini", "the copy is %TEMP%\\VanaCore\\vanacore.<pid>.ini");
    check(exists(copy), "the copy is there");
    check(!exists(stale), "a copy of a process that has ended is removed");
    check(exists(other), "a file that isn't a copy is left alone");
    check(value(copy, L"client", L"pol") == L"C:\\Games\\POL" && value(copy, L"server", L"password") == L"secret" &&
              value(copy, L"graphics", L"renderer") == L"d3d12",
          "Windows reads the copy as the file");
    check(value(copy, L"graphics", L"effects") == L"1", "a value's comment isn't in the copy (Windows read \"1 ; on by default\")");
    check(plain(copy) && bom(copy), "the copy is plain (no comments), UTF-16 with its byte order mark");
    check(!settings::upstream() && !settings::pending(), "upstream off, nothing pending");
    check(settings::file() == file && settings::shared() == file, "the file and vanacore.ini are one");

    // 2. something else writes the file: the game doesn't see it, and it's pending
    write_utf16(file, L"; VanaCore's settings\r\n[client]\r\n;ini.upstream=0\r\npol=C:\\Games\\POL\r\nchat.color=#112233\r\n\r\n"
                      L"[server]\r\nuser=someone\r\npassword=secret\r\n\r\n[graphics]\r\n; the master switch\r\n"
                      L"effects=0 ; on by default\r\nrenderer=d3d12\r\nantialias=fxaa\r\n");
    check(settings::pending(), "an external write is pending");
    next_look();
    check(value(copy, L"graphics", L"effects") == L"1" && value(copy, L"graphics", L"antialias") == L"<none>",
          "the copy doesn't take it (upstream off)");
    check(settings::pending(), "still pending after a tick");

    // 3. the game writes a key: the file has it and its external edits, the copy has it and none of them; the copy at
    // once, the file a few seconds after the game's last change
    check(ini::set(copy, L"graphics", L"shadows", L"0"), "ini::set on the copy succeeds");
    check(ini::set(copy, L"graphics", L"shadows", L"1 ; a note"), "and again (a slider dragged), with a comment");
    check(value(copy, L"graphics", L"shadows") == L"1", "the copy has it at once, without the comment");
    check(value(file, L"graphics", L"shadows") == L"<none>", "the file doesn't yet");
    check(!settings::pending(), "the game's own change waiting isn't taken for the file's");
    next_look();
    check(value(file, L"graphics", L"shadows") == L"<none>", "a second after, the file still doesn't");
    Sleep(2100);
    settings::tick();
    check(value(file, L"graphics", L"shadows") == L"1", "the key is in the file 3 seconds after the last change, without the comment");
    check(value(file, L"graphics", L"effects") == L"0 ; on by default" && value(file, L"graphics", L"antialias") == L"fxaa",
          "the file keeps the external edits, and its own comments");
    check(value(copy, L"graphics", L"effects") == L"1" && value(copy, L"graphics", L"antialias") == L"<none>",
          "the copy took none of the external edits");
    check(settings::pending(), "still pending");
    check(bom(file) && bom(copy), "UTF-16 byte order marks kept");
    check(ini::set(copy, L"client", L"chat.color", nullptr) && value(copy, L"client", L"chat.color") == L"<none>" && plain(copy),
          "a key removed from the copy is its line taken out");
    ini::save(true);
    check(read_text(file).find(L";chat.color=#112233") != std::wstring::npos, "in vanacore.ini it's commented out where it was");

    many_at_once(folder); // 3b

    // 4. ini.upstream=1 (set on the copy, so also in the file): the next look takes the file
    check(ini::set(copy, L"client", L"ini.upstream", L"1"), "ini.upstream=1 set");
    check(settings::upstream(), "upstream on");
    ini::save(true);
    check(value(file, L"client", L"ini.upstream") == L"1", "ini.upstream=1 is in the file");
    next_look();
    check(value(copy, L"graphics", L"effects") == L"0" && value(copy, L"graphics", L"antialias") == L"fxaa", "taken up");
    check(!settings::pending(), "nothing pending after");
    check(plain(copy), "the copy is still plain");

    // 5. upstream off again; an external write is left; reload() takes it
    check(ini::set(copy, L"client", L"ini.upstream", L"0"), "ini.upstream=0 set");
    check(!settings::upstream(), "upstream off");
    ini::save(true);
    write_utf16(file, L"[client]\r\nini.upstream=0\r\npol=C:\\Games\\POL\r\n\r\n[server]\r\nuser=someone\r\npassword=secret\r\n\r\n"
                      L"[graphics]\r\neffects=2\r\nrenderer=d3d12\r\nantialias=fxaa\r\nshadows=1\r\n");
    next_look();
    check(value(copy, L"graphics", L"effects") == L"0", "an external write isn't taken up (upstream off)");
    check(settings::pending(), "pending");
    check(settings::reload(), "reload succeeds");
    check(value(copy, L"graphics", L"effects") == L"2", "reload took it up");
    check(!settings::pending(), "nothing pending after reload");

    settings::shutdown();
    check(!exists(copy), "shutdown deletes the copy");

    // 6. an account's own file (--ini, the launcher's: made from its profile, plain): the game reads and writes it alone
    const std::wstring mine = base + L"\\vanacore.b26bdff30f24.ini";
    write_utf16(file, L"[graphics]\r\neffects=9\r\nrenderer=d3d11\r\n\r\n[characters]\r\nmain=Player\r\n");
    write_utf16(mine, L"[client]\r\npol=C:\\Games\\POL\r\n\r\n[ffxi]\r\nresolution.game=2560,1440\r\n\r\n"
                      L"[graphics.effects]\r\ndebug=5\r\n\r\n[graphics]\r\ngrass.rings.show=1\r\n");
    const std::wstring copy2 = settings::install(mine, file);
    check(value(copy2, L"graphics.effects", L"debug") == L"<none>" && value(copy2, L"graphics", L"grass.rings.show") == L"<none>",
          "a debug view saved by an older VanaCore isn't in the copy: the game starts without one");
    check(!settings::pending(), "and the file having it isn't a change pending");
    check(ini::set(copy2, L"graphics.effects", L"debug", L"3"), "a debug view picked");
    ini::save(true);
    check(value(copy2, L"graphics.effects", L"debug") == L"3" && value(mine, L"graphics.effects", L"debug") == L"5",
          "the copy has it, the file never gets it");
    check(settings::reload() && value(copy2, L"graphics.effects", L"debug") == L"3", "reload keeps the view up");
    check(ini::set(copy2, L"graphics.effects", L"debug", nullptr), "the view put away");
    check(settings::file() == mine && settings::shared() == file, "the account's file, and vanacore.ini shared");
    check(value(copy2, L"ffxi", L"resolution.game") == L"2560,1440" && value(copy2, L"graphics", L"effects") == L"<none>" &&
              value(copy2, L"graphics", L"renderer") == L"<none>",
          "the copy is the account's file alone: nothing of vanacore.ini's (a missing key is VanaCore's default)");
    check(ini::set(copy2, L"graphics", L"bloom", L"1 ; my note"), "a setting set");
    check(ini::set(copy2, L"ffxi", L"resolution.game", nullptr), "a setting reset");
    ini::save(true);
    check(value(mine, L"graphics", L"bloom") == L"1" && value(mine, L"ffxi", L"resolution.game") == L"<none>",
          "they go to the account's file, without the comment");
    check(read_text(mine).find(L';') == std::wstring::npos, "which keeps no comment");
    check(value(file, L"graphics", L"bloom") == L"<none>" && value(file, L"graphics", L"effects") == L"9",
          "vanacore.ini isn't touched");
    write_utf16(file, L"[graphics]\r\neffects=5\r\n\r\n[characters]\r\nmain=Player\r\n");
    check(!settings::pending(), "a change to vanacore.ini isn't this game's");
    write_utf16(mine, L"[client]\r\npol=C:\\Games\\POL\r\n\r\n[graphics]\r\nbloom=0\r\n");
    check(settings::pending(), "a hand edit of the account's file is pending");
    check(ini::set(copy2, L"client", L"ini.upstream", L"1"), "upstream on");
    ini::save(true); // (the file is looked at once the game's own changes are in it)
    write_utf16(mine, L"[client]\r\npol=C:\\Games\\POL\r\nini.upstream=1\r\n\r\n[graphics]\r\nbloom=0\r\n");
    next_look();
    check(value(copy2, L"graphics", L"bloom") == L"0", "upstream on: the account's file is watched, and taken up");

    // 7. merge(): another game's settings made this one's
    const std::wstring other_game = folder + L"\\vanacore.2147483001.ini";
    write_utf16(other_game, L"[client]\r\npol=D:\\Elsewhere\\POL\r\nchat.color=#445566 ; theirs\r\n\r\n[graphics]\r\neffects=7\r\n"
                            L"grass=1\r\nrenderer=d3d9\r\n\r\n[vana]\r\nx=1\r\n\r\n[mcp]\r\nport=1\r\n");
    check(ini::set(copy2, L"vana", L"x", L"500"), "this window's place is set here");
    check(ini::set(copy2, L"mcp", L"port", L"47800"), "an MCP port is set here");
    const int changed = settings::merge(other_game);
    check(changed >= 3, "merge reports what it changed");
    check(value(copy2, L"graphics", L"effects") == L"7" && value(copy2, L"graphics", L"grass") == L"1" &&
              value(copy2, L"graphics", L"renderer") == L"d3d9",
          "their settings are taken");
    check(value(copy2, L"client", L"chat.color") == L"#445566", "a value's comment isn't");
    check(value(copy2, L"graphics", L"bloom") == L"<none>", "a setting they haven't is gone (its default)");
    check(value(copy2, L"client", L"pol") == L"C:\\Games\\POL" && value(copy2, L"mcp", L"port") == L"47800" &&
              value(copy2, L"vana", L"x") == L"500",
          "the install's path, MCP and the window's place are kept");
    ini::save(true);
    check(value(mine, L"graphics", L"effects") == L"7" && value(mine, L"graphics", L"bloom") == L"<none>", "the file has it too");
    check(settings::merge(other_game) == 0, "a second merge changes nothing");
    check(settings::merge(folder + L"\\no-such-game.ini") == -1, "a game that isn't there is refused");
    DeleteFileW(other_game.c_str());

    // 8. the copy goes with the game; the file stays, with a change still waiting saved
    check(ini::set(copy2, L"graphics", L"bloom", L"1"), "a change made just before the game ends");
    settings::shutdown();
    check(!exists(copy2), "shutdown deletes the copy");
    check(exists(mine), "the file stays");
    check(value(mine, L"graphics", L"bloom") == L"1", "the change waiting is saved as the game ends");
    check(!exists(copy2 + L".writing"), "no .writing file left");

    refused(mine, file); // 9
    encodings(mine); // 10
    holding(mine, file); // 11
    no_frame_waits(mine, file); // 12

    // cleanup: temp files only
    for (const std::wstring& path : {file, mine, other})
        DeleteFileW(path.c_str());
    RemoveDirectoryW(folder.c_str());
    RemoveDirectoryW(tmp.c_str());
    RemoveDirectoryW(base.c_str());

    printf("\n%s (%d failed)\n", g_failed == 0 ? "PASS" : "FAIL", g_failed);
    return g_failed == 0 ? 0 : 1;
}
