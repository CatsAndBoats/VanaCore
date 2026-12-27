// Equipment modifiers and their conditions. Included by equipstats.cpp after add_mod and to_16.

// `mods` with what description `text` says over them: each stat it gives a number for (its label one of "words"), the
// description's, except the same number with the other sign (the server's way round kept); a stat it doesn't give stays
// the server's (one a description words without a number: Enhances "Double Attack" effect)
void apply_description(std::vector<Mod>& mods, const std::vector<equipdesc::Said>& parsed, bool missing_only = false)
{
    std::vector<Mod> said;
    for (const equipdesc::Said& s : parsed) {
        const auto word = g_words.find(s.label);
        if (word == g_words.end())
            continue;
        const int value = s.value * word->second.scale;
        const auto at = std::find_if(said.begin(), said.end(), [&](const Mod& m) { return m.stat == word->second.stat; });
        if (at != said.end())
            at->value = to_16(at->value + value);
        else
            said.push_back({word->second.stat, to_16(value)});
    }
    for (const Mod& m : said) {
        const auto at = std::find_if(mods.begin(), mods.end(), [&](const Mod& o) { return o.stat == m.stat; });
        if (at == mods.end())
            mods.push_back(m);
        else if (!missing_only && std::abs(at->value) != std::abs(m.value))
            at->value = m.value;
    }
}

struct ItemStats {
    std::vector<Mod> mods;
    std::vector<Latent> latents;
    bool from_description = false;
};

// Retail's English item descriptions supply stats the bundled
// server data doesn't have. Leave the original data available to item_stats().server.
void retail_words(StatIndex& index)
{
    const auto word = [&](const char* label, const char* name, std::int16_t scale = 1) {
        if (const auto it = index.find(name); it != index.end())
            g_words.try_emplace(label, Word{static_cast<std::uint16_t>(it->second), scale});
    };
    const auto add = [&](const char* label, const char* name, const char* title, const char* brief = "", bool highest = false) {
        if (!index.count(name) && g_stats.size() < 0xFFFF) {
            index.emplace(name, static_cast<int>(g_stats.size()));
            g_stats.push_back({title, 1, false, highest, brief, name});
        }
        word(label, name);
    };
    for (const char* name : {"DEF", "HP", "MP", "STR", "DEX", "VIT", "AGI", "INT", "MND", "CHR"}) {
        std::string label(name);
        for (char& c : label)
            c = static_cast<char>(c + ('a' - 'A'));
        word(label.c_str(), name);
    }
    word("potency of cursna effects received", "ENHANCES_CURSNA_RCVD");
    word("spell interruption rate%", "SPELLINTERRUPT", -1);
    add("duration of refresh effects received", "REFRESH_DURATION_RCVD", "Refresh duration received", "Refresh dur. rcvd.");
    add("converts damage taken to tp", "DMG_TO_TP", "Damage taken to TP", "Dmg. to TP");
    add("magic accuracy skill", "MACC_SKILL", "Magic Accuracy skill", "M. Acc. skill", true); // a weapon's own: two don't add up
    add("pet accuracy", "PET_ACC", "Pet Accuracy");
    add("pet ranged accuracy", "PET_RACC", "Pet Ranged Accuracy", "Pet Rng. Acc.");
    add("pet magic accuracy", "PET_MACC", "Pet Magic Accuracy", "Pet Mag. Acc.");
}

void add_condition(ItemStats& item, const std::vector<Mod>& mods, std::uint16_t condition, std::uint16_t param)
{
    for (const Mod& mod : mods) {
        const auto same = [&](const Latent& l) { return l.condition == condition && l.param == param && l.stat == mod.stat; };
        if (std::none_of(item.latents.begin(), item.latents.end(), same))
            item.latents.push_back({mod.stat, mod.value, condition, param});
    }
}

void retail_conditions(ItemStats& item, const std::string& text)
{
    struct Rule {
        const char* prefix;
        std::uint16_t condition, param;
    };
    constexpr Rule rules[] = {
        {"Citizen of San d'Oria:", kNationCitizen, 0}, {"Citizens of San d'Oria:", kNationCitizen, 0},
        {"Citizen of Bastok:", kNationCitizen, 1},     {"Citizens of Bastok:", kNationCitizen, 1},
        {"Citizen of Windurst:", kNationCitizen, 2},   {"Citizens of Windurst:", kNationCitizen, 2},
        {"Left ear:", kEquippedInSlot, 11},           {"Right ear:", kEquippedInSlot, 12},
    };
    for (const Rule& rule : rules) {
        const auto at = text.find(rule.prefix);
        if (at == std::string::npos)
            continue;
        std::vector<Mod> mods;
        apply_description(mods, equipdesc::parse_retail(text.substr(at + std::strlen(rule.prefix))));
        add_condition(item, mods, rule.condition, rule.param);
    }
}

