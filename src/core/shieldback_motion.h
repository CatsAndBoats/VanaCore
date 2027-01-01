// How a character with their shield on their back moves (included by shieldback.cpp alone).
//
// Out of battle a race's upper body has two files of motions, standing, walking, running, stepping aside and being hit: one for
// a character with no shield, and after it the same with the shield's arm held up. The game picks one by what the off hand
// holds. In battle it's the weapon's file, whatever the shield: that isn't touched, so the stance is the game's own.
namespace vanacore::shieldback {
namespace {

using UpperBodyFile = int(__thiscall*)(Byte* actor, int race, int hand);
using DropMotions = void(__thiscall*)(Byte* actor, int kind);

// Of an actor
constexpr std::ptrdiff_t kEntity = 0x70, kMotionAsked = 0x7d8, kMotionFiles = 0x7e4, kHasShield = 0x87d, kReads = 0x8a4, kPartsIn = 0x8b0;
// Of an entity: its kind and race, its actor, what it's doing, and how far into or out of a battle stance it is
constexpr std::ptrdiff_t kKind = 0xee, kRace = 0xef, kActor = 0xa0, kStatus = 0x170, kChanging = 0x1bc;
// Of an actor's file of motions, in a list
constexpr std::ptrdiff_t kNext = 4, kFileKind = 0xc, kFileLayer = 0x10, kFile = 0x14;
constexpr int kOutOfBattle = 0, kUpperBody = 1; // such a file's kind and layer
constexpr int kRaces = 8;                       // the players'
constexpr std::uint32_t kAllParts = 0x1ff, kNoMotion = 0x20202020;
constexpr Byte kReadOutOfBattle = 1;
constexpr ULONGLONG kCheckEvery = 500;

UpperBodyFile g_upper_body;
DropMotions g_drop_motions;
bool g_on_back; // the option

int __fastcall upper_body_file(Byte* actor, void*, int race, int hand)
{
    const auto entity = value_at<const Byte*>(actor + kEntity);
    const int whose = entity ? entity[kRace] : race;
    if (!g_on_back || actor[kHasShield] != 1 || whose < 1 || whose > kRaces)
        return g_upper_body(actor, race, hand);
    actor[kHasShield] = 0;
    const int file = g_upper_body(actor, race, hand);
    actor[kHasShield] = 1;
    return file;
}

// Whether the actor moves by the file for the other setting
bool wrong_file(Byte* actor, int race)
{
    for (auto file = value_at<const Byte*>(actor + kMotionFiles); file; file = value_at<const Byte*>(file + kNext))
        if (value_at<int>(file + kFileKind) == kOutOfBattle && value_at<int>(file + kFileLayer) == kUpperBody)
            return value_at<int>(file + kFile) != upper_body_file(actor, nullptr, race, 0);
    return false;
}

// Gives a character the file for the setting, by the game's own way of reading it. False when it has to wait for what they're
// doing (resting, riding...) to end.
bool put_right(const Byte* entity)
{
    const auto actor = entity ? value_at<Byte*>(entity + kActor) : nullptr;
    const int kind = entity ? entity[kKind] : -1, race = entity ? entity[kRace] : 0;
    if (!actor || (kind != 0 && kind != 1 && kind != 6) || race < 1 || race > kRaces || value_at<const Byte*>(actor + kEntity) != entity ||
        actor[kHasShield] != 1 || !wrong_file(actor, race))
        return true;
    if (value_at<std::uint32_t>(entity + kStatus) != 0 || entity[kChanging] != 0 || actor[kReads] != 0 ||
        (value_at<std::uint32_t>(actor + kPartsIn) & kAllParts) != kAllParts)
        return false;
    g_drop_motions(actor, kOutOfBattle);
    actor[kReads] = kReadOutOfBattle;
    mem::ref_at<std::uint32_t>(actor, kMotionAsked) = kNoMotion; // once it's in, the motion they're in starts again from it
    return true;
}

void find_motions(HMODULE game)
{
    const auto file = scan::find(game, "56 57 8B 7C 24 0C 8B F1 83 FF 09 7C 05 BF 01 00 00 00 8B CE E8 ?? ?? ?? ?? 83 F8 01 75");
    const auto shield = scan::find(game, "0F BE 8E 7D 08 00 00 33 C0 66 8B 04 7D ?? ?? ?? ?? 5F 5E 8D 44 08 01 C2 08 00");
    const auto drop = scan::find(game, "53 8D 99 E4 07 00 00 56 8B 33 85 F6 74 ?? 55 8B 6C 24 10 57 8B 46 0C 8B 7E 04 3B C5");
    if (file && shield > file && shield - file < 0x100 && drop) {
        g_drop_motions = reinterpret_cast<DropMotions>(drop);
        g_upper_body = reinterpret_cast<UpperBodyFile>(imports::detour(reinterpret_cast<void*>(file), 6, reinterpret_cast<void*>(&upper_body_file)));
    }
    if (!g_upper_body)
        log::write(L"Shields on Back: this client's choice of motions wasn't found, so the shield's arm stays up");
}

// Everyone here, after a switch. True once there's nobody left to change over.
bool put_all_right()
{
    const game::Addresses at = game::addresses();
    bool all = at.entities != 0;
    for (unsigned i = 0; at.entities != 0 && i < at.entity_count; ++i)
        all = put_right(reinterpret_cast<const Byte* const*>(at.entities)[i]) && all;
    return all;
}
}

void on_frame(bool on)
{
    static bool looked, changed; // for the game's code; the option was switched, and characters here have the other file
    static ULONGLONG checked;
    if (on && !looked) {
        looked = true;
        find_motions(GetModuleHandleW(L"FFXiMain.dll"));
    }
    changed = changed || on != g_on_back;
    g_on_back = on;
    const ULONGLONG now = GetTickCount64();
    if (!changed || !g_upper_body || now - checked < kCheckEvery)
        return;
    checked = now;
    changed = !put_all_right();
}
}
