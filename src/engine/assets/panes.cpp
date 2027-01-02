#include "engine/assets/panes.h"
#include <algorithm>

namespace {
    // EAresSurfaceType: the materials of glass have one of these two, and bullets cross the first one more easily
    bool isGlass(int surface) { return surface == 8 || surface == 31; }

    // The opacity is the alpha to this power (option 21, in tools/extractor, Materials). The dark and the frosted glass have it below 1, and
    // leave a tenth of the light or less: nobody is seen behind them.
    bool isDark(const MaterialCpu& m) { return m.options & 1 << 21 && m.power < 1; }
}

std::vector<Pane> findPanes(const MapCpu& map) {
    std::vector<Pane> r;
    for (const PieceCpu& p : map.pieces) {
        const MeshCpu& mesh = map.meshes[size_t(p.mesh)];
        const auto placed = [&](const Vec3& a) {
            return Vec3{a.x * p.m[0] + a.y * p.m[4] + a.z * p.m[8] + p.m[12], a.x * p.m[1] + a.y * p.m[5] + a.z * p.m[9] + p.m[13],
                a.x * p.m[2] + a.y * p.m[6] + a.z * p.m[10] + p.m[14]};
        };
        for (const SectionCpu& s : mesh.s) {
            if (s.material < 0 || size_t(s.material) >= std::min(p.materials.size(), p.surfaces.size())) continue;
            const int surface = p.surfaces[size_t(s.material)];
            const MaterialCpu& material = map.materials[size_t(p.materials[size_t(s.material)])];
            if (!isGlass(surface) || material.mode != 3 || isDark(material)) continue;
            for (size_t k = size_t(s.start); k + 2 < size_t(s.start + s.total); k += 3)
                r.push_back({placed(mesh.v[mesh.i[k]].p), placed(mesh.v[mesh.i[k + 1]].p), placed(mesh.v[mesh.i[k + 2]].p), surface});
        }
    }
    return r;
}
