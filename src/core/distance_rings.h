// The draw distance's rings ([graphics] drawdistance and drawdistance.objects, in yalms): everything of the zone's inside
// one round the camera is drawn, the same number of yalms in every zone. An include unit of distance.cpp (inside its
// anonymous namespace).
//
// The game measures each piece's distance from the camera already, every frame, against one of two limits:
//   - the ground, hills and buildings against the zone's own distance times its multiplier. That distance is the zone's, by
//     its weather (302 in Tahrongi Canyon, 252 in most), so a multiplier is another distance in each: World and Scenery's
//     ring is the multiplier that comes to it, worked out each frame (ring_multiplier), and the fog and the water follow it
//   - the pieces with a distance of their own (chunk+0x0B; trees, rocks and props: 11,154 of La Theine's 12,203 pieces, most
//     50 or 200 out) against that, d² <= M * far² (far² at chunk+0xD0, M at renderer+0x39428: the scenery's multiplier, not
//     squared). In five places, each `fld [renderer+39428h]; fmul [chunk+0D0h]`: Objects' ring goes in place of both
// But not for a piece whose own distance is 1 yalm, or 0: a collision stand-in (casters.cpp's drawable), an untextured shape the
// player walks on or runs into and never sees, a mark most zones use and Ru'Aun Gardens on 1,482 of its 3,283 pieces. Drawn to the
// ring, they covered the islands' floors and walls in flat purple (0.9.88 to 0.9.90). Those keep their own distance

// fld dword [r+39428h]; fmul dword [r+0D0h], and the one with mov edx,eax between them
constexpr char kObjectTest[] = "D9 ?? 28 94 03 00 D8 ?? D0 00 00 00";
constexpr char kObjectTestMove[] = "D9 ?? 28 94 03 00 8B D0 D8 ?? D0 00 00 00";
constexpr int kObjectTests = 5;           // how many the game has, both kinds together
constexpr std::size_t kObjectTestMax = 14; // the longer one's bytes
constexpr std::size_t kObjectStub = 32;    // the room for each one's stub
constexpr float kUnseenFarSq = 1.0f;       // a piece's own distance squared, at most: one never seen

// In kCharDistance's function: mov ecx,esi; call <the zone's own distance>. The function gives the distance the game draws
// to: a zone's with kind 0, as its draw works it out (0x1017D5F5), the characters' with 1
constexpr int kZoneKind = 0;

struct ObjectTest {
    std::uintptr_t at = 0;
    std::size_t size = 0;
    std::uint8_t game[kObjectTestMax] = {}, ours[kObjectTestMax] = {};
};

ObjectTest g_object_tests[kObjectTests];
int g_object_found = 0;         // of them; anything but kObjectTests leaves the game's be
bool g_objects_searched = false;
bool g_objects_ours = false;    // ours are in
volatile float g_object_ring_sq = 0.0f; // Objects' ring squared, read by the game's code
float g_zone_own = 0.0f;        // how far the zone being drawn goes at 1x (0: not known, no zone yet)

// How far the game draws the zone at 1x, in yalms; 0 while there's none
float zone_own()
{
    if (g_config == nullptr || g_char_distance == nullptr || g_scenery.field == nullptr)
        return 0.0f;
    const std::uintptr_t config = *g_config;
    if (config == 0 || *reinterpret_cast<const std::uintptr_t*>(config + kConfigArea) == 0)
        return 0.0f;
    // by its own function (which halves a zone of over 500), the multiplier 1 while it's worked out (as fog() does)
    const float now = *g_scenery.field;
    *g_scenery.field = 1.0f;
    const float own = g_char_distance(config, nullptr, kZoneKind);
    *g_scenery.field = now;
    return own > 1.0f && own < 100000.0f ? own : 0.0f;
}

// The multiplier World and Scenery's ring comes to in this zone
float ring_multiplier(float ring)
{
    return ring / (g_zone_own > 0.0f ? g_zone_own : kRingScenery);
}

