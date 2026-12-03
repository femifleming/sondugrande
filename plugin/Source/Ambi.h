// Sondugrande plug-in: Ambisonics, ported from the application's sondugrande/ambi.py.
// ACN channel order, SN3D normalisation, no Condon-Shortley phase (AmbiX), up to 7th order
// (64 channels). x to the front, y to the left, z up; azimuth turns to the left.
//
// Part of Sondugrande, a derivative of SoundGrain (Olivier Belanger), GPL version 3 or later.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace sdg
{
constexpr double kPi = 3.14159265358979323846;

struct Vec3
{
    float x = 0, y = 0, z = 0;
    Vec3 operator+ (Vec3 o) const noexcept { return { x + o.x, y + o.y, z + o.z }; }
    Vec3 operator- (Vec3 o) const noexcept { return { x - o.x, y - o.y, z - o.z }; }
    Vec3 operator* (float k) const noexcept { return { x * k, y * k, z * k }; }
    float dot (Vec3 o) const noexcept { return x * o.x + y * o.y + z * o.z; }
    Vec3 cross (Vec3 o) const noexcept { return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x }; }
    float length() const noexcept { return std::sqrt (x * x + y * y + z * z); }
    Vec3 normalised() const noexcept { const float l = length(); return l > 1.0e-9f ? *this * (1.0f / l) : Vec3 { 1, 0, 0 }; }
};

namespace ambi
{
constexpr int kMaxOrder = 7;
constexpr int kCh = 64;
using Coefs = std::array<float, kCh>;

constexpr int chFor (int order) noexcept { return (order + 1) * (order + 1); }
inline int orderFor (int channels) noexcept
{
    int o = 0;
    while (o < kMaxOrder && chFor (o + 1) <= channels) ++o;
    return o;
}
inline int orderOf (int acn) noexcept { int l = 0; while ((l + 1) * (l + 1) <= acn) ++l; return l; }

inline const std::array<std::array<double, kMaxOrder + 1>, kMaxOrder + 1>& sn3d()
{
    static const auto t = []
    {
        std::array<std::array<double, kMaxOrder + 1>, kMaxOrder + 1> n {};
        auto fact = [] (int k) { double f = 1.0; for (int i = 2; i <= k; ++i) f *= i; return f; };
        for (int l = 0; l <= kMaxOrder; ++l)
            for (int m = 0; m <= l; ++m)
                n[(size_t) l][(size_t) m] = std::sqrt ((m == 0 ? 1.0 : 2.0) * fact (l - m) / fact (l + m));
        return n;
    }();
    return t;
}

// SN3D real spherical harmonics of a unit direction (ambi.sh)
inline Coefs sh (Vec3 d, int order) noexcept
{
    order = std::clamp (order, 0, kMaxOrder);
    Coefs y {};
    const double x = d.x, yy = d.y, z = d.z;
    const auto& N = sn3d();
    double cm = 1.0, sm = 0.0, qmm = 1.0;
    for (int m = 0; m <= order; ++m)
    {
        if (m > 0)
        {
            const double c = cm * x - sm * yy, s = cm * yy + sm * x;
            cm = c; sm = s;
            qmm *= (2.0 * m - 1.0);
        }
        double q2 = 0.0, q1 = qmm;
        for (int l = m; l <= order; ++l)
        {
            double q;
            if (l == m) q = qmm;
            else if (l == m + 1) q = z * (2.0 * m + 1.0) * qmm;
            else q = ((2.0 * l - 1.0) * z * q1 - (l + m - 1.0) * q2) / (double) (l - m);
            if (l > m) { q2 = q1; q1 = q; }
            const double nq = N[(size_t) l][(size_t) m] * q;
            y[(size_t) (l * l + l + m)] = (float) (nq * cm);
            if (m > 0) y[(size_t) (l * l + l - m)] = (float) (nq * sm);
        }
    }
    return y;
}

inline Vec3 fromAzEl (double az, double el) noexcept
{
    return { (float) (std::cos (el) * std::cos (az)), (float) (std::cos (el) * std::sin (az)), (float) std::sin (el) };
}

// level make-up when the higher orders fade (ambi.spread_gain)
inline float spreadGain (int order, float factor) noexcept
{
    double full = 0, now = 0;
    for (int l = 0; l <= order; ++l) { full += 2 * l + 1; now += (2 * l + 1) * std::pow ((double) factor, 2.0 * l); }
    return (float) std::pow (full / std::max (now, 1.0e-12), 0.25);
}

// gains of a source at p (the unit sphere is the loudspeaker sphere), direction only: inside
// 'near' of the radius the higher orders fade so a sound through the middle spreads round the
// head; 'spread' fades them on purpose for a wide source (ambi.encode)
inline Coefs encode (Vec3 p, int order, float spread = 0.0f, float near = 0.12f) noexcept
{
    const float r = p.length();
    auto y = sh (p.normalised(), order);
    const float wide = 1.0f - std::clamp (spread, 0.0f, 1.0f);
    const float factor = std::min (1.0f, r / std::max (near, 1.0e-6f)) * wide;
    const float make = spreadGain (order, wide);
    float wl = 1.0f;
    for (int l = 0; l <= order; ++l, wl *= factor)
        for (int c = l * l; c < chFor (l); ++c) y[(size_t) c] *= wl * make;
    return y;
}
} // namespace ambi
} // namespace sdg
