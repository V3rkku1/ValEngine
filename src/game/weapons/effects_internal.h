// Small math shared by the effects.
#pragma once
#include "game/weapons/effects.h"
#include "engine/assets/data_names.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace effects_detail {
    constexpr float kReturn = 6.28318531f, kDegree = .0174532925f;
    constexpr size_t kMaxAlive = 400, kMaxParticles = 300;
    using Props = std::map<std::string, std::pair<std::vector<float>, std::string>>;
    inline Vec3 turn(const Vec3& a, const Vec3& b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
    inline float size(const Vec3& a) { return std::sqrt(dot(a, a)); }

    inline Vec3 unit(const Vec3& a) {
        const float n = size(a);
        return n > 1e-6f ? a * (1 / n) : Vec3{};
    }

    inline Vec3 direction(const Vec3& p, const Matrix& m) {
        return {p.x * m[0] + p.y * m[4] + p.z * m[8], p.x * m[1] + p.y * m[5] + p.z * m[9],
            p.x * m[2] + p.y * m[6] + p.z * m[10]};
    }

    // Unreal rotation, in degrees: roll in X, pitch in Y, yaw in Z.
    inline Quat rotate(float rolls, float pitches, float yaws) {
        const float r = rolls * kDegree / 2, p = pitches * kDegree / 2, y = yaws * kDegree / 2, sr = std::sin(r),
            cr = std::cos(r), sp = std::sin(p), cp = std::cos(p), sy = std::sin(y), cy = std::cos(y);
        return {cr * sp * sy - sr * cp * cy, -cr * sp * cy - sr * cp * sy, cr * cp * sy - sr * sp * cy,
            cr * cp * cy + sr * sp * sy};
    }
}

using namespace effects_detail;
