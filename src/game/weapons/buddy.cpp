#include "game/weapons/buddy.h"
#include <algorithm>

std::vector<BuddyName> loadBuddies(const std::filesystem::path& data) {
    std::vector<BuddyName> r;
    for (const Agent& a : loadAgents(data / L"buddies")) r.push_back({a.name, a.file});  // the same kind of list
    return r;
}

std::filesystem::path buddyFile(const std::filesystem::path& data, const std::string& level) {
    return data / L"buddies" / (level.substr(level.rfind('/') + 1) + ".buddy");
}

std::shared_ptr<const Buddy> readBuddy(ID3D11Device* d, const std::filesystem::path& file) {
    auto r = std::make_shared<Buddy>();
    Hands& k = r->look;
    FileReader l = openLook(file, Buddy::kVersion);
    std::vector<TextureCpu> ts;
    std::vector<PaintCpu> pt;
    readMaterials(l, ts, k.mat);
    readPaints(l, pt, k.mat.size(), ts.size());
    Vec3 low{1e9f, 1e9f, 1e9f}, high = low * -1;
    for (size_t left = l.count(112); left > 0; left--) {
        if (l.one<int>() != 1) throw std::runtime_error("bad model");
        Buddy::Piece& p = r->pieces.emplace_back();
        p.model = readModel(l, d, k.mat.size());
        l.copy(&p.at, sizeof(Bone));
        for (int c = 0; c < 8; c++) {
            const Vec3 &a = p.model.smallest, &b = p.model.largest;
            const Vec3 q = transformPoint({c & 1 ? b.x : a.x, c & 2 ? b.y : a.y, c & 4 ? b.z : a.z}, matrix(p.at));
            low = {std::min(low.x, q.x), std::min(low.y, q.y), std::min(low.z, q.z)};
            high = {std::max(high.x, q.x), std::max(high.y, q.y), std::max(high.z, q.z)};
        }
    }
    if (r->pieces.empty()) throw std::runtime_error("bad model");
    r->middle = (low + high) * .5f;
    for (size_t i = 0; i < k.mat.size() && i < pt.size(); i++)
        if (!k.mat[i].mode && pt[i].exists) k.mat[i].mode = 3;  // as in readLook
    smoothGradients(ts, pt);
    k.tex = createTextures(d, ts);
    k.pin = Paints::create(d, pt, k.tex);
    return r;
}
