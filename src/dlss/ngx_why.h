// NGX's log lines as VanaCore.Dlss.exe reads them: which of them say why something failed, and their text made short enough
// for /vana's message (VanaDlssShared::nr_message). Text alone, nothing of NGX's or Direct3D's.
#pragma once

#include <string>

namespace {

// A path in a line down to its file name (a drive's path: "C:\..." the line is shorter for)
std::string without_dirs(const std::string& line)
{
    std::string out;
    size_t at = 0;
    while (at < line.size()) {
        size_t end = at;
        while (end < line.size() && line[end] != ' ' && line[end] != '\'' && line[end] != '"')
            ++end;
        const std::string token = line.substr(at, end - at);
        const bool path = token.size() > 3 && token[1] == ':' && (token[2] == '\\' || token[2] == '/');
        const size_t slash = token.find_last_of("\\/");
        out += path && slash != std::string::npos ? token.substr(slash + 1) : token;
        if (end < line.size())
            out += line[end];
        at = end + 1;
    }
    return out;
}

// An NGX line without its "[time] [tid][function:line]" front or a closing full stop
std::string ngx_text(const char* message)
{
    std::string line = message;
    size_t at = 0;
    while (at < line.size() && line[at] == '[') {
        const size_t close = line.find(']', at);
        if (close == std::string::npos)
            break;
        at = close + 1;
        while (at < line.size() && line[at] == ' ')
            ++at;
    }
    line.erase(0, at);
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r' || line.back() == ' ' || line.back() == '.'))
        line.pop_back();
    return without_dirs(line);
}

// The lines NGX gives at every start whatever the card, which say nothing of what runs: its look in its own cache for each
// feature's DLL (never there: the DLLs are VanaCore's), its settings file, its kernels, its log's own name. Never one that
// says "error"
bool ngx_noise(const char* message)
{
    std::string lower = message;
    for (char& c : lower)
        c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    if (lower.find("error") != std::string::npos)
        return false;
    for (const char* word : {"from cache", "denial value 0 ", "ngxloadconfig", "loadmappingfiledata", "cubin", "ngxrayreconstruction",
                             "paddedwindownetwork", "setlogfilename", "logging hooks"})
        if (lower.find(word) != std::string::npos)
            return true;
    return false;
}

bool reads_as_why(const std::string& lower)
{
    // "Feature dlssnr failed to load ... from cache": said on every card, where DLSS 5 runs too (ngx_noise)
    if (lower.find("from cache") != std::string::npos)
        return false;
    for (const char* word : {"error", "fail", "unable", "unsupported", "not supported", "denied", "invalid", "refus", "signature",
                             "cannot", "can't", "couldn't", "not allowed", "not found", "out of memory", "mismatch"})
        if (lower.find(word) != std::string::npos)
            return true;
    // NGX's deny list: "Feature dlssnr, denial value 0 for ..." is the allowed one
    const size_t denial = lower.find("denial value ");
    return denial != std::string::npos && denial + 13 < lower.size() && lower[denial + 13] != '0';
}

// NGX's line on a DLL it couldn't load, "nvLoadSignedLibraryW() failed on snippet 'x.dll' missing or corrupted - last error
// <Windows' reason>", as "couldn't load x.dll: <Windows' reason>": as it comes, /vana's message ends before the reason. Any
// other line as it is
std::string ngx_short(const std::string& line)
{
    const std::string snippet = " failed on snippet '", last = " last error";
    const size_t from = line.find(snippet);
    const size_t end = from == std::string::npos ? from : line.find('\'', from + snippet.size());
    const size_t error = end == std::string::npos ? end : line.find(last, end);
    if (error == std::string::npos)
        return line;
    std::string name = line.substr(from + snippet.size(), end - from - snippet.size());
    name.erase(0, name.find_last_of("\\/") + 1); // a folder with a space in its name is still there (without_dirs)
    const size_t reason = line.find_first_not_of(" :", error + last.size());
    return "couldn't load " + name + (reason == std::string::npos ? "" : ": " + line.substr(reason));
}

} // namespace
