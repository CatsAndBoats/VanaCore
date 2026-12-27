#include "menubuttons.hpp"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "chat.hpp"
#include "configmenu.hpp"
#include "log.hpp"
#include "menufont.hpp"
#include "scan.hpp"
#include "sortorder.hpp"

namespace vanacore::menubuttons {
namespace {

// ---- the buttons ----

constexpr int kMenus = 2;
constexpr const char* kElements[kMenus] = {"main_menu", "action_menu"};    // gameui's names
constexpr const wchar_t* kKeys[kMenus] = {L"mainmenu.add", L"action.add"}; // the player's, [client]
constexpr const char* kNames[kMenus] = {"main menu", "Action Menu"};       // the log's
constexpr std::size_t kLabelMost = 24; // letters a label has at most (label_fits: what fits the button decides)
constexpr std::size_t kSettingMost = 2048;

std::string g_own[kMenus];             // the settings' text as read
std::vector<Button> g_buttons[kMenus]; // the player's, then the addons'
unsigned g_version[kMenus] = {1, 1};
ULONGLONG g_next = 0;

int index_of(Menu menu)
{
    return menu == Menu::main ? 0 : 1;
}

std::string trimmed(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string::npos)
        return "";
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

// A label the menu font can set and the button holds whole: label_fits
bool good_label(const std::string& label)
{
    return label_fits(label);
}

// The number of the main menu's button of this name (sortorder.hpp's kMenuNames, case aside), 0 for none
int menu_number(std::string name)
{
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto* const found = std::find(std::begin(sortorder::kMenuNames), std::end(sortorder::kMenuNames), name);
    return found != std::end(sortorder::kMenuNames) ? static_cast<int>(found - std::begin(sortorder::kMenuNames)) + 1 : 0;
}

// "Label=/command|Label@log_out=/command": what isn't a label and a command starting with a slash is passed over; after an
// @, the game's button it goes under
void read_own(const std::string& text, std::vector<Button>& out)
{
    std::size_t at = 0;
    while (at <= text.size() && static_cast<int>(out.size()) < kMost) {
        std::size_t end = text.find('|', at);
        if (end == std::string::npos)
            end = text.size();
        const std::string entry = text.substr(at, end - at);
        const std::size_t equals = entry.find('=');
        if (equals != std::string::npos) {
            Button button;
            const std::string name = entry.substr(0, equals);
            const std::size_t place = name.find('@');
            button.label = trimmed(name.substr(0, place));
            button.under = place != std::string::npos ? menu_number(trimmed(name.substr(place + 1))) : 0;
            button.command = trimmed(entry.substr(equals + 1));
            if (good_label(button.label) && button.command.size() > 1 && button.command[0] == '/')
                out.push_back(std::move(button));
        }
        at = end + 1;
    }
}

bool same(const std::vector<Button>& a, const std::vector<Button>& b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (a[i].label != b[i].label || a[i].command != b[i].command || a[i].key != b[i].key || a[i].tint != b[i].tint ||
            a[i].under != b[i].under)
            return false;
    return true;
}

void refresh()
{
    for (int m = 0; m < kMenus; ++m) {
        std::vector<Button> now;
        read_own(g_own[m], now);
        for (const gameui::MenuItem& item : gameui::menu_items(kElements[m])) {
            if (static_cast<int>(now.size()) >= kMost)
                break;
            now.push_back({item.label, "", item.key, item.display, item.tint, 0});
        }
        if (!same(now, g_buttons[m])) {
            g_buttons[m] = std::move(now);
            ++g_version[m];
        }
    }
}

// ---- the sheets' sprites ----

// A part, as a DAT's sheet chunk has it (61 bytes): its corners (left, top, right, top, left, bottom, right, bottom), the
// texels' size and place, all 16 bits; a byte; the four corners' colours (R, G, B, A, 0x7F the texel's own); its blending;
// its image's name
struct Quad {
    int left, top, right, bottom, u, v;
};
using Colour = std::uint8_t[4];
constexpr std::size_t kPartSize = 61, kPartColours = 25, kPartBlend = 41, kPartImage = 45;

constexpr Colour kLetterColour = {0x7F, 0x7F, 0x7F, 0x7F}, kShadowColour = {0x7F, 0x7F, 0x7F, 0x20};
constexpr Colour kButtonBlend = {0x01, 0x00, 0x02, 0x01}, kShadowBlend = {0x01, 0x02, 0x00, 0x01};
constexpr Colour kFrameBlend = {0x01, 0x00, 0x01, 0x01}, kWellColour = {0x00, 0x00, 0x00, 0x70};
constexpr Colour kBackTop = {0x7F, 0x7F, 0x7F, 0x7F}, kBackBottom = {0x40, 0x40, 0x40, 0x40};
constexpr std::uint8_t kButtonAlpha = 0x70;
constexpr int kButtonWidth = 88, kButtonLeftHalf = 48, kLabelLeft = 5, kShadowShift = 2, kSpaceGap = 6;

void put_part(std::vector<std::uint8_t>& out, const Quad& q, const Colour& top, const Colour& bottom, const Colour& blend, const char* image)
{
    std::uint8_t part[kPartSize] = {};
    const int shorts[12] = {q.left, q.top, q.right, q.top, q.left, q.bottom, q.right, q.bottom, q.right - q.left, q.bottom - q.top, q.u, q.v};
    for (int i = 0; i < 12; ++i) {
        part[2 * i] = static_cast<std::uint8_t>(shorts[i]);
        part[2 * i + 1] = static_cast<std::uint8_t>(shorts[i] >> 8);
    }
    for (int corner = 0; corner < 4; ++corner)
        std::memcpy(part + kPartColours + 4 * corner, corner < 2 ? top : bottom, 4);
    std::memcpy(part + kPartBlend, blend, 4);
    std::memcpy(part + kPartImage, image, 16);
    out.insert(out.end(), part, part + kPartSize);
}

struct Placed {
    const menufont::Glyph* glyph;
    int x;
};

// The label's letters left to right from kLabelLeft, as the game spaces its words; one too long for the button is set a
// pixel closer a letter, then from 2 further left, then 2 closer. Past that its end is left off (`whole` false).
std::vector<Placed> set_letters(const std::string& label, bool* whole = nullptr)
{
    constexpr int kTries[][2] = {{kLabelLeft, 0}, {kLabelLeft, 1}, {kLabelLeft - 2, 1}, {kLabelLeft - 2, 2}}; // start, closer
    std::vector<Placed> placed;
    bool fits = true;
    for (const auto& [start, closer] : kTries) {
        placed.clear();
        int x = start;
        fits = true;
        for (const char c : label) {
            const menufont::Glyph* glyph = menufont::glyph(c);
            if (glyph == nullptr) {
                x += kSpaceGap - closer;
                continue;
            }
            fits = x + glyph->w + kShadowShift <= kButtonWidth;
            if (!fits)
                break;
            placed.push_back({glyph, x});
            x += glyph->advance - closer;
        }
        if (fits)
            break;
    }
    if (whole != nullptr)
        *whole = fits;
    return placed;
}

// ---- the Action Menu ----

// The game's menus (configmenu.cpp's notes): the manager's windows (+0) and layouts (+0x1C), a list's node (+0 the next,
// +0x10 its item, +0x14 skipped), a layout's parse (+8: its first, the window's block in the payload) and name (+0x46), a
// window's layout (+4), handler (+0xC) and the item its cursor is on (+0x4C), an item's part's help line (+0x4A has one,
// +0x4C its text), a sheet's name (+0x24). A handler's slot 6 is its input (the event, the item; ret 8).
constexpr std::ptrdiff_t kWindows = 0, kLayouts = 0x1C, kNodeNext = 0, kNodeItem = 0x10, kNodeSkip = 0x14;
constexpr std::ptrdiff_t kLayoutParse = 8, kLayoutName = 0x46, kSheetName = 0x24;
constexpr std::ptrdiff_t kWindowLayout = 4, kWindowHandler = 0xC, kWindowCursor = 0x4C, kPartHasHelp = 0x4A, kPartHelp = 0x4C;
constexpr int kNodesMost = 65536, kInputSlot = 6, kPressLeft = 3, kSelect = 5, kCancel = 6;
using Input = void(__thiscall*)(void* handler, int event, int item);

// "menu    playermo" (ROM\119\51.DAT, read 2026-12-17): a window 112 x 168 whose frame is "menu    frames" sprite 166 (the
// background, then two halves of a well for each item: from 23 and 71 across, 7 down and 16 apart, 15 tall), and ten items
// 88 x 16 one under the other from 21, 5 (Attack ... ), linked round, each a sprite and its help line's text number.
// A layout's payload (configmenu.cpp's notes): its name, 1, the count of blocks after the window's, to +0x20; blocks of
// +0 their size, +2 x, +4 y, +0xA width, +0xC height; the window's +0x14 its count of sprites; an item's +0x12 its id, +0x15
// the ids before, after, up, down, right and left of it, +0x1B its count of sprites, +0x1D and +0x1E its strings' lengths;
// at +0x20 the sprites, 20 bytes each (a slot, the sprite's number, the sheet's name), then the strings.
constexpr char kActionName[17] = "menu    playermo";
constexpr std::size_t kHeader = 0x20, kCountAt = 0x11, kBlockX = 2, kBlockY = 4, kBlockWidth = 0xA, kBlockHeight = 0xC;
constexpr std::size_t kWindowSprites = 0x14, kItemId = 0x12, kItemLinks = 0x15, kItemSprites = 0x1B, kItemStrings = 0x1D;
constexpr std::size_t kSprites = 0x20, kSpriteNumber = 2, kSpriteSheet = 4, kSpriteSize = 20;
enum Link { kBefore, kAfter, kUp, kDown, kRight, kLeft };
constexpr std::size_t kPayloadMost = 0x1000;
constexpr int kItemHeight = 16, kGameItemsMost = 16;
constexpr int kWindowWidth = 112, kActionWellX = 23, kActionWellY = 7, kActionWellHeight = 15, kActionLabelHeight = 15;

// The Action Menu's commands aren't its layout's items: its handler (FFXiMain.dll's, read 2026-12-17) makes a list of
// those that apply now (to you, a monster, a player: Attack, Check, Trade ...) each time it's updated, the ids of a table
// of the game's below 0x1C at +0x1C (13 at most), their count at +0x53, and the window's rows (+0x58) as many; it draws
// each id's label sprite into the row of its place, sets the window's frame from a layout of the count's
// ("menu    actionm1" to "actiom10": 16 taller a row, the bottom where it was) and the help line from the table. Ours are
// put on the end of that list as ids kOurId on (so a row is a place in it: rows 11 to 13 are our layout's items), and
// the four places the game looks an id up in its table, or a frame by the count, ask here first:
//   - the list made (the builder's end, before the window's rows are set from the count: mov eax,[ebp+8]; pop edi;
//     test eax,eax become a call to build_end): ours added, and the whole put in an addon's order (vana.sort.action);
//   - a row's label sprite (the draw's call of the handler's sprite of an id): ours from our sheet;
//   - the help line (the update's call for the text of the cursor's id): ours from g_help;
//   - the frame's name (add eax,<the names> after the count's shl 5): a table of ours, the game's ten and ours for 11 to
//     13 (layouts "menu    vcactm11" to 13, made from "actiom10" with our sheet's frames).
// A choice of ours, and a press left on it (the game's would call the table's function for the id), are caught at the
// menus' input dispatch (dispatch, from gameui.cpp's hook): no id of ours reaches the game's table but the help line's
// lookup, which reads a word of the game's data after it and is passed over. Nothing is added unless all of it is in.
constexpr char kBuildEnd[] = "8A 45 53 46 3C 0D 72 ?? 8B 45 08 5F 85 C0 5E 74 ?? 66 0F B6 4D 53 66 89 48 58";
constexpr std::ptrdiff_t kBuildEndAt = 8; // the 6 bytes replaced: mov eax,[ebp+8] / pop edi / test eax,eax
constexpr char kDrawLabel[] = "66 8B 55 00 8B CE 52 E8 ?? ?? ?? ?? 3B C3 74 ?? 0F BF 4C 24 10 3B CF";
constexpr std::ptrdiff_t kDrawLabelAt = 7; // call <the handler's sprite of an id> (__thiscall, ret 4: the id, 16 bits)
constexpr char kHelpLine[] = "6A 00 57 6A 0E E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 83 C4 08 50 E8 ?? ?? ?? ?? C6 46 52 00";
constexpr std::ptrdiff_t kHelpLineAt = 5; // call <a text of the game's> (__cdecl: 0xE, its number), esi the handler
constexpr char kFrameNames[] = "25 FF 00 00 00 48 79 02 33 C0 C1 E0 05 05 ?? ?? ?? ?? 50 E8";
constexpr std::ptrdiff_t kFrameNamesAt = 14; // the names' address: 32 bytes each, the layout's name first
constexpr std::ptrdiff_t kHandlerWindow = 8, kListIds = 0x1C, kListCount = 0x53;
constexpr int kListMost = 13, kGameFrames = 10, kFramesMost = kListMost - kGameFrames, kOurId = 0x40;
// A sheet on the sheets' list: its sprites (an array of pointers) at +0x20, their count at +0x3C
constexpr std::ptrdiff_t kSheetSprites = 0x20, kSheetSpriteCount = 0x3C;
constexpr char kFrameFrom[17] = "menu    actiom10";
constexpr int kFrameFromHeight = 168, kFrameNameSize = 32, kFrameLayoutMost = 0x100;

// Our sheet's sprites: the frames for 11 to 13 rows, then each button's label
constexpr char kActionSheet[17] = "menu    vcaction";
constexpr int kFirstLabel = kFramesMost;
constexpr std::size_t kSheetMost = 16 + 1 + 3 * 16 + 2 + kMost * (1 + 2 * (2 + 2 * kButtonWidth / 3) * kPartSize) +
                                   kFramesMost * (1 + (1 + 2 * kListMost) * kPartSize);

struct Action {
    bool failed = false;
    bool added = false;
    char* added_at = nullptr; // the layout object the game made of ours
    bool sheet_in = false;
    bool waiting_said = false;
    bool patched = false;      // the four places in the game's code ask here
    int frames = 0;            // our frame layouts on the manager's list (rows 11 on: as many more as there are)
    int game_items = 0;        // the game's items (10)
    void** sprites = nullptr;  // our sheet's, while it's on the sheets' list
    int sprite_count = 0;
    std::vector<Button> made;  // the buttons it was put in with
};
Action g_action;

using GameLabel = void*(__thiscall*)(void* handler, int id);
using GameText = const char*(__cdecl*)(int kind, int number);
GameLabel g_game_label = nullptr;
GameText g_game_text = nullptr;
char g_frame_names[kListMost][kFrameNameSize] = {};
alignas(16) std::uint8_t g_frame_layouts[kFramesMost][kFrameLayoutMost];
alignas(16) std::uint8_t g_layout[kPayloadMost];
alignas(16) std::uint8_t g_original[kPayloadMost];
std::size_t g_original_size = 0;
alignas(16) std::uint8_t g_sheet[kSheetMost];

template <typename T> T& at(void* base, std::ptrdiff_t offset)
{
    return *reinterpret_cast<T*>(static_cast<char*>(base) + offset);
}

using configmenu::get16;
using configmenu::set16;

const std::uint8_t* parsed_from(char* layout)
{
    char* parse = at<char*>(layout, kLayoutParse);
    const auto* window = parse != nullptr ? at<const std::uint8_t*>(parse, 0) : nullptr;
    return window != nullptr ? window - kHeader : nullptr;
}

// The Action Menu's layouts on the manager's list: the first (the one the game opens and takes off by name), ours, how many
struct Found {
    char* first = nullptr;
    char* ours = nullptr;
    int named = 0;
};

Found find_layouts(char* manager)
{
    Found found;
    int nodes = 0;
    for (char* node = at<char*>(manager, kLayouts); node != nullptr && nodes < kNodesMost; node = at<char*>(node, kNodeNext), ++nodes) {
        char* layout = at<std::uint8_t>(node, kNodeSkip) == 0 ? at<char*>(node, kNodeItem) : nullptr;
        if (layout == nullptr || std::memcmp(layout + kLayoutName, kActionName, 16) != 0)
            continue;
        found.first = found.first == nullptr ? layout : found.first;
        found.ours = parsed_from(layout) == g_layout ? layout : found.ours;
        ++found.named;
    }
    return found;
}

// A window of the manager's made from `layout` (open, or closing), or nullptr
char* window_of(char* manager, const char* layout)
{
    int nodes = 0;
    for (char* node = at<char*>(manager, kWindows); node != nullptr && nodes < kNodesMost; node = at<char*>(node, kNodeNext), ++nodes) {
        char* window = at<char*>(node, kNodeItem);
        if (window != nullptr && layout != nullptr && at<char*>(window, kWindowLayout) == layout)
            return window;
    }
    return nullptr;
}

// Our sheet on the sheets' list, or nullptr
char* find_sheet(char* sheets)
{
    int nodes = 0;
    for (char* node = at<char*>(sheets, 0); node != nullptr && nodes < kNodesMost; node = at<char*>(node, kNodeNext), ++nodes) {
        char* sheet = at<std::uint8_t>(node, kNodeSkip) == 0 ? at<char*>(node, kNodeItem) : nullptr;
        if (sheet != nullptr && std::memcmp(sheet + kSheetName, kActionSheet, 16) == 0)
            return sheet;
    }
    return nullptr;
}

bool sheet_listed(char* sheets)
{
    return find_sheet(sheets) != nullptr;
}

void hand(configmenu::Menus::Payload function, void* list, const void* payload)
{
    function(list, &payload);
}

void give_up(const wchar_t* what)
{
    log::write(L"Menu buttons: the game's Action Menu isn't the one VanaCore knows (%ls): it's left without buttons", what);
    g_action.failed = true;
}

void wait_for(const wchar_t* what)
{
    if (!g_action.waiting_said)
        log::write(L"Menu buttons: waiting to put buttons in the game's Action Menu (%ls): tried again", what);
    g_action.waiting_said = true;
}

// The game's layout read: where each block starts, the payload's length, and its items as known (ids 1 to n in order,
// 88 x 16 one under the other, linked round). The count of items, or 0 with `odd` saying what isn't as known.
struct Blocks {
    std::size_t at[kGameItemsMost + 1] = {};
    std::size_t total = 0;
};

int read_game(const std::uint8_t* p, std::size_t room, Blocks& blocks, const wchar_t*& odd)
{
    const int count = room >= kHeader ? p[kCountAt] : 0;
    odd = L"its header";
    if (count < 2 || count > kGameItemsMost || std::memcmp(p, kActionName, 16) != 0 || p[0x10] != 1)
        return 0;
    odd = L"its blocks";
    std::size_t offset = kHeader;
    for (int b = 0; b <= count; ++b) {
        const std::size_t size = offset + 2 <= room ? static_cast<std::size_t>(p[offset] | p[offset + 1] << 8) : 0;
        if (size < kSprites || size % 16 != 0 || offset + size > room)
            return 0;
        blocks.at[b] = offset;
        offset += size;
    }
    blocks.total = offset;
    odd = L"its frame";
    if (p[blocks.at[0] + kWindowSprites] < 1)
        return 0;
    odd = L"its items";
    const std::uint8_t* first = p + blocks.at[1];
    for (int id = 1; id <= count; ++id) {
        const std::uint8_t* item = p + blocks.at[id];
        if (get16(item + kItemId) != id || get16(item + kBlockX) != get16(first + kBlockX) || get16(item + kBlockWidth) != kButtonWidth ||
            get16(item + kBlockHeight) != kItemHeight || get16(item + kBlockY) != get16(first + kBlockY) + (id - 1) * kItemHeight)
            return 0;
    }
    const std::uint8_t* last = p + blocks.at[count];
    odd = L"its order";
    if (last[kItemLinks + kAfter] != 1 || last[kItemLinks + kDown] != 1 || first[kItemLinks + kBefore] != count ||
        first[kItemLinks + kUp] != count)
        return 0;
    odd = L"its size";
    return blocks.total + static_cast<std::size_t>(kMost) * kBlockSize <= kPayloadMost ? count : 0;
}

// Ours: every block as the game's, and rows for the list's places after its items (rows 11 to 13: the window's frame is the
// count's, from the frame layouts), linked round between its last item and the first, each a label (our sprites
// kFirstLabel on) and no texts. The handler draws each row's label over them.
std::size_t make_layout(const std::uint8_t* game, const Blocks& blocks, int count, int buttons)
{
    std::memset(g_layout, 0, sizeof g_layout);
    std::memcpy(g_layout, game, blocks.total);
    g_layout[kCountAt] = static_cast<std::uint8_t>(count + buttons);
    const int last_id = count + buttons;
    std::uint8_t* first = g_layout + blocks.at[1];
    std::uint8_t* last = g_layout + blocks.at[count];
    last[kItemLinks + kAfter] = last[kItemLinks + kDown] = static_cast<std::uint8_t>(count + 1);
    first[kItemLinks + kBefore] = first[kItemLinks + kUp] = static_cast<std::uint8_t>(last_id);
    for (int i = 0; i < buttons; ++i) {
        const int id = count + 1 + i;
        std::uint8_t* block = g_layout + blocks.total + static_cast<std::size_t>(i) * kBlockSize;
        put_block(block, id, get16(first + kBlockX), get16(first + kBlockY) + (id - 1) * kItemHeight, kFirstLabel + i, kActionSheet);
        const auto before = static_cast<std::uint8_t>(id - 1), after = static_cast<std::uint8_t>(id == last_id ? 1 : id + 1);
        const std::uint8_t links[6] = {before, after, before, after, static_cast<std::uint8_t>(id), static_cast<std::uint8_t>(id)};
        std::memcpy(block + kItemLinks, links, sizeof links);
    }
    return blocks.total + static_cast<std::size_t>(buttons) * kBlockSize;
}

// Our sheet: its name, the images its parts use, its sprites (the frames for 11 to 13 rows as the game's for 10, "menu
// framesus" 166, 16 taller a row; then each button's label)
bool make_sheet(const std::vector<Button>& buttons)
{
    std::vector<std::uint8_t> out(kActionSheet, kActionSheet + 16);
    out.push_back(static_cast<std::uint8_t>(std::size(kImages)));
    for (const char* image : kImages)
        out.insert(out.end(), image, image + 16);
    const std::size_t sprites = kFirstLabel + buttons.size();
    out.push_back(static_cast<std::uint8_t>(sprites));
    out.push_back(static_cast<std::uint8_t>(sprites >> 8));
    for (int rows = kGameFrames + 1; rows <= kListMost; ++rows)
        put_frame(out, kWindowWidth, kFrameFromHeight + (rows - kGameFrames) * kItemHeight, rows,
                  {kActionWellX, kActionWellY, kActionWellHeight});
    for (const Button& button : buttons)
        put_label(out, button, kActionLabelHeight);
    if (out.size() > sizeof g_sheet)
        return false;
    std::memcpy(g_sheet, out.data(), out.size());
    return true;
}

// ---- help lines ----

constexpr std::size_t kHelpMost = 96;
char g_help[kMenus][kMost][kHelpMost] = {}; // the game keeps a pointer to an item's line: these stay where they are

void help_text(const Button& button, char (&out)[kHelpMost])
{
    char text[kHelpMost];
    if (!button.command.empty())
        std::snprintf(text, sizeof text, "Runs %s.", button.command.c_str());
    else
        std::snprintf(text, sizeof text, "From the %s addon.", button.display.c_str());
    if (std::strcmp(text, out) != 0)
        std::memcpy(out, text, sizeof out);
}

// ---- the game's list of commands (kBuildEnd's notes) ----

// The handler's window, when it's one made from our layout; else nullptr
char* our_window(char* handler)
{
    char* window = handler != nullptr ? at<char*>(handler, kHandlerWindow) : nullptr;
    return window != nullptr && g_action.added_at != nullptr && at<char*>(window, kWindowLayout) == g_action.added_at ? window : nullptr;
}

// The button at place `place` (1 on) of the handler's list, or -1 for one of the game's (or none)
int our_button(char* handler, int place)
{
    if (handler == nullptr || place < 1 || place > at<std::uint8_t>(handler, kListCount))
        return -1;
    const int n = at<short>(handler, kListIds + (place - 1) * 2) - kOurId;
    return n >= 0 && n < static_cast<int>(g_action.made.size()) ? n : -1;
}

// The list in an addon's order (vana.sort.action, sortorder.hpp's Action): each id by the place its command has in the
// order, ours by theirs (those it doesn't name after the rest), what it hides left out (unless that's every one), what
// there are no rows for left off the end. `ids` the list, `count` its length, `most` the rows.
int put_in_order(short* ids, int count, int most, const sortorder::Action& order)
{
    constexpr int kAfter = 0x1000; // ranks for what the order doesn't name: after the rest, in the list's order
    int rank_of[sortorder::kActionItems + 1], made_rank[kMost];
    std::fill(std::begin(rank_of), std::end(rank_of), kAfter);
    std::fill(std::begin(made_rank), std::end(made_rank), kAfter);
    for (int r = 0; r < static_cast<int>(order.order.size()) && order.order[static_cast<std::size_t>(r)] != 0; ++r) {
        const int number = order.order[static_cast<std::size_t>(r)];
        if (number <= sortorder::kActionItems) {
            rank_of[number] = r;
            continue;
        }
        const char* name = order.extras[static_cast<std::size_t>(number - sortorder::kActionItems - 1)].data();
        for (std::size_t i = 0; i < g_action.made.size() && i < kMost; ++i)
            made_rank[i] = sort_name(g_action.made[i]) == name ? r : made_rank[i];
    }
    struct Entry {
        int rank;
        short id;
    };
    Entry entries[kListMost];
    int kept = 0, game = 0;
    for (int i = 0; i < count && i < kListMost; ++i) {
        const int id = ids[i], n = id - kOurId;
        const int number = id >= 0 && id < static_cast<int>(std::size(sortorder::kActionOf)) ? sortorder::kActionOf[id] : 0;
        const bool ours = n >= 0 && n < kMost;
        game += ours ? 0 : 1;
        if (!ours && number != 0 && order.hidden[static_cast<std::size_t>(number)])
            continue;
        const int rank = ours ? made_rank[n] : number != 0 ? rank_of[number] : kAfter;
        entries[kept++] = {rank * kListMost + i, ids[i]};
    }
    if (std::none_of(entries, entries + kept, [](const Entry& e) { return e.id < kOurId; }) && game > 0)
        return count; // every one of the game's hidden: the game's list as it is
    std::sort(entries, entries + kept, [](const Entry& a, const Entry& b) { return a.rank < b.rank; });
    kept = std::min(kept, most);
    for (int i = 0; i < kept; ++i)
        ids[i] = entries[i].id;
    return kept;
}

// The list just made, before the window's rows are set from its count: ours on its end (when the window is made from our
// layout), as many as there are rows for, and the whole put in an addon's order when there's one
void __stdcall built(char* handler)
{
    const configmenu::Menus* menus = configmenu::menus();
    const char* window = handler != nullptr ? at<char*>(handler, kHandlerWindow) : nullptr;
    if (!g_action.patched || menus == nullptr || window == nullptr)
        return;
    const bool ours = our_window(handler) != nullptr;
    const int most = ours ? kGameFrames + g_action.frames : kGameFrames;
    auto* ids = &at<short>(handler, kListIds);
    int count = at<std::uint8_t>(handler, kListCount);
    if (ours) {
        char* sheet = find_sheet(menus->sheets);
        g_action.sprites = sheet != nullptr ? at<void**>(sheet, kSheetSprites) : nullptr;
        g_action.sprite_count = sheet != nullptr ? at<int>(sheet, kSheetSpriteCount) : 0;
        for (std::size_t i = 0; i < g_action.made.size() && i < kMost && count < kListMost; ++i, ++count)
            ids[count] = static_cast<short>(kOurId + i);
    }
    const sortorder::Action* order = sortorder::action();
    if (order != nullptr)
        count = put_in_order(ids, count, most, *order);
    at<std::uint8_t>(handler, kListCount) = static_cast<std::uint8_t>(std::min(count, most));
}

// In place of the builder's mov eax,[ebp+8] / pop edi / test eax,eax: built first (ebp the handler), then those, the
// game's edi popped from under the return into it
__declspec(naked) void build_end()
{
    __asm {
        pushad
        push ebp
        call built
        popad
        mov eax, dword ptr [ebp + 8]
        pop ecx
        pop edi
        test eax, eax
        jmp ecx
    }
}

// A row's label sprite (the draw's call, __thiscall on the handler: the id, 16 bits): ours from our sheet, the game's
// from its own
void* __fastcall label_sprite(char* handler, int, int id)
{
    const int n = static_cast<short>(id) - kOurId;
    if (n < 0 || our_window(handler) == nullptr)
        return g_game_label(handler, id);
    const int sprite = kFirstLabel + n;
    const bool have = n < static_cast<int>(g_action.made.size()) && g_action.sprites != nullptr && sprite < g_action.sprite_count;
    return have ? g_action.sprites[sprite] : nullptr; // none: the row isn't drawn, as the game's id without a sprite
}

// The help line's text for the cursor's row: ours, or nullptr for the game's
const char* __stdcall help_of(char* handler)
{
    char* window = our_window(handler);
    const int n = window != nullptr ? our_button(handler, at<short>(window, kWindowCursor)) : -1;
    return n >= 0 && n < kMost ? g_help[index_of(Menu::action)][n] : nullptr;
}

// In place of the update's call for a text of the game's (__cdecl: 0xE, its number; esi the handler)
__declspec(naked) void help_line()
{
    __asm {
        push esi
        call help_of
        test eax, eax
        jz game
        ret
    game:
        jmp dword ptr [g_game_text]
    }
}

bool write_code(std::uintptr_t to, const void* bytes, std::size_t size)
{
    DWORD protect = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(to), size, PAGE_EXECUTE_READWRITE, &protect))
        return false;
    std::memcpy(reinterpret_cast<void*>(to), bytes, size);
    VirtualProtect(reinterpret_cast<void*>(to), size, protect, &protect);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(to), size);
    return true;
}

