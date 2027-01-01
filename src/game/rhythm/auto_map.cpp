#include "game/rhythm/auto_map.h"
#include "game/rhythm/rhythm_game.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <numeric>

namespace {
    using Complex = std::complex<float>;
    constexpr double kPi = 3.14159265358979;
    constexpr int kFramesPerSecond = 100;  // of the attacks; the long notes use half of it
    constexpr double kGridReach = .04;  // seconds: an attack this close to the beat grid goes to it
    constexpr double kEdge = .3;  // nothing this close to the ends of the song
    constexpr double kShortestHold = .4, kLongestHold = 2.4, kMostHeld = .4;  // seconds; fraction of the song inside holds

    class Fourier {
    public:
        explicit Fourier(size_t size) : size_(size), turns_(size / 2), window_(size), data_(size) {
            for (size_t i = 0; i < size / 2; i++) turns_[i] = std::polar(1.f, float(-2 * kPi * double(i) / double(size)));
            for (size_t i = 0; i < size; i++) window_[i] = float(.5 - .5 * std::cos(2 * kPi * double(i) / double(size))) * 4 / float(size);
        }

        // Loudness of each frequency around a sample. Both channels go through one transform, as real and imaginary parts.
        void listen(const SoundTrack& s, ptrdiff_t center, std::vector<float>& middle, std::vector<float>& side) {
            for (size_t i = 0; i < size_; i++) {
                const ptrdiff_t k = center - ptrdiff_t(size_ / 2) + ptrdiff_t(i);
                data_[i] = k >= 0 && k < ptrdiff_t(s.middle.size()) ? Complex(s.middle[size_t(k)], s.side[size_t(k)]) * window_[i] : 0;
            }
            transform();
            middle.resize(size_ / 2);
            side.resize(size_ / 2);
            for (size_t k = 1; k < size_ / 2; k++) {
                const Complex a = data_[k], b = std::conj(data_[size_ - k]);
                middle[k] = std::abs(a + b) / 2;
                side[k] = std::abs(a - b) / 2;
            }
        }

    private:
        void transform() {
            for (size_t i = 1, j = 0; i < size_; i++) {
                size_t bit = size_ >> 1;
                for (; j & bit; bit >>= 1) j ^= bit;
                j ^= bit;
                if (i < j) std::swap(data_[i], data_[j]);
            }
            for (size_t length = 2; length <= size_; length <<= 1)
                for (size_t start = 0; start < size_; start += length)
                    for (size_t k = 0; k < length / 2; k++) {
                        const Complex a = data_[start + k], b = data_[start + k + length / 2] * turns_[k * (size_ / length)];
                        data_[start + k] = a + b;
                        data_[start + k + length / 2] = a - b;
                    }
        }

        size_t size_;
        std::vector<Complex> turns_;
        std::vector<float> window_;
        std::vector<Complex> data_;
    };

    // Largest value up to reach frames away.
    std::vector<float> largestAround(const std::vector<float>& v, int reach) {
        std::vector<float> r(v.size());
        const int n = int(v.size());
        for (int i = 0; i < n; i++)
            r[size_t(i)] = *std::max_element(v.begin() + std::max(0, i - reach), v.begin() + std::min(n, i + reach + 1));
        return r;
    }

    // How much louder each instant got, over all the frequencies: drums, plucked strings and syllables stand out.
    std::vector<float> findAttacks(const SoundTrack& s, double level) {
        constexpr int kBands = 24;
        Fourier fourier(1024);
        const double bin = double(s.rate) / 1024;
        const size_t frames = s.middle.size() * kFramesPerSecond / size_t(s.rate);
        std::vector<float> attacks(frames), middle, side;
        std::array<std::array<float, kBands>, 3> last{};
        for (size_t f = 0; f < frames; f++) {
            fourier.listen(s, ptrdiff_t(f * size_t(s.rate) / kFramesPerSecond), middle, side);
            std::array<float, kBands> now{};
            for (size_t k = 1; k < middle.size(); k++) {
                const double octaves = std::log2(std::max(1., double(k) * bin / 40));
                now[size_t(std::min(kBands - 1., octaves * kBands / 8.2))] += middle[k] + side[k];
            }
            for (size_t b = 0; b < kBands; b++) {
                now[b] = float(std::log1p(20 * now[b] / level));
                // the lowest bands carry the kick drum
                attacks[f] += std::max(0.f, now[b] - last[(f + 1) % 3][b]) * (b < 6 ? 1.6f : 1);
            }
            last[f % 3] = now;
        }
        // without what is always there
        std::vector<double> sum(frames + 1);
        for (size_t f = 0; f < frames; f++) sum[f + 1] = sum[f] + attacks[f];
        std::vector<float> clean(frames);
        for (size_t f = 0; f < frames; f++) {
            const size_t a = f > 40 ? f - 40 : 0, b = std::min(frames, f + 41);
            clean[f] = std::max(0.f, attacks[f] - float((sum[b] - sum[a]) / double(b - a)));
        }
        return clean;
    }

