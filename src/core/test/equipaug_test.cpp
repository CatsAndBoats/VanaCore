// equipaug.cpp's tests: ranked gear's augments read from the game's table as its item help reads them, and retail's
// ordinary augments as its help shows them (issue #74).
// From a Visual Studio developer prompt (x86):
//   cl /EHsc /std:c++20 /W4 /nologo equipaug_test.cpp ../equipaug.cpp
//   equipaug_test.exe ["<FFXI folder>\ROM\118\114.DAT"]
// With the game's DAT the same items are read from its own table too.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <vector>

#include "../equipaug.hpp"

using vanacore::equipaug::Line;
namespace aug = vanacore::equipaug;

namespace {

int g_failures = 0;
void check(bool ok, const char* what)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++g_failures;
    }
}

constexpr std::size_t kSelectors = 0x80, kRecords = 0x3080, kRecordSize = 0x4C;

struct Record {
    std::uint16_t index, stat, mask;
    short values[32]; // by rank
};
// The 2026 retail table's (ROM\118\114.DAT) records for the issue's items
const Record kRecordsUsed[] = {
    // Knight's Beads +2 (selector 205): HP, VIT and MND, Damage taken
    {83, 0x9, 0x0, {0, 1, 2, 4, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60, 60, 60, 60, 60, 60, 0}},
    {84, 0x802, 0x24, {0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 7, 8, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15, 15, 15, 15, 15, 0}},
    {85, 0x37, 0x0, {0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 0}},
    // Nyame, path B (selector 443): Attack and Rng. Atk., Weapon skill damage, "Double Attack", Accuracy and Rng. Acc.
    {757, 0x805, 0x3, {0, 2, 4, 6, 8, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 0}},
    {758, 0x147, 0x0, {0, 1, 1, 2, 2, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6, 6, 7, 7, 7, 8, 8, 8, 9, 9, 9, 10, 10, 10, 11, 11, 11, 0}},
    {759, 0x8f, 0x0, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5, 0}},
    {760, 0x804, 0x3, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0}},
    // A path A earring with a pet's line (selector 492): Accuracy, Rng. Acc. and Mag. Acc.; Enmity; Quadruple Attack; Pet:
    {861, 0x804, 0x7, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 0}},
    {879, 0x1d, 0x0, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1, -1, -2, -2, -3, -3, -4, -4, -5, -5, -6, -6, -7, -7, -7, -8, 0}},
    {882, 0x162, 0x0, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 0}},
    {864, 0x810, 0x64, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 0}},
    // Made up: a group the help doesn't know (0 at rank 5, 1 at rank 6), "TP Bonus" (shown times 10), all attributes
    {900, 0x809, 0x1, {0, 0, 0, 0, 0, 0, 1}},
    {901, 0x161, 0x0, {0, 25}},
    {902, 0x1000, 0x0, {0, 3}},
};

void put16(std::vector<std::uint8_t>& at, std::size_t offset, unsigned value)
{
    at[offset] = static_cast<std::uint8_t>(value);
    at[offset + 1] = static_cast<std::uint8_t>(value >> 8);
}

std::vector<std::uint8_t> made_table()
{
    std::vector<std::uint8_t> table(kRecords + 903 * kRecordSize);
    const auto selector = [&](unsigned which, std::initializer_list<unsigned> records) {
        unsigned slot = 0;
        for (const unsigned record : records)
            put16(table, kSelectors + which * 12 + 2 * slot++, record);
    };
    selector(205, {83, 84, 85});
    selector(443, {757, 758, 759, 760});
    selector(492, {861, 879, 882, 864});
    selector(900, {900});
    selector(901, {901});
    selector(902, {902});
    selector(903, {950}); // a record past the table's end
    for (const Record& r : kRecordsUsed) {
        const std::size_t at = kRecords + r.index * kRecordSize;
        put16(table, at + 8, r.stat);
        put16(table, at + 10, r.mask);
        for (int rank = 0; rank < 32; ++rank)
            put16(table, at + 12 + rank * 2, static_cast<std::uint16_t>(r.values[rank]));
    }
    return table;
}

// A ranked item's extdata: kind 3, flag 0x80 (the game's 0x83), its rank and its selector at +8
void ranked_extra(std::uint8_t (&extra)[24], int selector, int rank)
{
    std::memset(extra, 0, sizeof extra);
    extra[0] = 3;
    extra[1] = 0x83;
    extra[6] = static_cast<std::uint8_t>(rank << 2);
    extra[8] = static_cast<std::uint8_t>(selector);
    extra[9] = static_cast<std::uint8_t>(selector >> 8);
}

