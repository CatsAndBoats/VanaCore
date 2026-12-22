#include "ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <list>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "gui.hpp"
#include "cutscene.hpp"
#include "hideui.hpp"
#include "layout.hpp"

namespace vanacore::ui {
namespace {

std::list<Box> g_boxes; // stable addresses, drawn front to back in creation order
std::unordered_map<int, Box*> g_by_id; // the same boxes by id: every property an addon sets finds its box
int g_next_id = 1;
unsigned g_width = 0;
unsigned g_height = 0;

unsigned g_game_width = 0, g_game_height = 0;

// The block_mouse boxes as last drawn, for input.cpp (which may run on another thread).
std::mutex g_block_lock;
std::vector<RECT> g_block;

// Each group's boxes (Box::group) as Addons > Layout has them drawn (objectscale.hpp), by group, in the interface's pixels. As
// the last frame drew them, for to_own (any thread).
std::mutex g_placed_lock;
std::map<std::string, objectscale::Placed> g_placed;

// A left press over a group's boxes, while it's held: the box it's on, and the mouse then, on the screen and in the
// addon's own pixels
struct Press {
    std::uintptr_t id = 0;
    objectscale::Place place;
    int x = 0, y = 0, own_x = 0, own_y = 0;
    bool carried = false; // its addon moves what it's on with the mouse
};
std::map<std::string, Press> g_presses; // by group (g_placed_lock)

// A rect's colour as 0xAARRGGBB (its style.background: red, green, blue 0-255, opacity 0-1).
std::uint32_t rect_argb(const Box& box)
{
    const float* c = box.style.background;
    const auto channel = [](float v) { return static_cast<std::uint32_t>(std::lround(v < 0 ? 0 : v > 255 ? 255 : v)); };
    return channel(c[3] * 255.0f) << 24 | channel(c[0]) << 16 | channel(c[1]) << 8 | channel(c[2]);
}

// A rect with rounded corners, as a picture: each pixel covered by as much of the shape as its middle
// is inside the edge (a signed distance, so the edge is antialiased). Made again when its size,
// radius or colour changes.
void round_rect(Box& box)
{
    const std::uint32_t argb = rect_argb(box);
    const std::wstring key = L"round " + std::to_wstring(box.width) + L"x" + std::to_wstring(box.height) + L" " +
                             std::to_wstring(box.radius) + L" " + std::to_wstring(argb);
    if (key == box.loaded)
        return;
    box.loaded = key;
    const int w = box.width > 0 ? box.width : 0, h = box.height > 0 ? box.height : 0;
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(w) * h);
    const float r = (std::max)((std::min)(static_cast<float>(box.radius), (std::min)(w, h) / 2.0f), 0.5f); // (a square one too)
    const float half_w = w / 2.0f, half_h = h / 2.0f;
    const float alpha = static_cast<float>(argb >> 24);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            // from the middle, how far past the straight edges' inner box, less the radius
            const float dx = (std::max)(std::fabs(x + 0.5f - half_w) - (half_w - r), 0.0f);
            const float dy = (std::max)(std::fabs(y + 0.5f - half_h) - (half_h - r), 0.0f);
            const float distance = std::sqrt(dx * dx + dy * dy) - r;
            const float cover = distance <= -0.5f ? 1.0f : distance >= 0.5f ? 0.0f : 0.5f - distance;
            pixels[static_cast<std::size_t>(y) * w + x] =
                static_cast<std::uint32_t>(std::lround(alpha * cover)) << 24 | (argb & 0xFFFFFF);
        }
    box.sprite.set_image(std::move(pixels), w, h);
}

// Whether the box is drawn now, at its x and y, in this layer
bool on_screen(const Box& box, bool hidden, int layer)
{
    return box.visible && !hidden && !box.placed && box.layer == layer && !cutscene::hides(box.owner);
}

} // namespace

Box& create(const std::string& owner)
{
    Box& box = g_boxes.emplace_back();
    box.id = g_next_id++;
    box.owner = owner;
    box.style.weight = FW_NORMAL;
    g_by_id[box.id] = &box;
    return box;
}

Box* find(int id)
{
    const auto found = g_by_id.find(id);
    return found != g_by_id.end() ? found->second : nullptr;
}

void destroy(int id)
{
    for (auto it = g_boxes.begin(); it != g_boxes.end(); ++it) {
        if (it->id == id) {
            it->sprite.release();
            g_by_id.erase(id);
            g_boxes.erase(it);
            return;
        }
    }
}

void destroy_owned(const std::string& owner)
{
    for (auto it = g_boxes.begin(); it != g_boxes.end();) {
        if (it->owner == owner) {
            it->sprite.release();
            g_by_id.erase(it->id);
            it = g_boxes.erase(it);
        } else {
            ++it;
        }
    }
}

