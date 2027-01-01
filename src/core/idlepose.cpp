#include "idlepose.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iterator>
#include <new>
#include <thread>

#include "bonescale.hpp"
#include "dats.hpp"
#include "log.hpp"
#include "mem.hpp"
#include "scan.hpp"
#include "settings.hpp"

namespace vanacore::idlepose {
namespace {

using Byte = unsigned char;
using mem::ref_at;
using mem::value_at;

// Of an actor (the model the game draws)
constexpr std::ptrdiff_t kEntity = 0x70, kHidden = 0xB0, kWhy = 0xB2, kFade = 0x59C, kMount = 0x5F8, kSolid = 0x664, kModelFlags = 0x6A4, kObject = 0x6B8,
                         kShadowMade = 0x6C0, kPictureMade = 0x6EC, kPieces = 0x728, kPosed = 0x72C, kMotionFiles = 0x7E4, kDrawnWeapons = 0x83C, kLookFlags = 0x840, kLookAt = 0x848, kLean = 0x878, kHasShield = 0x87D,
                         kWaist = 0x881, kWorld = 0x998, kCheckTurn = 0x9F0, kSeen = 0x9F4, kCheckNow = 0x9F8, kPoseNow = 0xA04;
constexpr std::size_t kTurns = 0x18; // from kCheckTurn to after kPoseNow
constexpr Byte kMeshesDrawn = 4;     // of kModelFlags: set by the draw, which then draws none again
constexpr Byte kLooksNowhere = 2;    // of kLookFlags
// (kShadowMade: the draw lays the shadow drawn for it and clears this. kPictureMade: the same of a see-through body's own picture.
// kPieces: how many meshes it was drawn with last; under 2 it has no shadow)
// Of an entity
constexpr std::ptrdiff_t kRace = 0xEF, kActor = 0xA0, kStatus = 0x170;
// Of a model's object: its motions, a list for each layer (7), then where its head turns and how far
constexpr std::ptrdiff_t kNextObject = 4, kSkeleton = 0xC, kBoneFlags = 0x1C, kLists = 0x24, kLookWeight = 0xBC, kListsEnd = 0xC0;
constexpr std::ptrdiff_t kListSize = 0x14, kFirst = 4;
constexpr int kOverlay = 5, kAllLayers = 7;
// Of a motion in a list
constexpr std::ptrdiff_t kNextTrack = 4, kName = 0x30, kClip = 0x34;
// Of a file of motions in the actor's list
constexpr std::ptrdiff_t kNextFile = 4, kFileKind = 0xC, kFileLayer = 0x10, kFile = 0x14;
constexpr int kUpperOutOfBattle = 0, kWaistOutOfBattle = 5; // (their kinds)

// A motion's clip in memory: what the game adds before its section of the file, then the section: its name, its type and size, and
// from 0x12 how many bones it moves, its last frame and how many frames go by in two 60ths of a second
constexpr std::size_t kBefore = 0x20, kSize = 4, kLoaded = 0x11, kLastFrame = 0x14, kRate = 0x16, kHeader = 0x1A, kBoneSize = 0x54;
constexpr std::size_t kMostClip = 1u << 20;
constexpr std::uint32_t kMotionSection = 0x2B;

// A race's out-of-battle motions: the legs' file, after it the upper body's two (without and with a shield), then the waist's
constexpr int kRaces = 8;
constexpr std::uint32_t kRaceFiles[kRaces] = {7072, 10248, 13424, 16600, 19776, 19776, 23176, 26352};
constexpr int kRacePlayer[kRaces] = {0, 1, 2, 3, 4, 4, 5, 6}; // in bonescale::kPlayers
constexpr std::uint32_t kUpper = 1, kWaists = 3, kMostWaists = 16;

// The game's: a clip's bones, at this frame, into the pose being worked out
using PlayClip = void(__thiscall*)(const void* clip, int layer, float frame, float weight, void* bones);
constexpr char kPlayClip[] = "83 EC 08 D9 44 24 14 D8 1D ?? ?? ?? ?? 53 8B D9 57 0F BF 4B 32 DF E0";
PlayClip g_play = nullptr;

// A motion as the game's lists have them, playing a clip of ours: the game's own would only play one of its resources
constexpr int kMethods = 21, kPlay = 14;
struct Track {
    const void* const* methods = nullptr;
    Track* next = nullptr;
    const void* unused08 = nullptr;
    float unused0c = 0, weight = 1, unused14 = 0, unused18 = 0, part = 1, unused20 = 1, frame = 0, speed = 1, loops = 0;
    char name[4] = {'i', 'd', 'l', '0'};
    const void* handle = nullptr;
    const void* clip = nullptr; // (ours)
};
static_assert(offsetof(Track, weight) == 0x10 && offsetof(Track, part) == 0x1C && offsetof(Track, frame) == 0x24 && offsetof(Track, name) == kName &&
              offsetof(Track, handle) == kClip);

void __fastcall play(const Track* track, void*, int layer, void*, void* bones, const void*)
{
    g_play(track->clip, layer, track->frame, track->weight, bones);
}

// The game's own motions' methods with that one in place of theirs, from a motion there is; null without one yet
const void* const* methods(const Byte* object)
{
    static const void* ours[kMethods];
    static bool made = false;
    for (int layer = 0; !made && layer < kLayers; ++layer)
        if (const auto track = value_at<const Byte*>(object + kLists + layer * kListSize + kFirst)) {
            made = mem::try_copy(ours, value_at<std::uintptr_t>(track), sizeof ours);
            ours[kPlay] = reinterpret_cast<const void*>(&play);
        }
    return made ? ours : nullptr;
}

bool found()
{
    static bool looked = false;
    if (looked)
        return g_play != nullptr;
    looked = true;
    g_play = reinterpret_cast<PlayClip>(scan::find(GetModuleHandleW(L"FFXiMain.dll"), kPlayClip));
    if (g_play == nullptr)
        log::write(L"Graphics: this client's motions weren't found, so an addon's picture of a character idle follows what they do");
    return g_play != nullptr;
}

std::size_t section_size(const Byte* section)
{
    return (value_at<std::uint32_t>(section + kSize) >> 7 & 0x7FFFF) * 16;
}

// Whether a clip is whole, and moves only bones there are
bool fits(const std::vector<Byte>& clip, int bones)
{
    if (clip.size() < kBefore + kHeader)
        return false;
    const Byte* const section = clip.data() + kBefore;
    const std::size_t moved = value_at<std::uint16_t>(section + 0x12), size = clip.size() - kBefore;
    const auto last = value_at<std::uint16_t>(section + kLastFrame);
    const float rate = value_at<float>(section + kRate);
    if (kHeader + moved * kBoneSize > size || last == 0 || !std::isfinite(rate) || rate < 0.0f)
        return false;
    for (std::size_t i = 0; i < moved; ++i)
        if (value_at<std::uint32_t>(section + kHeader + i * kBoneSize) >= static_cast<std::uint32_t>(bones))
            return false;
    return true;
}

// The clip of this name in a file of motions, as the game would have it in memory; empty without it
std::vector<Byte> clip_in(const std::vector<Byte>& file, const char* name)
{
    for (std::size_t at = 0; at + kHeader <= file.size();) {
        const Byte* const section = file.data() + at;
        const std::size_t size = section_size(section);
        if (size < 16 || at + size > file.size())
            break;
        if (size >= kHeader && (value_at<std::uint32_t>(section + kSize) & 0x7F) == kMotionSection && std::memcmp(section, name, 4) == 0) {
            std::vector<Byte> clip(kBefore + size);
            std::memcpy(clip.data() + kBefore, section, size);
            clip[kBefore + kLoaded] = 1;
            auto& last = ref_at<std::uint16_t>(clip.data(), kBefore + kLastFrame);
            last = static_cast<std::uint16_t>(last - (last != 0));
            return clip;
        }
        at += size;
    }
    return {};
}

// [client] shieldback, read once a second: with it on, a character out of battle stands as one without a shield
bool shields_on_back()
{
    static ULONGLONG read = 0;
    static bool on = false;
    const ULONGLONG now = GetTickCount64();
    if (read == 0 || now - read >= 1000) {
        read = now;
        const std::wstring& ini = settings::copy().empty() ? settings::file() : settings::copy();
        on = GetPrivateProfileIntW(L"client", L"shieldback", 0, ini.c_str()) != 0;
    }
    return on;
}

// What's changed for a drawing, kept to be put back
class Kept {
public:
    void keep(void* at, std::size_t size)
    {
        const std::size_t from = bytes_.size();
        bytes_.resize(from + size);
        std::memcpy(bytes_.data() + from, at, size);
        parts_.push_back({at, size});
    }
    template <typename T> void set(Byte* base, std::ptrdiff_t offset, T value)
    {
        keep(base + offset, sizeof value);
        ref_at<T>(base, offset) = value;
    }
    void put_back()
    {
        std::size_t end = bytes_.size();
        for (auto part = parts_.rbegin(); part != parts_.rend(); ++part) {
            end -= part->size;
            std::memcpy(part->at, bytes_.data() + end, part->size);
        }
        bytes_.clear(), parts_.clear();
    }

private:
    struct Part {
        void* at;
        std::size_t size;
    };
    std::vector<Byte> bytes_;
    std::vector<Part> parts_;
};
Kept g_kept; // (its memory kept from frame to frame)

double seconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

struct Pose::Reading {
    Files files;
    Clips clips;
    std::atomic<bool> done{false};
};

// The files of a player's idle motions, or none for a model that isn't a player's
Pose::Files Pose::files_of(const unsigned char* actor, const unsigned char* entity, const unsigned char* object)
{
    Files files;
    const int race = entity[kRace];
    const bonescale::Pose pose(const_cast<Byte*>(object));
    if (race < 1 || race > kRaces || bonescale::player(pose) != &bonescale::kPlayers[kRacePlayer[race - 1]])
        return files;
    const std::uint32_t base = kRaceFiles[race - 1];
    const auto waist = value_at<signed char>(actor + kWaist);
    files.id = {base, base + kUpper + (actor[kHasShield] == 1 && !shields_on_back()), waist == 0 ? 0 : base + kWaists + static_cast<std::uint32_t>(std::max(0, waist - 1))};
    // what the game itself has of them, out of battle
    for (auto file = value_at<const Byte*>(actor + kMotionFiles); file != nullptr; file = value_at<const Byte*>(file + kNextFile)) {
        const int kind = value_at<int>(file + kFileKind), layer = value_at<int>(file + kFileLayer);
        const auto id = value_at<std::uint32_t>(file + kFile);
        if (kind == kUpperOutOfBattle && layer == 1 && id - base - kUpper < 2)
            files.id[1] = id;
        else if (kind == kWaistOutOfBattle && layer == 2 && id - base - kWaists < kMostWaists)
            files.id[2] = id;
    }
    return files;
}

// Whether these files' clips are in hand, asking for them when they aren't
bool Pose::read(const Files& files)
{
    if (reading_ == nullptr || !(reading_->files == files)) {
        reading_ = std::make_shared<Reading>();
        reading_->files = files;
        std::thread([reading = reading_] {
            try {
                std::vector<Byte> base;
                if (dats::read(reading->files.id[0], base))
                    for (int layer = 0; layer < kLayers; ++layer) {
                        const char name[5] = {'i', 'd', 'l', static_cast<char>('0' + layer), 0};
                        auto& clip = reading->clips.layer[static_cast<std::size_t>(layer)];
                        const std::uint32_t id = reading->files.id[static_cast<std::size_t>(layer)];
                        std::vector<Byte> file;
                        if (layer != 0 && id != 0 && dats::read(id, file))
                            clip = clip_in(file, name);
                        if (clip.empty() && (layer == 0 || id != 0)) // (Elvaan women's upper body is in the legs' file)
                            clip = clip_in(base, name);
                    }
            } catch (const std::bad_alloc&) {
                reading->clips = {};
            }
            reading->done.store(true, std::memory_order_release);
        }).detach();
    }
    if (!reading_->done.load(std::memory_order_acquire) || !fits(reading_->clips.layer[0], bones_))
        return false;
    if (clips_.get() != &reading_->clips)
        clips_ = std::shared_ptr<const Clips>(reading_, &reading_->clips), copied_ = {};
    return true;
}

// The clips the model is in copied when it stands idle, each part in one motion alone
bool Pose::copy(const unsigned char* object)
{
    std::array<std::uintptr_t, kLayers> handles{};
    for (int layer = 0; layer < kLayers; ++layer) {
        const auto track = value_at<const Byte*>(object + kLists + layer * kListSize + kFirst);
        if (track == nullptr && layer != 0)
            continue;
        if (track == nullptr || value_at<const Byte*>(track + kNextTrack) != nullptr || std::memcmp(track + kName, "idl", 3) != 0)
            return false;
        handles[static_cast<std::size_t>(layer)] = value_at<std::uintptr_t>(track + kClip);
    }
    if (handles == copied_ && clips_ != nullptr)
        return true;
    auto clips = std::make_shared<Clips>();
    for (std::size_t layer = 0; layer < handles.size(); ++layer) {
        if (handles[layer] == 0)
            continue;
        std::uintptr_t clip = 0;
        Byte head[kBefore + 16];
        if (!mem::try_copy(&clip, handles[layer], sizeof clip) || clip == 0 || !mem::try_copy(head, clip, sizeof head))
            return false;
        const std::size_t size = section_size(head + kBefore);
        if (size < kHeader || size > kMostClip)
            return false;
        clips->layer[layer].resize(kBefore + size);
        if (!mem::try_copy(clips->layer[layer].data(), clip, kBefore + size))
            return false;
    }
    clips_ = clips, copied_ = handles;
    return true;
}

bool Pose::reading() const
{
    return reading_ != nullptr && !reading_->done.load(std::memory_order_acquire);
}

bool Pose::ready(std::uintptr_t model)
{
    const auto actor = reinterpret_cast<const Byte*>(model);
    const auto entity = value_at<const Byte*>(actor + kEntity), object = value_at<const Byte*>(actor + kObject);
    if (entity == nullptr || value_at<const Byte*>(entity + kActor) != actor || object == nullptr || value_at<const Byte*>(object + kNextObject) != nullptr || !found())
        return false;
    const bonescale::Pose pose(const_cast<Byte*>(object));
    const auto skeleton = value_at<std::uintptr_t>(object + kSkeleton);
    if (pose.bones == 0)
        return false;
    if (skeleton != skeleton_ || pose.bones != bones_)
        clips_ = nullptr, copied_ = {}, skeleton_ = skeleton, bones_ = pose.bones;
    const Files files = files_of(actor, entity, object);
    if (files.id[0] == 0 || !read(files))
        copy(object);
    return clips_ != nullptr && fits(clips_->layer[0], bones_) && methods(object) != nullptr;
}

void Pose::draw(std::uintptr_t model, Draw draw, std::int32_t* drawn)
{
    const auto actor = reinterpret_cast<Byte*>(model);
    const auto entity = value_at<Byte*>(actor + kEntity), object = value_at<Byte*>(actor + kObject);
    const bonescale::Pose pose(object);
    const double now = seconds();
    const auto went = static_cast<float>(std::clamp(now - at_, 0.0, 0.25) * 60.0);
    at_ = now;

    g_kept.keep(object + kLists, kListsEnd - kLists);
    g_kept.keep(pose.matrices, sizeof(bonescale::Matrix) * static_cast<std::size_t>(pose.bones));
    if (const auto flags = value_at<void*>(object + kBoneFlags))
        g_kept.keep(flags, static_cast<std::size_t>(pose.bones));
    Track tracks[kLayers];
    for (int layer = 0; layer < kAllLayers; ++layer) {
        auto& first = ref_at<const void*>(object, kLists + layer * kListSize + kFirst);
        if (layer >= kOverlay)
            first = nullptr;
        if (layer >= kLayers)
            continue; // (the eyes and the mouth go on as they are)
        const auto& clip = clips_->layer[static_cast<std::size_t>(layer)];
        first = nullptr;
        if (!fits(clip, pose.bones))
            continue;
        const Byte* const section = clip.data() + kBefore;
        float& frame = frame_[static_cast<std::size_t>(layer)];
        frame = std::fmod(frame + went * value_at<float>(section + kRate) * 0.5f, static_cast<float>(value_at<std::uint16_t>(section + kLastFrame)));
        Track& track = tracks[layer];
        track.methods = methods(object), track.frame = frame, track.name[3] = static_cast<char>('0' + layer), track.clip = clip.data();
        first = &track;
    }
    ref_at<float>(object, kLookWeight) = 0.0f;

    g_kept.keep(actor + kModelFlags, sizeof(std::uint32_t));
    actor[kModelFlags] &= static_cast<Byte>(~kMeshesDrawn);
    g_kept.set<Byte>(actor, kShadowMade, 0); // (its shadow on the ground is left for the character's own draw)
    g_kept.keep(actor + kPictureMade, 1);
    g_kept.set<std::uint32_t>(actor, kPieces, 0);
    g_kept.set<Byte>(actor, kPosed, 0);
    g_kept.keep(actor + kLookAt, 0x10);
    g_kept.keep(actor + kWorld, sizeof(bonescale::Matrix));
    g_kept.keep(actor + kCheckTurn, kTurns);
    ref_at<int>(actor, kCheckTurn) = -1, ref_at<int>(actor, kSeen) = 1; // (in view: not to be looked into)
    actor[kCheckNow] = 0, actor[kPoseNow] = 1;
    g_kept.set<Byte>(actor, kHidden, 0);
    g_kept.set<std::uint16_t>(actor, kWhy, 0);
    g_kept.set<float>(actor, kFade, 1.0f);
    g_kept.set<float>(actor, kSolid, 1.0f);
    g_kept.set<std::uint32_t>(actor, kMount, 0);
    g_kept.set<std::uint32_t>(actor, kDrawnWeapons, 0); // (and the one in hand)
    g_kept.set<Byte>(actor, kLean, 0xFF);               // (not with the ground)
    g_kept.set<std::uint32_t>(entity, kStatus, 0);      // (neither fighting nor down)
    const Byte looks = actor[kLookFlags] & kLooksNowhere;
    actor[kLookFlags] |= kLooksNowhere;
    const std::int32_t count = drawn != nullptr ? *drawn : 0;
    if (drawn != nullptr)
        *drawn = 0;

    draw(model, nullptr);

    if (drawn != nullptr)
        *drawn = count;
    actor[kLookFlags] = static_cast<Byte>((actor[kLookFlags] & ~kLooksNowhere) | looks); // (its others say what the draw has looked up)
    g_kept.put_back();
}

} // namespace vanacore::idlepose
