// Included by equipstats.cpp inside its namespace (its helpers and data, after item_mods): each item's augments'
// modifiers. The extdata's kind and flags say how the game's own item help reads them (equipaug.hpp): ordinary augments
// as the server works them out, ranked gear's (Odyssey's, the +2 and +3 job necks...) from the game's own table, and any
// other layout none. Ranked gear read as ordinary augments gave stats it hasn't: Knight's Beads +2's table selector (205,
// at +8) was augment 205, SUBLIMATION_BONUS +1 (issue #74).
//
// The server that works ordinary augments out is CatsEyeXI's on CatsEyeXI: its table (sql/augments.sql, the item data's
// "augments") is what its players get, even where it isn't what the item's help shows. On retail it's Square Enix's, whose
// numbers are the help's, so there each augment is read by the game's own help code. The CatsEyeXI table gave retail gear
// other numbers: paired Mag. Acc. and "Mag. Atk. Bns." (augment 70) n + 33 where the help shows n + 1, DEF, Evasion, Mag.
// Evasion, Save TP, spell interruption rate down and status resistance (1152 to 1158, 360) n + 10, n + 3 or n + 2 for
// (n + 1) x 10, x 3 or x 2, and the fifth augment (Ambuscade capes') not at all (issue #74).

constexpr std::uint32_t kRankedDat = 81; // ROM\118\114.DAT, the game's MENU_Unk1: its "mnc2" section

// The game's item help's augment lines: `int __cdecl(const std::uint8_t in[20], std::uint32_t* pairs)`, the input as
// equipaug::help_input makes it, the pairs (text, value) it writes and how many (FFXiMain.dll 0x100FED40 in the 2026
// client, which zeroes 45 pairs). Found on retail only, when the data is read; null when it isn't, or once a call faulted.
using ItemHelp = int(__cdecl*)(const std::uint8_t* in, std::uint32_t* pairs);
constexpr char kItemHelp[] =
    "8B 54 24 04 81 EC ?? ?? 00 00 B9 ?? 00 00 00 33 C0 53 55 8B AC 24 ?? ?? 00 00 56 57 8B FD 33 F6 F3 AB 66 81 7A 0C 00 28";
constexpr int kHelpPairs = 128;
std::atomic<ItemHelp> g_help{nullptr};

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
    if (!client::retail())
        return;
    if (const HMODULE game = GetModuleHandleW(L"FFXiMain.dll"); game != nullptr)
        g_help.store(reinterpret_cast<ItemHelp>(scan::find(game, kItemHelp)));
    if (g_help.load() == nullptr)
        log::write(L"Equipment stats: the game's item help wasn't found: ordinary augments are counted as the CatsEyeXI server has them");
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

int call_help(ItemHelp help, const std::uint8_t* in, std::uint32_t* pairs)
{
    __try {
        return help(in, pairs);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// One ordinary augment's lines as the game's help shows them (retail), into `lines`: how many, or 0 when the help isn't
// there, shows none, or shows one that isn't a stat of the data's (a "Pet:" and its lines, a weapon skill's name, a
// number in other units): that augment is then counted from the server's table
int help_mods(std::uint16_t id, const std::uint8_t* extra, int slot, equipaug::Line* lines)
{
    const ItemHelp help = g_help.load();
    std::uint8_t in[equipaug::kHelpInput];
    if (help == nullptr || !equipaug::help_input(extra, id, slot, in))
        return 0;
    std::uint32_t pairs[kHelpPairs * 2] = {};
    const int count = call_help(help, in, pairs);
    if (count < 0) {
        g_help.store(nullptr);
        log::write(L"Equipment stats: the game's item help faulted (item %u): ordinary augments are counted as the CatsEyeXI server has them",
                   static_cast<unsigned>(id));
        return 0;
    }
    const int n = equipaug::help_lines(pairs, std::min(count, kHelpPairs), lines);
    for (int i = 0; i < n; ++i)
        if (int stat = 0, value = 0; !ranked_mod(lines[i], stat, value))
            return 0;
    return n;
}

// One ordinary augment word's modifiers as the server works them out ((value > 0 ? value + n : value - n) * multiplier, in
// 16 bits; items/item_equipment.cpp SetAugmentMod) from its 11-bit id and 5-bit n; null for an id the data hasn't
const std::vector<AugmentMod>* server_mods(std::uint16_t word, int& n)
{
    const auto found = word != 0 ? g_augments.find(static_cast<std::uint16_t>(word & 0x7FF)) : g_augments.end();
    n = word >> 11;
    return found != g_augments.end() ? &found->second : nullptr;
}
std::int16_t server_value(const AugmentMod& mod, int n)
{
    const int base = mod.value > 0 ? mod.value + n : mod.value - n;
    return static_cast<std::int16_t>(base * std::max<int>(mod.multiplier, 1));
}

// Each augment's modifiers: ranked gear's (ranked_sums), or ordinary augments' from the words at +2, +4, +6, +8 (and +10
// without flag 0x40, on retail; an item that isn't charged): the help's (help_mods) on retail, else the server's. Nothing
// for another layout: its words aren't those.
void augment_sums(std::vector<int>& sums, std::uint16_t id, const std::uint8_t* extra)
{
    if (g_charged.count(id) != 0)
        return;
    const equipaug::Format format = equipaug::format(extra);
    if (format == equipaug::Format::kRanked)
        ranked_sums(sums, extra);
    if (format != equipaug::Format::kOrdinary)
        return;
    const int slots = g_help.load() != nullptr ? equipaug::ordinary_slots(extra) : 4;
    for (int i = 0; i < slots; ++i) {
        equipaug::Line lines[equipaug::kMaxLines];
        if (const int count = help_mods(id, extra, i, lines); count > 0) {
            for (int l = 0; l < count; ++l)
                if (int stat = 0, value = 0; ranked_mod(lines[l], stat, value))
                    add_mod(sums, stat, value);
            continue;
        }
        int n = 0;
        if (const std::vector<AugmentMod>* mods = server_mods(value_at<std::uint16_t>(extra + 2 + i * 2), n); mods != nullptr)
            for (const AugmentMod& mod : *mods)
                add_mod(sums, mod.stat, server_value(mod, n));
    }
}
