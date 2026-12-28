#pragma once

#include <cstdint>
#include <vector>

#include "weaponparts.hpp"

// The model of whoever a blow is aimed at, as it stands this frame: every triangle the game draws of it, moved by its bones as the
// game moves them, for a blade to be traced against (weaponsparks.cpp). Gathered piece by piece from the game's draw of each mesh
// (weaponfx.cpp), only while a blow is on its way. Only used from the game's thread.
namespace vanacore::weaponbody {

using weaponparts::Vec;

struct Touch {
    float t = 0;   // how far along the line, yalms
    Vec at, normal; // where, and which way the surface faces there: back along the line
};

class Body {
public:
    void clear();
    // A mesh the game is about to draw, with the pose's matrices, one to a bone. Left out when it can't be read
    void add(std::uintptr_t mesh, const float (*matrices)[16]);
    // Its middle and how far it reaches from there, once every mesh is in
    void done();

    bool empty() const { return corners_.empty(); }
    const Vec& middle() const { return middle_; }
    float top() const { return top_; }       // (height runs down: the smaller)
    float bottom() const { return bottom_; }
    // The first of it a line from `from` along `way` (a unit) meets within `far_` yalms
    bool trace(const Vec& from, const Vec& way, float far_, Touch& touch) const;
    // The point of it nearest `to`
    Vec nearest(const Vec& to) const;

private:
    std::vector<Vec> points_;
    std::vector<std::uint16_t> corners_; // three points to a triangle
    Vec middle_;
    float radius_ = 0, top_ = 0, bottom_ = 0;
};

} // namespace vanacore::weaponbody
