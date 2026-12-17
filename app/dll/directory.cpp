// The server directory: res\server_directory.json (directory.h)
#include "directory.h"

#include "net.h"
#include "signin.h"
#include "../exe/json.h"

#include <windows.h>

namespace vcapp::directory {

namespace {

HMODULE module_self()
{
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&module_self), &module);
    return module;
}

std::vector<Listing> load()
{
    std::vector<Listing> out;
    const HMODULE module = module_self();
    const HRSRC found = FindResourceW(module, L"SERVER_DIRECTORY", MAKEINTRESOURCEW(10)); // RT_RCDATA
    const HGLOBAL loaded = found != nullptr ? LoadResource(module, found) : nullptr;
    const char* bytes = loaded != nullptr ? static_cast<const char*>(LockResource(loaded)) : nullptr;
    json::Value v;
    if (bytes == nullptr || !json::parse(std::string(bytes, SizeofResource(module, found)), v))
        return out;
    for (const json::Value& s : v["servers"].items) {
        Listing l;
        l.name = net::wide(s["name"].str());
        l.host = net::wide(s["host"].str());
        if (l.name.empty() || l.host.empty())
            continue;
        l.version = net::wide(s["version"].str());
        l.link = net::wide(s["link"].str());
        l.icon = s["icon"].str().empty() ? L"" : L"res:" + net::wide(s["icon"].str());
        l.own = s["client"].str() == "own";
        l.signin = signin::origin_of(net::wide(s["signin"]["site"].str()));
        l.button = net::wide(s["signin"]["button"].str());
        out.push_back(std::move(l));
    }
    return out;
}

} // namespace

const std::vector<Listing>& list()
{
    static const std::vector<Listing> listings = load();
    return listings;
}

const Listing* find(const std::wstring& host)
{
    for (const Listing& l : list())
        if (!host.empty() && _wcsicmp(l.host.c_str(), host.c_str()) == 0)
            return &l;
    return nullptr;
}

std::wstring button(const std::wstring& host)
{
    const Listing* l = find(host);
    return l != nullptr && !l->button.empty() ? l->button : L"Sign In";
}

} // namespace vcapp::directory
