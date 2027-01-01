// What makes the things in the hands trail the camera: a spring the camera pulls, and how much of each of four poses (east, west, north
// and south) shows for it.
#pragma once
#include <algorithm>
#include <cmath>

struct LookSpring {
    float x[2]{}, v[2]{};  // degrees, across and up

    void step(const float (&turned)[2], float stiffness, float damping, float dt) {
        const int steps = std::clamp(int(std::ceil(dt * 480)), 1, 64);
        const float h = dt / float(steps), c = 2 * damping * std::sqrt(stiffness);
        for (int e = 0; e < 2; e++)
            for (int k = 0; k < steps; k++) {
                x[e] -= turned[e] / float(steps);
                v[e] += (-stiffness * x[e] - c * v[e]) * h;
                x[e] += v[e] * h;
            }
    }

    // limit: how much a pose may change per second, 0 for any; degrees: where it shows whole
    void show(float (&weight)[4], float limit, float degrees, float dt, float times = 1) const {
        const float p[4] = {std::max(0.f, x[0]) * times, std::max(0.f, -x[0]) * times, std::max(0.f, x[1]) * times, std::max(0.f, -x[1]) * times},
            sum = p[0] + p[1] + p[2] + p[3], most = limit > 0 ? limit * dt : 1.f;
        for (int e = 0; e < 4; e++) weight[e] += std::clamp(p[e] / std::max(degrees, sum) - weight[e], -most, most);
    }
};
