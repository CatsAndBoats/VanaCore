#include "greylabels.hpp"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

#include "log.hpp"
#include "scan.hpp"

namespace vanacore::greylabels {
namespace {

// The menus' DAT (ROM\119\51, and ROM\91\15 in a game in Japanese) has two sprites of most labels: one in white, and one for
// while the option can't be chosen, its letters' corners 40 40 7F (R G B; 7F the letter's own colour), which a menu puts in
// the button's place. (The game's other way, a button's state 5, draws the white one see-through.) Read from both DATs
// 2026-12-31: 160 labels in English, and nothing else on the letters' sheets is that colour with the labels' blending.
//
// A sheet's payload parsed (0x1011f540 in the unpacked FFXiMain): its name at +24h, its shapes an array at +20h, their count
// at +3Ch (16 bits). A shape: its quads' list (+4: the first node, a node's next at +0, its quad at +10h), their count
// (+14h). A quad (0x1011f970): its blending at +2Dh (four bytes), its picture's name at +32h, its four corners' colours at
// +60h, 1Ch apart (A R G B, each of R, G, B the DAT's and one).
constexpr std::ptrdiff_t kSheetShapes = 0x20, kSheetCount = 0x3C, kShapeList = 4, kShapeCount = 0x14;
constexpr std::ptrdiff_t kBlend = 0x2D, kName = 0x32, kColour = 0x60, kCorner = 0x1C;
constexpr std::uint8_t kAdded[] = {0x01, 0x00, 0x02, 0x01}; // a label's letters' (its shadow copy's is another)
constexpr std::uint32_t kRgb = 0xFFFFFF, kBlue = 0x414180, kGrey = 0x484848; // (doubled as they're drawn: #8282FF, #909090)
constexpr std::string_view kLetters = "fon"; // in every letters' sheet's name ("font    font", "menu    menufont", "menu    mn6font")
constexpr std::size_t kNameSize = 16;

// The sheets' list: the first node, the last, and how many (a node's next at +0, its sheet at +10h, set to skip at +14h)
constexpr std::ptrdiff_t kFirst = 0, kLast = 4, kCount = 0x10, kNodeNext = 0, kNodeItem = 0x10, kNodeSkip = 0x14;
constexpr int kSheetsMost = 4096, kQuadsMost = 4096;
// What the DAT's sheet chunks call as they load and are let go, side by side (configmenu.cpp's): the list's address in each
constexpr char kSheetThunks[] = "51 83 C1 30 8D 44 24 00 89 4C 24 00 50 B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 59 C3 90 90 90 90 90 90 90 "
                                "51 83 C1 30 8D 44 24 00 89 4C 24 00 50 B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 59 C3 90 90 90 90 90 90 90 "
                                "56 57 8B F1 E8";
constexpr std::ptrdiff_t kThunkSheetsAt = 14, kThunkNext = 32;

template <typename T>
T at(const char* from, std::ptrdiff_t offset)
{
    T value;
    std::memcpy(&value, from + offset, sizeof value);
    return value;
}

// The list as it was when its labels were last made grey, and the first letter that was: the menus loaded again are another
// list, or that letter is blue again (their memory given back and taken in the same order)
struct Seen {
    const char* first;
    const char* last;
    int count;
    const char* letter;
};
bool g_tried = false;
const char* g_sheets = nullptr;
Seen g_seen = {};

bool label_letter(const char* quad, std::uint32_t rgb)
{
    return (at<std::uint32_t>(quad, kColour) & kRgb) == rgb && std::memcmp(quad + kBlend, kAdded, sizeof kAdded) == 0;
}

// `quad` made grey if it's a letter of a label that can't be chosen
bool make_grey(char* quad)
{
    if (!label_letter(quad, kBlue) || std::string_view(quad + kName, kNameSize).find(kLetters) == std::string_view::npos)
        return false;
    for (int i = 0; i < 4; ++i) {
        char* corner = quad + kColour + i * kCorner;
        const std::uint32_t colour = (at<std::uint32_t>(corner, 0) & ~kRgb) | kGrey;
        std::memcpy(corner, &colour, sizeof colour);
    }
    return true;
}

int grey_shape(const char* shape, Seen& seen)
{
    int made = 0;
    const int count = at<int>(shape, kShapeCount);
    const char* node = at<const char*>(shape, kShapeList);
    for (int i = 0; node != nullptr && i < count && i < kQuadsMost; ++i, node = at<const char*>(node, kNodeNext)) {
        char* quad = at<char*>(node, kNodeItem);
        if (quad == nullptr || !make_grey(quad))
            continue;
        if (seen.letter == nullptr)
            seen.letter = quad;
        ++made;
    }
    return made;
}

int grey_sheet(const char* sheet, Seen& seen)
{
    int made = 0;
    const char* const* shapes = at<const char* const*>(sheet, kSheetShapes);
    const int count = at<std::uint16_t>(sheet, kSheetCount);
    for (int i = 0; shapes != nullptr && i < count; ++i)
        if (shapes[i] != nullptr)
            made += grey_shape(shapes[i], seen);
    return made;
}

// Every sheet's labels, if the list isn't the one done last: how many letters were made grey, -1 if it can't be read
int grey_all()
{
    __try {
        Seen now = {at<const char*>(g_sheets, kFirst), at<const char*>(g_sheets, kLast), at<int>(g_sheets, kCount), g_seen.letter};
        if (now.first == g_seen.first && now.last == g_seen.last && now.count == g_seen.count &&
            (now.letter == nullptr || label_letter(now.letter, kGrey)))
            return 0;
        now.letter = nullptr;
        int made = 0, sheets = 0;
        for (const char* node = now.first; node != nullptr && sheets < kSheetsMost; node = at<const char*>(node, kNodeNext), ++sheets) {
            const char* sheet = at<char>(node, kNodeSkip) == 0 ? at<const char*>(node, kNodeItem) : nullptr;
            if (sheet != nullptr)
                made += grey_sheet(sheet, now);
        }
        g_seen = now;
        return made;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_seen = {};
        return -1;
    }
}

void find_sheets(HMODULE game)
{
    g_tried = true;
    const std::uintptr_t thunks = scan::find(game, kSheetThunks);
    if (thunks != 0) {
        const auto* code = reinterpret_cast<const char*>(thunks);
        const auto* sheets = at<const char*>(code, kThunkSheetsAt);
        if (sheets == at<const char*>(code, kThunkNext + kThunkSheetsAt))
            g_sheets = sheets;
    }
    if (g_sheets == nullptr)
        log::write(L"Menu labels: the menus' sprites weren't found in FFXiMain.dll: options that can't be chosen keep the game's blue");
}

} // namespace

void on_frame()
{
    if (!g_tried) {
        const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
        if (game == nullptr)
            return;
        find_sheets(game);
    }
    if (g_sheets != nullptr)
        grey_all();
}

bool grey(const char* quad)
{
    return label_letter(quad, kGrey);
}

} // namespace vanacore::greylabels
