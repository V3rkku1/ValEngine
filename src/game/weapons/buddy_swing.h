// How a gun buddy hangs: its weight goes to the ground and the weapon drags it. The physics of the game is in code; here it is a pendulum.
#pragma once
#include "engine/render/skeleton.h"

class BuddySwing {
public:
    // at: where it hangs from, in the world. middle: of its weight, from there. Gives at turned around that point.
    Matrix step(const Matrix& at, const Vec3& middle, float dt) {
        const Vec3 pin{at[12], at[13], at[14]}, rest = transformPoint(middle, at) - pin, went = pin - pin_;
        const float away = std::sqrt(dot(rest, rest));
        if (away < .1f) return at;
        if (isNew_ || dt > .25f || dot(went, went) > 200 * 200) {
            isNew_ = false;
            d_ = {0, 0, -1};
            v_ = going_ = {};
        } else if (dt > 1e-5f) {
            constexpr float kGravity = 980, kBrake = 4, kMost = 4000;
            const Vec3 going = went * (1 / dt);
            Vec3 pull = (going_ - going) * (1 / dt);
            if (const float p = std::sqrt(dot(pull, pull)); p > kMost) pull = pull * (kMost / p);
            going_ = going;
            pull.z -= kGravity;
            const int n = std::clamp(int(std::ceil(dt * 480)), 1, 120);
            const float h = dt / float(n);
            for (int i = 0; i < n; i++) {
                const Vec3 f = pull * (1 / away);
                v_ = (v_ + (f - d_ * dot(f, d_)) * h) * std::exp(-kBrake * h);
                d_ = d_ + v_ * h;
                d_ = d_ * (1 / std::sqrt(dot(d_, d_)));
                v_ = v_ - d_ * dot(v_, d_);
            }
        }
        pin_ = pin;
        const Vec3 from = rest * (1 / away), side = cross(from, d_);
        const float c = dot(from, d_);
        const Quat turn = c < -.9999f ? normal(std::fabs(from.x) < .9f ? Quat{0, -from.z, from.y, 0} : Quat{from.z, 0, -from.x, 0}) : normal({side.x, side.y, side.z, 1 + c});
        Matrix r = at;
        r[12] = r[13] = r[14] = 0;
        return r * matrix({turn, pin, {1, 1, 1}});
    }
    void again() { isNew_ = true; }
private:
    Vec3 d_, v_, pin_, going_;
    bool isNew_ = true;
};
