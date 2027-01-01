#include "game/maps/ropes.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>

namespace {
    // shortcut: these sizes and names are ours, not of the game; read the actors of the ropes in Map.cs when their class is known
    constexpr float kShortest = 250, kThickest = 120, kJoins = 60, kReach = 180;

    bool isRopeName(const std::string& path) {
        std::string s = path.substr(path.find_last_of('/') + 1);
        for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
        for (const char* word : {"ascender", "zipline"})
            if (s.find(word) != std::string::npos) return true;
        for (size_t at = s.find("rope"); at != std::string::npos; at = s.find("rope", at + 1))
            if (!at || (s[at - 1] != 'p' && s[at - 1] != 'u')) return true;  // neither propeller nor Europe
        return false;
    }

    float size(const Vec3& v) { return std::sqrt(dot(v, v)); }
    Vec3 nearest(const Rope& r, const Vec3& p) {
        const Vec3 d = r.to - r.from;
        return r.from + d * std::clamp(dot(p - r.from, d) / dot(d, d), 0.f, 1.f);
    }

    // A rope may be made of pieces, one after the other.
    bool join(Rope& a, const Rope& b) {
        const Vec3 d = a.to - a.from, e = b.to - b.from;
        if (std::fabs(dot(d, e)) < .98f * size(d) * size(e)) return false;
        const float closest = std::min({size(nearest(a, b.from) - b.from), size(nearest(a, b.to) - b.to), size(nearest(b, a.from) - a.from)});
        if (closest > kJoins) return false;
        Rope r = a;
        for (const Vec3& p : {b.from, b.to}) {
            if (dot(p - a.from, d) < dot(r.from - a.from, d)) r.from = p;
            if (dot(p - a.from, d) > dot(r.to - a.from, d)) r.to = p;
        }
        a = r;
        return true;
    }
}

std::vector<Rope> findRopes(const MapCpu& map, std::string* seen) {
    std::vector<Rope> ropes;
    for (const PieceCpu& p : map.pieces) {
        const MeshCpu& mesh = map.meshes[size_t(p.mesh)];
        if (mesh.v.empty()) continue;
        const bool named = isRopeName(mesh.name);
        if (!named && !seen) continue;
        Vec3 least = mesh.v[0].p, most = least;
        for (const Vertex& v : mesh.v) {
            least = {std::min(least.x, v.p.x), std::min(least.y, v.p.y), std::min(least.z, v.p.z)};
            most = {std::max(most.x, v.p.x), std::max(most.y, v.p.y), std::max(most.z, v.p.z)};
        }
        const Vec3 half = (most - least) * .5f, center = (most + least) * .5f;
        std::array<Vec3, 3> sides;
        for (int k = 0; k < 3; k++) sides[size_t(k)] = Vec3{p.m[k * 4], p.m[k * 4 + 1], p.m[k * 4 + 2]} * (k == 0 ? half.x : k == 1 ? half.y : half.z);
        std::sort(sides.begin(), sides.end(), [](const Vec3& a, const Vec3& b) { return dot(a, a) > dot(b, b); });
        const float length = size(sides[0]) * 2, thick = size(sides[1]) * 2;
        if (thick > kThickest || length < thick * 2) continue;
        const Vec3 at = Vec3{p.m[12], p.m[13], p.m[14]} + Vec3{p.m[0], p.m[1], p.m[2]} * center.x + Vec3{p.m[4], p.m[5], p.m[6]} * center.y
            + Vec3{p.m[8], p.m[9], p.m[10]} * center.z;
        if (seen && (named || length >= kShortest))
            *seen += (named ? "rope  " : "other ") + mesh.name + "  " + std::to_string(int(length)) + " x " + std::to_string(int(thick)) + "  at "
                + std::to_string(int(at.x)) + ' ' + std::to_string(int(at.y)) + ' ' + std::to_string(int(at.z)) + '\n';
        if (!named) continue;
        Rope r{at - sides[0], at + sides[0]};
        if (r.from.z > r.to.z) std::swap(r.from, r.to);
        ropes.push_back(r);
    }
    for (size_t a = 0; a < ropes.size(); a++)
        for (size_t b = a + 1; b < ropes.size();)
            if (join(ropes[a], ropes[b])) {
                ropes.erase(ropes.begin() + std::ptrdiff_t(b));
                b = a + 1;  // it is longer now: it may touch one it did not
            } else b++;
    std::erase_if(ropes, [](const Rope& r) { return size(r.to - r.from) < kShortest; });
    return ropes;
}

int ropeAtHand(const std::vector<Rope>& ropes, const Player& p, const World& world) {
    const Vec3 eye = p.pos + Vec3{0, 0, p.eye};
    int best = -1;
    float least = kReach;
    for (size_t k = 0; k < ropes.size(); k++) {
        const Vec3 held = p.pos + Vec3{0, 0, ropes[k].hangs(p.height)}, at = nearest(ropes[k], held), d = at - eye;
        const float away = size(at - held);
        if (away >= least) continue;
        // not through a wall; the rope itself, or what holds it, does not count
        constexpr float kOwn = 45;
        if (const float n = size(d); n > kOwn && world.raycast(eye, eye + d * (1 - kOwn / n)).found) continue;
        least = away;
        best = int(k);
    }
    return best;
}