struct Want {
    Line::Kind kind;
    std::uint16_t text;
    int value;
};

void expect(const std::vector<std::uint8_t>& table, int selector, int rank, std::initializer_list<Want> want, const char* what)
{
    std::uint8_t extra[24];
    ranked_extra(extra, selector, rank);
    check(aug::format(extra) == aug::Format::kRanked, "a ranked item's extdata isn't read as ordinary augments");
    Line lines[aug::kMaxLines];
    const int count = aug::ranked_lines(table, extra, lines);
    bool same = count == static_cast<int>(want.size());
    int i = 0;
    for (const Want& w : want) {
        if (i < count)
            same = same && lines[i].kind == w.kind && lines[i].text == w.text && lines[i].value == w.value;
        ++i;
    }
    if (!same) {
        std::fprintf(stderr, "  %s: %d lines:", what, count);
        for (int j = 0; j < count; ++j)
            std::fprintf(stderr, " [%d %u %d]", lines[j].kind, lines[j].text, lines[j].value);
        std::fprintf(stderr, "\n");
    }
    check(same, what);
}

// The issue's three items, from `table` (made here, or the game's own)
void issue_items(const std::vector<std::uint8_t>& table, const char* whose)
{
    std::printf("issue #74's items from %s\n", whose);
    // HP +60, VIT +15, MND +15, damage taken -7%
    expect(table, 205, 25, {{Line::kStat, 9, 60}, {Line::kStat, 13, 15}, {Line::kStat, 16, 15}, {Line::kStat, 55, 7}},
           "Knight's Beads +2 at rank 25");
    // Attack and Rng. Atk. +35, Weapon skill damage +11%, "Double Attack" +5%, Accuracy and Rng. Acc. +10
    expect(table, 443, 30,
           {{Line::kStat, 19, 35}, {Line::kStat, 21, 35}, {Line::kStat, 327, 11}, {Line::kStat, 143, 5}, {Line::kStat, 18, 10}, {Line::kStat, 20, 10}},
           "Nyame path B at rank 30");
    // Accuracy, Rng. Acc. and Mag. Acc. +11; slots 2 and 3 closed ("-----"); the pet's line isn't the wearer's
    expect(table, 492, 11,
           {{Line::kStat, 18, 11}, {Line::kStat, 20, 11}, {Line::kStat, 24, 11}, {Line::kInactive, 0x3FF, 0}, {Line::kInactive, 0x3FF, 0},
            {Line::kPet, 100, 11}},
           "path A earring at rank 11");
}

void layouts()
{
    std::uint8_t extra[24] = {2, 3};
    extra[10] = 0x8C;
    extra[11] = 0x06;
    check(aug::required_slot(extra) == 12, "right ear qualifier in word five");
    extra[1] |= 0x40;
    check(aug::required_slot(extra) == -1, "trial number is not a slot header");
    extra[2] = 0x8B;
    extra[3] = 0xFE;
    check(aug::required_slot(extra) == 11, "ignore the five value bits on a header");
    extra[1] = 0x23;
    check(aug::system_two(extra) && aug::required_slot(extra) == -1, "path layout has no ordinary header");
    for (const int flag : {0x08, 0x10, 0x80}) {
        extra[1] = static_cast<std::uint8_t>(0x23 | flag);
        check(!aug::system_two(extra), "mixed layout");
    }
    extra[0] = 1;
    extra[1] = 0x23;
    check(!aug::system_two(extra) && aug::required_slot(extra) == -1, "charges are not flags");
}

void formats()
{
    const auto format = [](std::uint8_t kind, std::uint8_t flags) {
        const std::uint8_t extra[24] = {kind, flags};
        return aug::format(extra);
    };
    check(format(2, 0x03) == aug::Format::kOrdinary, "kind 2, flags 0x03 (the server's augments): ordinary");
    check(format(2, 0x43) == aug::Format::kOrdinary, "kind 2, flags 0x43 (with a trial number): ordinary");
    check(format(3, 0x83) == aug::Format::kRanked, "kind 3, flags 0x83: ranked");
    check(format(3, 0x03) == aug::Format::kNone, "kind 3 without 0x80: no augments");
    for (const int flag : {0x80, 0x20, 0x10, 0x08})
        check(format(2, static_cast<std::uint8_t>(0x03 | flag)) == aug::Format::kOther, "kind 2 with another layout's flag: not ordinary");
    check(format(0, 0) == aug::Format::kNone && format(1, 0) == aug::Format::kNone, "kinds 0 and 1: no augments");
}

