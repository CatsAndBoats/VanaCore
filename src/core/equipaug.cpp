#include "equipaug.hpp"

#include <cstring>

namespace vanacore::equipaug {
namespace {

// The table's layout (offsets in the section's data): 1024 selectors of 12 bytes at 0x80, each up to four u16 record
// indices (0 ends them); records of 0x4C bytes at 0x3080, each the stat or group at +8, the group's mask at +10 and an
// i16 number for each rank 0 to 31 at +12. The help reads the number at the item's rank first: 0 is a closed slot.
constexpr std::size_t kSelectors = 0x80, kSelectorSize = 12, kRecords = 0x3080, kRecordSize = 0x4C;

std::uint16_t u16(const std::uint8_t* at) { return static_cast<std::uint16_t>(at[0] | at[1] << 8); }

// The help's groups: the stats a record's mask picks (bit 0 the first), each with the record's number
struct Group {
    std::uint16_t id;
    std::uint8_t count;
    std::uint16_t members[9];
};
constexpr Group kGroups[] = {
    {0x801, 9, {9, 10, 11, 12, 13, 14, 15, 16, 17}}, // HP, MP, STR ... CHR
    {0x802, 7, {11, 12, 13, 14, 15, 16, 17}},        // STR ... CHR (the help writes their names, then one number)
    {0x803, 8, {1, 2, 3, 4, 5, 6, 7, 8}},            // the eight elements
    {0x804, 3, {18, 20, 24}},                        // Accuracy, Rng. Acc., Mag. Acc.
    {0x805, 4, {19, 21, 133, 362}},                  // Attack, Rng. Atk., "Mag. Atk. Bns.", Magic Damage
    {0x806, 4, {23, 134, 22, 25}},                   // DEF, "Mag. Def. Bns.", Evasion, Mag. Evasion
    {0x807, 5, {18, 20, 19, 133, 23}},               // Accuracy, Rng. Acc., Attack, "Mag. Atk. Bns.", DEF
    {0x808, 5, {24, 133, 362, 134, 25}},             // Mag. Acc., "Mag. Atk. Bns.", Magic Damage, "Mag. Def. Bns.", Mag. Evasion
};
constexpr std::uint16_t kAllAttributes = 0x1000, kTpBonus = 0x161, kPetFirst = 0x810, kPetLast = 0x81B, kSkillDamage = 0x81C;

// A record's stat or group as lines of `kind`
int add(std::uint16_t stat, std::uint16_t mask, int value, Line::Kind kind, std::uint8_t slot, Line* out, int n)
{
    if (stat == kAllAttributes)
        stat = 0x802, mask = 0x7F;
    if (stat < 0x800) {
        if (n < kMaxLines)
            out[n++] = {kind, stat, stat == kTpBonus ? value * 10 : value, slot};
        return n;
    }
    for (const Group& group : kGroups)
        if (group.id == stat) {
            for (int i = 0; i < group.count; ++i)
                if ((mask & (1u << i)) != 0 && n < kMaxLines)
                    out[n++] = {kind, group.members[i], value, slot};
            return n;
        }
    if (n < kMaxLines)
        out[n++] = {Line::kOther, stat, value, slot};
    return n;
}

// The stats a ranked line can be (the texts the 2026 table uses whose stat is plain), as the server's modifiers: the same
// ones its augments of the same text are (sql/augments.sql), or its items' (DMG, SPELLINTERRUPT and the other "down" ones
// as item_mods has them). Texts left out (a recast, "Chance of double damage", a pet's) aren't counted.
struct Named {
    std::uint16_t text;
    const char* stat;
    std::int8_t sign;
};
constexpr Named kNamed[] = {
    {9, "HP", 1}, {10, "MP", 1}, {11, "STR", 1}, {12, "DEX", 1}, {13, "VIT", 1}, {14, "AGI", 1}, {15, "INT", 1},
    {16, "MND", 1}, {17, "CHR", 1}, {18, "ACC", 1}, {19, "ATT", 1}, {20, "RACC", 1}, {21, "RATT", 1}, {22, "EVA", 1},
    {23, "DEF", 1}, {24, "MACC", 1}, {25, "MEVA", 1}, {26, "CRITHITRATE", 1}, {29, "ENMITY", 1},
    {30, "DMG_RATING", 1}, {32, "HASTE_GEAR", 1},
    {36, "SPELLINTERRUPT", 1}, // "Spell interruption rate down %d%%"
    {37, "DMGPHYS", 1}, // "Phys. dmg. taken %+d%%": the number is already negative
    {50, "STATUSRES", 1},
    {55, "DMG", -1}, // "Damage taken -%d%%"
    {133, "MATT", 1}, {134, "MDEF", 1}, {137, "REGEN", 1}, {138, "REFRESH", 1}, {139, "RAPID_SHOT", 1},
    {140, "FASTCAST", 1}, {141, "CONSERVE_MP", 1}, {142, "STORETP", 1}, {143, "DOUBLE_ATTACK", 1},
    {144, "TRIPLE_ATTACK", 1}, {145, "COUNTER", 1}, {176, "SLEEPRES", 1}, {180, "SILENCERES", 1}, {185, "BINDRES", 1},
    {188, "CHARMRES", 1}, {194, "KICK_ATTACK_RATE", 1}, {195, "SUBTLE_BLOW", 1}, {211, "SNAPSHOT", 1},
    {212, "RECYCLE", 1}, {251, "DAKEN", 1}, {285, "SHIELD", 1}, {286, "PARRY", 1}, {288, "HEALING", 1},
    {289, "ENHANCE", 1}, {290, "ENFEEBLE", 1}, {292, "DARK", 1},
    {321, "PERPETUATION_REDUCTION", 1}, // "Avatar perpetuation cost" -%d
    {322, "SONG_SPELLCASTING_TIME", 1}, // "Song spellcasting time -%d%%"
    {326, "WSACC", 1}, {327, "ALL_WSDMG_ALL_HITS", 1}, {328, "CRIT_DMG_INCREASE", 1}, {329, "CURE_POTENCY", 1},
    {330, "WALTZ_POTENCY", 1}, {332, "SKILLCHAINDMG", 1}, {343, "ENH_DRAIN_ASPIR", 1}, {353, "TP_BONUS", 1},
    {354, "QUAD_ATTACK", 1}, {356, "CURE_POTENCY_RCVD", 1}, {362, "MAGIC_DAMAGE", 1}, {363, "SHIELDBLOCKRATE", 1},
    {368, "PHALANX_RECEIVED", 1}, {371, "REGEN_BONUS", 1}, {380, "DAMAGE_LIMITP", 1}, {515, "ENSPELL_DMG_BONUS", 1},
    {1248, "ENH_MAGIC_DURATION", 1}, {1249, "HELIX_DURATION", 1}, {1251, "ENF_MAG_DURATION", 1},
    {1285, "MAGIC_BURST_BONUS_CAPPED", 1}, {1286, "MAGIC_BURST_BONUS_UNCAPPED", 1}, {1302, "DOUBLE_ATTACK_DMG", 1},
    {1303, "COUNTER_DAMAGE", 1}, {1305, "TRIPLE_ATTACK_DMG", 1}, {1536, "SUBTLE_BLOW_II", 1},
};

} // namespace

Format format(const std::uint8_t* extra)
{
    if (extra[0] == 3)
        return (extra[1] & 0x80) != 0 ? Format::kRanked : Format::kNone;
    if (extra[0] != 2)
        return Format::kNone;
    return (extra[1] & (0x80 | 0x20 | 0x10 | 0x08)) != 0 ? Format::kOther : Format::kOrdinary;
}

int rank(const std::uint8_t* extra) { return (extra[6] >> 2) & 31; }
int selector(const std::uint8_t* extra) { return u16(extra + 8); }

bool table(const std::vector<std::uint8_t>& dat, std::vector<std::uint8_t>& out)
{
    for (std::size_t at = 0; at + 16 <= dat.size();) {
        std::uint32_t meta = 0;
        std::memcpy(&meta, dat.data() + at + 4, 4);
        const std::size_t length = static_cast<std::size_t>(meta >> 7) * 16;
        if (length < 16 || length > dat.size() - at)
            return false;
        if (std::memcmp(dat.data() + at, "mnc2", 4) == 0) {
            if (length - 16 < kRecords)
                return false;
            out.assign(dat.begin() + static_cast<std::ptrdiff_t>(at + 16), dat.begin() + static_cast<std::ptrdiff_t>(at + length));
            return true;
        }
        at += length;
    }
    return false;
}

int ranked_lines(const std::vector<std::uint8_t>& mnc2, const std::uint8_t* extra, Line* out)
{
    const int which = selector(extra), at_rank = rank(extra);
    if (which == 0)
        return 0;
    if (mnc2.size() < kRecords || which >= static_cast<int>((kRecords - kSelectors) / kSelectorSize))
        return -1;
    const std::uint8_t* entry = mnc2.data() + kSelectors + static_cast<std::size_t>(which) * kSelectorSize;
    int n = 0;
    for (std::uint8_t slot = 0; slot < 4; ++slot) {
        const std::uint16_t index = u16(entry + slot * 2);
        if (index == 0)
            break;
        const std::size_t at = kRecords + static_cast<std::size_t>(index) * kRecordSize;
        if (index >= 0x8000 || at + kRecordSize > mnc2.size()) // (the help reads it signed: 0x8000 up is no record)
            return -1;
        const std::uint8_t* record = mnc2.data() + at;
        const int value = static_cast<std::int16_t>(u16(record + 12 + at_rank * 2));
        const std::uint16_t stat = u16(record + 8), mask = u16(record + 10);
        if (value == 0) {
            if (n < kMaxLines)
                out[n++] = {Line::kInactive, 0x3FF, 0, slot};
        } else if (stat >= kPetFirst && stat <= kPetLast) {
            if (n < kMaxLines)
                out[n++] = {Line::kPet, mask, value, slot}; // (the pet's stat or group is the mask's)
        } else if (stat == kSkillDamage) {
            if (n < kMaxLines)
                out[n++] = {Line::kOther, mask, value, slot}; // (the mask the weapon skill's text, then "DMG:%+d%%")
        } else {
            n = add(stat, mask, value, Line::kStat, slot, out, n); // (one at 0x8000 or above: kOther)
        }
    }
    return n;
}

const char* stat_of(std::uint16_t text, int& sign)
{
    for (const Named& named : kNamed)
        if (named.text == text) {
            sign = named.sign;
            return named.stat;
        }
    return nullptr;
}

} // namespace vanacore::equipaug
