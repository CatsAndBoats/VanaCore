#pragma once

#include <cstdint>

// [graphics] crowd and crowd.fps: how many characters the game gives a model at once (graphics.cpp reads the settings,
// crowd.cpp writes the game's limit).
namespace vanacore::crowd {

struct Settings {
    int limit = 50; // crowd: the most characters with a model at once outside the Mog House; 50 is the game's own
    int fps = 0;    // crowd.fps: a frame rate to hold by showing fewer of them (never over `limit`); 0 off
};

// Each frame, on the game's thread: the game's limit found the first time it's wanted (once FFXiMain.dll is there), and
// kept as `settings` says; and the game's other limit, on the models it draws in a frame, lifted while the free camera is on or
// `limit` is over the game's own.
void apply(const Settings& settings);

// The game's count of the models drawn this frame, which that other limit is held against (0 again each frame); nullptr when
// it isn't found. A model drawn only for its shadow takes itself off it (modelcasters.cpp). Game thread.
std::int32_t* models_drawn();

// The most models drawn in a frame while the free camera is on (VanaCam's slider), nearest first: set unless `most` is below 0,
// 0 for all of them; returned either way. Back to 0 with the free camera off. Game thread.
int fly_models(int most);

} // namespace vanacore::crowd
