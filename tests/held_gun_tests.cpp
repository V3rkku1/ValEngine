// The weapon with a skin in the place of the common one of a body: which way it is turned.
#include "game/weapons/buddy_swing.h"
#include "game/weapons/same_axes.h"
#include <cmath>
#include <cstdio>

static int failures = 0;
static void check(const char* what, bool ok) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}
static bool close(const Vec3& a, const Vec3& b) { return dot(a - b, a - b) < 1e-4f; }

using Pairs = std::vector<std::pair<Vec3, Vec3>>;

int main() {
    // root, muzzle, magazine and sight of a rifle that points along x
    const Vec3 rifle[] = {{1, 0, 2}, {60, 0, 9}, {18, 0, -4}, {12, 0, 14}};
    const auto turnedBy = [&](const Matrix& m) {
        Pairs r;
        for (const Vec3& p : rifle) r.push_back({p, transformPoint(p, m)});
        return r;
    };
    const auto fits = [&](const Pairs& bones) {
        const Matrix m = sameAxes(bones);
        bool all = !isMirrored(m);
        for (const auto& [a, b] : bones) all &= close(transformPoint(a, m), b);
        return all;
    };
    check("without bones, it stays as it is", close(transformPoint({1, 2, 3}, sameAxes({})), {1, 2, 3}));
    check("with only the root, it moves to it and does not turn", close(transformPoint({2, 2, 3}, sameAxes({{{1, 2, 3}, {5, 5, 5}}})), {6, 5, 5}));
    check("the same axes", fits(turnedBy(matrix({{}, {}, {1, 1, 1}}))));
    check("the same axes, in another place", fits(turnedBy(matrix({{}, {3, -2, 7}, {1, 1, 1}}))));
    // the socket of the hands turns it this way
    check("on the axes of the socket", fits(turnedBy(matrix({{.5f, -.5f, .5f, .5f}, {4, 0, 1}, {1, 1, 1}}))));
    const float h = std::sqrt(.5f);
    bool every = true;
    for (const Quat& a : {Quat{}, Quat{h, 0, 0, h}, Quat{1, 0, 0, 0}, Quat{-h, 0, 0, h}})
        for (const Quat& b : {Quat{}, Quat{0, 0, h, h}, Quat{0, 0, 1, 0}, Quat{0, 0, -h, h}, Quat{0, h, 0, h}, Quat{0, -h, 0, h}})
            every &= fits(turnedBy(matrix({normal(b * a), {1, 2, 3}, {1, 1, 1}})));
    check("any of the 24 ways", every);

    Pairs moved = turnedBy(matrix({{0, 0, h, h}, {}, {1, 1, 1}}));
    moved[1].second = moved[1].second + Vec3{1.5f, -.5f, 1};
    moved.push_back({{0, 0, 0}, {300, -200, 90}});  // kept far away in one of the two
    const Matrix m = sameAxes(moved);
    check("bones that do not quite coincide do not tilt it", close(transformPoint(rifle[2], m), moved[2].second));
    check("a second magazine beside the first is of the weapon", isTogether({18, 0, -4}, {18, 5, -6}));
    check("a spare one kept under the view is not", !isTogether({18, 0, -4}, {-10, 20, -60}));

    // a gun buddy 5 cm long, on a point of a weapon that is turned on its side
    const Vec3 middle{0, 0, -5};
    const auto weightOf = [&](const Matrix& at) { return transformPoint(middle, at) - Vec3{at[12], at[13], at[14]}; };
    for (const Quat& q : {Quat{}, Quat{h, 0, 0, h}, Quat{1, 0, 0, 0}, normal(Quat{.3f, -.5f, .2f, .6f})})
        for (const bool left : {false, true}) {
            BuddySwing s;
            Matrix at = matrix({q, {100, 20, 160}, {1, 1, 1}});
            if (left) at = mirrored(at);
            const Matrix r = s.step(at, middle, .01f);
            check("a gun buddy hangs to the ground from any side", close(weightOf(r), {0, 0, -5}) && close({r[12], r[13], r[14]}, {100, 20, 160}) && isMirrored(r) == isMirrored(at));
        }
    BuddySwing swing;
    Matrix at = matrix({{}, {0, 0, 160}, {1, 1, 1}});
    swing.step(at, middle, .01f);
    float back = 0, most = 0;
    for (int i = 0; i < 60; i++) {
        at[12] += 6.75f * std::min(1.f, float(i) / 10);  // starts to run, along x
        back = std::min(back, weightOf(swing.step(at, middle, .01f)).x);
    }
    for (int i = 0; i < 600; i++) {
        const Vec3 w = weightOf(swing.step(at, middle, .01f));
        most = std::max(most, std::fabs(std::sqrt(dot(w, w)) - 5));
        if (i == 599) check("and it comes to rest again", close(w, {0, 0, -5}));
    }
    check("it stays behind when the weapon leaves", back < -1);
    check("it never stretches", most < .01f);
    at[12] += 5000;
    check("a jump to another place does not throw it", close(weightOf(swing.step(at, middle, .01f)), {0, 0, -5}));
    return failures;
}
