#pragma once

#include <QPointF>
#include <algorithm>
#include <cmath>

// The globe is a unit sphere. A point at latitude φ, longitude λ is
// (cos φ sin λ, sin φ, cos φ cos λ): y points to the north pole and
// (0, 0, 1) is where the prime meridian meets the equator.
//
// The view looks at the sphere from +z after turning it so the point
// (centerLat, centerLon) faces the viewer, north up. View x runs right
// (east at the centre) and view y up; z > 0 is the visible hemisphere.
namespace globemath {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;

struct Vec3 {
    double x = 0, y = 0, z = 0;
};

inline Vec3 fromLatLon(double latDeg, double lonDeg) {
    const double lat = latDeg * kDeg, lon = lonDeg * kDeg;
    return {std::cos(lat) * std::sin(lon), std::sin(lat), std::cos(lat) * std::cos(lon)};
}

inline double latOf(const Vec3 &v) { return std::asin(std::clamp(v.y, -1.0, 1.0)) / kDeg; }
inline double lonOf(const Vec3 &v) { return std::atan2(v.x, v.z) / kDeg; }

// Precomputed sines and cosines of the view's centre.
struct View {
    double sinLat = 0, cosLat = 1, sinLon = 0, cosLon = 1;

    View() = default;
    View(double centerLatDeg, double centerLonDeg)
        : sinLat(std::sin(centerLatDeg * kDeg)), cosLat(std::cos(centerLatDeg * kDeg)),
          sinLon(std::sin(centerLonDeg * kDeg)), cosLon(std::cos(centerLonDeg * kDeg)) {}

    // View space to world: tilt by the centre latitude, then spin by its
    // longitude.
    Vec3 toWorld(const Vec3 &v) const {
        const double y1 = v.y * cosLat + v.z * sinLat;
        const double z1 = -v.y * sinLat + v.z * cosLat;
        return {v.x * cosLon + z1 * sinLon, y1, -v.x * sinLon + z1 * cosLon};
    }

    // World to view space: the inverse of toWorld.
    Vec3 toView(const Vec3 &w) const {
        const double x1 = w.x * cosLon - w.z * sinLon;
        const double z1 = w.x * sinLon + w.z * cosLon;
        return {x1, w.y * cosLat - z1 * sinLat, w.y * sinLat + z1 * cosLat};
    }
};

// Great-circle distance in kilometres.
inline double distanceKm(double lat1, double lon1, double lat2, double lon2) {
    const Vec3 a = fromLatLon(lat1, lon1), b = fromLatLon(lat2, lon2);
    const double dot = std::clamp(a.x * b.x + a.y * b.y + a.z * b.z, -1.0, 1.0);
    return std::acos(dot) * 6371.0;
}

} // namespace globemath