    // How well a steady beat of this frequency follows the attacks.
    double follows(const std::vector<float>& attacks, double beatsPerSecond) {
        std::complex<double> sum = 0;
        const std::complex<double> step = std::polar(1., -2 * kPi * beatsPerSecond / kFramesPerSecond);
        std::complex<double> turn = 1;
        for (const float a : attacks) {
            sum += turn * double(a);
            turn *= step;
        }
        return std::abs(sum);
    }

    void findBeat(const std::vector<float>& attacks, AutoMap& map) {
        const size_t n = attacks.size();
        const auto repeats = [&](double lag) {
            double sum = 0;
            const size_t k = size_t(lag);
            const float part = float(lag - double(k));
            for (size_t i = 0; i + k + 1 < n; i++) sum += attacks[i] * (attacks[i + k] * (1 - part) + attacks[i + k + 1] * part);
            return sum;
        };
        double best = 0, bpm = 0;
        for (double b = 60; b < 200; b *= 1.01) {
            const double lag = 60. * kFramesPerSecond / b, far = std::log2(b / 120) / .75;
            const double score = (repeats(lag) + .5 * repeats(lag * 2) + .25 * repeats(lag * 4)) * std::exp(-.5 * far * far);
            if (score > best) {
                best = score;
                bpm = b;
            }
        }
        if (bpm <= 0) return;
        // a small error adds up over the song, so the fine value comes from the whole of it
        const double around = bpm, step = std::max(.002, 6. * kFramesPerSecond / double(n));
        best = 0;
        for (double b = around * .985; b < around * 1.015; b += step)
            if (const double score = follows(attacks, b / 60); score > best) {
                best = score;
                bpm = b;
            }
        if (const double whole = std::round(bpm); std::fabs(whole - bpm) < .15 && follows(attacks, whole / 60) > best * .97) bpm = whole;

        const double beat = 60 / bpm;
        double phase = 0;
        best = -1;
        for (double p = 0; p < beat; p += .005) {
            double score = 0;
            for (double t = p; t * kFramesPerSecond < double(n) - 1; t += beat) {
                const double at = t * kFramesPerSecond;
                const size_t k = size_t(at);
                score += attacks[k] + (attacks[k + 1] - attacks[k]) * (at - double(k));
            }
            if (score > best) {
                best = score;
                phase = p;
            }
        }
        map.bpm = float(bpm);
        map.firstBeat = float(phase);
    }

    // The beat as it is around each moment: played music and edited videos run a little ahead of the steady grid or behind it, and in
    // places have no beat at all.
    class LocalGrid {
    public:
        LocalGrid(const std::vector<float>& attacks, const AutoMap& map) : first_(map.firstBeat) {
            if (map.bpm <= 0) return;
            const double part = 60. / map.bpm / 4;
            std::vector<std::complex<double>> sums{0};
            std::vector<double> weights{0};
            for (size_t f = 0; f < attacks.size(); f++) {
                const double turn = 2 * kPi * (double(f) / kFramesPerSecond - first_) / part;
                sums.push_back(sums.back() + std::polar(double(attacks[f]) * attacks[f], turn));
                weights.push_back(weights.back() + double(attacks[f]) * attacks[f]);
            }
            for (size_t f = 0; f < attacks.size(); f += kEvery) {
                const size_t a = f > kReach ? f - kReach : 0, b = std::min(attacks.size(), f + kReach);
                const std::complex<double> sum = sums[b] - sums[a];
                Place p{std::arg(sum) / (2 * kPi) * part, std::abs(sum) > .4 * (weights[b] - weights[a]) && weights[b] > weights[a]};
                if (std::fabs(p.ahead) < .02) p.ahead = 0;
                places_.push_back(p);
            }
        }
        // The nearest line, or false when it is farther than reach.
        bool pull(double& time, double step, double reach) const {
            if (places_.empty()) return false;
            const Place& p = places_[std::min(places_.size() - 1, size_t(std::max(0., time) * kFramesPerSecond / kEvery))];
            const double from = first_ + p.ahead, on = from + std::round((time - from) / step) * step;
            if (!p.hasBeat || std::fabs(on - time) > reach) return false;
            time = on;
            return true;
        }

