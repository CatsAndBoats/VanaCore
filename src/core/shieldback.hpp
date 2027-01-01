#pragma once

namespace vanacore::shieldback {
// The shield of a character whose pose the game has just worked out (its KzObject) goes on their back, unless they're in
// battle. `actor` is whose it is, or null (a model in a menu).
void carry(unsigned char* object, const unsigned char* actor);

// With the option `on` they move as a character with no shield does out of battle, its arm down. Every frame: after a switch,
// those already here change over.
void on_frame(bool on);
}