void refresh(Box& box)
{
    if (box.rect) {
        if (box.radius > 0)
            round_rect(box);
        return;
    }
    if (box.image) {
        // its colour (not its opacity, which it's drawn with) made into the picture
        const std::uint32_t tint = rect_argb(box) & 0xFFFFFF;
        const int across = box.repeat_x > 1 ? box.repeat_x : 1, down = box.repeat_y > 1 ? box.repeat_y : 1;
        const std::wstring key = box.file + L"|" + std::to_wstring(box.width) + L"x" + std::to_wstring(box.height) + L"|" +
                                 std::to_wstring(across) + L"x" + std::to_wstring(down) + L"|" + std::to_wstring(tint);
        if (key == box.loaded)
            return;
        box.loaded = key;
        // one tile's size: the box's over the repeats (its own size when the box has none)
        int width = box.width > 0 ? std::max(1, box.width / across) : 0;
        int height = box.height > 0 ? std::max(1, box.height / down) : 0;
        std::vector<std::uint32_t> pixels;
        if (box.file.empty() || !text::load_image(box.file, width, height, pixels) || width <= 0 || height <= 0) {
            box.sprite.set_image({}, 0, 0);
            return;
        }
        if (across > 1 || down > 1) {
            std::vector<std::uint32_t> tiled(static_cast<size_t>(width) * across * height * down);
            for (int y = 0; y < height * down; ++y)
                for (int x = 0; x < width * across; ++x)
                    tiled[static_cast<size_t>(y) * width * across + x] = pixels[static_cast<size_t>(y % height) * width + x % width];
            pixels.swap(tiled);
            width *= across;
            height *= down;
        }
        if (tint != 0xFFFFFF) {
            const std::uint32_t tr = tint >> 16 & 0xFF, tg = tint >> 8 & 0xFF, tb = tint & 0xFF;
            for (std::uint32_t& p : pixels)
                p = (p & 0xFF000000) | ((p >> 16 & 0xFF) * tr / 255) << 16 | ((p >> 8 & 0xFF) * tg / 255) << 8 | (p & 0xFF) * tb / 255;
        }
        box.sprite.set_image(std::move(pixels), width, height);
        return;
    }
    text::Style style = box.style;
    style.align_right = box.right;
    box.sprite.set(box.text, style);
}

void refresh_placed(Box& box)
{
    if (box.rect)
        round_rect(box);
    else
        refresh(box);
}

