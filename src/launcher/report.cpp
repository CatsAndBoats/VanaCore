#include "report.hpp"

#include <vector>

namespace vanacore::out {

LogFile& log()
{
    static LogFile file;
    return file;
}

void note(const std::wstring& message)
{
    log().write(L"[VanaCore.exe] " + message);
}

namespace {

struct Held {
    bool error = false;
    std::wstring message;
    WORD color = 0;
};

std::vector<Held>& held()
{
    static std::vector<Held> lines;
    return lines;
}

} // namespace

void show(const FILE* stream, const std::wstring& message, WORD color)
{
    const HANDLE out = GetStdHandle(stream == stderr ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    if (out == nullptr || out == INVALID_HANDLE_VALUE) { // (no console yet)
        if (held().size() < 200)
            held().push_back({stream == stderr, message, color});
        return;
    }
    write_console_line(out, message, color);
}

void replay()
{
    std::vector<Held> lines;
    lines.swap(held());
    for (Held& line : lines) {
        show(line.error ? stderr : stdout, line.message, line.color);
        wchar_t* const text = line.message.data();
        SecureZeroMemory(text, line.message.size() * sizeof(wchar_t)); // (show's lines may be secrets)
    }
}

void say(const FILE* stream, const std::wstring& message, WORD color)
{
    show(stream, message, color);
    note(message);
}

} // namespace vanacore::out
