// Sondugrande plug-in: the geometry of the room, ported from the application's sondugrande/space.py.
//
//  canvas (cx, cy, cz): what trajectories are stored in. SoundGrain's drawing surface laid on the
//          floor, 1000 x 1000 units, plus a height: cx left to right (the sound from start to end),
//          cy from the front wall (0) to the back wall (1000), cz the height above ear level.
//          500 units are one radius of the loudspeaker sphere.
//  room   (right, front, up), centred on the listener, in radii: what the views draw.
//  ambi   (x front, y left, z up): the Ambisonic convention.
//
// Part of Sondugrande, a derivative of SoundGrain (Olivier Belanger), GPL version 3 or later.
#pragma once
#include "Ambi.h"
#include <cmath>

namespace sdg::space
{
constexpr float kCanvas = 1000.0f, kHalf = 500.0f, kHeight = 500.0f, kSpeedOfSound = 343.0f;

inline Vec3 canvasToRoom (Vec3 c) noexcept { return { (c.x - kHalf) / kHalf, (kHalf - c.y) / kHalf, c.z / kHalf }; }
inline Vec3 roomToCanvas (Vec3 r) noexcept { return { r.x * kHalf + kHalf, kHalf - r.y * kHalf, r.z * kHalf }; }
inline Vec3 roomToAmbi (Vec3 r) noexcept { return { r.y, -r.x, r.z }; }
inline Vec3 ambiToRoom (Vec3 a) noexcept { return { -a.y, a.x, a.z }; }
inline Vec3 canvasToAmbi (Vec3 c) noexcept { return roomToAmbi (canvasToRoom (c)); }
inline Vec3 clipCanvas (Vec3 c) noexcept
{
    return { std::clamp (c.x, 0.0f, kCanvas), std::clamp (c.y, 0.0f, kCanvas), std::clamp (c.z, -kHeight, kHeight) };
}
// turn about the vertical (radians, to the left)
inline Vec3 rotateZ (Vec3 p, float a) noexcept
{
    const float c = std::cos (a), s = std::sin (a);
    return { c * p.x - s * p.y, s * p.x + c * p.y, p.z };
}

// SoundGrain's X (place in the sound) and Y (the Y-axis parameters) of a canvas point, with the
// application's default sources: the floor is SoundGrain's surface (left to right is the sound,
// back to front is Y from 0 to 1)
inline void grainXY (Vec3 c, float& x, float& y) noexcept
{
    x = std::clamp (c.x / kCanvas, 0.0f, 1.0f);
    y = std::clamp (1.0f - c.y / kCanvas, 0.0f, 1.0f);
}

// level, propagation delay (s) and air-absorption cutoff (Hz) of a source 'dist' radii away
// (space.distance_cues, after Balloon Palace's Distance.h and the IEM RoomEncoder)
struct Cues { float gain, delay, cutoff; };
inline Cues distanceCues (float dist, float roomM, float rolloff, float air, float doppler) noexcept
{
    const float d = std::max (dist, 0.0f);
    const float gain = std::min (4.0f, std::pow (1.0f / std::max (d, 0.25f), std::max (0.0f, rolloff)));
    const float metres = d * roomM;
    return { gain, doppler * metres / kSpeedOfSound, 20000.0f / (1.0f + air * metres / 12.5f) };
}

// 'count' points round a source, 'angle' radians off it as seen from the listener, at its
// distance: where one stream's grains land (space.scatter_ring)
inline Vec3 scatterPoint (Vec3 p, float angle, int k, int count, float turn, float wobble) noexcept
{
    const float dist = p.length();
    if (dist < 1.0e-6f || angle <= 1.0e-6f) return p;
    const Vec3 axis = p * (1.0f / dist);
    const Vec3 helper = std::abs (axis.z) < 0.9f ? Vec3 { 0, 0, 1 } : Vec3 { 1, 0, 0 };
    const Vec3 u = axis.cross (helper).normalised();
    const Vec3 v = axis.cross (u);
    const float a = angle * (0.35f + 0.65f * wobble);
    const float th = turn + 2.0f * (float) kPi * (float) k / (float) count;
    const Vec3 d = axis * std::cos (a) + (u * std::cos (th) + v * std::sin (th)) * std::sin (a);
    return d * dist;
}

// ---------------------------------------------------------------------------------------------
// The camera of the room views (space.Camera): an orbiting 3D view or Top / Front / Side.
struct Camera
{
    enum View { ThreeD = 0, Top, Front, Side };
    int view = ThreeD;
    float yaw = (float) (-28.0 * kPi / 180.0), pitch = (float) (32.0 * kPi / 180.0);
    float distance = 5.2f, zoom = 1.0f, fov = (float) (38.0 * kPi / 180.0);
    float width = 800, height = 600;

    bool ortho() const noexcept { return view != ThreeD; }
    void basis (Vec3& right, Vec3& up, Vec3& forward) const noexcept
    {
        if (view == Top)   { right = { 1, 0, 0 }; up = { 0, 1, 0 }; forward = { 0, 0, -1 }; return; }
        if (view == Front) { right = { 1, 0, 0 }; up = { 0, 0, 1 }; forward = { 0, 1, 0 }; return; }
        if (view == Side)  { right = { 0, -1, 0 }; up = { 0, 0, 1 }; forward = { 1, 0, 0 }; return; }
        const float cy = std::cos (yaw), sy = std::sin (yaw), cp = std::cos (pitch), sp = std::sin (pitch);
        forward = { -sy * cp, cy * cp, -sp };
        right = { cy, sy, 0 };
        up = right.cross (forward);
    }
    float scale() const noexcept
    {
        const float base = std::min (width, height);
        if (ortho()) return base * 0.40f * zoom;
        return base * 0.5f / std::tan (fov / 2.0f) / distance * zoom;
    }
    // room point -> screen (x, y); false if behind the eye
    bool project (Vec3 p, float& sx, float& sy) const noexcept
    {
        Vec3 r, u, f; basis (r, u, f);
        const float x = p.dot (r), y = p.dot (u), z = p.dot (f);
        if (ortho())
        {
            const float s = scale();
            sx = width / 2 + x * s; sy = height / 2 - y * s;
            return true;
        }
        const float depth = z + distance;
        const float fl = std::min (width, height) * 0.5f / std::tan (fov / 2.0f) * zoom;
        const float d = std::max (depth, 0.05f);
        sx = width / 2 + x * fl / d; sy = height / 2 - y * fl / d;
        return depth > 0.05f;
    }
    void ray (float sx, float sy, Vec3& origin, Vec3& dir) const noexcept
    {
        Vec3 r, u, f; basis (r, u, f);
        if (ortho())
        {
            const float s = scale();
            origin = r * ((sx - width / 2) / s) + u * ((height / 2 - sy) / s) - f * 50.0f;
            dir = f;
            return;
        }
        const float fl = std::min (width, height) * 0.5f / std::tan (fov / 2.0f) * zoom;
        dir = (f * fl + r * (sx - width / 2) + u * (height / 2 - sy)).normalised();
        origin = f * -distance;
    }
};

// where a ray meets a plane (false if it runs along it or the plane is behind)
inline bool rayPlane (Vec3 o, Vec3 d, Vec3 point, Vec3 normal, Vec3& hit) noexcept
{
    const float den = d.dot (normal);
    if (std::abs (den) < 1.0e-6f) return false;
    const float t = (point - o).dot (normal) / den;
    if (t < 0) return false;
    hit = o + d * t;
    return true;
}
} // namespace sdg::space