// The code at `site` made a call of `to`, `size` bytes (5, then nops)
bool call_at(std::uintptr_t site, const void* to, std::size_t size = 5)
{
    std::uint8_t code[8] = {0xE8, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    const auto rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(to) - (site + 5));
    std::memcpy(code + 1, &rel, sizeof rel);
    return size >= 5 && size <= sizeof code && write_code(site, code, size);
}

// What the call at `site` calls
std::uintptr_t called_by(std::uintptr_t site)
{
    std::int32_t rel = 0;
    std::memcpy(&rel, reinterpret_cast<const void*>(site + 1), sizeof rel);
    return site + 5 + static_cast<std::uintptr_t>(rel);
}

// The four places in the game's code asking here, once, and the menus' input dispatch hooked (a choice of ours, a press
// left on one): false if any of it isn't there (another client's code), and nothing of ours goes in the list
bool patch_in()
{
    if (g_action.patched)
        return true;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr || !gameui::watch_input())
        return false;
    const std::uintptr_t build = scan::find(game, kBuildEnd), label = scan::find(game, kDrawLabel);
    const std::uintptr_t text = scan::find(game, kHelpLine), frames = scan::find(game, kFrameNames);
    if (build == 0 || label == 0 || text == 0 || frames == 0)
        return false;
    const char* names = *reinterpret_cast<const char* const*>(frames + kFrameNamesAt);
    std::memcpy(g_frame_names, names, static_cast<std::size_t>(kGameFrames) * kFrameNameSize);
    for (int i = 0; i < kFramesMost; ++i)
        std::snprintf(g_frame_names[kGameFrames + i], kFrameNameSize, "menu    vcactm%d", kGameFrames + 1 + i);
    g_game_label = reinterpret_cast<GameLabel>(called_by(label + kDrawLabelAt));
    g_game_text = reinterpret_cast<GameText>(called_by(text + kHelpLineAt));
    const char* table = g_frame_names[0];
    // each as the game's until the last (the list's end) is in: built adds nothing before
    g_action.patched = write_code(frames + kFrameNamesAt, &table, sizeof table) && call_at(label + kDrawLabelAt, &label_sprite) &&
                       call_at(text + kHelpLineAt, &help_line) && call_at(build + kBuildEndAt, &build_end, 6);
    if (g_action.patched)
        log::write(L"Menu buttons: the Action Menu's list of commands takes VanaCore's (FFXiMain.dll+0x%X, +0x%X, +0x%X, +0x%X)",
                   static_cast<unsigned>(build + kBuildEndAt - reinterpret_cast<std::uintptr_t>(game)),
                   static_cast<unsigned>(label + kDrawLabelAt - reinterpret_cast<std::uintptr_t>(game)),
                   static_cast<unsigned>(text + kHelpLineAt - reinterpret_cast<std::uintptr_t>(game)),
                   static_cast<unsigned>(frames + kFrameNamesAt - reinterpret_cast<std::uintptr_t>(game)));
    return g_action.patched;
}

