#include "weaponsparks.hpp"

#include <random>

#include "game.hpp"

namespace vanacore::weaponsparks {
namespace {

using namespace weaponparts;

constexpr std::size_t kMostBursts = 32, kMostSparks = 900;
constexpr float kGravity = 9.0f, kDrag = 1.6f;
constexpr float kSwing = 4.0f;    // yalms a second: a tip slower than this isn't striking
constexpr double kSoonest = 0.08; // seconds after it's asked for before a blade's pass counts: the end of the swing before

struct Burst { // asked for and not flown yet
    unsigned target = 0, from = 0;
    std::uint32_t target_id = 0;
    int hand = kMain; // kSlots: no blade's, by its wait alone
    Colour colour{1.0f, 0.75f, 0.38f};
    float amount = 28, size = 1, wait = 0.6f;
    double asked = -1; // when, once a frame has seen it
    float nearest = 1e9f;
    Vec tip, velocity; // the blade's where it was nearest
};
struct Spark {
    Vec at, velocity;
    Colour colour;
    float life = 0, age = 0, size = 1, floor = 0;
    bool flash = false; // the light of the blow itself: it stays where it is
};

std::vector<Burst> g_bursts;
std::vector<Spark> g_sparks;
Beams g_beams;
double g_last = 0;

float random(float least, float most)
{
    static std::minstd_rand engine{20261227};
    return std::uniform_real_distribution<float>(least, most)(engine);
}

struct Body { // what's struck
    Vec feet;
    float radius = 0, scale = 1;
};
bool body(unsigned index, std::uint32_t id, Body& out)
{
    game::Entity entity;
    if (!game::entity(index, entity) || (id != 0 && entity.id != id))
        return false;
    out.feet = {entity.x, entity.z, entity.y};
    out.scale = std::clamp(entity.hitbox_size > 0.0f ? entity.hitbox_size * 2.0f : 1.0f, 0.7f, 5.0f);
    out.radius = 0.28f * out.scale;
    return true;
}

// The burst flies: from the target's side nearest the attacker, as high as the blade was, out toward the attacker and along the way
// the blade went
void fly(const Burst& burst, bool seen)
{
    Body target, attacker;
    if (!body(burst.target, burst.target_id, target))
        return;
    Vec out{0, 0, 1};
    if (body(burst.from, 0, attacker))
        out = attacker.feet - target.feet;
    out.y = 0;
    out = unit(out);
    Vec at = target.feet + out * target.radius;
    at.y = target.feet.y - std::min(1.0f * target.scale, 2.0f);
    if (seen)
        at.y = std::clamp(burst.tip.y, target.feet.y - 2.0f * target.scale, target.feet.y - 0.25f);
    const Vec along = seen ? unit(burst.velocity) * std::min(length(burst.velocity) * 0.18f, 3.0f) : Vec{};
    g_sparks.push_back({at, {}, burst.colour, 0.1f, 0, 0.3f * burst.size, 0, true});
    for (int i = 0; i < static_cast<int>(burst.amount) && g_sparks.size() < kMostSparks; ++i) {
        const Vec any = unit({random(-1, 1), random(-1, 1), random(-1, 1)});
        const float speed = random(1.2f, 5.0f);
        const Vec velocity = (any + out * 0.7f + Vec{0, -0.45f, 0}) * speed + along;
        g_sparks.push_back({at + any * 0.04f, velocity, burst.colour, random(0.22f, 0.75f), 0, random(0.6f, 1.3f) * burst.size, target.feet.y, false});
    }
}

void move(Spark& spark, float dt)
{
    spark.age += dt;
    if (spark.flash)
        return;
    spark.velocity = spark.velocity * std::max(0.0f, 1.0f - kDrag * dt);
    spark.velocity.y += kGravity * dt;
    spark.at = spark.at + spark.velocity * dt;
    if (spark.at.y > spark.floor && spark.velocity.y > 0.0f) {
        spark.at.y = spark.floor;
        spark.velocity = {spark.velocity.x * 0.6f, spark.velocity.y * -0.38f, spark.velocity.z * 0.6f};
    }
}

void show(const Spark& spark)
{
    const float left = std::clamp(1.0f - spark.age / spark.life, 0.0f, 1.0f);
    if (spark.flash) {
        const float r = spark.size * (1.3f - 0.3f * left);
        const std::uint32_t bright = ink(mix(spark.colour, {}, 0.5f), 0.8f * left);
        g_beams.add({spark.at, spark.at, r, r, VANACORE_GFX_BEAM_ADDED, 0, bright, bright, 1.2f * left});
        return;
    }
    const float bright = std::sqrt(left);
    g_beams.add({spark.at, spark.at - spark.velocity * 0.028f, 0.009f * spark.size, 0.003f * spark.size, VANACORE_GFX_BEAM_ADDED, 0.3f,
                ink(mix(spark.colour, {}, 0.7f * left), bright), ink(spark.colour, 0.35f * bright), 0.8f * bright});
}

} // namespace

int lua_sparks(lua_State* L)
{
    const auto asked = luaL_checkinteger(L, 1);
    Burst burst;
    burst.target = asked >= 0 ? static_cast<unsigned>(asked) : ~0u;
    const char* wrong = nullptr;
    if (!lua_isnoneornil(L, 2)) {
        luaL_checktype(L, 2, LUA_TTABLE);
        if (!read_colour(L, 2, "color", burst.colour))
            wrong = "color isn't '#RRGGBB'";
        read_number(L, 2, "amount", 1, 160, burst.amount);
        read_number(L, 2, "size", 0.25f, 4, burst.size);
        read_number(L, 2, "wait", 0, 3, burst.wait);
        lua_getfield(L, 2, "from");
        burst.from = lua_type(L, -1) == LUA_TNUMBER && lua_tointeger(L, -1) >= 0 ? static_cast<unsigned>(lua_tointeger(L, -1)) : 0;
        lua_pop(L, 1);
        lua_getfield(L, 2, "hand");
        if (lua_type(L, -1) == LUA_TSTRING && slot_named(lua_tostring(L, -1)) >= kHeld)
            burst.hand = kSlots;
        else if (lua_type(L, -1) == LUA_TSTRING)
            burst.hand = slot_named(lua_tostring(L, -1));
        lua_pop(L, 1);
    }
    if (wrong != nullptr)
        return luaL_error(L, "vana.world.sparks: %s", wrong);
    bool found = false;
    {
        game::Entity entity;
        found = game::entity(burst.target, entity);
        burst.target_id = entity.id;
    }
    if (found && g_bursts.size() < kMostBursts)
        g_bursts.push_back(burst);
    lua_pushboolean(L, found);
    return 1;
}

bool any()
{
    return !g_bursts.empty() || !g_sparks.empty();
}

bool waiting(unsigned index)
{
    return std::any_of(g_bursts.begin(), g_bursts.end(), [&](const Burst& burst) { return burst.from == index && burst.hand < kHeld; });
}

void blade(unsigned index, int slot, const Vec& tip, const Vec& velocity, double now)
{
    for (auto burst = g_bursts.begin(); burst != g_bursts.end(); ++burst) {
        if (burst->from != index || burst->hand != slot || burst->asked < 0 || now - burst->asked < kSoonest)
            continue;
        Body target;
        if (!body(burst->target, burst->target_id, target))
            continue;
        const Vec to{tip.x - target.feet.x, 0, tip.z - target.feet.z};
        const float away = length(to);
        if (away < burst->nearest) {
            burst->nearest = away, burst->tip = tip, burst->velocity = velocity;
            continue;
        }
        // going away again after a fast pass within reach of the target: the blow
        if (length(burst->velocity) < kSwing || burst->nearest > target.radius + 1.6f) {
            burst->nearest = away, burst->tip = tip, burst->velocity = velocity;
            continue;
        }
        fly(*burst, true);
        g_bursts.erase(burst);
        return; // (one blow, one burst)
    }
}

void draw(double now)
{
    const float dt = std::clamp(static_cast<float>(now - g_last), 0.0f, 0.1f);
    g_last = now;
    for (std::size_t i = 0; i < g_bursts.size();) {
        Burst& burst = g_bursts[i];
        if (burst.asked < 0)
            burst.asked = now;
        if (now - burst.asked < burst.wait) {
            ++i;
            continue;
        }
        fly(burst, false);
        g_bursts.erase(g_bursts.begin() + static_cast<std::ptrdiff_t>(i));
    }
    for (Spark& spark : g_sparks)
        move(spark, dt);
    g_sparks.erase(std::remove_if(g_sparks.begin(), g_sparks.end(), [](const Spark& spark) { return spark.age >= spark.life; }), g_sparks.end());
    for (const Spark& spark : g_sparks)
        show(spark);
    g_beams.send();
}

void clear()
{
    g_bursts.clear();
    g_sparks.clear();
}

} // namespace vanacore::weaponsparks
