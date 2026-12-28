#include "weaponsparks.hpp"

#include <windows.h>

#include <map>
#include <random>

#include "game.hpp"
#include "imports.hpp"
#include "log.hpp"
#include "scan.hpp"

namespace vanacore::weaponsparks {
namespace {

using namespace weaponparts;

constexpr std::size_t kMostBursts = 32, kMostSparks = 900;
constexpr float kGravity = 9.0f, kDrag = 1.6f;
constexpr double kSoonest = 0.3; // seconds after it's asked for before a blade can be there: a swing draws back first, and may cross
constexpr double kBetween = 0.35; // ... and after the blow before: its weapon comes back
constexpr double kKept = 6.0;     // a blow the game never says has landed is forgotten
constexpr float kReach = 2.5f;    // yalms past a blade's tip its line is followed: many a swing stops short of what it hits

struct Burst { // asked for, and not over yet
    unsigned target = 0, from = 0;
    std::uint32_t target_id = 0;
    int hand = kMain; // kSlots: no blade's
    int blow = -1;    // which of the attack's results it is, -1 not said: by its wait then
    Colour colour{1.0f, 0.75f, 0.38f};
    float amount = 28, size = 1, wait = 0.6f;
    double asked = -1; // when, once a frame has seen it
    bool flown = false; // its sparks are out: kept until the game says the blow has landed, so the next one's isn't taken for it
    bool passed = false; // the blade has been by at speed: where its tip was nearest, and how fast
    float nearest = 1e9f;
    Vec tip, velocity;
    bool touched = false; // the blade's line has met the target: nearest where, and how far past the tip
    float gap = 0;
    weaponbody::Touch touch;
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

// Who's struck, as they stand: by target index, their model of the last frame it was drawn
struct Struck {
    weaponbody::Body body, next; // whole, and being gathered
    double at = -1;
};
std::map<unsigned, Struck> g_struck;

struct Round { // where an attacker's action is
    int blow = 0;     // the result that comes next
    double at = -1e9; // when the last one landed
};
std::map<unsigned, Round> g_rounds; // by the attacker's target index

float random(float least, float most)
{
    static std::minstd_rand engine{20261227};
    return std::uniform_real_distribution<float>(least, most)(engine);
}

struct Body { // where it stands, and how big it is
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

// The burst flies: from the point struck, off the surface there and on along the way the blade went
void throw_sparks(const Burst& burst, const weaponbody::Touch& touch, float floor)
{
    const Vec along = unit(burst.velocity) * std::min(length(burst.velocity) * 0.18f, 3.0f);
    g_sparks.push_back({touch.at, {}, burst.colour, 0.1f, 0, 0.3f * burst.size, 0, true});
    for (int i = 0; i < static_cast<int>(burst.amount) && g_sparks.size() < kMostSparks; ++i) {
        const Vec any = unit({random(-1, 1), random(-1, 1), random(-1, 1)});
        const float speed = random(1.2f, 5.0f);
        const Vec velocity = (any + touch.normal * 0.8f + Vec{0, -0.4f, 0}) * speed + along;
        g_sparks.push_back({touch.at + any * 0.04f, velocity, burst.colour, random(0.22f, 0.75f), 0, random(0.6f, 1.3f) * burst.size, floor, false});
    }
}

const weaponbody::Body* model(unsigned index)
{
    const auto one = g_struck.find(index);
    return one != g_struck.end() && !one->second.body.empty() && g_last - one->second.at < 0.25 ? &one->second.body : nullptr;
}

// Where a blow lands that no blade was seen to touch: on the target's model, straight in from where the blade went by, or from the
// attacker's chest. Without its model in view, on a post the size of it
weaponbody::Touch landing(const Burst& burst, const Body& target)
{
    Body attacker;
    Vec from = target.feet + Vec{0, -1.2f, 2};
    if (burst.passed)
        from = burst.tip;
    else if (body(burst.from, 0, attacker))
        from = attacker.feet + Vec{0, -1.2f, 0};
    weaponbody::Touch touch;
    if (const weaponbody::Body* const flesh = model(burst.target)) {
        const float tall = flesh->bottom() - flesh->top();
        const Vec to{target.feet.x, std::clamp(from.y, flesh->top() + 0.2f * tall, flesh->bottom() - 0.15f * tall), target.feet.z};
        const Vec way = unit(to - from);
        if (!flesh->trace(from, way, 40, touch))
            touch.at = flesh->nearest(from), touch.normal = way * -1.0f;
        return touch;
    }
    Vec out = from - target.feet;
    out.y = 0;
    touch.normal = unit(out);
    touch.at = target.feet + touch.normal * target.radius;
    touch.at.y = burst.passed ? std::clamp(from.y, target.feet.y - 2.0f * target.scale, target.feet.y - 0.25f) : target.feet.y - std::min(1.0f * target.scale, 2.0f);
    return touch;
}

// It flies, from `touch` or where it lands without one; and with it the same blow's on everyone else it hit
void fly(Burst& burst, const weaponbody::Touch* touch)
{
    burst.flown = true;
    Body target;
    if (body(burst.target, burst.target_id, target))
        throw_sparks(burst, touch != nullptr ? *touch : landing(burst, target), target.feet.y);
    for (Burst& other : g_bursts)
        if (!other.flown && other.from == burst.from && other.asked == burst.asked && other.target != burst.target)
            fly(other, nullptr);
}

// ---- the game's own moment ----

// A motion says itself when its blow lands (a step of its routine, 0x2B): the game puts out the attack's next result there, its
// damage and its line in the chat, and the target flinches. CXiSchStatus::PutMessage (CatsEyeXI 0x1018B2D0), a thiscall on the
// attack's status: push esi; push edi; mov edi,ecx; mov ecx,[edi+0Ch]; ...
constexpr char kPut[] = "56 57 8B F9 8B 4F 0C 85 C9 75 05 5F 32 C0 5E C3 33 F6 8D 41 24 80 38 00 74 07 46 40 83 FE 40 72 F4";
constexpr std::size_t kPutPrologue = 7;
constexpr std::uintptr_t kAttack = 0xC; // the status' attack: a pointer to its caster's slot, how many results, a byte for each put out
constexpr std::uintptr_t kCaster = 4, kCount = 0x1C, kResults = 0x20, kPutOut = 0x24, kResult = 0x34, kEntityIndex = 0x74;
constexpr int kMostResults = 0x40;

using Put = std::uint32_t(__fastcall*)(std::uintptr_t status, void* edx);
Put g_put = nullptr;

struct Landed {
    unsigned from = 0, target = ~0u;
    int blow = 0, blows = 0;
};
bool next_result(std::uintptr_t status, Landed& out)
{
    __try {
        const auto attack = *reinterpret_cast<const std::uintptr_t*>(status + kAttack);
        if (attack == 0)
            return false;
        out.blows = *reinterpret_cast<const std::int16_t*>(attack + kCount);
        while (out.blow < kMostResults && reinterpret_cast<const char*>(attack + kPutOut)[out.blow] != 0)
            ++out.blow;
        if (out.blow >= out.blows || out.blow >= kMostResults)
            return false;
        const auto results = *reinterpret_cast<const std::uintptr_t*>(attack + kResults);
        const auto* const caster = *reinterpret_cast<const std::uintptr_t* const*>(attack + kCaster);
        const auto* const target = *reinterpret_cast<const std::uintptr_t* const*>(results + static_cast<std::uintptr_t>(out.blow) * kResult);
        if (caster == nullptr || *caster == 0)
            return false;
        out.from = *reinterpret_cast<const std::uint32_t*>(*caster + kEntityIndex);
        if (target != nullptr && *target != 0) // (else it's gone)
            out.target = *reinterpret_cast<const std::uint32_t*>(*target + kEntityIndex);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

void landed(const Landed& now)
{
    Round& round = g_rounds[now.from];
    round.blow = now.blow + 1 < now.blows ? now.blow + 1 : 0, round.at = g_last;
    const auto burst = std::find_if(g_bursts.begin(), g_bursts.end(), [&](const Burst& one) { return one.from == now.from && one.target == now.target && one.blow == now.blow; });
    if (burst == g_bursts.end())
        return;
    if (!burst->flown)
        fly(*burst, nullptr);
    g_bursts.erase(burst);
}

std::uint32_t __fastcall put(std::uintptr_t status, void* edx)
{
    Landed now;
    const bool is = next_result(status, now);
    const std::uint32_t result = g_put(status, edx);
    if (is)
        landed(now);
    return result;
}

void install()
{
    static bool searched = false;
    const HMODULE module = GetModuleHandleW(L"FFXiMain.dll");
    if (searched || module == nullptr)
        return;
    searched = true;
    const std::uintptr_t function = scan::find(module, kPut);
    if (function == 0 || !imports::detour(reinterpret_cast<Put>(function), kPutPrologue, &put, g_put))
        log::write(L"Sparks: the game's own moment of a blow wasn't found or couldn't be hooked: they fly as the blade is seen to hit, or after a wait");
}

// It goes by the game's moment, not by its wait
bool told(const Burst& burst)
{
    return g_put != nullptr && burst.blow >= 0;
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
        float blow = 0;
        read_number(L, 2, "blow", 0, kMostResults, blow);
        burst.blow = static_cast<int>(blow) - 1;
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
    install();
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
    return std::any_of(g_bursts.begin(), g_bursts.end(), [&](const Burst& burst) { return !burst.flown && burst.from == index && burst.hand < kHeld; });
}

bool struck(unsigned index)
{
    return std::any_of(g_bursts.begin(), g_bursts.end(), [&](const Burst& burst) { return !burst.flown && burst.target == index; });
}

void flesh(unsigned index, std::uintptr_t mesh, const float (*matrices)[16])
{
    g_struck[index].next.add(mesh, matrices);
}

void standing(unsigned index, double now)
{
    const auto one = g_struck.find(index);
    if (one == g_struck.end() || one->second.next.empty())
        return;
    one->second.next.done();
    std::swap(one->second.body, one->second.next);
    one->second.next.clear();
    one->second.at = now;
}

// The blade's line, from the hand through the tip and on, followed from where it was the last frame to where it is: true once it has
// touched, or gone by where its line came nearest
bool cuts(Burst& burst, const weaponbody::Body& flesh, const Blade& was, const Blade& is)
{
    const Vec a = was.tip - was.grip, b = is.tip - is.grip;
    const float long_ = length(b);
    const int steps = std::clamp(static_cast<int>(length(b - a) / 0.12f) + 1, 1, 10);
    for (int i = 1; i <= steps; ++i) {
        const float k = static_cast<float>(i) / static_cast<float>(steps);
        weaponbody::Touch touch;
        if (!flesh.trace(was.grip + (is.grip - was.grip) * k, unit(a + (b - a) * k), long_ + kReach, touch)) {
            if (burst.touched)
                return true;
            continue;
        }
        const float gap = std::max(0.0f, touch.t - long_);
        if (burst.touched && gap > burst.gap + 0.02f)
            return true;
        if (!burst.touched || gap < burst.gap)
            burst.touch = touch, burst.gap = gap;
        burst.touched = true;
        if (gap <= 0.0f)
            return true;
    }
    return false;
}

void blade(unsigned index, int slot, const Blade& was, const Blade& is, float dt)
{
    const Round& round = g_rounds[index];
    const auto burst = std::find_if(g_bursts.begin(), g_bursts.end(), [&](const Burst& one) { return !one.flown && one.from == index && one.hand == slot; });
    if (burst == g_bursts.end() || burst->asked < 0 || (told(*burst) && burst->blow != round.blow) || is.at - burst->asked < kSoonest || is.at - round.at < kBetween)
        return;
    Body target;
    if (!body(burst->target, burst->target_id, target))
        return;
    const Vec velocity = ((is.tip - is.grip) - (was.tip - was.grip)) * (1.0f / dt);
    // a swing, not a weapon drawn back or carried: every one of the game's own is faster as it hits
    const bool swung = length(velocity) >= std::max(9.0f, 10.0f * length(is.tip - is.grip));
    const float away = length(Vec{is.tip.x - target.feet.x, 0, is.tip.z - target.feet.z});
    if (swung && away < burst->nearest)
        burst->passed = true, burst->nearest = away, burst->tip = is.tip, burst->velocity = velocity;
    const weaponbody::Body* const flesh = model(burst->target);
    if (swung && flesh != nullptr ? cuts(*burst, *flesh, was, is) : burst->touched)
        fly(*burst, &burst->touch);
}

void draw(double now)
{
    const float dt = std::clamp(static_cast<float>(now - g_last), 0.0f, 0.1f);
    g_last = now;
    for (Burst& burst : g_bursts)
        if (burst.asked < 0)
            burst.asked = now;
    for (Burst& burst : g_bursts)
        if (!burst.flown && !told(burst) && now - burst.asked >= burst.wait)
            fly(burst, nullptr);
    g_bursts.erase(std::remove_if(g_bursts.begin(), g_bursts.end(), [&](const Burst& burst) { return told(burst) ? now - burst.asked > kKept : burst.flown; }), g_bursts.end());
    if (g_bursts.empty())
        g_struck.clear();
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
    g_struck.clear();
}

} // namespace vanacore::weaponsparks