// The first layout of a name on the manager's list, or nullptr
char* layout_named(char* manager, const char* name)
{
    int nodes = 0;
    for (char* node = at<char*>(manager, kLayouts); node != nullptr && nodes < kNodesMost; node = at<char*>(node, kNodeNext), ++nodes) {
        char* layout = at<std::uint8_t>(node, kNodeSkip) == 0 ? at<char*>(node, kNodeItem) : nullptr;
        if (layout != nullptr && std::memcmp(layout + kLayoutName, name, 16) == 0)
            return layout;
    }
    return nullptr;
}

// Our frame layouts for 11 to 13 rows, made from the game's for 10 (each 16 taller a row and its bottom where it was, its
// frame our sheet's): those not on the manager's list put on, and left there (nothing else has their names).
// g_action.frames: how many are on, in order
void frames_in(const configmenu::Menus& menus)
{
    g_action.frames = 0;
    char* from = layout_named(menus.manager, kFrameFrom);
    const std::uint8_t* game = from != nullptr ? parsed_from(from) : nullptr;
    if (game == nullptr || std::memcmp(game, kFrameFrom, 16) != 0 || game[0x10] != 1 || game[kCountAt] != 0)
        return;
    const std::size_t size = static_cast<std::size_t>(get16(game + kHeader));
    if (size < kSprites + kSpriteSize || kHeader + size > kFrameLayoutMost || game[kHeader + kWindowSprites] < 1 ||
        get16(game + kHeader + kBlockHeight) != kFrameFromHeight)
        return;
    for (int i = 0; i < kFramesMost; ++i) {
        std::uint8_t* ours = g_frame_layouts[i];
        const char* name = g_frame_names[kGameFrames + i];
        if (layout_named(menus.manager, name) == nullptr) {
            std::memset(ours, 0, kFrameLayoutMost);
            std::memcpy(ours, game, kHeader + size);
            std::memcpy(ours, name, 16);
            std::uint8_t* window = ours + kHeader;
            const int taller = (i + 1) * kItemHeight;
            set16(window + kBlockY, get16(window + kBlockY) - taller);
            set16(window + kBlockHeight, kFrameFromHeight + taller);
            set16(window + kSprites + kSpriteNumber, i);
            std::memcpy(window + kSprites + kSpriteSheet, kActionSheet, 16);
            hand(menus.layout_add, menus.manager, ours);
        }
        char* listed = layout_named(menus.manager, name);
        if (listed == nullptr || parsed_from(listed) != ours)
            return;
        g_action.frames = i + 1;
    }
}

