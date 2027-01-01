#pragma once

#include <cstdint>

// The search results window (/sea, the Search menu's: "menu    scresult") as VanaCore's own text, every word of it in one True
// Font (search.font: /vana Game Options > Windows > Search Pages), drawn whole in VanaCore's interface pass where the game puts its
// own, as the lists' names are (listtext.cpp). Asked for 2026-12-28, "needs a True Font overhaul ... rewritten (not glyph replace)":
// the jobs and races were the game's small pictures of words ("THF", "Tar"), the levels True Font's digits laid one by one
// over the pictures' narrower ones, and the rank stood on the flag.
//   A name and an area are strings where the game draws them, a letter's picture at a time: 0x101C84B0 (the names', given the room
//   they have) and 0x101C7F10 (the areas' and the count's " [634]": chatfont.cpp's hook of it). The jobs, levels, race, flag and
//   rank are drawn off the player by 0x101C8E20 and, in the view the results turn to, 0x101C9170 (gamewin_players.h's hooks).
//   All of it is kept as the game draws it, and each row laid out whole once the window's drawn (Window::finish): "[SMN 75 /
//   BLM 25]  Hume  (flag) 10  Name  Area", in columns as wide as the font's words, one size for all of a row, made smaller
//   together where the font is too large for the window, wider apart where there's room over (asked for the same day: the game's
//   columns had room for its own small letters alone). The flag and the few pictures after a name are the game's, moved.
//   The title and "more" are pictures' letters: labeltext.cpp's, in the same font.
// The Link List (the Linkshell menu's list of members, "menu    link12  ") the same way, in the same font (asked for 2026-12-31):
// its lines are drawn by the same functions, its columns elsewhere (searchtext.cpp's kPlaces), the pearl before them the game's.
// The game's own draw where the font is off, a function wasn't found, a text is past ASCII or an addon hides the window. Another
// list's jobs are the same two functions': not taken, only what's drawn while one of these two windows is.
namespace vanacore::searchtext {

// Around the game's drawing of a window (chat.cpp's window draw), its layout (the window's +4; null none): the results' and the
// Link List told apart
struct Window {
    Window(const void* window, const char* layout);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    // Once the game has drawn it, its scale still set (hudwin::Scaled): the rows laid out and kept to be drawn
    void finish() const;

private:
    bool mine_ = false;
};

// A text the game is about to draw in one of the two windows with its letters' top left at x, y (the interface's units), in `colour`
// (the game's, 80h a channel full): kept to be drawn whole in its row, `end` where it ends (true: the game draws nothing). False in any
// other window.
bool text(int x, int y, const char* text, std::uint32_t colour, int& end);

// The same for a player's jobs, levels, race, flag and rank, drawn at x, y: 0x101C8E20's with all its parts, or (`other`)
// 0x101C9170's: the master level by the main job, no race
struct Line {
    int x, y;
    const char* player;
    std::uint32_t colour;
    bool other;
};
bool jobs(const Line& line, int& end);

// From the plain shape draw's hook (buttons.cpp; its x, y, colour, blending, quads to skip): one of a row's pictures after the name,
// kept to be drawn at its place in the row (true: not now)
bool icon(void* shape, const std::uint32_t (&at)[5]);

} // namespace vanacore::searchtext
