#pragma once
#include <algorithm>
#include <cmath>

namespace animation {
constexpr double pi = 3.141592653589793;
constexpr double walkDuration = 4.7;
constexpr double stride = 0.4;
constexpr double totalCycles = 4.0;
constexpr double startZ = -stride * totalCycles / 2;

inline double smoothstep(double u) { return u*u*(3-2*u); }

struct Walk {
    double cycles;
    double bodyZ;
    double activity;
};

inline Walk walk(double seconds) {
    // +Z is the direction of the muzzle. Ease forward, then remain still.
    double u = std::clamp(seconds / walkDuration, 0.0, 1.0);
    double cycles = totalCycles * smoothstep(u);
    return {cycles, startZ + stride * cycles, 4*u*(1-u)};
}

struct Paw {
    double worldZ; // Add the front/rear leg's rest position to this value.
    double lift;
};

inline Paw paw(double cycles, double offset) {
    double phase = cycles + offset;
    double step = std::floor(phase);
    double fraction = phase - step;
    double plantedZ = startZ + stride * (step - offset + 0.25);
    if (fraction <= 0.5) return {plantedZ, 0.0};

    // During stance the world-space position is constant. During swing the
    // paw travels to the NEXT foothold, rather than sweeping backward.
    double u = 2 * fraction - 1;
    double arc = std::sin(pi*u);
    return {plantedZ + stride*smoothstep(u), 0.14*arc*arc};
}
} // namespace animation