void put_in(const configmenu::Menus& menus, const Found& found)
{
    char* game = found.first;
    if (game == nullptr || window_of(menus.manager, game) != nullptr)
        return; // the menus aren't loaded yet, or the menu is open: at a later look
    if (found.named != 1) {
        wait_for(L"more than one Action Menu of its name");
        return;
    }
    const std::uint8_t* from = parsed_from(game);
    if (from == nullptr)
        return;
    std::size_t room = g_original_size;
    if (from != g_original) {
        // the payload's length: its DAT chunk's, from the chunk's header just before it (the game keeps the chunk whole)
        const std::uint32_t info = *reinterpret_cast<const std::uint32_t*>(from - 0xC);
        const std::size_t length = ((info >> 7) & 0x7FFFF) * 16;
        if ((info & 0x7F) != 0x30 || length <= 16 || length - 16 > kPayloadMost) {
            give_up(L"its DAT chunk");
            return;
        }
        room = length - 16;
    }
    Blocks blocks;
    const wchar_t* odd = nullptr;
    const int count = read_game(from, room, blocks, odd);
    if (count == 0) {
        give_up(odd);
        return;
    }
    if (from != g_original) {
        std::memcpy(g_original, from, blocks.total);
        g_original_size = blocks.total;
    }
    if (count != kGameFrames) {
        give_up(L"its count of items");
        return;
    }
    if (!patch_in()) {
        give_up(L"its list of commands");
        return;
    }
    const std::vector<Button>& buttons = g_buttons[index_of(Menu::action)];
    make_layout(g_original, blocks, count, std::min(static_cast<int>(buttons.size()), kFramesMost));
    if (!make_sheet(buttons)) {
        give_up(L"VanaCore's sheet is too big");
        return;
    }
    if (!sheet_listed(menus.sheets))
        hand(menus.sheet_add, menus.sheets, g_sheet);
    g_action.sheet_in = sheet_listed(menus.sheets);
    if (!g_action.sheet_in) {
        give_up(L"VanaCore's sheet wasn't taken");
        return;
    }
    frames_in(menus);
    hand(menus.layout_remove, menus.manager, kActionName); // the game's: the first of the name
    if (find_layouts(menus.manager).first == nullptr)
        hand(menus.layout_add, menus.manager, g_layout);
    const Found now = find_layouts(menus.manager);
    if (now.ours == nullptr || now.first != now.ours) {
        if (find_layouts(menus.manager).first == nullptr)
            hand(menus.layout_add, menus.manager, g_original);
        hand(menus.sheet_remove, menus.sheets, kActionSheet);
        g_action.sheet_in = false;
        give_up(L"its layout wasn't replaced");
        return;
    }
    g_action.added = true;
    g_action.added_at = now.ours;
    g_action.game_items = count;
    g_action.made = buttons;
    g_action.waiting_said = false;
    for (std::size_t i = 0; i < buttons.size() && static_cast<int>(i) < kMost; ++i)
        help_text(buttons[i], g_help[index_of(Menu::action)][i]);
    log::write(L"Menu buttons: %d buttons put in the game's Action Menu (rows after its commands, %d at most in all)",
               static_cast<int>(buttons.size()), kGameFrames + g_action.frames);
}

