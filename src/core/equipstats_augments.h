// Included by equipstats.cpp inside its namespace (its helpers and data, after item_mods): each item's augments'
// modifiers. The extdata's kind and flags say how the game's own item help reads them (equipaug.hpp): ordinary augments
// as the server works them out, ranked gear's (Odyssey's, the +2 and +3 job necks...) from the game's own table, and any
// other layout none. Ranked gear read as ordinary augments gave stats it hasn't: Knight's Beads +2's table selector (205,
// at +8) was augment 205, SUBLIMATION_BONUS +1 (issue #74).

constexpr std::uint32_t kRankedDat = 81; // ROM\118\114.DAT, the game's MENU_Unk1: its "mnc2" section

// The table (equipaug::table; empty if it wasn't read) and each augment text that is one of the data's stats: its stat
// (index into g_stats) and sign. Written by read_data before g_data says kRead, only read after.
std::vector<std::uint8_t> g_ranked;
struct RankedStat {
    int stat;
    int sign;
};
std::unordered_map<std::uint16_t, RankedStat> g_ranked_stats;

// (read_data, once the stats and their names are known)
void read_ranked(const StatIndex& index)
{
    std::vector<std::uint8_t> dat;
    if (!dats::read(kRankedDat, dat) || !equipaug::table(dat, g_ranked)) {
        g_ranked.clear();
        log::write(L"Equipment stats: the game's ranked augments table (DAT %u) wasn't read: ranked gear's augments aren't counted",
                   kRankedDat);
    }
    for (std::uint16_t text = 1; text < 0x800; ++text) {
        int sign = 1;
        const char* name = equipaug::stat_of(text, sign);
        if (const auto found = name != nullptr ? index.find(name) : index.end(); found != index.end())
            g_ranked_stats[text] = {found->second, sign};
    }
}

// A ranked line's stat and its value in the server's units (its number times the sign and the stat's unit: "Damage taken
// -7%" DMG -700), false for one that isn't the wearer's or isn't one of the data's stats
bool ranked_mod(const equipaug::Line& line, int& stat, int& value)
{
    const auto found = line.kind == equipaug::Line::kStat ? g_ranked_stats.find(line.text) : g_ranked_stats.end();
    if (found == g_ranked_stats.end())
        return false;
    stat = found->second.stat;
    value = to_16(line.value * found->second.sign * g_stats[stat].scale);
    return true;
}

void ranked_sums(std::vector<int>& sums, const std::uint8_t* extra)
{
    equipaug::Line lines[equipaug::kMaxLines];
    const int count = equipaug::ranked_lines(g_ranked, extra, lines);
    for (int i = 0; i < count; ++i)
        if (int stat = 0, value = 0; ranked_mod(lines[i], stat, value))
            add_mod(sums, stat, value);
}

// Each augment's modifiers: ranked gear's (ranked_sums), or ordinary augments as the server works them out ((value > 0 ?
// value + n : value - n) * multiplier, in 16 bits; items/item_equipment.cpp SetAugmentMod) from the 11-bit id and 5-bit n
// in the extdata's words at +2, +4, +6, +8 (an item that isn't charged). Nothing for another layout: its words aren't those.
void augment_sums(std::vector<int>& sums, std::uint16_t id, const std::uint8_t* extra)
{
    if (g_charged.count(id) != 0)
        return;
    const equipaug::Format format = equipaug::format(extra);
    if (format == equipaug::Format::kRanked)
        ranked_sums(sums, extra);
    if (format != equipaug::Format::kOrdinary)
        return;
    for (int i = 0; i < 4; ++i) {
        const auto word = value_at<std::uint16_t>(extra + 2 + i * 2);
        const auto found = word != 0 ? g_augments.find(static_cast<std::uint16_t>(word & 0x7FF)) : g_augments.end();
        if (found == g_augments.end())
            continue;
        const int n = word >> 11;
        for (const AugmentMod& mod : found->second) {
            const int base = mod.value > 0 ? mod.value + n : mod.value - n;
            add_mod(sums, mod.stat, static_cast<std::int16_t>(base * std::max<int>(mod.multiplier, 1)));
        }
    }
}
