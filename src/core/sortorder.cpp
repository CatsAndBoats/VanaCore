#include "sortorder.hpp"

#include <algorithm>
#include <utility>

#include "log.hpp"

namespace vanacore::sortorder {
namespace {

// The addons' orders of one list, in the order they asked: the first is in force
template <typename T> struct Holders {
    struct Held {
        std::string key;
        std::string name;
        T order{};
    };
    const wchar_t* list = nullptr;
    std::vector<Held> held;

    const T* in_force() const { return held.empty() ? nullptr : &held.front().order; }
    std::string holder() const { return held.empty() ? std::string() : held.front().name; }

    void say() const
    {
        if (held.empty())
            log::write(L"Sort: no addon orders %ls any more", list);
        else
            log::write(L"Sort: %ls in the order of the %hs addon", list, held.front().name.c_str());
    }

    bool hold(const std::string& key, const std::string& name, T order, std::string& by)
    {
        const auto mine = std::find_if(held.begin(), held.end(), [&](const Held& h) { return h.key == key; });
        if (mine != held.end())
            mine->order = std::move(order);
        else {
            held.push_back({key, name, std::move(order)});
            if (held.size() == 1)
                say();
        }
        if (held.front().key == key)
            return true;
        by = held.front().name;
        return false;
    }

    // True when it was in force
    bool free(const std::string& key)
    {
        const bool was = !held.empty() && held.front().key == key;
        std::erase_if(held, [&](const Held& h) { return h.key == key; });
        if (was)
            say();
        return was;
    }
};

Holders<Order> g_lists[] = {{L"the item lists", {}}, {L"the Magic lists", {}}, {L"the Abilities lists", {}}};
Holders<Menu> g_menu{L"the main menu", {}};
Holders<Action> g_action{L"the Action Menu", {}};
unsigned g_menu_version = 0;

Holders<Order>& of(List list) { return g_lists[static_cast<int>(list)]; }

} // namespace

bool hold(List list, const std::string& key, const std::string& name, Order order, std::string& holder)
{
    return of(list).hold(key, name, std::move(order), holder);
}

void free(List list, const std::string& key) { of(list).free(key); }

bool hold_menu(const std::string& key, const std::string& name, const Menu& menu, std::string& holder)
{
    const bool in_force = g_menu.hold(key, name, menu, holder);
    if (in_force)
        ++g_menu_version;
    return in_force;
}

void free_menu(const std::string& key)
{
    if (g_menu.free(key))
        ++g_menu_version;
}

bool hold_action(const std::string& key, const std::string& name, const Action& action, std::string& holder)
{
    return g_action.hold(key, name, action, holder);
}

void free_action(const std::string& key) { g_action.free(key); }

const Order* order(List list) { return of(list).in_force(); }
const Menu* menu() { return g_menu.in_force(); }
const Action* action() { return g_action.in_force(); }
unsigned menu_version() { return g_menu_version; }
std::string holder(List list) { return of(list).holder(); }
std::string menu_holder() { return g_menu.holder(); }
std::string action_holder() { return g_action.holder(); }

void release(const std::string& key)
{
    for (auto& list : g_lists)
        list.free(key);
    free_menu(key);
    free_action(key);
}

} // namespace vanacore::sortorder