namespace {

// A box's rectangle where its addon put it (its text or picture made first); false when it has no size
bool placed_rect(Box& box, RECT& r)
{
    if (!box.rect)
        refresh(box);
    const int w = box.rect ? box.width : box.sprite.width(), h = box.rect ? box.height : box.sprite.height();
    const int x = !box.rect && box.right ? box.x - w : box.x;
    r = RECT{x, box.y, x + w, box.y + h};
    return w > 0 && h > 0;
}

// Nothing of it to see: a text box with no text (Bars keeps empty text objects shown at 0,0), a rectangle or picture with no
// colour or no file. Not part of its group's place and size, which would be the whole screen.
bool draws_nothing(const Box& box)
{
    if (box.opacity <= 0.0f)
        return true;
    if (box.rect)
        return (rect_argb(box) >> 24) == 0;
    if (box.image)
        return box.file.empty() || box.style.background[3] <= 0.0f;
    return box.text.empty();
}

// "HP##objects/windower/bars/hp"
std::string part_name(const std::string& group, const std::string& part)
{
    std::string key = part;
    for (char& c : key)
        c = c == ' ' ? '_' : c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    return part + "##objects/" + group + "/" + key;
}

// The parts of the groups that have them (Box::part) told to Addons > Layout, each where its group has it drawn, and what's set
// for a part put on top of its boxes' places
void place_parts(const std::vector<std::string>& names, std::vector<objectscale::Placed>& placed)
{
    std::map<std::string, layout::ObjectGroup> parts;
    std::map<std::string, std::vector<objectscale::Place*>> places; // (each part's boxes', in the same order)
    for (size_t g = 0; g < placed.size(); ++g)
        for (size_t i = 0; i < placed[g].items.size(); ++i) {
            const objectscale::Item& item = placed[g].items[i];
            const Box* box = find(static_cast<int>(item.id));
            if (box == nullptr || box->part.empty())
                continue;
            objectscale::Place& at = placed[g].places[i];
            layout::ObjectGroup& part = parts[part_name(names[g], box->part)];
            part.owner = names[g];
            part.rest = true; // (the addon scale is in the group's)
            // (known by where its addon has it, moved as the group is: whatever the scale)
            const float x = at.x(item.at_x), y = at.y(item.at_y);
            part.items.push_back({item.id, at.drawn(item.box), x, y, item.key, item.at_x + at.dx - x, item.at_y + at.dy - y});
            places[part_name(names[g], box->part)].push_back(&at);
        }
    std::vector<layout::ObjectGroup> groups;
    for (auto& [name, part] : parts) {
        part.name = name;
        groups.push_back(std::move(part));
    }
    const std::vector<objectscale::Placed> moved = layout::objects(std::move(groups), 2);
    size_t p = 0;
    for (const auto& each : places) {
        for (size_t i = 0; i < each.second.size(); ++i)
            *each.second[i] = objectscale::both(*each.second[i], moved[p].places[i]);
        ++p;
    }
}

// Each group's boxes on the screen told to Addons > Layout (in ImGui's pixels, the game's back buffer's), and how it has them
// moved and scaled kept (g_placed) for this frame's drawing and the mouse
void update_groups(bool hidden)
{
    // the interface's pixels to ImGui's
    const float gx = g_width > 0 && g_game_width > 0 ? static_cast<float>(g_game_width) / static_cast<float>(g_width) : 1.0f;
    const float gy = g_height > 0 && g_game_height > 0 ? static_cast<float>(g_game_height) / static_cast<float>(g_height) : 1.0f;
    std::map<std::string, std::vector<objectscale::Item>> boxes;
    std::set<std::string> parted; // the groups with parts
    const bool keyed = layout::account();
    std::map<std::pair<std::string, bool>, std::uint32_t> made; // how many of each kind each group has made, shown or not
    for (Box& box : g_boxes) {
        const bool shape = box.rect || box.image;
        const std::uint32_t key = keyed && !box.group.empty() ? made[{box.group, shape}]++ | (shape ? 0x10000u : 0u) : 0;
        RECT r{};
        if (hidden || box.group.empty() || !box.visible || box.placed || draws_nothing(box) || !placed_rect(box, r))
            continue;
        boxes[box.group].push_back({static_cast<std::uintptr_t>(box.id),
                                    {static_cast<float>(r.left) * gx, static_cast<float>(r.top) * gy,
                                     static_cast<float>(r.right) * gx, static_cast<float>(r.bottom) * gy},
                                    static_cast<float>(box.x) * gx, static_cast<float>(box.y) * gy, key});
        if (!box.part.empty())
            parted.insert(box.group);
    }
    std::vector<layout::ObjectGroup> groups;
    std::vector<std::string> names;
    for (auto& [group, items] : boxes) {
        groups.push_back({"Text and shapes##objects/" + group, group, std::move(items), false, parted.count(group) != 0});
        names.push_back(group);
    }
    std::vector<objectscale::Placed> placed = layout::objects(std::move(groups), 1);
    place_parts(names, placed);
    std::map<std::string, objectscale::Placed> now;
    size_t i = 0;
    for (const auto& each : boxes) {
        objectscale::Placed& p = placed[i++];
        for (objectscale::Item& item : p.items)
            item.box = {item.box.x0 / gx, item.box.y0 / gy, item.box.x1 / gx, item.box.y1 / gy};
        for (objectscale::Place& at : p.places)
            at = {at.ox / gx, at.oy / gy, at.dx / gx, at.dy / gy, at.scale};
        now[each.first] = std::move(p);
    }
    const std::lock_guard lock(g_placed_lock);
    g_placed.swap(now);
}

// How a box is drawn: as it is, or as its group has it (one that draws nothing but takes the mouse, as the nearest that does)
objectscale::Place place_of(const Box& box)
{
    const auto group = box.group.empty() ? g_placed.end() : g_placed.find(box.group);
    if (group == g_placed.end())
        return {};
    const objectscale::Place* own = group->second.of(static_cast<std::uintptr_t>(box.id));
    if (own != nullptr)
        return *own;
    return box.block_mouse ? group->second.nearest(static_cast<float>(box.x), static_cast<float>(box.y)) : objectscale::Place{};
}

// Where a box's point (x, y) is drawn
POINT moved(const objectscale::Place& at, int x, int y)
{
    return POINT{static_cast<LONG>(std::lround(at.x(static_cast<float>(x)))), static_cast<LONG>(std::lround(at.y(static_cast<float>(y))))};
}

// One box drawn, moved and scaled as `m` has it; a block_mouse box's rectangle added to `block`
void draw_box(void* device, Box& box, const objectscale::Place& m, std::vector<RECT>& block)
{
    const float scale = m.scale;
    RECT r{};
    if (box.block_mouse) {
        placed_rect(box, r);
        const POINT a = moved(m, r.left, r.top), b = moved(m, r.right, r.bottom);
        block.push_back(RECT{a.x, a.y, b.x, b.y});
    }
    if (box.rect && box.radius <= 0) {
        std::uint32_t argb = rect_argb(box);
        if (box.opacity < 1.0f)
            argb = static_cast<std::uint32_t>(std::lround(static_cast<float>(argb >> 24) * box.opacity)) << 24 | (argb & 0xFFFFFF);
        const POINT a = moved(m, box.x, box.y), b = moved(m, box.x + box.width, box.y + box.height);
        if (box.width > 0 && box.height > 0 && b.x > a.x && b.y > a.y && (argb >> 24) != 0)
            text::fill(device, a.x, a.y, b.x - a.x, b.y - a.y, argb);
        return;
    }
    if (box.rect) {
        round_rect(box);
        const POINT a = moved(m, box.x, box.y);
        if (box.width > 0 && box.height > 0 && box.sprite.upload(device))
            box.sprite.draw(device, a.x, a.y, box.opacity, scale);
        return;
    }
    refresh(box);
    if (!box.image)
        box.sprite.set_dissolve(box.dissolve, box.dissolve_edge);
    const POINT a = moved(m, box.right ? box.x - box.sprite.width() : box.x, box.y);
    if (box.sprite.upload(device))
        box.sprite.draw(device, a.x, a.y, (box.image ? box.style.background[3] : 1.0f) * box.opacity, scale,
                        {box.wave, box.wave_length, box.wave_phase});
}

} // namespace

