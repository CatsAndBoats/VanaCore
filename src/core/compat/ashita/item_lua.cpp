// vana.game.item: an item as this game's own files have it, for addons (lua_ashita.hpp). vana.gamedata.items is CatsEyeXI's
// or retail's, as they were when the data was made; another server's client, or a newer one, has names and levels of its own.

#include "../../lua_ashita.hpp"

#include <windows.h>

#include <lua.hpp>

#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

#include "../../gametext.hpp"
#include "backend.hpp"
#include "host.hpp"

namespace vanacore::lua_ashita {
namespace {

constexpr uint16_t kWeapon = 4; // an item's Type

// An item DAT's text as vana.gamedata has it: UTF-8, an element icon (EF 1F to EF 26) as its word, and the auto-translate
// marks (FD and four bytes) left out
std::string item_text(std::string_view raw)
{
    static constexpr const char* kElements[] = {"Fire", "Ice", "Wind", "Earth", "Lightning", "Water", "Light", "Dark"};
    std::string out;
    size_t from = 0;
    size_t at = 0;
    const auto skip = [&](size_t bytes) {
        out += gametext::to_utf8(raw.substr(from, at - from));
        at = at + bytes < raw.size() ? at + bytes : raw.size();
        from = at;
    };
    while (at < raw.size()) {
        const auto c = static_cast<uint8_t>(raw[at]);
        if (c == 0xEF && at + 1 < raw.size()) {
            const auto icon = static_cast<size_t>(static_cast<uint8_t>(raw[at + 1])) - 0x1F;
            skip(2);
            if (icon < std::size(kElements))
                out += kElements[icon];
        } else if (c == 0xFD) {
            skip(5);
        } else {
            at += IsDBCSLeadByteEx(932, c) && at + 1 < raw.size() ? 2 : 1;
        }
    }
    skip(0);
    return out;
}

void set_number(lua_State* L, const char* name, uint32_t value)
{
    lua_pushnumber(L, value);
    lua_setfield(L, -2, name);
}

// strings: [0] the game's language, [1] Japanese, [2] English: the English one, as vana.gamedata's are, if there is one
void set_text(lua_State* L, const char* name, const char* const (&strings)[3])
{
    const char* raw = strings[2] != nullptr ? strings[2] : strings[0];
    const std::string text = raw != nullptr ? item_text(raw) : std::string();
    lua_pushlstring(L, text.data(), text.size());
    lua_setfield(L, -2, name);
}

} // namespace

int item(lua_State* L)
{
    const auto* record = static_cast<const ashita::sdk::IItem*>(ashita::resource_addon_item(static_cast<uint32_t>(luaL_checkinteger(L, 1))));
    const char* name = record == nullptr ? nullptr : record->Name[2] != nullptr ? record->Name[2] : record->Name[0];
    if (name == nullptr || *name == '\0' || std::string_view(name) == ".") { // (".": an id the files have, with nothing in it)
        lua_pushnil(L);
        return 1;
    }
    lua_newtable(L);
    set_number(L, "id", record->Id);
    set_text(L, "name", record->Name);
    set_text(L, "log_name", record->LogNameSingular);
    set_text(L, "log_plural", record->LogNamePlural);
    set_text(L, "description", record->Description);
    set_number(L, "type", record->Type);
    set_number(L, "flags", record->Flags);
    set_number(L, "stack", record->StackSize);
    set_number(L, "targets", record->Targets);
    set_number(L, "resource_id", record->ResourceId);
    if (record->Slots != 0) {
        set_number(L, "level", record->Level);
        set_number(L, "item_level", record->ItemLevel);
        set_number(L, "superior_level", record->SuperiorLevel);
        set_number(L, "slots", record->Slots);
        set_number(L, "races", record->Races);
        set_number(L, "jobs", record->Jobs);
        set_number(L, "shield_size", record->ShieldSize);
        if (record->Type == kWeapon) {
            set_number(L, "damage", record->Damage);
            set_number(L, "delay", record->Delay);
            set_number(L, "dps", record->DPS);
            set_number(L, "skill", record->Skill);
        }
    }
    return 1;
}

} // namespace vanacore::lua_ashita
