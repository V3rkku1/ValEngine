// The sound of a song in memory: what both speakers share and what sets them apart.
#pragma once
#include <vector>

struct SoundTrack {
    int rate = 0;  // samples per second
    std::vector<float> middle, side;  // half the sum and half the difference of left and right; voices are usually in the middle
};
