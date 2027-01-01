#pragma once

#include <memory>
#include <string_view>
#include <vector>

#include <vanacore/strings.hpp>

// The list of plugins loaded, as both hosts keep it (ashita\host.cpp, windower\host.cpp): each has its own Plugin, with a key
// (its name in lower case), `crashed` and `unloading`.
namespace vanacore::plugin_list {

template <typename Plugin> using List = std::vector<std::unique_ptr<Plugin>>;

// The one of that name; nullptr when there's none, or it's on its way out
template <typename Plugin> Plugin* find(const List<Plugin>& plugins, std::string_view name)
{
    const std::string key = strings::lower(name);
    for (const auto& plugin : plugins)
        if (plugin->key == key && !plugin->unloading)
            return plugin.get();
    return nullptr;
}

// The plugins to call now (a copy: a call can load or unload plugins)
template <typename Plugin> std::vector<Plugin*> to_call(const List<Plugin>& plugins)
{
    std::vector<Plugin*> out;
    out.reserve(plugins.size());
    for (const auto& plugin : plugins)
        if (!plugin->crashed && !plugin->unloading)
            out.push_back(plugin.get());
    return out;
}

// Each that asked to go while plugins were being called, through `remove`, which takes it out of the list
template <typename Plugin, typename Remove> void remove_leaving(List<Plugin>& plugins, Remove remove)
{
    for (std::size_t i = 0; i < plugins.size();) {
        if (plugins[i]->unloading)
            remove(*plugins[i]);
        else
            ++i;
    }
}

} // namespace vanacore::plugin_list
