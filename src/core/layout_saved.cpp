#include "layout_saved.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <string_view>

#include "ini.hpp"

namespace vanacore::layout::saved {
namespace {

constexpr const wchar_t* kSection = L"addons.layout";
constexpr float kSame = 1.5f; // moves this alike are the same one, each place rounded to a pixel on its own
constexpr std::size_t kNumbers = 11;

// (to_chars and from_chars: the same whatever locale an addon has set)
void add_number(std::string& out, float value)
{
    char text[48];
    const float kept = std::isfinite(value) ? std::round(value * 100.0f) / 100.0f : 0.0f;
    const auto end = std::to_chars(text, text + sizeof text, kept == 0.0f ? 0.0f : kept, std::chars_format::fixed);
    out.append(text, end.ptr);
}

template <class Number>
bool take(std::string_view& text, Number& value)
{
    const auto end = std::from_chars(text.data(), text.data() + text.size(), value);
    if (end.ec != std::errc())
        return false;
    text.remove_prefix(static_cast<std::size_t>(end.ptr - text.data()));
    return true;
}

bool take_char(std::string_view& text, char c)
{
    if (text.empty() || text.front() != c)
        return false;
    text.remove_prefix(1);
    return true;
}

// A name as an ini value can hold it: %XX for what isn't plain ASCII, and for a comment's, a quote's and this format's own
std::string escaped(const std::string& name)
{
    constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (std::size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        const auto byte = static_cast<unsigned char>(c);
        const bool inside = i > 0 && i + 1 < name.size(); // (a space at an end would be trimmed)
        if ((byte > 0x20 || (byte == 0x20 && inside)) && byte < 0x7F && std::string_view("%;\"'|").find(c) == std::string_view::npos)
            out += c;
        else
            out += {'%', kHex[byte >> 4], kHex[byte & 15]};
    }
    return out;
}

std::string unescaped(std::string_view text)
{
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        unsigned byte = 0;
        if (text[i] == '%' && i + 2 < text.size() &&
            std::from_chars(text.data() + i + 1, text.data() + i + 3, byte, 16).ptr == text.data() + i + 3) {
            out += static_cast<char>(byte);
            i += 2;
        } else {
            out += text[i];
        }
    }
    return out;
}

std::string_view until(std::string_view& text, char end)
{
    const std::size_t at = text.find(end);
    const std::string_view part = text.substr(0, at);
    text.remove_prefix(at == std::string_view::npos ? text.size() : at + 1);
    return part;
}

std::string narrow(const std::wstring& text)
{
    std::string out;
    for (const wchar_t c : text)
        out += c < 0x80 ? static_cast<char>(c) : '?';
    return out;
}

// One way across or down: the room there is for something `size` long (about as big as the screen: the screen)
float room(float size, float screen)
{
    return screen - size > screen * 0.1f ? screen - size : screen;
}

} // namespace

std::string encode(const std::string& name, const Place& p)
{
    std::string out;
    for (const float value : {p.x, p.y, p.w, p.h, p.screen_w, p.screen_h, p.scale, p.dx, p.dy, p.size_w, p.size_h}) {
        add_number(out, value);
        out += ',';
    }
    for (const auto& [flag, on] : {std::pair{'t', p.objects}, {'l', p.locked}, {'n', p.no_pointer}, {'f', p.follows}})
        if (on)
            out += flag;
    out += '|';
    for (std::size_t i = 0; i < p.refs.size() && i < kRefs; ++i) {
        out += (i == 0 ? "" : " ") + std::to_string(p.refs[i].key) + ":";
        add_number(out, p.refs[i].x);
        out += ':';
        add_number(out, p.refs[i].y);
    }
    return out + "|" + escaped(p.owner) + "|" + escaped(name);
}

