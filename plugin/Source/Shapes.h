// Sondugrande plug-in: trajectory shapes, as the application draws them (sondugrande/Trajectory.py):
// a drawn line is filled in with a point every 2 canvas units, and the ball takes one point per
// timer tick.
//
// Part of Sondugrande, a derivative of SoundGrain (Olivier Belanger), GPL version 3 or later.
#pragma once
#include "Space.h"
#include <vector>

namespace sdg::shapes
{
// the points between a and b, every 2 units (not a itself)
inline void fillTo (std::vector<Vec3>& pts, Vec3 b, size_t limit)
{
    if (pts.empty()) { pts.push_back (b); return; }
    const Vec3 a = pts.back();
    const Vec3 d = b - a;
    const int steps = (int) std::ceil (std::max ({ std::abs (d.x), std::abs (d.y), std::abs (d.z) }) / 2.0f);
    for (int i = 1; i <= steps && pts.size() < limit; ++i)
        pts.push_back (a + d * ((float) i / (float) steps));
}

inline std::vector<Vec3> line (Vec3 a, Vec3 b, size_t limit)
{
    std::vector<Vec3> p { a };
    fillTo (p, b, limit);
    return p;
}

// a circle round c (a level ring at c's height), starting at the front and turning left
inline std::vector<Vec3> circle (Vec3 c, float radius, size_t limit)
{
    std::vector<Vec3> p;
    const int n = std::clamp ((int) (2.0 * kPi * radius / 2.0), 8, (int) limit);
    for (int i = 0; i < n; ++i)
    {
        const double a = 2.0 * kPi * i / n;
        p.push_back (space::clipCanvas ({ c.x - radius * (float) std::sin (a), c.y - radius * (float) std::cos (a), c.z }));
    }
    return p;
}
} // namespace sdg::shapes
