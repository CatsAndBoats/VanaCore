// From an x86 Visual Studio developer prompt in src\core\test:
//   cl /nologo /W4 /EHsc /std:c++20 /DNOMINMAX equipdesc_test.cpp ../equipdesc.cpp
#include "../equipdesc.hpp"

#include <cstdio>

namespace {
int failures = 0;

void expect(const std::vector<vanacore::equipdesc::Said>& got, std::initializer_list<vanacore::equipdesc::Said> wanted,
            const char* label)
{
    bool ok = got.size() == wanted.size();
    std::size_t i = 0;
    for (const auto& entry : wanted) {
        ok = ok && got[i].label == entry.label && got[i].value == entry.value;
        ++i;
    }
    if (!ok) {
        std::printf("FAIL: %s\n", label);
        ++failures;
    }
}
} // namespace

int main()
{
    using namespace vanacore::equipdesc;
    expect(parse_retail("Haste10% \"Regen\"+3\n\"Refresh\"+1 \"Regain\"+2"),
           {{"haste%", 10}, {"regen", 3}, {"refresh", 1}, {"regain", 2}}, "Null Masque");
    expect(parse_retail("Potency of \"Cure\"\neffect received +10%\nPotency of \"Cursna\"\neffects received +10\n"
                        "Duration of Refresh\neffects received +20"),
           {{"potency of cure effect received%", 10}, {"potency of cursna effects received", 10},
            {"duration of refresh effects received", 20}}, "Gishdubar Sash");
    expect(parse_retail("Duration of Refresh effects\nreceived +15"), {{"duration of refresh effects received", 15}}, "wrap");
    expect(parse_retail("Spell interruption rate down 20%"), {{"spell interruption rate down%", 20}}, "unsigned reduction");
    expect(parse_retail("DMG:77 Delay:540 DEF:+15 HP+10\nPet: DEF:5 Accuracy+30"), {{"hp", 10}, {"def", 15}}, "fixed fields");
    expect(parse_retail("Attack+30\nCitizen of Bastok: \"Regain\"+2"), {{"attack", 30}}, "citizenship is conditional");
    expect(parse_retail("MP recovered\nwhile healing +7"), {{"mp recovered while healing", 7}}, "wrapped healing");
    expect(parse_retail("Enchantment: Consumes 1000 gil:\n\"Double Attack\"+100%"), {}, "Hoxne Ampulla");
    expect(parse_retail("Right ear: DEF:+22\nShield skill +11"), {}, "ear is conditional");
    expect(parse_retail("Haste+4% Latent effect: Haste10%"), {{"haste%", 4}}, "stop at latent");
    expect(parse("DEF:20 HP+10\nPet: Attack+15"), {{"hp", 10}}, "server parser");
    std::printf("description failures: %d\n", failures);
    return failures ? 1 : 0;
}
