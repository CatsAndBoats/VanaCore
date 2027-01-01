#include "portrait.hpp"

#include <windows.h>

#include <lua.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>
#include <vector>

#include "../gfx/vanacore_gfx.h"
#include "compat/ashita/host.hpp"
#include "d3d8.hpp"
#include "game.hpp"
#include "lua_api.hpp"
#include "mem.hpp"
#include "weaponglow.hpp"
#include "weaponparts.hpp"

namespace vanacore::portrait {
namespace {

using namespace weaponparts;

constexpr int kMostEach = 4;       // an addon's pictures at once
constexpr int kLeastSide = 16, kMostSide = 1024;
constexpr unsigned kAsked = 3;     // frames after the last call that a picture goes on being drawn
constexpr unsigned kKept = 300;    // ... and that it's kept
constexpr unsigned kSettled = 8;   // frames a new size is asked for before the texture is made again at it (a window being sized)
constexpr unsigned kLetGo = 4;     // frames a texture outlives its picture: the interface may be about to draw it
constexpr unsigned kAnew = 30;     // frames undrawn after which the camera doesn't ease from where it was
constexpr float kRadians = 3.14159265f / 180.0f;

// Model (its mount's matrix, when it rides one, and its own in the world, worked out as it's drawn) and entity
constexpr std::uintptr_t kEntity = 0x70, kMount = 0x5F8, kWorld = 0x998, kIndex = 0x74, kServerId = 0x78;

struct Options {
    bool head = false, idle = false;
    float angle = 0, pitch = 0, zoom = 1, light = 1;
};
struct Picture {
    std::string owner;
    unsigned index = 0;
    std::uint32_t id = 0;
    Options look;
    void* texture = nullptr;
    int width = 0, height = 0;           // the texture's
    int next_width = 0, next_height = 0; // the size asked for since, and for how many frames
    unsigned sized = 0;
    void* before = nullptr; // the texture of the last size, shown until the new one is drawn
    unsigned asked = 0, made = 0; // the frames it was last asked for, and its model last drawn for it
    unsigned stood = 0;  // the frame it was last drawn idle, or that was waited for
    idlepose::Pose pose; // for an idle one
};
struct Old {
    void* texture;
    unsigned at;
};

Picture g_pictures[VANACORE_GFX_PORTRAITS]; // by the renderer's slot; one with no owner is free
int g_count = 0;
std::vector<Old> g_old;
unsigned g_frame = 1;
bool g_drawing = false;
std::uintptr_t g_model = 0; // the one being drawn
unsigned g_waiting = 0;     // pictures to be told of it once it's known where it's drawn, a bit each

void let_go(void*& texture)
{
    if (texture != nullptr)
        g_old.push_back({texture, g_frame});
    texture = nullptr;
}

void drop(Picture& picture)
{
    vanacore_gfx_portrait_drop(static_cast<unsigned>(&picture - g_pictures));
    let_go(picture.texture), let_go(picture.before);
    picture = {};
    --g_count;
}

bool has_picture(const Picture& picture)
{
    return picture.texture != nullptr && vanacore_gfx_portrait_drawn(static_cast<unsigned>(&picture - g_pictures)) == picture.texture;
}

// Whether this picture is to be drawn from the entity's model now
bool takes(const Picture& picture, std::uintptr_t entity)
{
    return picture.texture != nullptr && g_frame - picture.asked <= kAsked && mem::value_at<std::uint32_t>(reinterpret_cast<const void*>(entity + kIndex)) == picture.index &&
           mem::value_at<std::uint32_t>(reinterpret_cast<const void*>(entity + kServerId)) == picture.id;
}

std::uintptr_t entity_of(std::uintptr_t model)
{
    return *reinterpret_cast<const std::uintptr_t*>(model + kEntity);
}

void* make_texture(int width, int height)
{
    void* const device = ashita::addon_object("device", false);
    void* texture = nullptr;
    if (device == nullptr || FAILED(d3d8::call(device, d3d8::slot::CreateTexture, static_cast<UINT>(width), static_cast<UINT>(height), 1u, DWORD{0},
                                               d3d8::kFormatA8R8G8B8, d3d8::kPoolManaged, &texture)))
        return nullptr;
    return texture;
}

// The texture at the size asked for: twice as fine where there's room, for smooth edges
void fit(Picture& picture, int width, int height)
{
    const float finer = std::min(2.0f, static_cast<float>(kMostSide) / static_cast<float>(std::max(width, height)));
    width = std::max(1, static_cast<int>(static_cast<float>(width) * finer)), height = std::max(1, static_cast<int>(static_cast<float>(height) * finer));
    if (picture.texture != nullptr && width == picture.width && height == picture.height) {
        picture.sized = 0;
        return;
    }
    if (width != picture.next_width || height != picture.next_height)
        picture.next_width = width, picture.next_height = height, picture.sized = 0;
    if (picture.texture != nullptr && ++picture.sized < kSettled)
        return;
    void* const texture = make_texture(width, height);
    if (texture == nullptr)
        return;
    if (has_picture(picture))
        let_go(picture.before), picture.before = picture.texture, picture.texture = nullptr;
    let_go(picture.texture);
    picture.texture = texture, picture.width = width, picture.height = height, picture.sized = 0;
}

// The options table's; what's wrong with it, or NULL
const char* read(lua_State* L, int options, Options& look)
{
    const auto word = [&](const char* key, const char* off, const char* on, bool& value) {
        lua_getfield(L, options, key);
        const char* const is = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : nullptr;
        const bool known = lua_isnil(L, -1) || (is != nullptr && (std::strcmp(is, off) == 0 || std::strcmp(is, on) == 0));
        value = is != nullptr && std::strcmp(is, on) == 0;
        lua_pop(L, 1);
        return known;
    };
    if (!word("view", "body", "head", look.head))
        return "view isn't 'body' or 'head'";
    if (!word("pose", "live", "idle", look.idle))
        return "pose isn't 'live' or 'idle'";
    read_number(L, options, "angle", -36000.0f, 36000.0f, look.angle);
    read_number(L, options, "pitch", -60.0f, 60.0f, look.pitch);
    read_number(L, options, "zoom", 0.25f, 8.0f, look.zoom);
    read_number(L, options, "light", 0.0f, 3.0f, look.light);
    return nullptr;
}

// This addon's picture of that character, seen and posed so: the one there is or a new one, NULL when there are too many
Picture* picture_of(const std::string& owner, unsigned index, const Options& look)
{
    Picture* unused = nullptr;
    int its = 0;
    for (Picture& picture : g_pictures) {
        if (picture.owner.empty()) {
            unused = unused != nullptr ? unused : &picture;
            continue;
        }
        if (picture.owner != owner)
            continue;
        if (picture.index == index && picture.look.head == look.head && picture.look.idle == look.idle)
            return &picture;
        ++its;
    }
    if (unused == nullptr || its >= kMostEach)
        return nullptr;
    unused->owner = owner, unused->index = index;
    ++g_count;
    return unused;
}

int none(lua_State* L, const char* why)
{
    lua_pushnil(L);
    lua_pushstring(L, why);
    return 2;
}

// The renderer told of the pictures the model is in and where it stands, by what it's drawn with: its entity may be a frame
// ahead of that. On a mount its matrix is its saddle's, which says nothing of where it faces
void tell()
{
    const std::uintptr_t entity = entity_of(g_model);
    float world[16];
    std::memcpy(world, reinterpret_cast<const void*>(g_model + kWorld), sizeof world);
    float heading = std::atan2(-world[2], world[0]);
    game::Entity is;
    if (mem::value_at<std::uint32_t>(reinterpret_cast<const void*>(g_model + kMount)) != 0 && game::entity(mem::value_at<std::uint32_t>(reinterpret_cast<const void*>(entity + kIndex)), is))
        heading = is.heading;
    for (std::size_t i = 0; i < std::size(g_pictures); ++i) {
        Picture& picture = g_pictures[i];
        if ((g_waiting >> i & 1) == 0)
            continue;
        const Options& o = picture.look;
        const float look[VANACORE_GFX_PORTRAIT_FLOATS] = {world[12], world[13], world[14], heading, std::fmod(o.angle, 360.0f) * kRadians, o.pitch * kRadians,
                                                          o.zoom, o.light, o.head ? 1.0f : 0.0f, g_frame - picture.made > kAnew ? 1.0f : 0.0f};
        vanacore_gfx_portrait(static_cast<unsigned>(i), picture.texture, look);
        picture.made = g_frame;
    }
    g_waiting = 0;
}

// The model is about to be drawn for these pictures: they're told of at its first mesh, its place being worked out in between
void begin(std::uintptr_t model, unsigned of, bool alone)
{
    g_model = model, g_waiting = of, g_drawing = true;
    if (alone)
        vanacore_gfx_portrait_alone(1);
    if (!weaponglow::hooked())
        tell(); // (no mesh is heard of: where it was drawn last)
}

} // namespace

int lua_portrait(lua_State* L)
{
    const auto asked = luaL_checkinteger(L, 1);
    const unsigned index = asked >= 0 ? static_cast<unsigned>(asked) : ~0u;
    const auto side = [&](int argument) {
        const double value = luaL_checknumber(L, argument);
        luaL_argcheck(L, value >= 1.0, argument, "a size in pixels");
        return std::clamp(static_cast<int>(std::min(value, 65536.0)), kLeastSide, kMostSide);
    };
    const int width = side(2), height = side(3);
    Options look;
    if (!lua_isnoneornil(L, 4)) {
        luaL_checktype(L, 4, LUA_TTABLE);
        if (const char* const wrong = read(L, 4, look))
            return luaL_error(L, "vana.world.portrait: %s", wrong);
    }
    if (vanacore_gfx_portraits() == 0)
        return none(L, "pictures need the renderer Direct3D 12 or 11");
    std::uint32_t id = 0;
    if (!game::entity_id(index, id) || id == 0)
        return none(L, "nobody is there");
    Picture* const picture = picture_of(lua_api::context(L).name, index, look);
    if (picture == nullptr)
        return none(L, "too many pictures at once");
    if (picture->id != id && picture->id != 0) { // (the index is another's now)
        vanacore_gfx_portrait_drop(static_cast<unsigned>(picture - g_pictures));
        let_go(picture->texture), let_go(picture->before);
    }
    picture->id = id, picture->look = look, picture->asked = g_frame;
    fit(*picture, width, height);
    void* shown = picture->before;
    if (has_picture(*picture)) {
        let_go(picture->before);
        shown = picture->texture;
    }
    if (shown == nullptr)
        return none(L, "not drawn yet");
    lua_pushlightuserdata(L, shown);
    return 1;
}

void release(const std::string& owner)
{
    for (Picture& picture : g_pictures)
        if (!owner.empty() && picture.owner == owner)
            drop(picture);
}

bool any()
{
    return g_count != 0;
}

bool wants(std::uintptr_t model)
{
    const std::uintptr_t entity = g_count != 0 ? entity_of(model) : 0;
    return entity != 0 && std::any_of(std::begin(g_pictures), std::end(g_pictures), [&](const Picture& one) { return takes(one, entity); });
}

void stand_in(std::uintptr_t model, idlepose::Draw draw, std::int32_t* drawn_count)
{
    const std::uintptr_t entity = g_count != 0 ? entity_of(model) : 0;
    idlepose::Pose* pose = nullptr; // one for all of them
    unsigned of = 0;
    for (std::size_t i = 0; entity != 0 && i < std::size(g_pictures); ++i) {
        Picture& picture = g_pictures[i];
        if (!picture.look.idle || !takes(picture, entity))
            continue;
        pose = pose != nullptr ? pose : &picture.pose;
        of |= 1u << i;
    }
    const bool ready = pose != nullptr && pose->ready(model);
    if (!ready && (pose == nullptr || !pose->reading()))
        return; // (drawing() has them as they are)
    for (std::size_t i = 0; i < std::size(g_pictures); ++i)
        if ((of >> i & 1) != 0)
            g_pictures[i].stood = g_frame;
    if (!ready)
        return;
    begin(model, of, true);
    pose->draw(model, draw, drawn_count);
    drawn();
}

void drawing(std::uintptr_t model)
{
    const std::uintptr_t entity = g_count != 0 ? entity_of(model) : 0;
    unsigned of = 0;
    for (std::size_t i = 0; entity != 0 && i < std::size(g_pictures); ++i)
        if (takes(g_pictures[i], entity) && !(g_pictures[i].look.idle && g_frame - g_pictures[i].stood <= kAsked))
            of |= 1u << i;
    if (of != 0)
        begin(model, of, false);
}

void drawn()
{
    if (g_drawing)
        vanacore_gfx_portrait_end();
    g_drawing = false, g_waiting = 0;
}

bool is_drawing()
{
    return g_drawing;
}

void part(int slot)
{
    if (g_waiting != 0)
        tell();
    vanacore_gfx_portrait_part(slot <= kRanged                   ? VANACORE_GFX_PORTRAIT_HELD
                               : slot == kFace || slot == kHead ? VANACORE_GFX_PORTRAIT_HEAD
                                                                : VANACORE_GFX_PORTRAIT_BODY);
}

void on_frame()
{
    ++g_frame;
    for (Picture& picture : g_pictures) {
        std::uint32_t id = 0;
        if (!picture.owner.empty() && (g_frame - picture.asked > kKept || !game::entity_id(picture.index, id) || id != picture.id))
            drop(picture);
    }
    for (auto old = g_old.begin(); old != g_old.end();) {
        if (g_frame - old->at <= kLetGo) {
            ++old;
            continue;
        }
        d3d8::call<ULONG>(old->texture, d3d8::slot::Release);
        old = g_old.erase(old);
    }
}

} // namespace vanacore::portrait
