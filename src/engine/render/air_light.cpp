#include "engine/render/air_light.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>

bool AirLight::load(const std::wstring& file) {
    samples_.clear();
    std::ifstream in(std::filesystem::path(file), std::ios::binary);
    char mark[4];
    unsigned n = 0;
    if (!in.read(mark, 4) || std::memcmp(mark, "TRL1", 4) || !in.read(reinterpret_cast<char*>(&n), 4) || n > 1000000) return false;
    static_assert(sizeof(Sample) == 28);
    std::vector<Sample> s(n);
    if (!in.read(reinterpret_cast<char*>(s.data()), std::streamsize(n * sizeof(Sample)))) return false;
    samples_ = std::move(s);
    return true;
}

void AirLight::set(std::vector<Sample> samples, const Vec3& scale) {
    samples_ = std::move(samples);
    scale_ = scale;
}

// Unreal's average: each point weighs by how close it is inside its own radius, and small radii weigh more.
Vec3 AirLight::at(const Vec3& p) const {
    if (samples_.empty()) return {kOpenAir, kOpenAir, kOpenAir};
    Vec3 sum;
    float total = 0, nearest = std::numeric_limits<float>::max();
    const Sample* closest = nullptr;
    for (const Sample& s : samples_) {
        const Vec3 d = s.pos - p;
        const float dd = dot(d, d), inverse = 1 / (s.radius * s.radius);
        if (dd < nearest) {
            nearest = dd;
            closest = &s;
        }
        if (const float w = (1 - dd * inverse) * inverse; w > 0) {
            sum = sum + s.color * w;
            total += w;
        }
    }
    const Vec3 c = total > 0 ? sum * (1 / total) : closest->color;
    return {c.x * scale_.x, c.y * scale_.y, c.z * scale_.z};
}
