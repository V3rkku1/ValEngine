#include "engine/assets/puddles.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace {
    constexpr int kWater = 4;  // EAresSurfaceType
    constexpr float kSeen = .5f;  // opacity from which there is water, and not its faded border
    constexpr float kFinest = 10;  // uu: side of the pieces a puddle is cut into

    // The opacity of a texture, from 0 to 1; one that has none, or whose format is not read here, is all opaque.
    class Opacity {
    public:
        explicit Opacity(const TextureCpu* t) {
            if (!t || (t->format != 3 && t->format != 87)) return;
            // a small image is enough
            size_t k = 0;
            while (k + 1 < t->mips.size() && std::max(t->w, t->h) >> k > 256) k++;
            w_ = std::max(1, t->w >> k);
            h_ = std::max(1, t->h >> k);
            isBlocks_ = t->format == 3;
            const size_t needed = isBlocks_ ? size_t((w_ + 3) / 4) * size_t((h_ + 3) / 4) * 16 : size_t(w_) * size_t(h_) * 4;
            if (k < t->mips.size() && t->mips[k].size() >= needed) data_ = t->mips[k].data();
        }

        float at(float u, float v) const {
            if (!data_) return 1;
            const int x = std::min(int((u - std::floor(u)) * float(w_)), w_ - 1), y = std::min(int((v - std::floor(v)) * float(h_)), h_ - 1);
            if (!isBlocks_) return float(data_[(size_t(y) * size_t(w_) + size_t(x)) * 4 + 3]) / 255;
            // DXT5: two values and 16 numbers of 3 bits, which pick one of the 8 values between them
            const unsigned char* b = data_ + (size_t(y / 4) * size_t((w_ + 3) / 4) + size_t(x / 4)) * 16;
            uint64_t bits = 0;
            for (int i = 0; i < 6; i++) bits |= uint64_t(b[2 + i]) << (8 * i);
            const int pick = int(bits >> (3 * (y % 4 * 4 + x % 4)) & 7), a = b[0], c = b[1];
            if (pick < 2) return float(pick ? c : a) / 255;
            if (a > c) return float((8 - pick) * a + (pick - 1) * c) / (7 * 255);
            return pick == 6 ? 0.f : pick == 7 ? 1.f : float((6 - pick) * a + (pick - 1) * c) / (5 * 255);
        }
    private:
        const unsigned char* data_ = nullptr;
        int w_ = 0, h_ = 0;
        bool isBlocks_ = false;
    };

    struct Corner {
        Vec3 p;
        float u, v;
    };

    Corner between(const Corner& a, const Corner& b, float t) { return {a.p + (b.p - a.p) * t, a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t}; }

    // Cuts the triangle into small ones and keeps those where the water is seen.
    void addSeen(World& r, const std::array<Corner, 3>& c, const Opacity& opacity, float strength) {
        float longest = 0;
        for (size_t i = 0; i < 3; i++) {
            const Vec3 d = c[(i + 1) % 3].p - c[i].p;
            longest = std::max(longest, std::sqrt(dot(d, d)));
        }
        const int n = std::clamp(int(std::ceil(longest / kFinest)), 1, 200);
        // row i goes from side 0-1 to side 0-2 and has i + 1 corners
        const auto corner = [&](int i, int k) {
            const float t = float(i) / float(n);
            return between(between(c[0], c[1], t), between(c[0], c[2], t), i ? float(k) / float(i) : 0);
        };
        const auto add = [&](const Corner& a, const Corner& b, const Corner& d) {
            if (opacity.at((a.u + b.u + d.u) / 3, (a.v + b.v + d.v) / 3) * strength >= kSeen) r.add(a.p, b.p, d.p, 0, kWater);
        };
        for (int i = 0; i < n; i++)
            for (int k = 0; k <= i; k++) {
                add(corner(i, k), corner(i + 1, k), corner(i + 1, k + 1));
                if (k < i) add(corner(i, k), corner(i + 1, k + 1), corner(i, k + 1));
            }
    }
}

World findPuddles(const MapCpu& map) {
    World r;
    for (const PieceCpu& p : map.pieces) {
        const MeshCpu& mesh = map.meshes[size_t(p.mesh)];
        for (const SectionCpu& s : mesh.s) {
            if (s.material < 0 || size_t(s.material) >= std::min(p.materials.size(), p.surfaces.size())
                || p.surfaces[size_t(s.material)] != kWater) continue;
            const MaterialCpu& m = map.materials[size_t(p.materials[size_t(s.material)])];
            if (m.mode != 3) continue;
            const Opacity opacity(m.color >= 0 ? &map.textures[size_t(m.color)] : nullptr);
            for (size_t k = size_t(s.start); k + 2 < size_t(s.start + s.total); k += 3) {
                std::array<Corner, 3> c;
                for (size_t i = 0; i < 3; i++) {
                    const Vertex& v = mesh.v[mesh.i[k + i]];
                    const Vec3& a = v.p;
                    c[i] = {{a.x * p.m[0] + a.y * p.m[4] + a.z * p.m[8] + p.m[12], a.x * p.m[1] + a.y * p.m[5] + a.z * p.m[9] + p.m[13],
                        a.x * p.m[2] + a.y * p.m[6] + a.z * p.m[10] + p.m[14]}, v.u, v.v};
                }
                addSeen(r, c, opacity, m.x[0]);
            }
        }
    }
    r.prepare();
    return r;
}
