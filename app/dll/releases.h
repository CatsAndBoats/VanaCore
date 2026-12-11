#pragma once
// VanaCore's and the App's releases on GitHub, read from its pages and never its API (60 calls an hour for an address that
// isn't signed in, shared by everyone behind it):
//
//   the latest VanaCore   where the releases page's /latest lands (/releases/tag/v<version>): the release marked latest,
//                         always a VanaCore (the App's are never marked latest)
//   its installer         /releases/download/v<version>/VanaCoreInstaller.exe, the same name on every release
//   the notes             the releases feed (releases.atom): the 10 newest releases, the 10 after a tag with ?after=
//   every version         the repository's tags (its list of refs, as `git ls-remote` reads it): a published release's tag
//
// Anything GitHub answers another way reads as nothing there: the callers say what they said when the API didn't answer.

#include <string>
#include <vector>

#include "net.h"

namespace vcapp::releases {

// A line of a release's notes: a section's heading, a bullet (its label, its text) or a line of text
struct Line {
    enum Kind { kHeading, kBullet, kText } kind = kText;
    std::wstring label, text;
};

// A release in the feed: its tag ("v0.9.48", "app-v0.1.14"), when it was last changed (UTC, "2026-12-10T00:53:12Z": the
// feed hasn't the day it was published) and its notes
struct Entry {
    std::wstring tag;
    std::string updated;
    std::vector<Line> lines;
};

constexpr std::size_t kFeedPage = 10; // releases in one answer of the feed

// "0.9.48": numbers with dots between, nothing else (safe in an address)
bool is_version(const std::wstring& text);

// The release marked latest: its tag ("v0.9.48"). False when it can't be read or isn't a VanaCore (v<version>)
bool latest(net::Http& http, std::wstring& tag);

// Where a VanaCore release's installer is ("0.9.48"; every release since 0.9.10 has one)
std::wstring installer(const std::wstring& version);

// The feed's releases, newest first: the newest, or the ones after the release tagged `after`
bool feed(net::Http& http, const std::wstring& after, std::vector<Entry>& out);
std::vector<Entry> parse_feed(const std::string& xml);

// Every VanaCore version tagged ("0.9.48"), in the order GitHub lists them
bool versions(net::Http& http, std::vector<std::wstring>& out);
std::vector<std::wstring> parse_versions(const std::string& refs);

} // namespace vcapp::releases
