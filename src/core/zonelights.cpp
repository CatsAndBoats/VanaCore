#include "zonelights.hpp"

#include "../gfx/vanacore_gfx.h"
#include "log.hpp"

#include <windows.h>

#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>

namespace vanacore::zonelights {

namespace {

constexpr std::uint32_t kEnd = 0x00, kDirectory = 0x01, kGenerator = 0x05, kKeyframes = 0x19;
constexpr std::uint8_t kSetup = 0x01, kColor = 0x16, kPointLight = 0x58, kTimePower = 0x6C; // a generator's second stream's
constexpr std::uint8_t kPointLightElement = 0x47;
constexpr std::size_t kMostLights = 512, kMostPlaces = 2048;

std::uint32_t u32(const std::uint8_t* p)
{
    std::uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

float f32(const std::uint8_t* p)
{
    float v;
    std::memcpy(&v, p, 4);
    return v;
}

// What a generator's second stream says of it
struct Setup {
    const std::uint8_t* at = nullptr; // its position
    std::uint8_t element = 0;
    std::uint32_t color = 0x80808080u, curve = 0;
    float range = 10.0f;
};

// The stream from `offset` of the section (its header included, `length` bytes): operations of a byte and a length in 4-byte
// words (5 bits), ended by a 0
Setup read_setup(const std::uint8_t* section, std::size_t length, std::size_t offset)
{
    Setup s;
    while (offset + 4 <= length) {
        const std::uint32_t head = u32(section + offset);
        const std::uint8_t op = head & 0xFF;
        const std::size_t size = (head >> 8 & 0x1F) * 4;
        if (op == 0 || size == 0 || offset + size > length)
            break;
        const std::uint8_t* p = section + offset;
        if (op == kSetup && size >= 36)
            s.at = p + 20, s.element = p[33];
        else if (op == kColor && size >= 8)
            s.color = u32(p + 4);
        else if (op == kPointLight && size >= 8)
            s.range = f32(p + 4);
        else if (op == kTimePower && size >= 12)
            s.curve = u32(p + 8);
        offset += size;
    }
    return s;
}

// A keyframe section's pairs (a time from 0, rising, to 1; its value)
std::vector<float> read_pairs(const std::uint8_t* p, std::size_t length)
{
    std::vector<float> pairs;
    float last = -1.0f;
    for (std::size_t at = 0; at + 8 <= length && pairs.size() < 64; at += 8) {
        const float time = f32(p + at), value = f32(p + at + 4);
        if (!(time > last) || !(time <= 1.0f) || !std::isfinite(value))
            break;
        pairs.push_back(time), pairs.push_back(value);
        last = time;
    }
    return pairs;
}

Zone g_zone;
float g_sent = -1.0f; // the minute the lights were last given for; under 0: not yet

// The flames found here (set): cache\flames\<zone>.txt, a flame a line (x height y as the world is drawn, and its size: its
// widest draw's radius, left out by an older file); seeded once the zone's
// places are given (update), and written again when more are found (checked every kFlamesEvery ms)
constexpr unsigned kFlamesMost = 256;
constexpr ULONGLONG kFlamesEvery = 5000;
std::wstring g_flames;          // the file; empty: none (no zone)
bool g_flames_seed = false;     // to be given once the zone's places are
unsigned g_flames_saved = 0;    // how many it holds
float g_flames_sizes = 0.0f;    // ... their sizes added up (written again when they grow)
ULONGLONG g_flames_at = 0;

void seed_flames(unsigned zone)
{
    g_flames_seed = false;
    std::vector<float> xyz;
    std::ifstream in(g_flames);
    std::string line;
    g_flames_sizes = 0.0f;
    while (xyz.size() < kFlamesMost * 4 && std::getline(in, line))
    {
        std::istringstream row(line);
        float x, h, y, size = 0.0f;
        if (!(row >> x >> h >> y))
            continue;
        row >> size;
        xyz.insert(xyz.end(), {x, h, y, size});
        g_flames_sizes += size;
    }
    g_flames_saved = static_cast<unsigned>(xyz.size() / 4);
    if (xyz.empty())
        return;
    vanacore_gfx_seed_lamp_flames(xyz.data(), g_flames_saved);
    log::write(L"Graphics: zone %u's lamps: %u flames found before (cache\\flames), lit from the start", zone, g_flames_saved);
}

void save_flames()
{
    const ULONGLONG now = GetTickCount64();
    if (g_flames.empty() || g_flames_seed || now - g_flames_at < kFlamesEvery)
        return;
    g_flames_at = now;
    float xyz[kFlamesMost * 4];
    const unsigned n = vanacore_gfx_lamp_flames(xyz, kFlamesMost);
    float sizes = 0.0f;
    for (unsigned i = 0; i < n; ++i)
        sizes += xyz[i * 4 + 3];
    if (n < g_flames_saved || (n == g_flames_saved && sizes <= g_flames_sizes + 0.01f))
        return;
    CreateDirectoryW(g_flames.substr(0, g_flames.find_last_of(L'\\')).c_str(), nullptr);
    std::ofstream out(g_flames, std::ios::trunc);
    out.setf(std::ios::fixed), out.precision(3);
    for (unsigned i = 0; i < n; ++i)
        out << xyz[i * 4] << ' ' << xyz[i * 4 + 1] << ' ' << xyz[i * 4 + 2] << ' ' << xyz[i * 4 + 3] << '\n';
    if (out)
        g_flames_saved = n, g_flames_sizes = sizes;
}

unsigned g_zone_id = 0;

} // namespace

void parse(const std::vector<std::uint8_t>& dat, Zone& out)
{
    out = {};
    std::vector<std::uint32_t> directories;
    std::unordered_map<std::uint32_t, std::vector<float>> curves;
    std::vector<std::uint32_t> curve_of; // each light's, by its name (the keyframes can come after the generator)
    std::uint32_t mode = 0, doors = 0;
    std::memcpy(&mode, "mode", 4), std::memcpy(&doors, "door", 4);
    std::size_t at = 0;
    while (at + 16 <= dat.size()) {
        const std::uint8_t* section = dat.data() + at;
        const std::uint32_t info = u32(section + 4), type = info & 0x7F;
        const std::size_t length = static_cast<std::size_t>(info >> 7 & 0x7FFFF) * 16;
        if (length < 16 || at + length > dat.size())
            break;
        if (type == kDirectory)
            directories.push_back(u32(section));
        else if (type == kEnd && !directories.empty())
            directories.pop_back();
        else if (type == kKeyframes)
            curves.emplace(u32(section), read_pairs(section + 16, length - 16));
        else if (type == kGenerator && length >= 0x90) {
            const Setup s = read_setup(section, length, u32(section + 0x84));
            const std::uint32_t top = directories.size() > 1 ? directories[1] : 0; // (the first is the zone's own)
            if (s.at != nullptr) {
                const float x = f32(s.at), y = f32(s.at + 4), z = f32(s.at + 8);
                const bool placed = std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && (x != 0.0f || y != 0.0f || z != 0.0f);
                if (placed && s.element == kPointLightElement && top == mode && out.lights.size() < kMostLights) {
                    Light l{{x, y, z},
                            {(s.color & 0xFF) / 128.0f, (s.color >> 8 & 0xFF) / 128.0f, (s.color >> 16 & 0xFF) / 128.0f},
                            s.range,
                            {}};
                    out.lights.push_back(std::move(l));
                    curve_of.push_back(s.curve);
                } else if (placed && s.element != kPointLightElement && top != doors && out.places.size() < kMostPlaces * 3)
                    out.places.insert(out.places.end(), {x, y, z});
            }
        }
        at += length;
    }
    for (std::size_t i = 0; i < out.lights.size(); ++i)
        if (const auto c = curves.find(curve_of[i]); curve_of[i] != 0 && c != curves.end())
            out.lights[i].power = c->second, out.lights[i].hours = lamp_hours(c->second);
}

float power(const std::vector<float>& pairs, float time)
{
    if (pairs.size() < 2)
        return 1.0f;
    if (time <= pairs[0])
        return pairs[1];
    for (std::size_t i = 2; i + 1 < pairs.size(); i += 2)
        if (time <= pairs[i]) {
            const float span = pairs[i] - pairs[i - 2], k = span > 0.0f ? (time - pairs[i - 2]) / span : 1.0f;
            return pairs[i - 1] + (pairs[i + 1] - pairs[i - 1]) * k;
        }
    return pairs.back();
}

bool lamp_hours(const std::vector<float>& pairs)
{
    if (pairs.size() < 2)
        return false;
    const float evening = power(pairs, 20.0f / 24.0f), dawn = power(pairs, 4.0f / 24.0f);
    return evening > 0.0f && dawn > 0.0f && power(pairs, 0.5f) <= 0.05f * std::fmin(evening, dawn);
}

void set(const std::vector<std::uint8_t>& dat, unsigned zone, const std::wstring& dir)
{
    parse(dat, g_zone);
    g_sent = -1.0f;
    g_zone_id = zone;
    g_flames = dat.empty() || zone == 0 ? std::wstring() : dir + L"\\cache\\flames\\" + std::to_wstring(zone) + L".txt";
    g_flames_seed = !g_flames.empty(), g_flames_saved = 0;
    log::write(L"Graphics: zone %u has %u lights and %u other effects of its own (its DAT)", zone,
               static_cast<unsigned>(g_zone.lights.size()), static_cast<unsigned>(g_zone.places.size() / 3));
}

void update(float minute)
{
    save_flames();
    if (g_sent >= 0.0f && std::fabs(minute - g_sent) < 0.5f)
        return;
    g_sent = minute > 0.0f ? minute : 0.0f;
    std::vector<float> lights;
    lights.reserve(g_zone.lights.size() * 9);
    bool hours = false, on = false; // (the zone has street lamps; any of them lit now)
    for (const Light& l : g_zone.lights) {
        // (a curve's power is the game's own units: a street lamp's 2 to 4 when lit, where a light with none has 1 - so as on or off)
        float most = 0.0f;
        for (std::size_t i = 1; i < l.power.size(); i += 2)
            most = std::fmax(most, l.power[i]);
        const float k = l.power.empty() ? 1.0f : most > 0.0f ? power(l.power, g_sent / 1440.0f) / most : 0.0f;
        if (l.hours)
            hours = true, on = on || k > 0.0f;
        lights.insert(lights.end(), {l.at[0], l.at[1], l.at[2], l.range, l.color[0], l.color[1], l.color[2], std::fmax(k, 0.0f),
                                     l.hours ? 1.0f : 0.0f});
    }
    vanacore_gfx_set_zone_lights(lights.data(), static_cast<unsigned>(g_zone.lights.size()), g_zone.places.data(),
                                 static_cast<unsigned>(g_zone.places.size() / 3));
    vanacore_gfx_lamp_hours(!hours || on); // flames not drawn since lit only in the street lamps' hours
    if (g_flames_seed)
        seed_flames(g_zone_id);
}

} // namespace vanacore::zonelights
