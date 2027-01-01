// How strong each range of the sound of a song is at each moment, from bass to treble, for what moves along with the music.
#pragma once
#include "engine/audio/sound_track.h"
#include <array>
#include <vector>

struct Spectrum {
    static constexpr int kBands = 32, kPerSecond = 60;
    using Levels = std::array<float, kBands>;  // 0 to 1, compared to the loudest moments of the song
    std::vector<std::array<unsigned char, kBands>> moments;
    Levels at(double time) const;  // zeros outside the song
};

// Takes a moment: call it away from the main thread.
Spectrum measureSpectrum(const SoundTrack& sound);