// A weapon's own damage, delay and skill (Dagger, Parrying and Guarding skill +242: from +60) go with that weapon alone, and
// the server's data has none of them as modifiers. Counted, two weapons gave Parrying skill +484. A bonus to a skill on a
// weapon is a small one, and stays.
void drop_weapons_own(std::vector<equipdesc::Said>& said, const std::string& text)
{
    if (text.find("Delay:") == std::string::npos && text.find("Delay+") == std::string::npos)
        return;
    constexpr std::string_view skills[] = {"hand-to-hand skill", "dagger skill",       "sword skill",    "great sword skill", "axe skill",
                                           "great axe skill",    "scythe skill",       "polearm skill",  "katana skill",      "great katana skill",
                                           "club skill",         "staff skill",        "archery skill",  "marksmanship skill", "throwing skill",
                                           "parrying skill",     "guarding skill"};
    std::erase_if(said, [&](const equipdesc::Said& s) {
        return s.label == "dmg" || s.label == "delay" ||
               (s.value >= 60 && std::find(std::begin(skills), std::end(skills), s.label) != std::end(skills));
    });
}

// Whether the text before a "Pet:" ends in a condition the client can't test, whose bonuses the pet's go on with (Voluspa
// Pole's Domain Invasion): those aren't counted, as such a latent effect isn't
bool pet_in_condition(std::string_view before)
{
    return before.find("Domain Invasion:") != std::string_view::npos || before.find("Dynamis (D):") != std::string_view::npos;
}

void retail_description(ItemStats& item, std::uint16_t id, const std::string& text, std::uint32_t hash)
{
    // These server rows describe different equipment. Limit replacements to the verified
    // retail descriptions so a changed tooltip alone can't discard hidden bonuses.
    if (item.from_description && ((id == 26323 && hash == 2281803646u) || (id == 26534 && hash == 1130771655u)))
        item.mods.clear(); // Gishdubar Sash, Arke Corazza
    const auto mods = item.mods.size(), latents = item.latents.size();
    auto said = equipdesc::parse_retail(text);
    drop_weapons_own(said, text);
    apply_description(item.mods, said, !item.from_description);
    retail_conditions(item, text);
    if (const auto at = text.find("Pet:"); at != std::string::npos && !pet_in_condition(std::string_view(text).substr(0, at))) {
        auto pet = equipdesc::parse_retail(text.substr(at + 4));
        for (auto& stat : pet)
            stat.label = "pet " + stat.label;
        if (std::string_view(text).substr(0, at).ends_with("Main hand:\n")) {
            std::vector<Mod> bonuses;
            apply_description(bonuses, pet);
            add_condition(item, bonuses, kEquippedInSlot, 0);
        } else {
            apply_description(item.mods, pet, true);
        }
    }
    if (item.mods.size() != mods || item.latents.size() != latents)
        item.from_description = true;
}

template <typename T>
const std::vector<T>& bundled(const std::unordered_map<std::uint16_t, std::vector<T>>& table, std::uint16_t id)
{
    static const std::vector<T> empty;
    const auto found = table.find(id);
    return found != table.end() ? found->second : empty;
}

// Game thread. Cache the conditions, never their current result. Don't cache a failed DAT read.
const ItemStats* resolved_item(std::uint16_t id)
{
    static std::unordered_map<std::uint16_t, ItemStats> resolved;
    if (const auto found = resolved.find(id); found != resolved.end())
        return &found->second;
    const char* raw = ashita::resource_item_description(id);
    if (raw == nullptr)
        return nullptr;
    ItemStats item{bundled(g_items, id), bundled(g_latents, id)};
    const std::string text = equipdesc::ascii(raw);
    const auto described = g_described.find(id);
    const auto hash = equipdesc::fingerprint(text);
    item.from_description = described == g_described.end() || described->second != hash;
    if (client::retail())
        retail_description(item, id, text, hash);
    else if (item.from_description)
        apply_description(item.mods, equipdesc::parse(text));
    return &resolved.emplace(id, std::move(item)).first->second;
}

const std::vector<Mod>& item_mods(std::uint16_t id)
{
    const auto* item = resolved_item(id);
    return item != nullptr ? item->mods : bundled(g_items, id);
}

const std::vector<Latent>& item_latents(std::uint16_t id)
{
    const auto* item = resolved_item(id);
    return item != nullptr ? item->latents : bundled(g_latents, id);
}