bool decode(const std::string& text, std::string& name, Place& place)
{
    std::string_view rest = text;
    std::string_view numbers = until(rest, '|'), refs = until(rest, '|');
    std::array<float, kNumbers> n{};
    for (float& value : n)
        if (!take(numbers, value) || !take_char(numbers, ',') || !std::isfinite(value))
            return false;
    const auto flag = [&](char c) { return numbers.find(c) != std::string_view::npos; };
    place = Place{};
    place.x = n[0], place.y = n[1], place.w = n[2], place.h = n[3];
    place.screen_w = n[4], place.screen_h = n[5];
    place.scale = std::clamp(n[6], 0.25f, 4.0f);
    place.dx = n[7], place.dy = n[8];
    place.size_w = n[9], place.size_h = n[10];
    place.objects = flag('t'), place.locked = flag('l'), place.no_pointer = flag('n'), place.follows = flag('f');
    while (!refs.empty() && place.refs.size() < kRefs) {
        std::string_view one = until(refs, ' ');
        Ref ref;
        if (take(one, ref.key) && take_char(one, ':') && take(one, ref.x) && take_char(one, ':') && take(one, ref.y))
            place.refs.push_back(ref);
    }
    place.owner = unescaped(until(rest, '|'));
    name = unescaped(rest);
    return !name.empty();
}

Place fit(const Place& place, float screen_w, float screen_h)
{
    Place out = place;
    if (place.screen_w <= 0 || place.screen_h <= 0 || screen_w <= 0 || screen_h <= 0 ||
        (place.screen_w == screen_w && place.screen_h == screen_h))
        return out;
    out.x = place.x / room(place.w, place.screen_w) * room(place.w, screen_w);
    out.y = place.y / room(place.h, place.screen_h) * room(place.h, screen_h);
    out.x = std::round(out.x), out.y = std::round(out.y);
    out.dx = std::round(place.dx * screen_w / place.screen_w);
    out.dy = std::round(place.dy * screen_h / place.screen_h);
    out.screen_w = screen_w, out.screen_h = screen_h;
    for (Ref& ref : out.refs)
        ref.x += out.x - place.x, ref.y += out.y - place.y;
    return out;
}

bool moved(const std::vector<Ref>& from, const std::vector<Ref>& to, float& dx, float& dy)
{
    std::vector<Ref> moves;
    for (const Ref& a : from)
        for (const Ref& b : to)
            if (a.key == b.key)
                moves.push_back({a.key, b.x - a.x, b.y - a.y});
    int most = 0;
    for (const Ref& m : moves) {
        const auto alike = static_cast<int>(std::count_if(moves.begin(), moves.end(), [&](const Ref& other) {
            return std::fabs(other.x - m.x) <= kSame && std::fabs(other.y - m.y) <= kSame;
        }));
        if (alike > most)
            most = alike, dx = m.x, dy = m.y;
    }
    return most > 0;
}

void load(const std::wstring& ini, Places& places)
{
    places.clear();
    std::vector<ini::Value> values;
    if (ini.empty() || !ini::load(ini, values))
        return;
    for (const ini::Value& value : values) {
        const int id = _wtoi(value.key.c_str());
        std::string name;
        Place place;
        if (id <= 0 || _wcsicmp(value.section.c_str(), kSection) != 0 || !decode(narrow(value.value), name, place))
            continue;
        place.id = id;
        places[name] = std::move(place);
    }
}

bool store(const std::wstring& ini, Places& places, const std::map<std::string, int>& names)
{
    int last = 0;
    for (const auto& [name, place] : places)
        last = std::max(last, place.id);
    for (const auto& [name, id] : names)
        last = std::max(last, id);
    std::vector<ini::Change> changes;
    for (const auto& [name, id] : names) {
        const auto found = places.find(name);
        if (found == places.end()) {
            if (id > 0)
                changes.push_back({kSection, std::to_wstring(id), std::wstring(), true});
            continue;
        }
        if (found->second.id == 0)
            found->second.id = ++last;
        const std::string text = encode(name, found->second);
        changes.push_back({kSection, std::to_wstring(found->second.id), std::wstring(text.begin(), text.end()), false});
    }
    return changes.empty() || ini::set(ini, changes);
}

} // namespace vanacore::layout::saved
