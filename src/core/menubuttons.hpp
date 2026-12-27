#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "gameui.hpp"

// Buttons of the player's own and of addons in the game's main menu and Action Menu. The player's come from
// [client] mainmenu.add and action.add ("Label=/command|Label=/command": the label letters, digits and spaces, label_fits, the
// command a line that starts with a slash, run as if typed; a main menu label can name the game's button it goes under,
// "Label@log_out=/command", by sortorder.hpp's kMenuNames), the addons' from vana.gameui.add('main_menu' or 'action_menu',
// label, fn): the player's first, then the addons' in the order they were added, kMost in all. Choosing one runs its
// command (or the addon's function) at the next frame and closes the menu, as choosing one of the game's that opens a
// window of its own does.
//   The main menu's are singlemenu.cpp's: its rebuilt layouts get them under the game's button each names, or after the
// items (the game's two pages kept when the one list isn't on: each page a button taller for each of its own, those that
// name no button on page 1). The Action Menu's are here: the game makes that
// menu's rows from a list of the commands that apply now, so ours go on the end of that list (four places in the game's
// code ask here: the list made, a row's label, the help line, the frame for the count; menubuttons.cpp's kBuildEnd notes),
// 13 rows at most in all, and "menu    playermo"'s layout is rebuilt with rows 11 to 13 after its ten items and put on
// the menu manager's list in place of the game's while the menu is shut, with frames for 11 to 13 rows made as the
// game's ("menu    framesus" 166). A choice of one is caught at the menus' input dispatch (gameui.cpp's hook). Each
// button's label is a sprite of the game's button and menu font (menufont.hpp), drawn and lit by the game's own code as
// its buttons are; its help line says what it runs.
namespace vanacore::menubuttons {

enum class Menu { main, action };
constexpr int kMost = 8; // a menu's buttons at most, the player's and the addons' together

struct Button {
    std::string label;
    std::string command; // the player's: the line it runs; an addon's: empty
    std::string key;     // an addon's (gameui::key), for the 'gameui_button' event; the player's: empty
    std::string display; // the addon's name, for the help line
    gameui::Tint tint = gameui::kBlue;
    int under = 0; // the main menu's: the game's button it goes under (sortorder.hpp's number, 1 on), 0 for after them all
};

// A label a button can have: letters, digits and spaces, not only spaces, and every letter set within the button (88 wide)
// in the menu font, as put_label sets them; how many that is depends on the letters (11 to 14; "Hello World" fits)
bool label_fits(const std::string& label);

// `ini` (the session's settings): [client] mainmenu.add and action.add. Read now, and again by reload whenever they change.
void install(const wchar_t* ini);
void reload(const wchar_t* ini);

// The menu's buttons as they are now (the player's, then the addons'), and a number that changes whenever they do. Made
// again twice a second by on_frame.
const std::vector<Button>& buttons(Menu menu);
unsigned version(Menu menu);

// The name an addon's order (vana.sort.menu, vana.sort.action) gives the button: "addon:<name>" (that addon's) or
// "button:<label>" (the player's), lowercase
std::string sort_name(const Button& button);

// A button chosen (one of those a menu was made with): its command run, or its addon told, at the next frame
void chosen(Menu menu, const Button& button);

// A button's label as a sprite of a sheet (its parts' count, then the parts: a DAT sheet chunk's sprite), the button 88 wide
// and `height` tall in its tint, the label's letters in the menu font with the game's faint shadow, as the game's own
// labels are made ("menu    windowps" 13, Status; "menu    keytops3" 1, Attack); and a window's frame: the menu's
// background, `width` x `height`, with `wells` of the button's wells (as the game's frames have them: from `well`'s x and y,
// each its height tall and 16 apart). Both appended to `out`. The images they use: kImages, which the sheet lists.
struct Well {
    int x, y, height;
};
void put_label(std::vector<std::uint8_t>& out, const Button& button, int height);
void put_frame(std::vector<std::uint8_t>& out, int width, int height, int wells, const Well& well);
// A sprite of one clear texel: what a block put out of sight shows (singlemenu.cpp's page arrows)
void put_blank(std::vector<std::uint8_t>& out);
constexpr const char* kImages[] = {"menu    buttonto", "font    font    ", "menu    newtex  "};

// A button's block in a layout's payload (kBlockSize bytes at `to`): item `id`, 88 x 16 at x, y, its one sprite `sprite`
// of the sheet named `sheet` (16 letters), no help line or title of the game's texts; linked to nothing yet (`links`: the
// ids before, after, up, down, right and left of it, which the caller sets)
constexpr std::size_t kBlockSize = 0x40, kBlockLinks = 0x15;
void put_block(std::uint8_t* to, int id, int x, int y, int sprite, const char* sheet);

// The help line of each button in `made` (those the window's layout was made with) in the window (a window of the menu
// manager's: the main menu's, singlemenu.cpp), its items `first` on: set on their parts as the game's are, and shown again when the cursor is on one
// already. Each frame the window is up. `from`: how many of the menu's lines another window of it has (the main menu's page 1,
// for page 2's), as the game keeps a pointer to each.
void help_lines(char* window, Menu menu, const std::vector<Button>& made, int first, std::size_t from = 0);

// Each frame, from Present, on the game's thread: twice a second the buttons made again from the settings and the addons,
// and the Action Menu's layout put in with them (or the game's put back with none) while the menu is shut.
void on_frame();

// gameui.cpp's hook of the menus' input dispatch, for every event a window hands its handler: true for a choice of one of
// the Action Menu's buttons, which is then run and the menu closed (the handler given a cancel in its place)
bool dispatch(const void* window, int event, int item);
// The hook is wanted: the Action Menu has buttons
bool wants_dispatch();

// The label (a sprite: a button's shape) the Action Menu's handler draws for command `id` of its list, one of ours
// included, into `shape` (nullptr: it has none), for rowlabels.cpp. False when the game's code for it isn't found. It reads
// the handler: guard the call.
bool action_label(void* handler, int id, const char*& shape);

} // namespace vanacore::menubuttons