void take_out(const configmenu::Menus& menus, const Found& found)
{
    if (window_of(menus.manager, found.ours) != nullptr)
        return;
    if (found.first != found.ours) {
        wait_for(L"another Action Menu of its name");
        return;
    }
    hand(menus.layout_remove, menus.manager, kActionName);
    if (find_layouts(menus.manager).first == nullptr)
        hand(menus.layout_add, menus.manager, g_original);
    hand(menus.sheet_remove, menus.sheets, kActionSheet);
    g_action.sheet_in = false;
    g_action.added = false;
    g_action.added_at = nullptr;
    g_action.sprites = nullptr;
    g_action.made.clear();
    log::write(L"Menu buttons: the game's Action Menu put back as it was (its buttons changed, or there are none)");
}

void action_look()
{
    const configmenu::Menus* menus = configmenu::menus();
    if (menus == nullptr)
        return;
    const Found found = find_layouts(menus->manager);
    if (g_action.added && found.ours == nullptr) {
        // the game let its menus go (logging out, a reload), ours with them: put in again when they're back
        g_action.added = false;
        g_action.added_at = nullptr;
        g_action.sprites = nullptr;
        log::write(L"Menu buttons: the game's menus were let go; the Action Menu's buttons go back in when they're loaded");
    }
    if (found.ours == nullptr && g_action.sheet_in && window_of(menus->manager, g_action.added_at) == nullptr) {
        hand(menus->sheet_remove, menus->sheets, kActionSheet);
        g_action.sheet_in = false;
    }
    const std::vector<Button>& wanted = g_buttons[index_of(Menu::action)];
    if (!wanted.empty() && found.ours == nullptr && !g_action.sheet_in)
        put_in(*menus, found);
    else if (found.ours != nullptr && (wanted.empty() || !same(wanted, g_action.made)))
        take_out(*menus, found); // put in again with the new ones at the next look; waits while the menu is open
}

} // namespace