void made_up(const std::vector<std::uint8_t>& table)
{
    // The old reading of the words at +2 to +8 took Knight's Beads +2's selector for augment 205 (SUBLIMATION_BONUS +1)
    std::uint8_t extra[24];
    ranked_extra(extra, 205, 25);
    check(aug::selector(extra) == 205 && aug::rank(extra) == 25, "the selector at +8, the rank in byte 6");
    // A slot closed at this rank is checked before its stat: 0 is "-----" whatever the stat, 1 an unknown group's line
    expect(table, 900, 5, {{Line::kInactive, 0x3FF, 0}}, "an unknown group at 0 is a closed slot");
    expect(table, 900, 6, {{Line::kOther, 0x809, 1}}, "an unknown group at 1 is nothing the wearer gets");
    expect(table, 901, 1, {{Line::kStat, 0x161, 250}}, "TP Bonus is shown times 10");
    expect(table, 902, 1,
           {{Line::kStat, 11, 3}, {Line::kStat, 12, 3}, {Line::kStat, 13, 3}, {Line::kStat, 14, 3}, {Line::kStat, 15, 3}, {Line::kStat, 16, 3},
            {Line::kStat, 17, 3}},
           "all attributes");
    expect(table, 0, 10, {}, "selector 0: none");
    Line lines[aug::kMaxLines];
    ranked_extra(extra, 903, 1);
    check(aug::ranked_lines(table, extra, lines) == -1, "a record past the table's end: not read");
    ranked_extra(extra, 1024, 1);
    check(aug::ranked_lines(table, extra, lines) == -1, "a selector past the table's 1024: not read");
    ranked_extra(extra, 205, 25);
    check(aug::ranked_lines({}, extra, lines) == -1, "no table: not read");

    int sign = 0;
    check(std::strcmp(aug::stat_of(55, sign), "DMG") == 0 && sign == -1, "Damage taken -%d%%: DMG, negative");
    check(std::strcmp(aug::stat_of(9, sign), "HP") == 0 && sign == 1, "HP");
    check(std::strcmp(aug::stat_of(327, sign), "ALL_WSDMG_ALL_HITS") == 0, "Weapon skill damage");
    check(aug::stat_of(0x3FF, sign) == nullptr && aug::stat_of(1300, sign) == nullptr, "texts that aren't stats");
}

// The follow-up's retail items, read as the game's item help reads them: what help_input gives it, and its pairs (text,
// value) for that input as the 2026 client's own code wrote them (the help called on each word)
struct Helped {
    std::uint16_t word = 0;
    std::vector<std::uint32_t> pairs;
};
int sum_of(const char* stat, std::initializer_list<Helped> words)
{
    int total = 0;
    for (const Helped& h : words) {
        Line lines[aug::kMaxLines];
        const int count = aug::help_lines(h.pairs.data(), static_cast<int>(h.pairs.size() / 2), lines);
        for (int i = 0; i < count; ++i) {
            int sign = 0;
            const char* name = aug::stat_of(lines[i].text, sign);
            check(name != nullptr, "every line of these augments is a stat");
            if (name == nullptr)
                std::fprintf(stderr, "  (a line of augment %d)\n", h.word & 0x7FF);
            else if (std::strcmp(name, stat) == 0)
                total += lines[i].value * sign;
        }
    }
    return total;
}

