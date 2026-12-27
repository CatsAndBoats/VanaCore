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

// The stats a help line can be (the texts of the "augments" string table whose number is a plain stat), as the server's
// modifiers: the same ones its augments of the same text are (sql/augments.sql, where their numbers agree with the help's
// at every n), or its items' (DMG, SPELLINTERRUPT and the other "down" ones as item_mods has them). Texts left out (a
// recast in other units, "Chance of double damage", a text with no number, "Pet:" and the pet's lines) aren't counted.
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
    // The ordinary augments' texts as well (the help of every augment id, 1 to 0x7FF)
    {1, "FIRE_MEVA", 1}, {2, "ICE_MEVA", 1}, {3, "WIND_MEVA", 1}, {4, "EARTH_MEVA", 1}, {5, "THUNDER_MEVA", 1},
    {6, "WATER_MEVA", 1}, {7, "LIGHT_MEVA", 1}, {8, "DARK_MEVA", 1}, {27, "CRITICAL_HIT_EVASION", 1},
    {31, "DELAYP", 1}, // "Delay:%+d%%"
    {33, "HASTE_GEAR", -1}, // "Slow"%+d
    {34, "HPHEAL", 1}, {35, "MPHEAL", 1}, {38, "DMGMAGIC", 1}, {39, "DMGBREATH", 1}, {40, "MAGIC_CRITHITRATE", 1},
    {41, "DMG", 1}, // "Damage taken %+d%%": the number is already negative
    {51, "ALL_SONGS_EFFECT", 1}, {54, "INQUARTATA", 1}, {146, "DUAL_WIELD", 1}, {147, "TREASURE_HUNTER", 1},
    {148, "GILFINDER", 1}, {151, "MARTIAL_ARTS", 1}, {153, "SHIELD_MASTERY_TP", 1}, {177, "POISONRES", 1},
    {178, "PARALYZERES", 1}, {179, "BLINDRES", 1}, {181, "PETRIFYRES", 1}, {182, "VIRUSRES", 1}, {183, "CURSERES", 1},
    {184, "STUNRES", 1}, {186, "GRAVITYRES", 1}, {187, "SLOWRES", 1}, {198, "ZANSHIN", 1}, {215, "NINJA_TOOL", 1},
    {233, "BLOOD_BOON", 1}, {237, "OCCULT_ACUMEN", 1}, {256, "HTH", 1}, {257, "DAGGER", 1}, {258, "SWORD", 1},
    {259, "GSWORD", 1}, {260, "AXE", 1}, {261, "GAXE", 1}, {262, "SCYTHE", 1}, {263, "POLEARM", 1}, {264, "KATANA", 1},
    {265, "GKATANA", 1}, {266, "CLUB", 1}, {267, "STAFF", 1}, {277, "AUTO_MELEE_SKILL", 1}, {278, "AUTO_RANGED_SKILL", 1},
    {279, "AUTO_MAGIC_SKILL", 1}, {280, "ARCHERY", 1}, {281, "MARKSMAN", 1}, {282, "THROW", 1}, {287, "DIVINE", 1},
    {291, "ELEM", 1}, {293, "SUMMONING", 1}, {294, "NINJUTSU", 1}, {295, "SINGING", 1}, {296, "STRING", 1},
    {297, "WIND", 1}, {298, "BLUE", 1}, {299, "GEOMANCY", 1}, {300, "HANDBELL", 1},
    {320, "BP_DELAY", 1}, {323, "CURE_CAST_TIME", 1}, {324, "CALL_BEAST_DELAY", 1}, {325, "QUICK_DRAW_RECAST", 1},
    {331, "WALTZ_DELAY", -1}, {333, "CONSERVE_TP", 1}, {334, "MAGIC_BURST_BONUS_CAPPED", 1},
    {335, "MAGIC_CRIT_DMG_INCREASE", 1}, {336, "SIC_READY_RECAST", 1}, {337, "SONG_RECAST_DELAY", 1},
    {338, "BARRAGE_COUNT", 1}, {339, "ENHANCES_ELEMENTAL_SIPHON", 1}, {340, "PHANTOM_RECAST", 1},
    {341, "REPAIR_POTENCY", 1}, {347, "HEALING_MAGIC_RECAST", -1}, {348, "ELEMENTAL_MAGIC_RECAST", -1},
    {349, "ENFEEBLING_MAGIC_RECAST", -1}, {351, "QUICK_MAGIC", 1}, {355, "ENHANCING_MAGIC_RECAST", -1},
    {360, "SAVETP", 1}, // "Save TP %+d": (n + 1) x 10 (the server's table has n + 10)
    {370, "REVERSE_FLOURISH_EFFECT", 1}, {616, "FIRE_AFFINITY_PERP", 1}, {617, "ICE_AFFINITY_PERP", 1},
    {618, "WIND_AFFINITY_PERP", 1}, {619, "EARTH_AFFINITY_PERP", 1}, {620, "THUNDER_AFFINITY_PERP", 1},
    {621, "WATER_AFFINITY_PERP", 1}, {622, "LIGHT_AFFINITY_PERP", 1}, {623, "DARK_AFFINITY_PERP", 1},
    {1250, "INDI_DURATION", 1}, {1264, "MEDITATE_DURATION", 1}, {1281, "CAPACITY_BONUS", 1},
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

int ordinary_slots(const std::uint8_t* extra) { return (extra[1] & 0x40) != 0 ? 4 : 5; }

bool slot_header(std::uint16_t word) { return (word & 0x7F0) == 0x680; }

int required_slot(const std::uint8_t* extra)
{
    if (format(extra) != Format::kOrdinary)
        return -1;
    for (int i = 0; i < ordinary_slots(extra); ++i) {
        const auto word = u16(extra + 2 + 2 * i);
        if (slot_header(word))
            return word & 0xF;
    }
    return -1;
}

// Path gear's three byte pairs at +6. Leave unknown and mixed layouts alone.
bool system_two(const std::uint8_t* extra) { return extra[0] == 2 && (extra[1] & 0xB8) == 0x20; }

bool help_input(const std::uint8_t* extra, std::uint16_t item, int slot, std::uint8_t (&in)[kHelpInput])
{
    std::memset(in, 0, sizeof in);
    if (slot < 0 || slot >= ordinary_slots(extra))
        return false;
    std::memcpy(in + 2, extra + 2 + slot * 2, 2);
    if (u16(in + 2) == 0)
        return false;
    in[0] = extra[0];
    in[1] = extra[1];
    in[12] = static_cast<std::uint8_t>(item);
    in[13] = static_cast<std::uint8_t>(item >> 8);
    return true;
}

int help_lines(const std::uint32_t* pairs, int count, Line* out)
{
    int n = 0;
    for (int i = 0; i < count && n < kMaxLines; ++i)
        if (pairs[i * 2] != 0) // (0 ends one of the help's rows)
            out[n++] = {Line::kStat, static_cast<std::uint16_t>(pairs[i * 2]), static_cast<std::int32_t>(pairs[i * 2 + 1]), 0};
    return n;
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
