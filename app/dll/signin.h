#pragma once
// A server's website sign-in, for servers whose own launcher logs in through their website (Unbound XI's: Discord, or the
// website's own password) and hands the game a single-use launch token instead of a password. The website's API, as their
// launcher uses it (https only, no redirects):
//   POST <site>/api/launcher/session/start          -> {browser_url, device_code, interval, expires_in}
//   the player signs in at browser_url (<site>/auth/launcher?request=...) in their browser
//   POST <site>/api/launcher/session/status          (Bearer device_code) -> {status: pending|signed_in, profile: {name}}
//   the device code is then the session's key, kept (sealed) and used for every start:
//   POST <site>/api/launcher/session/play            (Bearer key) -> {username, login_token}: 401, the key's no longer good
//   POST <site>/api/launcher/session/logout          (Bearer key)
// VanaCore's login sends username and login_token (VanaCore.exe --json), as their xiloader does.

#include <atomic>
#include <string>

namespace vcapp::signin {

// A signed-in session: its key (the device code), the name the website shows for it
struct Session {
    std::string key;
    std::wstring name;
};

// The website's origin ("https://host"), from `url`: "" when it isn't an https address
std::wstring origin_of(const std::wstring& url);

// Signs in at `site`: opens the player's browser on its sign-in page and waits (up to the website's limit) for the player
// to finish. False, `error` saying why, when it didn't (refused, ran out, `stop` set, the website unreachable).
bool sign_in(const std::wstring& site, const std::atomic<bool>& stop, Session& out, std::wstring& error);

// A game login for the session: the server account's name and a single-use launch token. `expired`: the website no
// longer takes the key (sign in again).
bool play(const std::wstring& site, const std::string& key, std::string& user, std::string& token, bool& expired,
          std::wstring& error);

// Tells the website the session's over (best effort)
void sign_out(const std::wstring& site, const std::string& key);

} // namespace vcapp::signin