    private:
        static constexpr size_t kEvery = kFramesPerSecond / 2, kReach = 4 * kFramesPerSecond;
        struct Place {
            double ahead;
            bool hasBeat;
        };
        double first_;
        std::vector<Place> places_;
    };

    struct LongNote {
        double from, to, quality;
    };

    // Notes that keep their pitch, mostly in the middle of the stereo, where the voice is.
    std::vector<LongNote> findLongNotes(const SoundTrack& s) {
        constexpr int kPitches = 120, kHarmonics = 5;  // a quarter of a semitone each, from 150 Hz
        constexpr double kStep = 2. / kFramesPerSecond;
        struct Frame {
            int pitch = 0;
            float strength = 0, stands = 0;  // stands: how far above the other pitches
        };
        Fourier fourier(2048);
        const double bin = double(s.rate) / 2048;
        std::vector<Frame> frames(size_t(double(s.middle.size()) / s.rate / kStep));
        std::vector<float> middle, side;
        for (size_t f = 0; f < frames.size(); f++) {
            fourier.listen(s, ptrdiff_t(double(f) * kStep * s.rate), middle, side);
            for (size_t k = 0; k < middle.size(); k++) middle[k] = std::sqrt(std::max(0.f, middle[k] - side[k] * .7f));
            double all = 0;
            for (int p = 0; p < kPitches; p++) {
                const double hz = 150 * std::exp2(p / 48.);
                float strength = 0, weight = 1;
                for (int h = 1; h <= kHarmonics; h++, weight *= .8f) {
                    const double at = hz * h / bin;
                    const size_t k = size_t(at);
                    if (k + 1 < middle.size()) strength += weight * (middle[k] + (middle[k + 1] - middle[k]) * float(at - double(k)));
                }
                all += strength / kPitches;
                if (strength > frames[f].strength) frames[f] = {p, strength, 0};
            }
            if (all > 0) frames[f].stands = float(frames[f].strength / all);
        }
        std::vector<float> strengths;
        for (const Frame& f : frames) strengths.push_back(f.strength);
        const std::vector<float> loudest = largestAround(strengths, int(6 / kStep));

        std::vector<LongNote> notes;
        for (size_t i = 0; i < frames.size();) {
            const auto sings = [&](size_t k) { return frames[k].stands > 1.45f && frames[k].strength > loudest[k] * .5f; };
            if (!sings(i)) {
                i++;
                continue;
            }
            double pitch = frames[i].pitch, quality = 0;
            float top = 0;
            size_t end = i;
            for (size_t k = i, missed = 0; k < frames.size() && missed < 4; k++) {
                if (!sings(k) || std::fabs(frames[k].pitch - pitch) > 4 || frames[k].strength < top * .6f) {
                    missed++;
                    continue;
                }
                missed = 0;
                pitch += (frames[k].pitch - pitch) * .15;  // vibrato and slow slides
                top = std::max(top, frames[k].strength);
                quality += frames[k].stands * kStep;
                end = k;
            }
            if (double(end - i) * kStep >= kShortestHold) notes.push_back({double(i) * kStep, double(end) * kStep, quality});
            i = end + 1;
        }
        return notes;
    }

    struct Attack {
        double time, weight;
    };

    // The attacks worth an orb, on the grid when they are close to it.
    std::vector<Attack> chooseAttacks(const std::vector<float>& attacks, const LocalGrid& grid, double slot) {
        std::vector<float> sorted = attacks;
        const size_t high = sorted.size() * 98 / 100;
        std::nth_element(sorted.begin(), sorted.begin() + ptrdiff_t(high), sorted.end());
        const float usual = sorted[high];
        const std::vector<float> loudest = largestAround(attacks, 4 * kFramesPerSecond);
        std::vector<Attack> r;
        for (size_t f = 3; f + 3 < attacks.size(); f++) {
            const float a = attacks[f];
            if (a < usual * .15f || a < loudest[f] * .25f || a != *std::max_element(attacks.begin() + ptrdiff_t(f) - 3, attacks.begin() + ptrdiff_t(f) + 4))
                continue;
            Attack found{double(f) / kFramesPerSecond, std::sqrt(a / loudest[f])};
            if (grid.pull(found.time, slot, kGridReach)) found.weight *= 1.8;
            else if (grid.pull(found.time, slot / 2, kGridReach)) found.weight *= 1.1;
            else if (grid.pull(found.time, slot / 4, kGridReach)) found.weight *= .8;
            else found.weight *= .7;
            r.push_back(found);
        }
        return r;
    }

