#include "releases.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cwctype>

#include "version.h"

namespace vcapp::releases {

namespace {

constexpr wchar_t kPage[] = L"https://github.com/" VCAPP_GITHUB_REPO L"/releases";
constexpr wchar_t kRefs[] = L"https://github.com/" VCAPP_GITHUB_REPO L".git/info/refs?service=git-upload-pack";
constexpr std::size_t kMostFeed = 4u << 20, kMostRefs = 8u << 20;

void append_utf8(std::string& out, unsigned code)
{
    if (code < 0x80)
        out += static_cast<char>(code);
    else if (code < 0x800)
        out += {static_cast<char>(0xC0 | (code >> 6)), static_cast<char>(0x80 | (code & 0x3F))};
    else if (code < 0x10000)
        out += {static_cast<char>(0xE0 | (code >> 12)), static_cast<char>(0x80 | ((code >> 6) & 0x3F)), static_cast<char>(0x80 | (code & 0x3F))};
    else
        out += {static_cast<char>(0xF0 | (code >> 18)), static_cast<char>(0x80 | ((code >> 12) & 0x3F)), static_cast<char>(0x80 | ((code >> 6) & 0x3F)),
                static_cast<char>(0x80 | (code & 0x3F))};
}

// &amp; &lt; &#39; &#x2019; and the like as the characters they stand for (XML's and the few of HTML's GitHub writes)
std::string unescaped(const std::string& s)
{
    static const struct {
        const char* name;
        unsigned code;
    } kNamed[] = {{"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '}};
    std::string out;
    out.reserve(s.size());
    for (std::size_t at = 0; at < s.size(); ++at) {
        const std::size_t end = s[at] == '&' ? s.find(';', at) : std::string::npos;
        if (end == std::string::npos || end - at > 10 || end - at < 2) {
            out += s[at];
            continue;
        }
        const std::string name = s.substr(at + 1, end - at - 1);
        unsigned code = 0;
        if (name[0] == '#')
            code = static_cast<unsigned>(name.size() > 1 && (name[1] == 'x' || name[1] == 'X') ? std::strtoul(name.c_str() + 2, nullptr, 16)
                                                                                                : std::strtoul(name.c_str() + 1, nullptr, 10));
        else
            for (const auto& n : kNamed)
                if (name == n.name)
                    code = n.code;
        if (code == 0 || code > 0x10FFFF) {
            out += s[at];
            continue;
        }
        append_utf8(out, code);
        at = end;
    }
    return out;
}

// The text between `open` and `close` after `from` and before `to`, "" when it isn't there
std::string between(const std::string& s, const char* open, const char* close, std::size_t from, std::size_t to)
{
    std::size_t a = s.find(open, from);
    if (a == std::string::npos || a >= to)
        return {};
    a += std::char_traits<char>::length(open);
    const std::size_t b = s.find(close, a);
    return b == std::string::npos || b > to ? std::string() : s.substr(a, b - a);
}

// Runs of spaces and line ends as one space, none at the ends; UTF-16
std::wstring tidy(const std::string& s)
{
    std::string out;
    for (const char c : unescaped(s)) {
        const bool space = c == ' ' || c == '\n' || c == '\r' || c == '\t';
        if (!space)
            out += c;
        else if (!out.empty() && out.back() != ' ')
            out += ' ';
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return net::wide(out);
}

// A release's notes as GitHub's feed has them (its Markdown made HTML) back into lines: h3 and smaller a heading, li a
// bullet (a bold start its label), p a line of text. The release's own title (h1, h2) is left out, every other tag
// dropped and its text kept.
std::vector<Line> lines_of(const std::string& html)
{
    std::vector<Line> out;
    Line line;
    std::string text, label;
    bool open = false, in_label = false;
    const auto flush = [&] {
        if (open) {
            line.text = tidy(text), line.label = tidy(label);
            if (!line.text.empty() || !line.label.empty())
                out.push_back(line);
        }
        open = in_label = false;
        text.clear(), label.clear();
    };
    const auto start = [&](Line::Kind kind) {
        flush();
        open = true;
        line = Line{};
        line.kind = kind;
    };
    for (std::size_t at = 0; at < html.size();) {
        if (html[at] != '<') {
            if (open)
                (in_label ? label : text) += html[at];
            ++at;
            continue;
        }
        const std::size_t end = html.find('>', at);
        if (end == std::string::npos)
            break;
        std::string tag = html.substr(at + 1, end - at - 1);
        at = end + 1;
        const bool closing = !tag.empty() && tag[0] == '/';
        tag = tag.substr(closing ? 1 : 0, tag.find_first_of(" \t\r\n/", closing ? 1 : 0) - (closing ? 1 : 0));
        std::transform(tag.begin(), tag.end(), tag.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const bool bullet = open && line.kind == Line::kBullet;
        if (tag == "h1" || tag == "h2") {
            flush();
        } else if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '3' && tag[1] <= '6') {
            closing ? flush() : start(Line::kHeading);
        } else if (tag == "li") {
            closing ? flush() : start(Line::kBullet);
        } else if (tag == "p" && !bullet) { // (a bullet's own paragraphs are the bullet)
            closing ? flush() : start(Line::kText);
        } else if (tag == "strong" || tag == "b") {
            if (closing)
                in_label = false;
            else if (bullet && label.empty() && text.find_first_not_of(" \t\r\n") == std::string::npos)
                in_label = true;
        } else if (tag == "br" && open) {
            (in_label ? label : text) += ' ';
        }
    }
    flush();
    return out;
}

} // namespace

bool is_version(const std::wstring& text)
{
    if (text.empty() || text.size() > 24 || text.find_first_not_of(L"0123456789.") != std::wstring::npos)
        return false;
    return text.front() != L'.' && text.back() != L'.' && text.find(L"..") == std::wstring::npos;
}

bool latest(net::Http& http, std::wstring& tag)
{
    static const std::wstring kTag = L"/releases/tag/";
    std::wstring landed;
    if (!http.head(std::wstring(kPage) + L"/latest", &landed))
        return false;
    const std::size_t at = landed.rfind(kTag);
    if (at == std::wstring::npos)
        return false; // (no release at all lands on the releases page itself)
    tag = landed.substr(at + kTag.size());
    tag = tag.substr(0, tag.find_first_of(L"?#"));
    return tag.size() > 1 && tag[0] == L'v' && is_version(tag.substr(1));
}

std::wstring installer(const std::wstring& version)
{
    return std::wstring(kPage) + L"/download/v" + version + L"/VanaCoreInstaller.exe";
}

std::vector<Entry> parse_feed(const std::string& xml)
{
    std::vector<Entry> out;
    for (std::size_t at = xml.find("<entry>"); at != std::string::npos; at = xml.find("<entry>", at + 1)) {
        std::size_t to = xml.find("</entry>", at);
        to = to == std::string::npos ? xml.size() : to;
        Entry e;
        // (its page's address ends in its tag: <link rel="alternate" type="text/html" href=".../releases/tag/v0.9.48"/>)
        e.tag = net::wide(unescaped(between(xml, "/releases/tag/", "\"", at, to)));
        e.updated = between(xml, "<updated>", "</updated>", at, to);
        const std::size_t content = xml.find("<content", at);
        if (content != std::string::npos && content < to)
            e.lines = lines_of(unescaped(between(xml, ">", "</content>", content, to)));
        if (!e.tag.empty())
            out.push_back(std::move(e));
    }
    return out;
}

bool feed(net::Http& http, const std::wstring& after, std::vector<Entry>& out)
{
    out.clear();
    // (a tag is put in the address only when every character of it can go there as it is: ours all can)
    if (after.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_") != std::wstring::npos)
        return false;
    std::string body;
    if (!http.get(std::wstring(kPage) + L".atom" + (after.empty() ? L"" : L"?after=" + after), L"application/atom+xml", kMostFeed, body, nullptr) ||
        body.find("<feed") == std::string::npos)
        return false;
    out = parse_feed(body);
    return true;
}

std::vector<std::wstring> parse_versions(const std::string& refs)
{
    // a line each: "<its length, 4 hex digits><the commit, 40 hex digits> refs/tags/v0.9.48"; a tag that is its own object
    // (none of ours) has a second line ending ^{}
    static const std::string kTag = " refs/tags/v";
    std::vector<std::wstring> out;
    for (std::size_t at = refs.find(kTag); at != std::string::npos; at = refs.find(kTag, at + 1)) {
        const std::size_t from = at + kTag.size();
        const std::wstring version = net::wide(refs.substr(from, refs.find_first_of("\n^", from) - from));
        if (is_version(version) && std::find(out.begin(), out.end(), version) == out.end())
            out.push_back(version);
    }
    return out;
}

bool versions(net::Http& http, std::vector<std::wstring>& out)
{
    std::string body;
    out.clear();
    if (!http.get(kRefs, L"*/*", kMostRefs, body, nullptr) || body.find("# service=git-upload-pack") == std::string::npos)
        return false;
    out = parse_versions(body);
    return true;
}

} // namespace vcapp::releases
