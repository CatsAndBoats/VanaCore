#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// A second drawing of a character, standing idle whatever they're doing (vana.world.portrait's pose = 'idle', portrait.cpp). The
// game's own draw of the model is called once more with the model's motions swapped for its idle ones, no weapon in hand, no mount
// and nothing to look at, and everything it was is put back after: the character itself, drawn next as ever, never knows. So it's
// dressed, and altered (Shields on Back...), as they are. The caller sees that what this draws isn't put in the world.
//
// A player's idle motions are read from the game's files by race, since in battle the game itself lets go of them; anyone else's
// are copied from the game while they stand idle. Game thread.
namespace vanacore::idlepose {

using Draw = void(__fastcall*)(std::uintptr_t model, void* edx);

constexpr int kLayers = 3; // a motion's parts: the legs, the upper body and the waist

struct Clips {
    std::array<std::vector<std::uint8_t>, kLayers> layer; // as the game has each in memory; one it hasn't is empty
};

class Pose {
public:
    // Whether this model can be drawn so now. Starts reading what it needs the first time
    bool ready(std::uintptr_t model);
    // ... and when it can't, whether it's still reading
    bool reading() const;
    // Draws it. `drawn`: the game's count of the models drawn this frame, left as it was (or null)
    void draw(std::uintptr_t model, Draw draw, std::int32_t* drawn);

private:
    struct Reading;
    struct Files {
        std::array<std::uint32_t, kLayers> id{}; // 0 none
        bool operator==(const Files& other) const { return id == other.id; }
    };
    bool read(const Files& files);
    bool copy(const unsigned char* object);
    static Files files_of(const unsigned char* actor, const unsigned char* entity, const unsigned char* object);

    std::shared_ptr<const Clips> clips_;
    std::shared_ptr<Reading> reading_; // the files asked for last, read on a thread of its own
    Files files_;
    std::uintptr_t skeleton_ = 0; // whose the clips are
    int bones_ = 0;
    std::array<std::uintptr_t, kLayers> copied_{}; // the game's handles of the clips copied
    std::array<float, kLayers> frame_{};
    double at_ = 0; // when they were drawn last, in seconds
};

} // namespace vanacore::idlepose
