#include "rowlabels.hpp"

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "menubuttons.hpp"
#include "scan.hpp"

namespace vanacore::rowlabels {
namespace {

constexpr char kAction[] = "menu    playermo", kMonster[] = "menu    mp_pmode";
// A window's handler (+0xC), and the handler's window (+8)
constexpr std::ptrdiff_t kHandler = 0xC, kWindow = 8;
// The Action Menu's handler: its commands' ids (16 bits each) and their count (menubuttons.cpp's notes)
constexpr std::ptrdiff_t kIds = 0x1C, kIdCount = 0x53;
constexpr int kIdsMost = 13;
// Monstrosity's: the shapes it draws, a pointer each (its layout's own, of the rows its commands have there), and their count
constexpr std::ptrdiff_t kShapes = 0x1C, kShapeCount = 0x14;
constexpr int kShapesMost = 8;
// ... as its draw has them (FFXiMain's 0x10140E62, retail's too: mov al,[esi+14h] ... lea ebp,[esi+1Ch])
constexpr char kMonsterDraw[] = "8A 46 14 3A C3 66 89 5C 24 0E 66 89 5C 24 10 66 89 5C 24 12 0F 86 ?? ?? ?? ?? 55 57 BF 01 00 00 00 8D 6E 1C";

bool monster_known()
{
    static bool searched = false, known = false;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (!searched && game != nullptr) {
        searched = true;
        known = scan::find(game, kMonsterDraw) != 0;
    }
    return known;
}

template <typename T> T field(const char* base, std::ptrdiff_t offset)
{
    T value;
    std::memcpy(&value, base + offset, sizeof value);
    return value;
}

// The shape on row `row`, nullptr past the list's end; false when the game's code for it isn't as known
bool action_shape(char* handler, int row, const char*& shape)
{
    const int count = std::min<int>(field<std::uint8_t>(handler, kIdCount), kIdsMost);
    const int id = row >= 1 && row <= count ? field<short>(handler, kIds + (row - 1) * 2) : 0; // (0: a command with no label)
    return menubuttons::action_label(handler, id, shape);
}

bool monster_shape(const char* handler, int row, const char*& shape)
{
    if (!monster_known())
        return false;
    const int count = std::min<int>(field<std::uint8_t>(handler, kShapeCount), kShapesMost);
    shape = row >= 1 && row <= count ? field<const char*>(handler, kShapes + (row - 1) * 4) : nullptr;
    return true;
}

} // namespace

bool listed(const void* window, const char (&name)[16], int row, const char*& shape)
{
    shape = nullptr;
    const bool action = std::memcmp(name, kAction, 16) == 0;
    if (!action && std::memcmp(name, kMonster, 16) != 0)
        return false;
    __try {
        char* handler = field<char*>(static_cast<const char*>(window), kHandler);
        if (handler == nullptr || field<const void*>(handler, kWindow) != window)
            return false;
        return action ? action_shape(handler, row, shape) : monster_shape(handler, row, shape);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        shape = nullptr;
        return false;
    }
}

} // namespace vanacore::rowlabels
