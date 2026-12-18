#include "loginfade.hpp"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "log.hpp"
#include "scan.hpp"

namespace vanacore::loginfade {
namespace {

// The game's app object has its state at +0x44: 5 for the title screen and the lobby, 6 while it logs in to the map server,
// 0xA from then on (the world). State 5 (CatsEyeXI FFXiMain.dll +0x13970) has its step at +4: 1 is the title screen and the
// lobby. Once they're done, 2 sets the screen's colour (+0x334) to full (0x80808080) and 3 counts 60 frames, then goes on
// to state 6 if the colour drawn (+0x31C, copied from +0x334 each frame) is still full, else back to 2. The fade to black
// that runs then makes it miss, so it took 2 to 3 seconds at 60 FPS.
//
// The fade is a task of the game's schedulers (their 0x51; CatsEyeXI: made at +0x58DE8, its step +0x603F0, its destructor
// +0x60560). One is live at a time, kept in a global. Each frame it writes +0x334 (end + change * time left / length), and
// its end colour when it finishes, is replaced or is destroyed. At login the game never fades back in (its zone-in's fade
// is skipped while the app's +9 is set), so a black end written after state 5 would stay: the world black. That's why
// the 60-frame count stays the game's, and the fade is made to end, and stay, at full colour instead.
//
// mov [edi+48h],51h; the end colour's 4 bytes from the script; mov ecx,[live fade]; test; je; its destructor;
// mov ecx,[app]; mov [live fade],edi
constexpr char kFadeMade[] = "C7 47 48 51 00 00 00 8A 53 08 88 57 46 8A 43 09 88 47 45 8A 4B 0A 88 4F 44 8A 53 0B 88 57 47 "
                             "8B 0D ?? ?? ?? ?? 85 C9 74 07 8B 01 6A 01 FF 50 18 8B 0D ?? ?? ?? ?? 89 3D ?? ?? ?? ??";
constexpr std::ptrdiff_t kLive = 33, kApp = 50, kLiveAgain = 56; // the operands
constexpr std::size_t kAppStep = 4, kAppState = 0x44, kAppColour = 0x334;
constexpr std::size_t kFadeChange = 0x3C, kFadeChangeBytes = 8; // four 16-bit changes, one a channel
constexpr std::size_t kFadeEnd = 0x44, kFadeKind = 0x48;
constexpr std::uint32_t kScreen = 0x51; // the kind that fades +0x334
constexpr std::uint32_t kFull = 0x80808080;

constexpr std::uint32_t kLobby = 5, kLoggingIn = 6, kWorld = 0xA;
constexpr std::int16_t kLobbyDone = 2; // state 5's step from which the lobby is done
// From the lobby's end: about as long as the game's own wait was, and well before a cutscene can start in the world
constexpr ULONGLONG kWindowMs = 3000;

bool g_searched = false;
std::uint8_t** g_live = nullptr; // the game's pointer to its live screen fade
std::uint8_t** g_app = nullptr;  // and to its app object
bool g_waiting = false;          // the lobby was done last frame, the game in state 5 still
ULONGLONG g_since = 0;           // when the lobby was done; 0: not logging in, the game's fades are its own
bool g_said = false;             // the log has said a fade was left out

std::uint32_t read(const std::uint8_t* at)
{
    std::uint32_t value = 0;
    std::memcpy(&value, at, sizeof value);
    return value;
}

bool darkens(std::uint32_t colour)
{
    return (colour & 0xFF) < 0x80 || (colour >> 8 & 0xFF) < 0x80 || (colour >> 16 & 0xFF) < 0x80;
}

void find()
{
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    g_searched = true;
    const std::uintptr_t made = scan::find(game, kFadeMade);
    if (made == 0 || scan::operand(made, kLive) != scan::operand(made, kLiveAgain)) {
        log::write(L"Login fade: the game's screen fade wasn't found; its wait after the character select stays as it is");
        return;
    }
    g_live = reinterpret_cast<std::uint8_t**>(scan::operand(made, kLive));
    g_app = reinterpret_cast<std::uint8_t**>(scan::operand(made, kApp));
}

// The live fade, and what one that's over left, at full colour
void keep_lit(std::uint8_t* app)
{
    std::uint8_t* const fade = *g_live;
    if (fade != nullptr) {
        const std::uint32_t end = read(fade + kFadeEnd);
        if (read(fade + kFadeKind) != kScreen || !darkens(end))
            return;
        std::memset(fade + kFadeChange, 0, kFadeChangeBytes);
        std::memcpy(fade + kFadeEnd, &kFull, sizeof kFull);
        if (!g_said) {
            g_said = true;
            log::write(L"Login fade: the fade to black after the character select is left out, so the login doesn't wait for it");
        }
    }
    if (darkens(read(app + kAppColour)))
        std::memcpy(app + kAppColour, &kFull, sizeof kFull);
}

} // namespace

void on_frame()
{
    if (!g_searched)
        find();
    if (g_app == nullptr || *g_app == nullptr)
        return;
    std::uint8_t* const app = *g_app;
    const std::uint32_t state = read(app + kAppState);
    std::int16_t step = 0;
    std::memcpy(&step, app + kAppStep, sizeof step);
    const bool waiting = state == kLobby && step >= kLobbyDone;
    if (waiting && !g_waiting)
        g_since = GetTickCount64();
    g_waiting = waiting;
    if (g_since == 0)
        return;
    const bool in_world = state == kWorld;
    if ((!waiting && state != kLoggingIn && !in_world) || (in_world && GetTickCount64() - g_since >= kWindowMs)) {
        g_since = 0; // logged in, or back out of it: an error, or the title screen
        return;
    }
    keep_lit(app);
}

} // namespace vanacore::loginfade