bool label_fits(const std::string& label)
{
    if (label.empty() || label.size() > kLabelMost || trimmed(label).empty() ||
        !std::all_of(label.begin(), label.end(), [](char c) { return c == ' ' || std::isalnum(static_cast<unsigned char>(c)) != 0; }))
        return false;
    bool whole = false;
    set_letters(label, &whole);
    return whole;
}

void install(const wchar_t* ini)
{
    reload(ini);
}

void reload(const wchar_t* ini)
{
    for (int m = 0; m < kMenus; ++m) {
        wchar_t text[kSettingMost] = {};
        GetPrivateProfileStringW(L"client", kKeys[m], L"", text, static_cast<DWORD>(std::size(text)), ini);
        std::string utf8;
        for (const wchar_t* c = text; *c != 0; ++c)
            utf8.push_back(*c < 0x80 ? static_cast<char>(*c) : '?'); // (a label is letters, digits and spaces; a command ASCII)
        g_own[m] = utf8;
    }
    g_next = 0; // taken up at the next frame
}

std::string sort_name(const Button& button)
{
    std::string name = button.command.empty() ? "addon:" + button.key.substr(button.key.find('/') + 1) : "button:" + button.label;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name;
}

const std::vector<Button>& buttons(Menu menu)
{
    return g_buttons[index_of(menu)];
}

