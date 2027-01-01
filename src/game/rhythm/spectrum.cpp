#include "game/rhythm/spectrum.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <utility>

namespace {
    constexpr size_t kWindow = 2048;
    constexpr double kLowest = 45, kHighest = 9000;  // Hz
    constexpr double kPi = 3.14159265358979;

    using Complex = std::complex<float>;

    void transform(std::vector<Complex>& v, const std::vector<Complex>& turns) {
        const size_t n = v.size();
        for (size_t i = 1, j = 0; i < n; i++) {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(v[i], v[j]);
        }
        for (size_t size = 2; size <= n; size *= 2)
            for (size_t i = 0; i < n; i += size)
                for (size_t k = 0; k < size / 2; k++) {
                    const Complex a = v[i + k], b = v[i + k + size / 2] * turns[k * (n / size)];
                    v[i + k] = a + b;
                    v[i + k + size / 2] = a - b;
                }
    }
}

Spectrum::Levels Spectrum::at(double time) const {
    Levels levels{};
    const double p = time * kPerSecond;
    if (p < 0 || p >= double(moments.size())) return levels;
    const size_t i = size_t(p), next = std::min(i + 1, moments.size() - 1);
    const float f = float(p - double(i));
    for (size_t b = 0; b < kBands; b++) levels[b] = (float(moments[i][b]) * (1 - f) + float(moments[next][b]) * f) / 255;
    return levels;
}

Spectrum measureSpectrum(const SoundTrack& sound) {
    Spectrum result;
    if (sound.rate <= 0 || sound.middle.empty()) return result;
    std::vector<Complex> turns(kWindow / 2), v(kWindow);
    std::vector<float> fade(kWindow);
    for (size_t k = 0; k < turns.size(); k++) turns[k] = std::polar(1.f, float(-2 * kPi * double(k) / kWindow));
    for (size_t k = 0; k < kWindow; k++) fade[k] = float(.5 - .5 * std::cos(2 * kPi * double(k) / kWindow));
    std::array<double, Spectrum::kBands + 1> edges;  // in lines of the transform
    for (size_t b = 0; b < edges.size(); b++)
        edges[b] = kLowest * std::pow(kHighest / kLowest, double(b) / Spectrum::kBands) * kWindow / sound.rate;

    const size_t count = size_t(double(sound.middle.size()) / sound.rate * Spectrum::kPerSecond) + 1;
    std::vector<Spectrum::Levels> raw(count);
    for (size_t m = 0; m < count; m++) {
        const long long from = (long long)(double(m) / Spectrum::kPerSecond * sound.rate) - (long long)(kWindow / 2);
        for (size_t k = 0; k < kWindow; k++) {
            const long long i = from + (long long)(k);
            v[k] = i >= 0 && i < (long long)(sound.middle.size()) ? sound.middle[size_t(i)] * fade[k] : 0.f;
        }
        transform(v, turns);
        for (size_t b = 0; b < Spectrum::kBands; b++) {
            const size_t first = size_t(edges[b]), last = std::min(std::max(first + 1, size_t(edges[b + 1])), kWindow / 2 - 1);
            float power = 0;
            for (size_t k = first; k <= last; k++) power = std::max(power, std::norm(v[k]));
            raw[m][b] = std::pow(power, .25f);
        }
    }
    // each range against its own loud moments, so the treble moves as much as the bass
    Spectrum::Levels loud{};
    std::vector<float> all(count);
    for (size_t b = 0; b < Spectrum::kBands; b++) {
        for (size_t m = 0; m < count; m++) all[m] = raw[m][b];
        const auto place = all.begin() + std::ptrdiff_t(double(count - 1) * .985);
        std::nth_element(all.begin(), place, all.end());
        loud[b] = *place;
    }
    const float loudest = *std::max_element(loud.begin(), loud.end());
    if (loudest <= 1e-3f) return result;
    result.moments.resize(count);
    for (size_t m = 0; m < count; m++)
        for (size_t b = 0; b < Spectrum::kBands; b++) {
            const float level = std::min(1.f, raw[m][b] / std::max(loud[b], loudest * .12f));
            result.moments[m][b] = static_cast<unsigned char>(std::lround(255 * std::pow(level, 2.2f)));
        }
    return result;
}
