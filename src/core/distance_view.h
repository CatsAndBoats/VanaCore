// The Debug window's Draw distance tab (ring_view, distance.hpp): the zone's pieces from above round the camera, each one inside
// its ring, outside it, or inside and left out all the same. An include unit of distance.cpp (inside its anonymous namespace).
// Read in the game's own draw of the zone, where its renderer, zone and camera are there for certain, and only while the tab
// asks. Where the game stores the objects' multiplier, once a draw:
//   call <multiplier>; fstp dword [ebp+39428h]; mov eax,[...]; mov ecx,[ebp+39420h]
constexpr char kZoneDraw[] = "E8 ?? ?? ?? ?? D9 9D 28 94 03 00 A1 ?? ?? ?? ?? 8B 8D 20 94 03 00";
constexpr std::uintptr_t kZoneDrawStore = 5; // the fstp (6 bytes): ours jumps to the stub, which runs it first
constexpr std::size_t kZoneDrawSize = 6;
constexpr std::uintptr_t kChunkPlace = 0x1C, kObjectReach = 0x39428; // where a piece is, as the game measures to it
constexpr ULONGLONG kViewEvery = 150, kViewKept = 1000; // ms between looks, and how long one is asked for (and good) for

RingView g_view;
float g_view_range = 0.0f;
ULONGLONG g_view_asked = 0, g_view_taken = 0;
bool g_view_searched = false;

// Whether a piece inside its ring is left undrawn: by the zone's view list for where the camera is, or as twin_hidden leaves it out
bool view_left_out(Twins& t, std::uintptr_t renderer, std::uintptr_t chunk, std::size_t i)
{
    const bool listed = t.camera_known && *reinterpret_cast<const int*>(t.camera) != 0;
    if (listed && !g_list_skipped)
        return !t.listed[i] && (!g_fill || piece_hidden(t, renderer, chunk, i, true, listed) || fill_hidden(t, renderer, chunk, i));
    return g_node_hooked && piece_hidden(t, renderer, chunk, i, true, listed);
}

void __cdecl look(std::uintptr_t renderer)
{
    const ULONGLONG now = GetTickCount64();
    if (now - g_view_asked > kViewKept || now - g_view_taken < kViewEvery || g_view_range <= 0.0f)
        return;
    g_view_taken = now;
    const std::uintptr_t slot = renderer + kZoneSlots; // (the first: the zone the camera's in)
    const std::uintptr_t chunks = *reinterpret_cast<const std::uintptr_t*>(slot + kSlotChunks);
    const int count = *reinterpret_cast<const int*>(slot + kSlotChunkCount);
    g_view = RingView{};
    if (chunks == 0 || count <= 0)
        return;
    Twins& t = zone_twins(0, slot);
    const std::uintptr_t camera = *reinterpret_cast<const std::uintptr_t*>(renderer + kCameraList);
    if (camera != t.camera)
        pick_twins(t, camera);
    const auto* eye = reinterpret_cast<const float*>(renderer + kCameraEye);
    const float zone_sq = *reinterpret_cast<const float*>(renderer + kDrawDistanceSq);
    const float reach = *reinterpret_cast<const float*>(renderer + kObjectReach);
    g_view.own = g_zone_own;
    g_view.world = std::sqrt(zone_sq);
    g_view.objects = g_objects_ours ? std::sqrt(g_object_ring_sq) : 0.0f;
    std::copy(eye, eye + 3, g_view.eye);
    float farthest_sq = 0.0f;
    for (int i = 0; i < count; ++i) {
        const std::uintptr_t chunk = chunks + static_cast<std::uintptr_t>(i) * kChunkSize;
        if (*reinterpret_cast<const std::uintptr_t*>(chunk + kChunkMesh) == 0)
            continue;
        const auto* at = reinterpret_cast<const float*>(chunk + kChunkPlace);
        const float x = at[0] - eye[0], y = at[1] - eye[1], z = at[2] - eye[2];
        const float d_sq = x * x + y * y + z * z;
        const bool object = *reinterpret_cast<const std::uint8_t*>(chunk + kHasFar) != 0;
        const float far_sq = *reinterpret_cast<const float*>(chunk + kFarSq);
        const float limit_sq = !object                  ? zone_sq
                               : !g_objects_ours        ? reach * far_sq
                               : far_sq <= kUnseenFarSq ? far_sq
                                                        : g_object_ring_sq;
        const RingView::Piece kind = d_sq > limit_sq                                                ? RingView::Outside
                                     : view_left_out(t, renderer, chunk, static_cast<std::size_t>(i)) ? RingView::LeftOut
                                     : object                                                        ? RingView::Object
                                                                                                     : RingView::World;
        ++g_view.count[object ? 1 : 0][kind == RingView::Outside ? 2 : kind == RingView::LeftOut ? 1 : 0];
        farthest_sq = (std::max)(farthest_sq, d_sq);
        // its square on the map: north (+z) up, the camera in the middle
        const float across = (x / g_view_range + 1.0f) * 0.5f * RingView::kSquares;
        const float down = (1.0f - z / g_view_range) * 0.5f * RingView::kSquares;
        if (across >= 0.0f && across < RingView::kSquares && down >= 0.0f && down < RingView::kSquares) {
            char& square = g_view.map[static_cast<int>(down) * RingView::kSquares + static_cast<int>(across)];
            square = (std::max)(square, static_cast<char>(kind));
        }
    }
    g_view.farthest = std::sqrt(farthest_sq);
    g_view.ready = true;
}

// look() in the game's draw, the first time the tab asks; it stays, and does nothing while the tab's shut
void hook_zone_draw()
{
    g_view_searched = true;
    const HMODULE game = GetModuleHandleW(L"FFXiMain.dll");
    const std::uintptr_t site = game != nullptr ? scan::find(game, kZoneDraw) : 0;
    auto* stub = site != 0 ? static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE,
                                                                       PAGE_EXECUTE_READWRITE))
                           : nullptr;
    // fstp dword [ebp+39428h] (the game's); pushad; push ebp (the renderer); call look; add esp,4; popad; jmp back
    std::uint8_t code[] = {0xD9, 0x9D, 0x28, 0x94, 0x03, 0x00, 0x60, 0x55, 0xE8, 0, 0, 0, 0, 0x83, 0xC4, 0x04, 0x61, 0xE9, 0, 0, 0, 0};
    if (stub != nullptr) {
        const std::uintptr_t at = site + kZoneDrawStore;
        put_rel(code, 9, stub, reinterpret_cast<const void*>(&look));
        put_rel(code, 18, stub, reinterpret_cast<const void*>(at + kZoneDrawSize));
        if (jump_to_stub(at, kZoneDrawSize, stub, code, sizeof code))
            return;
    }
    log::write(L"Graphics: couldn't find where the game draws the zone; the Debug window has no map of the draw distance");
}