unsigned version(Menu menu)
{
    return g_version[index_of(menu)];
}

void chosen(Menu menu, const Button& button)
{
    if (!button.command.empty()) {
        log::write(L"Menu buttons: %hs chosen in the %hs: %hs", button.label.c_str(), kNames[index_of(menu)], button.command.c_str());
        chat::run(1, button.command);
    } else
        gameui::button_chosen(kElements[index_of(menu)], button.key);
}

void put_label(std::vector<std::uint8_t>& out, const Button& button, int height)
{
    const std::vector<Placed> letters = set_letters(button.label);
    out.push_back(static_cast<std::uint8_t>(2 + 2 * letters.size()));
    const Colour tint = {button.tint[0], button.tint[1], button.tint[2], kButtonAlpha};
    put_part(out, {0, 0, kButtonLeftHalf, height, 16, 0}, tint, tint, kButtonBlend, kImages[0]);
    put_part(out, {kButtonLeftHalf, 0, kButtonWidth, height, 0, 16}, tint, tint, kButtonBlend, kImages[0]);
    for (const int shift : {kShadowShift, 0}) {
        const Colour& colour = shift != 0 ? kShadowColour : kLetterColour;
        const Colour& blend = shift != 0 ? kShadowBlend : kButtonBlend;
        for (const Placed& p : letters) {
            const int x = p.x + shift, y = p.glyph->y + shift;
            put_part(out, {x, y, x + p.glyph->w, y + p.glyph->h, p.glyph->u, p.glyph->v}, colour, colour, blend, kImages[1]);
        }
    }
}

