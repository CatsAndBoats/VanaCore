#pragma once
// A server's own addon, which its players need with VanaCore (directory.h: Setup): its .vcaddon package put in
// addons\vanacore by VanaCore's own installer (src\core\addonpkg.cpp), with every check a package opened by hand has.

#include <string>

namespace vcapp::package {

enum class Result { Current, Installed, Waiting, Failed };

// The package in `data`, downloaded from `url`, installed in VanaCore's folder `dir` when it's newer than the one there or
// there's none. It must be the addon `name`, and not a plugin. Waiting: it's newer, and `busy` (a game is running with the one there).
// `version`: the package's; `why`: what was wrong (Failed)
Result install(const std::wstring& dir, const std::wstring& name, const std::wstring& url, const std::string& data, bool busy,
               std::wstring& version, std::wstring& why);

// The addon's folder is there
bool installed(const std::wstring& dir, const std::wstring& name);
// The version its package had; "" when it isn't there, or no package put it there
std::wstring installed_version(const std::wstring& dir, const std::wstring& name);
// Its folder is a link (a developer's, to their working copy): left alone
bool linked(const std::wstring& dir, const std::wstring& name);

// The boot script scripts\<boot> loads it at each start: a line added unless one does already. False when it couldn't be written
bool load_at_start(const std::wstring& dir, const std::wstring& name, const std::wstring& boot);

} // namespace vcapp::package