void ordinary_help()
{
    std::printf("issue #74's retail augments, as the game's help shows them\n");
    // Chironic Hose: Mag. Acc. and "Mag. Atk. Bns." +21 (augment 70, n 20), Mag. Acc. +10 (35, n 9), "Mag. Atk. Bns." +8
    // (133, n 7). The CatsEyeXI table had augment 70 at n + 33: +53 each.
    const auto chironic = {Helped{70 | 20 << 11, {24, 21, 133, 21}}, Helped{35 | 9 << 11, {24, 10}}, Helped{133 | 7 << 11, {133, 8}}};
    check(sum_of("MACC", chironic) == 31, "Chironic Hose: Mag. Acc. +31");
    check(sum_of("MATT", chironic) == 29, "Chironic Hose: \"Mag. Atk. Bns.\" +29");
    // Ogma's Cape: spell interruption rate down 10% (0x485, n 4: (n + 1) x 2; the table had n + 2), DEF +50 (0x480, n 4),
    // status resistance +10 (0x486), Save TP +50 (0x168), with a row's end (text 0) between
    check(sum_of("SPELLINTERRUPT", {Helped{0x485 | 4 << 11, {36, 10}}}) == 10, "spell interruption rate down 10%");
    check(sum_of("DEF", {Helped{0x480 | 4 << 11, {0, 0, 23, 50}}}) == 50, "DEF +50");
    check(sum_of("STATUSRES", {Helped{0x486 | 4 << 11, {50, 10}}}) == 10, "status resistance +10");
    check(sum_of("SAVETP", {Helped{0x168 | 4 << 11, {360, 50}}}) == 50, "Save TP +50");
    check(sum_of("DMG_RATING", {Helped{45 | 4 << 11, {30, 5}}}) == 5, "augment 45 is DMG: only (the table adds DEATHRES)");
    int sign = 0;
    check(aug::stat_of(128, sign) == nullptr, "\"Pet:\" isn't a stat: a pet's augment is counted from the table");
    check(std::strcmp(aug::stat_of(185, sign), "BINDRES") == 0 && std::strcmp(aug::stat_of(186, sign), "GRAVITYRES") == 0,
          "\"Resist Bind\" and \"Resist Gravity\" by the help's texts (the table has them a place apart)");

    // The help's input: one word, the kind and flags, the item at +12; five words without flag 0x40, four with it
    std::uint8_t extra[24] = {2, 0x03};
    const std::uint16_t words[5] = {0x1046, 0x2023, 0, 0x3485, 0x0480};
    std::memcpy(extra + 2, words, sizeof words);
    std::uint8_t in[aug::kHelpInput];
    check(aug::ordinary_slots(extra) == 5, "five words without flag 0x40");
    check(aug::help_input(extra, 26246, 1, in) && in[0] == 2 && in[1] == 0x03 && in[2] == 0x23 && in[3] == 0x20 && in[4] == 0 &&
              in[12] == static_cast<std::uint8_t>(26246) && in[13] == 26246 >> 8,
          "the second word alone, at +2, the item at +12");
    check(!aug::help_input(extra, 26246, 2, in), "an empty word: no input");
    check(aug::help_input(extra, 26246, 4, in) && in[2] == 0x80 && in[3] == 0x04, "the fifth word, from +10");
    extra[1] = 0x43;
    check(aug::ordinary_slots(extra) == 4 && !aug::help_input(extra, 26246, 4, in), "flag 0x40: +10 isn't an augment");
}

void dat_sections(const std::vector<std::uint8_t>& table)
{
    const auto section = [](std::vector<std::uint8_t>& dat, const char* tag, const std::vector<std::uint8_t>& data) {
        const std::size_t length = 16 + (data.size() + 15) / 16 * 16;
        const std::uint32_t meta = static_cast<std::uint32_t>(length / 16) << 7 | 4;
        const std::size_t at = dat.size();
        dat.resize(at + length);
        std::memcpy(dat.data() + at, tag, 4);
        std::memcpy(dat.data() + at + 4, &meta, 4);
        std::memcpy(dat.data() + at + 16, data.data(), data.size());
    };
    std::vector<std::uint8_t> dat, out;
    section(dat, "menu", {});
    section(dat, "mon_", std::vector<std::uint8_t>(32, 7));
    section(dat, "mnc2", table);
    section(dat, "end\0", {});
    check(aug::table(dat, out) && out.size() >= table.size() && std::equal(table.begin(), table.end(), out.begin()), "the mnc2 section found");
    dat.resize(dat.size() / 2);
    check(!aug::table(dat, out), "a DAT cut short: no table");
    std::vector<std::uint8_t> none;
    section(none, "menu", {});
    section(none, "end\0", {});
    check(!aug::table(none, out), "a DAT without mnc2: no table");
}

} // namespace

int main(int argc, char** argv)
{
    const std::vector<std::uint8_t> table = made_table();
    formats();
    layouts();
    issue_items(table, "the records copied here");
    made_up(table);
    ordinary_help();
    dat_sections(table);
    if (argc > 1) {
        std::ifstream file(argv[1], std::ios::binary);
        const std::vector<std::uint8_t> dat{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        std::vector<std::uint8_t> game;
        check(aug::table(dat, game), "the game's DAT has the mnc2 section");
        if (!game.empty())
            issue_items(game, argv[1]);
    }
    if (g_failures == 0)
        std::printf("all passed\n");
    return g_failures == 0 ? 0 : 1;
}