void draw(void* device)
{
    std::vector<RECT> block;
    const bool hidden = hideui::hidden(); // the game's interface hidden ([ui] hide.key): none drawn, none taking the mouse
    update_groups(hidden);
    // by layer, the lowest first (almost always the one, 0), each in creation order
    std::set<int> layers;
    for (const Box& box : g_boxes)
        layers.insert(box.layer);
    for (const int layer : layers)
    for (Box& box : g_boxes) {
        if (!on_screen(box, hidden, layer))
            continue;
        draw_box(device, box, place_of(box), block);
    }
    const std::lock_guard lock(g_block_lock);
    g_block.swap(block);
}

void to_own(const std::string& group, int type, int& x, int& y)
{
    const std::lock_guard lock(g_placed_lock);
    if (type == 1 || (type != 2 && (GetKeyState(VK_LBUTTON) & 0x8000) == 0))
        g_presses.erase(group);
    const auto found = g_placed.find(group);
    if (found == g_placed.end())
        return;
    const objectscale::Placed& placed = found->second;
    const auto held = g_presses.find(group);
    if (held != g_presses.end()) {
        // The mouse on what was pressed, wherever it has gone. A box its addon drags along goes as far as the mouse does; one
        // scaled that holds still (a slider's bar) has the mouse move in its own pixels
        Press& press = held->second;
        const objectscale::Place* now = placed.of(press.id);
        press.carried = press.carried || (now != nullptr && (now->ox != press.place.ox || now->oy != press.place.oy));
        const float scale = press.carried ? 1.0f : press.place.scale;
        x = press.own_x + static_cast<int>(std::lround(static_cast<float>(x - press.x) / scale));
        y = press.own_y + static_cast<int>(std::lround(static_cast<float>(y - press.y) / scale));
        if (type == 2)
            g_presses.erase(held);
        return;
    }
    const objectscale::Item* on = placed.drawn_at(static_cast<float>(x), static_cast<float>(y));
    if (on == nullptr)
        return;
    const objectscale::Place& at = *placed.of(on->id);
    const int own_x = static_cast<int>(std::lround(at.own_x(static_cast<float>(x))));
    const int own_y = static_cast<int>(std::lround(at.own_y(static_cast<float>(y))));
    if (type == 1)
        g_presses[group] = {on->id, at, x, y, own_x, own_y};
    x = own_x;
    y = own_y;
}

bool boxes_block_mouse(int x, int y)
{
    const std::lock_guard lock(g_block_lock);
    for (const RECT& r : g_block)
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom)
            return true;
    return false;
}

bool blocks_mouse(int x, int y)
{
    return boxes_block_mouse(x, y) || gui::blocks_mouse(x, y);
}

void release()
{
    for (Box& box : g_boxes)
        box.sprite.release();
}

void set_screen(unsigned width, unsigned height)
{
    g_width = width;
    g_height = height;
}

void screen(unsigned& width, unsigned& height)
{
    width = g_width;
    height = g_height;
}

void set_game_screen(unsigned width, unsigned height)
{
    g_game_width = width;
    g_game_height = height;
}

void game_screen(unsigned& width, unsigned& height)
{
    width = g_game_width;
    height = g_game_height;
}

} // namespace vanacore::ui
