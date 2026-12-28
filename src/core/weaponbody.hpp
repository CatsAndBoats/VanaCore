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
    // Half of a pair (its boots): the mesh as it's written, or its mirror image; nothing of one that isn't a pair
    void add_side(std::uintptr_t mesh, const float (*matrices)[16], bool image);
    // A straight rod, in place of a mesh: four sides
    void rod(const Vec& from, const Vec& to, float radius);
    // Its middle and how far it reaches from there, once every mesh is in
    void done();

    bool empty() const { return corners_.empty(); }
    std::size_t triangles() const { return corners_.size() / 3; }
    const Vec& corner(std::size_t i) const { return points_[corners_[i]]; } // three to a triangle
    void triangle(std::size_t i, Vec (&out)[3]) const { out[0] = corner(i * 3), out[1] = corner(i * 3 + 1), out[2] = corner(i * 3 + 2); }
    const std::vector<Vec>& points() const { return points_; }
    const Vec& middle() const { return middle_; }
    const Vec& root() const { return root_; } // where the bone it hangs on is: the hand, for what's held
    float top() const { return top_; }       // (height runs down: the smaller)
    float bottom() const { return bottom_; }
    // The first of it a line from `from` along `way` (a unit) meets within `far_` yalms
    bool trace(const Vec& from, const Vec& way, float far_, Touch& touch) const;
    // The point of it nearest `to`
    Vec nearest(const Vec& to) const;

private:
    void add_from(std::uintptr_t mesh, const float (*matrices)[16], int first, int last);
    std::vector<Vec> points_;
    std::vector<std::uint16_t> corners_; // three points to a triangle
    Vec middle_, root_;
    float radius_ = 0, top_ = 0, bottom_ = 0;
};

} // namespace vanacore::weaponbody
