#include "pivot_scan.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>

namespace vcapp::pivot_scan {

namespace {

constexpr int kDeep = 4;    // folders down from the root an overlay is looked for
constexpr int kMost = 4000; // folders looked in, in all: a root that's a whole drive doesn't hold the window up for long

std::wstring lower(std::wstring text)
{
    for (wchar_t& c : text)
        c = c == L'/' ? L'\\' : static_cast<wchar_t>(std::towlower(c));
    return text;
}

bool is_folder(const std::wstring& path)
{
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

// `name` (lower case) is `stem` and a number or nothing: rom, rom2, sound9
bool numbered(const std::wstring& name, const wchar_t* stem)
{
    const std::size_t n = wcslen(stem);
    return name.compare(0, n, stem) == 0 && std::all_of(name.begin() + n, name.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; });
}

// What's in `folder`: its folders by name, and whether it's laid out like the FFXI folder (a ROM or sound folder,
// FTABLE.DAT or VTABLE.DAT in it)
struct Listing {
    std::vector<std::wstring> folders;
    bool overlay = false;
};
Listing look(const std::wstring& folder)
{
    Listing out;
    WIN32_FIND_DATAW found{};
    const HANDLE find = FindFirstFileW((folder + L"\\*").c_str(), &found);
    if (find == INVALID_HANDLE_VALUE)
        return out;
    do {
        const std::wstring name = found.cFileName, low = lower(name);
        if (name == L"." || name == L"..")
            continue;
        if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            out.folders.push_back(name);
            out.overlay = out.overlay || numbered(low, L"rom") || numbered(low, L"sound");
        } else {
            out.overlay = out.overlay || low == L"ftable.dat" || low == L"vtable.dat";
        }
    } while (FindNextFileW(find, &found));
    FindClose(find);
    std::sort(out.folders.begin(), out.folders.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    return out;
}

void walk(const std::wstring& root, const std::wstring& under, const Listing& here, int depth, int& looked, std::vector<std::wstring>& found)
{
    for (const std::wstring& folder : here.folders) {
        if (++looked > kMost)
            return;
        const std::wstring name = under.empty() ? folder : under + L"\\" + folder;
        const Listing in = look(root + L"\\" + name);
        if (in.overlay)
            found.push_back(name);
        else if (depth < kDeep)
            walk(root, name, in, depth + 1, looked, found);
    }
}

} // namespace

std::vector<std::wstring> find(const std::wstring& root)
{
    std::vector<std::wstring> found;
    int looked = 0;
    walk(root, L"", look(root), 1, looked, found);
    return found;
}

std::vector<std::wstring> problems(const std::wstring& root, const std::vector<std::wstring>& on, const std::vector<std::wstring>& off)
{
    std::vector<std::wstring> lines;
    const Listing top = look(root);
    if (top.overlay)
        lines.push_back(L"The game files are straight in the pivot folder. Put them in a folder of their own in it, such as pivot\\maps.");
    // the root's own folders that are an overlay, or have one in them
    std::vector<std::wstring> used{L"catseyexi"};
    const auto use = [&](const std::wstring& name) {
        const std::wstring low = lower(name);
        used.push_back(low.substr(0, low.find(L'\\')));
    };
    for (const std::wstring& name : off)
        use(name);
    for (const std::wstring& name : on) {
        const bool full = name.size() > 1 && (name[1] == L':' || name[0] == L'\\' || name[0] == L'/');
        const std::wstring folder = full ? name : root + L"\\" + name;
        if (!full)
            use(name);
        if (!is_folder(folder)) {
            lines.push_back(name + L": its folder is gone. Put it back, or switch it off.");
        } else if (!look(folder).overlay) {
            const std::vector<std::wstring> inside = find(folder);
            lines.push_back(!inside.empty() ? name + L": its files are a folder further in. Switch on " + name + L"\\" + inside[0] + L" instead."
                                            : name + L": no ROM or sound folder in it, so it does nothing.");
        }
    }
    if (!top.overlay)
        for (const std::wstring& name : top.folders)
            if (std::find(used.begin(), used.end(), lower(name)) == used.end())
                lines.push_back(name + L": no ROM or sound folder in it, so it can't be used.");
    return lines;
}

} // namespace vcapp::pivot_scan