void put_frame(std::vector<std::uint8_t>& out, int width, int height, int wells, const Well& well)
{
    out.push_back(static_cast<std::uint8_t>(1 + 2 * wells));
    put_part(out, {0, 0, width, height, 0, 0}, kBackTop, kBackBottom, kFrameBlend, kImages[2]);
    for (int i = 0; i < wells; ++i) {
        const int top = well.y + i * kItemHeight, bottom = top + well.height;
        put_part(out, {well.x, top, well.x + kButtonLeftHalf, bottom, 16, 0}, kWellColour, kWellColour, kFrameBlend, kImages[0]);
        put_part(out, {well.x + kButtonLeftHalf, top, well.x + kButtonWidth, bottom, 0, 16}, kWellColour, kWellColour, kFrameBlend,
                 kImages[0]);
    }
}

void put_blank(std::vector<std::uint8_t>& out)
{
    constexpr Colour kClear = {0, 0, 0, 0};
    out.push_back(1);
    put_part(out, {0, 0, 1, 1, 0, 0}, kClear, kClear, kFrameBlend, kImages[0]);
}

void put_block(std::uint8_t* to, int id, int x, int y, int sprite, const char* sheet)
{
    std::memset(to, 0, kBlockSize);
    set16(to, static_cast<int>(kBlockSize));
    set16(to + kBlockX, x);
    set16(to + kBlockY, y);
    set16(to + kBlockWidth, kButtonWidth);
    set16(to + kBlockHeight, kItemHeight);
    set16(to + kItemId, id);
    to[kItemSprites] = 1;
    to[kItemStrings] = to[kItemStrings + 1] = 2; // "-1", "-1": no texts of the game's (help_lines sets the line)
    set16(to + kSprites + kSpriteNumber, sprite);
    std::memcpy(to + kSprites + kSpriteSheet, sheet, 16);
    std::memcpy(to + kSprites + kSpriteSize, "-1\0-1", 6);
}

void help_lines(char* window, Menu menu, const std::vector<Button>& made, int first, std::size_t from)
{
    const configmenu::Menus* menus = configmenu::menus();
    if (window == nullptr || menus == nullptr)
        return;
    const int m = index_of(menu);
    for (std::size_t i = 0; i < made.size() && from + i < static_cast<std::size_t>(kMost); ++i) {
        char(&line)[kHelpMost] = g_help[m][from + i];
        const int item = first + static_cast<int>(i);
        char* part = menus->window_part(window, item);
        if (part == nullptr)
            continue;
        help_text(made[i], line);
        if (at<std::uint8_t>(part, kPartHasHelp) == 1 && at<const char*>(part, kPartHelp) == line)
            continue;
        at<std::uint8_t>(part, kPartHasHelp) = 1;
        at<const char*>(part, kPartHelp) = line;
        if (at<short>(window, kWindowCursor) == item)
            menus->window_help(window);
    }
}

void on_frame()
{
    const ULONGLONG now = GetTickCount64();
    if (now < g_next)
        return;
    g_next = now + 500;
    refresh();
    if (wants_dispatch())
        gameui::watch_input(); // the menus' input dispatch hooked, for a choice of one of the Action Menu's
    if (!g_action.failed && (!g_buttons[index_of(Menu::action)].empty() || g_action.added || g_action.sheet_in))
        action_look();
    // an addon's order for the Action Menu (vana.sort.action): the list's places asking here, buttons or none
    // (the input hook first: patch_in needs it, and its not being in yet is no reason to give up)
    if (!g_action.failed && !g_action.patched && sortorder::action() != nullptr && configmenu::menus() != nullptr &&
        gameui::watch_input() && !patch_in())
        give_up(L"its list of commands");
}

bool dispatch(const void* window, int event, int item)
{
    if (g_action.added_at == nullptr || window == nullptr || (event != kSelect && event != kPressLeft))
        return false;
    char* ctrl = const_cast<char*>(static_cast<const char*>(window));
    if (at<char*>(ctrl, kWindowLayout) != g_action.added_at)
        return false;
    char* handler = at<char*>(ctrl, kWindowHandler);
    const int n = our_button(handler, item);
    if (n < 0)
        return false;
    if (event == kSelect) {
        chosen(Menu::action, g_action.made[static_cast<std::size_t>(n)]);
        // the menu closed, as the player's cancel closes it
        reinterpret_cast<Input>(at<void**>(handler, 0)[kInputSlot])(handler, kCancel, item);
    }
    return true; // a press left on ours: the game's would call its table's function for the id, which it hasn't
}

bool action_label(void* handler, int id, const char*& shape)
{
    static bool searched = false;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (g_game_label == nullptr && !searched && game != nullptr) { // (patch_in has it already once buttons went in)
        searched = true;
        const std::uintptr_t draw = scan::find(game, kDrawLabel);
        if (draw != 0)
            g_game_label = reinterpret_cast<GameLabel>(called_by(draw + kDrawLabelAt));
    }
    if (g_game_label == nullptr)
        return false;
    shape = static_cast<const char*>(label_sprite(static_cast<char*>(handler), 0, id));
    return true;
}

bool wants_dispatch()
{
    return g_action.added_at != nullptr || !g_buttons[index_of(Menu::action)].empty();
}

} // namespace vanacore::menubuttons