    // A path that turns little by little, with longer steps after longer waits and no orb over the ones before it.
    void place(std::vector<Orb>& orbs, float size) {
        const double margin = size + .08, right = kVideoAspect - margin, bottom = 1 - margin;  // in heights of the video
        double x = kVideoAspect / 2, y = .5, heading = .6, turn = .45;
        unsigned random = 12345;
        for (size_t i = 0; i < orbs.size(); i++) {
            random = random * 1103515245 + 12345;
            const unsigned dice = random >> 16;
            if (dice % 6 == 0) turn = -turn;
            const double wait = i ? orbs[i].time - orbs[i - 1].end() : 0, length = std::clamp(wait * .6, size * 2.3, .6);
            if (i) {
                double bestScore = -1e9, bx = x, by = y, bh = heading;
                for (int n = 0; n < 24; n++) {
                    const double away = (n % 2 ? 1 : -1) * ((n + 1) / 2) * kPi / 12;
                    const double h = heading + turn + away, nx = x + std::cos(h) * length, ny = y + std::sin(h) * length;
                    if (nx < margin || nx > right || ny < margin || ny > bottom) continue;
                    double nearest = 1e9;
                    for (size_t k = i; k-- > 0 && k + 5 > i;)
                        nearest = std::min(nearest, std::hypot(nx - orbs[k].x * kVideoAspect, ny - orbs[k].y));
                    const double score = -std::fabs(away) - 40 * std::max(0., size * 2.2 - nearest);
                    if (score <= bestScore) continue;
                    bestScore = score;
                    bx = nx;
                    by = ny;
                    bh = h;
                }
                x = bx;
                y = by;
                heading = std::remainder(bh, 2 * kPi);
            }
            orbs[i].x = float(x / kVideoAspect);
            orbs[i].y = float(y);
        }
    }
}

AutoMap listenToSong(const SoundTrack& sound, const Beatmap& look) {
    AutoMap map;
    double power = 0;
    for (const float v : sound.middle) power += double(v) * v;
    const double lasts = sound.rate > 0 ? double(sound.middle.size()) / sound.rate : 0;
    const double level = std::sqrt(power / std::max<double>(1, double(sound.middle.size())));
    if (lasts < 2 || level < 1e-5 || sound.side.size() != sound.middle.size()) return map;

    const std::vector<float> attacks = findAttacks(sound, level);
    findBeat(attacks, map);
    // time between two orbs: a beat, or as many or as few as leave time to aim
    double slot = map.bpm > 0 ? 60. / map.bpm : .5;
    while (slot < .42) slot *= 2;
    while (slot >= .84) slot /= 2;
    const LocalGrid grid(attacks, map);
    const std::vector<Attack> strong = chooseAttacks(attacks, grid, slot);

    // the clearest long notes first, until there are enough
    std::vector<LongNote> notes = findLongNotes(sound);
    std::sort(notes.begin(), notes.end(), [](const LongNote& a, const LongNote& b) { return a.quality > b.quality; });
    const double rest = std::max(.3, slot * .6);  // to let go of a hold and aim at the next orb
    double held = 0;
    for (const LongNote& n : notes) {
        // it starts with the attack of the note, when there is one
        double from = n.from, near = .08;
        for (const Attack& a : strong)
            if (std::fabs(a.time - n.from) < near) {
                near = std::fabs(a.time - n.from);
                from = a.time;
            }
        double to = std::min(n.to, from + kLongestHold);
        grid.pull(to, slot / 2, .1);
        if (from < kEdge || to > lasts - kEdge || to - from < kShortestHold || held + to - from > lasts * kMostHeld) continue;
        if (std::any_of(map.orbs.begin(), map.orbs.end(), [&](const Orb& o) { return from < o.end() + rest && to + rest > o.time; })) continue;
        held += to - from;
        map.orbs.push_back({OrbType::Hold, from, .5f, .5f, float(std::round((to - from) * 1000))});
    }

    // then the strongest attacks that fit between them
    std::vector<Attack> chosen = strong;
    std::stable_sort(chosen.begin(), chosen.end(), [](const Attack& a, const Attack& b) { return a.weight > b.weight; });
    const double gap = slot * .7;
    for (const Attack& a : chosen) {
        if (a.time < kEdge || a.time > lasts - kEdge) continue;
        if (std::any_of(map.orbs.begin(), map.orbs.end(), [&](const Orb& o) {
                return a.time > o.time - gap && a.time < o.end() + (o.type == OrbType::Hold ? rest : gap);
            }))
            continue;
        map.orbs.push_back({OrbType::Tap, a.time});
    }
    std::sort(map.orbs.begin(), map.orbs.end(), [](const Orb& a, const Orb& b) { return a.time < b.time; });
    place(map.orbs, look.size);
    return map;
}
