#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// The augments in an item's extdata, read the way the game's own item help reads them (FFXiMain.dll's 0x100FED40 in the
// 2026 client: it fills the help's augment lines). The extdata's kind (byte 0) and flags (byte 1) say which layout it is.
// Ordinary augments (an 11-bit id and a 5-bit n in each word at +2) are summed in equipstats_augments.h: on CatsEyeXI as
// its server works them out, on retail as the help shows them (the game's own code called). Ranked gear (Odyssey's, the +2 and +3 job necks...) has a rank and a selector into the game's own table, the "mnc2"
// section of ROM\118\114.DAT (DAT 81). Equipment Stats (equipstats_augments.h) and its test (test\equipaug_test.cpp) use it.
namespace vanacore::equipaug {

enum class Format {
    kNone,     // no augments the help shows: a kind other than 2 or 3, or kind 3 without flag 0x80
    kOrdinary, // kind 2 with none of flags 0x80, 0x20, 0x10, 0x08: the four words at +2
    kRanked,   // kind 3 with flag 0x80: ranked_lines
    kOther,    // kind 2 with one of those flags: a layout of its own, not read here
};
Format format(const std::uint8_t* extra);

int rank(const std::uint8_t* extra);     // (extra[6] >> 2) & 31
int selector(const std::uint8_t* extra); // the little-endian 16 bits at +8

// The "mnc2" section's data, after its 16-byte header, out of ROM\118\114.DAT's bytes. False if the DAT doesn't have it.
bool table(const std::vector<std::uint8_t>& dat, std::vector<std::uint8_t>& out);

// One line of a ranked item's augments, as the help shows it: an entry of the "augments" string table (ROM\220\58.DAT,
// "Accuracy%+d ") and its number. A group (Accuracy, Rng. Acc. and Mag. Acc.) is a line for each stat its mask picks.
struct Line {
    enum Kind : std::uint8_t {
        kStat,     // the wearer's
        kInactive, // a slot that isn't open at this rank: its number there is 0. The help shows "-----" (text 0x3FF).
        kPet,      // a pet's (the help puts "Pet:", "Wyvern:", "Avatar:"... before it): not the wearer's
        kOther,    // no stat of the wearer's: a weapon skill's own damage ("Final Heaven": DMG:), or a group the help leaves out
    };
    Kind kind = kStat;
    std::uint16_t text = 0; // kOther: the record's stat or group, or the weapon skill's text
    int value = 0;          // as the help shows it ("TP Bonus" is the table's number times 10)
    std::uint8_t slot = 0;  // the item's record it came from, 0 to 3
};
constexpr int kMaxLines = 40; // 4 records, a group up to 9 stats each

// Ranked gear's lines (Format kRanked) from the table (`mnc2`, table's), at most kMaxLines into `out`: how many, or -1 if
// the table doesn't have the item's selector or one of its records (a newer item than the DAT that was read). A selector
// of 0 has none.
int ranked_lines(const std::vector<std::uint8_t>& mnc2, const std::uint8_t* extra, Line* out);

// Ordinary augments as the help reads them (retail, where the server's numbers are the help's and not the CatsEyeXI
// server's table): the help is called for one augment at a time, so each line is known to be that augment's. How many
// words an ordinary item has: 5 (+2 to +10), or 4 with flag 0x40, whose +10 is something else.
int ordinary_slots(const std::uint8_t* extra);

// Ordinary header 0x680 + equipment slot qualifies the other words. -1 if unrestricted.
int required_slot(const std::uint8_t* extra);
bool slot_header(std::uint16_t word);
bool system_two(const std::uint8_t* extra);
// The help's input for `slot`'s augment alone: the extdata's kind and flags, that word at +2, the item id at +12, zeros
// elsewhere (the help's other inputs, the wearer's, aren't read for these). False for a slot with no augment.
constexpr int kHelpInput = 20;
bool help_input(const std::uint8_t* extra, std::uint16_t item, int slot, std::uint8_t (&in)[kHelpInput]);
// The help's `count` pairs (text, value; a 0 text ends a row of its) as lines of kind kStat, at most kMaxLines
int help_lines(const std::uint32_t* pairs, int count, Line* out);

// The stat a kStat line's text is, as the server's modifier (equip_mods.json's name for it), and the sign its number takes
// there: -1 for "Damage taken -%d%%" (the server's DMG is negative). Its unit is the stat's own (DMG's 100). Null for a
// text that isn't one of these.
const char* stat_of(std::uint16_t text, int& sign);

} // namespace vanacore::equipaug
