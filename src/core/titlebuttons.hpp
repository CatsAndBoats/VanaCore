#pragma once

#include <cstdint>

struct lua_State;

// [client] title.buttons=1 (the default): the title screen's buttons (Select Character, Create Character, Delete Character,
// Config, Back) and those of the windows it opens (OK, Yes, No, Cancel, Accept...) drawn by VanaCore, each one smooth
// rounded box at the screen's own pixels with its label whole in True Font, in the place and the order the game drew them. The
// game draws each as three stretched pieces of a small picture ("menu    b1n") under pictures of letters ("menu    keytopHD";
// whole words in Japanese, "menu    titlwin"). The label's font is its own (title.buttons.font.family, .size, .bold...:
// chatfont_title.h), the box's colours title.buttons.color, .color2 and .gradient (titlebuttons_look.h). A label that can't be
// read, or title.buttons.font=game, keeps the game's letters, over VanaCore's box.
namespace vanacore::titlebuttons {

// `ini` (the settings file the game reads): [client] title.buttons and the box's colours.
void reload(const wchar_t* ini);
// Whether the shape drawing (buttons.cpp's hooks) and the menu picture drawing (itemslot.cpp's) are wanted for it.
bool active();

// Around the game's drawing of a shape (buttons.cpp's hooks of both shape draws): read, when it's one of these buttons
class Shape {
public:
    explicit Shape(const void* shape);
    ~Shape();
    Shape(const Shape&) = delete;
    Shape& operator=(const Shape&) = delete;

private:
    bool read_ = false;
};

// From itemslot.cpp's hook, for each quad: true when it's a part of a button VanaCore drew (at its first one).
bool on_quad(const char* quad, int x, int y, float sx, float sy, std::uint32_t colour, int flags);

// Puts `title_button` into the table on the top of the stack (vana.ui's, lua_api.cpp's open_ui): one of two sample buttons as a
// picture, for the preview in /vana (titlebuttons_sample.h).
void add(lua_State* L);

} // namespace vanacore::titlebuttons