// Ours for one of the tests: the limit from a stub, Objects' ring or, for a piece never seen, its own distance. False where the
// game's isn't as expected
bool object_test_ours(ObjectTest& test, std::uint8_t* stub)
{
    const std::uint8_t modrm = test.game[test.size - 5]; // the fmul's: [r+disp32], r the piece
    const auto piece = static_cast<std::uint8_t>(modrm & 7);
    if ((modrm & 0xF8) != 0x88 || piece == 4)
        return false;
    // cmp dword [r+0D0h],1.0 (neither is negative, so as whole numbers); jbe own; fld dword [g_object_ring_sq]; ret;
    // own: fld dword [r+0D0h]; ret
    std::uint8_t code[] = {0x81, static_cast<std::uint8_t>(0xB8 | piece), 0xD0, 0, 0, 0, 0, 0, 0, 0, 0x76, 0x07,
                           0xD9, 0x05, 0, 0, 0, 0, 0xC3,
                           0xD9, static_cast<std::uint8_t>(0x80 | piece), 0xD0, 0, 0, 0, 0xC3};
    static_assert(sizeof code <= kObjectStub);
    const auto ring = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&g_object_ring_sq));
    std::memcpy(code + 6, &kUnseenFarSq, sizeof kUnseenFarSq);
    std::memcpy(code + 14, &ring, sizeof ring);
    std::memcpy(stub, code, sizeof code);
    FlushInstructionCache(GetCurrentProcess(), stub, sizeof code);
    // (mov edx,eax;) call stub; nop (7 bytes). The flags the stub changes aren't read after any of the five
    const std::uint8_t move[] = {0x8B, 0xD0}, nop[] = {0x0F, 0x1F, 0x80, 0, 0, 0, 0};
    std::size_t at = 0;
    if (test.size == kObjectTestMax) {
        std::memcpy(test.ours, move, sizeof move);
        at = sizeof move;
    }
    const auto to_stub = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(stub) - (test.at + at + 5));
    test.ours[at] = 0xE8;
    std::memcpy(test.ours + at + 1, &to_stub, sizeof to_stub);
    std::memcpy(test.ours + at + 5, nop, sizeof nop);
    return true;
}

// The game's tests of the pieces with a distance of their own, found
void find_object_tests()
{
    g_objects_searched = true;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    if (game == nullptr)
        return;
    const auto base = reinterpret_cast<std::uintptr_t>(game);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const std::size_t image = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew)->OptionalHeader.SizeOfImage;
    int found = 0;
    for (const auto& [pattern, size] : {std::pair{kObjectTest, std::size_t{12}}, std::pair{kObjectTestMove, std::size_t{14}}})
        for (unsigned n = 0; found <= kObjectTests; ++n) {
            const std::uintptr_t at = scan::find(base, image, pattern, n);
            if (at == 0)
                break;
            if (found++ == kObjectTests)
                break;
            ObjectTest& test = g_object_tests[found - 1];
            test.at = at;
            test.size = size;
            std::memcpy(test.game, reinterpret_cast<const void*>(at), size);
        }
    auto* stubs = found == kObjectTests
                      ? static_cast<std::uint8_t*>(VirtualAlloc(nullptr, kObjectTests * kObjectStub, MEM_COMMIT | MEM_RESERVE,
                                                                PAGE_EXECUTE_READWRITE))
                      : nullptr;
    for (int i = 0; i < kObjectTests && found == kObjectTests; ++i)
        if (stubs == nullptr || !object_test_ours(g_object_tests[i], stubs + i * kObjectStub))
            found = 0;
    g_object_found = found;
    if (found != kObjectTests)
        log::write(L"Graphics: found %d of the %d places the game tests how far its objects are; they keep the game's reach "
                   L"([graphics] drawdistance.objects)",
                   found, kObjectTests);
    else
        log::write(L"Graphics: how far the game's objects are drawn is tested at FFXiMain.dll+0x%X and %d more places "
                   L"([graphics] drawdistance.objects)",
                   static_cast<unsigned>(g_object_tests[0].at - base), kObjectTests - 1);
}

// Objects' ring this frame, never past what the rest of the zone is drawn to (the ring of World and Scenery, the ferry's,
// ...); 0 puts the game's tests back, as a zone drawdistance.large_off holds at the game's own distance does: most of Al'Taieu's
// are made to be seen 400 to 800 out, and a ring would cut them short
void object_ring(const Settings& settings)
{
    const bool wanted = settings.objects > 0.0f && !g_whole_held;
    if (wanted) {
        const float own = g_zone_own > 0.0f ? g_zone_own : kRingScenery;
        const float ring = (std::min)(settings.objects, own * *g_scenery.field);
        g_object_ring_sq = ring * ring;
        if (!g_objects_searched)
            find_object_tests();
    }
    if (wanted == g_objects_ours || g_object_found != kObjectTests)
        return;
    for (const ObjectTest& test : g_object_tests)
        if (!write_code(test.at, wanted ? test.ours : test.game, test.size)) {
            log::write(L"Graphics: couldn't change how far the game's objects are drawn ([graphics] drawdistance.objects)");
            for (const ObjectTest& back : g_object_tests)
                write_code(back.at, back.game, back.size);
            g_object_found = 0;
            g_objects_ours = false;
            return;
        }
    g_objects_ours = wanted;
}
