#include "engine/assets/puddles.h"
#include "engine/render/occlusion.h"
#include <cmath>
#include <cstdio>
#include <random>
static int failures = 0;

static void verifies(const char* name, float v, float lo, float hi) {
    const bool ok = v >= lo && v <= hi;
    std::printf("%s %-52s %.3f (expected %.3f to %.3f)\n", ok ? "ok   " : "FAIL", name, v, lo, hi);
    failures += !ok;
}

static std::vector<Vec3> sheet(const TurnedBox& b) {
    // the two largest faces are enough: the thin side is the first
    std::vector<Vec3> r;
    const Vec3 a = b.center - b.half[1] - b.half[2], c = b.center + b.half[1] - b.half[2], d = b.center + b.half[1] + b.half[2],
        e = b.center - b.half[1] + b.half[2];
    for (const Vec3& p : {a, c, d, a, d, e}) r.push_back(p);
    return r;
}

static TurnedBox upright(const Vec3& center, float x, float y, float z) { return {center, {{x, 0, 0}, {0, y, 0}, {0, 0, z}}}; }

int main() {
    // at the origin, looking at +x, 90 degrees wide
    const float ratio = 16.f / 9, vp[16] = {0, 1, 0, 0, 0, 0, ratio, 0, 0, 0, 0, 5, 1, 0, 0, 0};
    const auto see = [&](const std::vector<TurnedBox>& boxes, const std::vector<bool>& solid) {
        Occlusion o;
        for (size_t i = 0; i < boxes.size(); i++) o.addPiece(solid[i] ? sheet(boxes[i]) : std::vector<Vec3>{});
        std::vector<char> shown(boxes.size(), 1);
        o.hide(vp, {}, 1920, boxes, shown);
        return shown;
    };
    const TurnedBox wall = upright({500, 0, 0}, 0, 200, 200);
    auto r = see({wall, upright({1000, 0, 0}, 50, 50, 50), upright({1000, 380, 0}, 50, 50, 50), upright({300, 0, 0}, 20, 20, 20),
        upright({500, 0, 0}, 0, 40, 40), upright({1000, 3000, 0}, 50, 50, 50), upright({3000, 1500, 0}, .2f, .2f, .2f)},
        {true, false, false, false, false, false, false});
    verifies("a wall does not hide itself", r[0], 1, 1);
    verifies("behind the wall", r[1], 0, 0);
    verifies("half out of the wall", r[2], 1, 1);
    verifies("in front of the wall", r[3], 1, 1);
    verifies("a drawing on the wall", r[4], 1, 1);
    verifies("out of the image", r[5], 0, 0);
    verifies("too small to be seen", r[6], 0, 0);
    // walls anywhere, even through the camera: whoever can be reached by a clear ray stays
    std::mt19937 rng(7);
    const auto any = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    int wrong = 0, hidden = 0;
    for (int turn = 0; turn < 60; turn++) {
        std::vector<TurnedBox> boxes;
        std::vector<bool> solid;
        World world;
        for (int k = 0; k < 14; k++) {
            const float yaw = any(0, 3.14f), half = any(100, 500), high = any(100, 400);
            boxes.push_back({{any(-100, 2000), any(-1200, 1200), any(-200, 200)}, {{}, {std::cos(yaw) * half, std::sin(yaw) * half, 0}, {0, 0, high}}});
            solid.push_back(true);
            const auto s = sheet(boxes.back());
            for (size_t i = 0; i < s.size(); i += 3) world.add(s[i], s[i + 1], s[i + 2]);
        }
        world.prepare();
        for (int k = 0; k < 200; k++) {
            boxes.push_back(upright({any(200, 4000), any(-3000, 3000), any(-800, 800)}, any(5, 60), any(5, 60), any(5, 60)));
            solid.push_back(false);
        }
        const auto s = see(boxes, solid);
        for (size_t i = 14; i < boxes.size(); i++) {
            if (s[i]) continue;
            hidden++;
            const TurnedBox& b = boxes[i];
            for (int k = 0; k < 40; k++) {
                const Vec3 p = b.center + b.half[0] * any(-1, 1) + b.half[1] * any(-1, 1) + b.half[2] * any(-1, 1);
                if (std::fabs(p.y) > p.x * .999f || std::fabs(p.z) * ratio > p.x * .999f) continue;
                const float close = 5 / p.x;  // what is before the near plane is not drawn
                if (!world.raycast(p * close, p).found) {
                    wrong++;
                    break;
                }
            }
        }
    }
    verifies("hidden among the walls", float(hidden), 3000, 12000);
    // the only ones: seen through a slit thinner than one point of the small image
    verifies("hidden, but a clear ray reaches it", float(wrong), 0, 2);

    // a puddle whose image has water only on its left half, and a ground that is no water
    MapCpu m;
    TextureCpu image{87, 1, 8, 8, {std::vector<unsigned char>(8 * 8 * 4)}};
    for (int k = 0; k < 64; k++) image.mips[0][size_t(k) * 4 + 3] = k % 8 < 4 ? 255 : 0;
    m.textures = {image};
    m.materials = {{"puddle", 3, 0, -1, -1, {1, 1, 1}, -1, -1, -1, 0, {1, 1, 1}, {}, 10, 0},
        {"ground", 1, -1, -1, -1, {1, 1, 1}, -1, -1, -1, 0, {1, 1, 1}, {}, 10, 0}};
    MeshCpu square;
    for (int k = 0; k < 4; k++)
        square.v.push_back({{k & 1 ? 100.f : 0.f, k & 2 ? 100.f : 0.f, 0}, {0, 0, 1}, k & 1 ? 1.f : 0.f, k & 2 ? 1.f : 0.f, 0, 0});
    square.i = {0, 2, 1, 1, 2, 3};
    square.s = {{0, 0, 6}};
    m.meshes = {square};
    PieceCpu p{0, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, {0}, {4}, -1, -1, -1, {}};
    m.pieces.push_back(p);
    p.m[12] = 1000;
    p.materials = {1};
    p.surfaces = {1};
    m.pieces.push_back(p);
    const World wet = findPuddles(m);
    const auto under = [&](float x) {
        const RayHit h = wet.raycast({x, 50, 20}, {x, 50, -60});
        return h.found ? float(h.surface) : -1.f;
    };
    verifies("on the water of a puddle", under(25), 4, 4);
    verifies("on its clear border", under(75), -1, -1);
    verifies("on a ground that is no water", under(1050), -1, -1);
    std::printf(failures ? "%d FAILURES\n" : "all good\n", failures);
    return failures != 0;
}
