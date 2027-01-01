// The sound of the game in the last three seconds before a round: a beep for each second and one when it starts. Any mode that
// makes the player wait calls update on every frame of the wait, and reset when it is interrupted.
#pragma once
#include "engine/audio/sound.h"
#include <array>

class Countdown {
public:
    static constexpr double kSeconds = 3;

    void load(const SoundEvent& whole);  // the sound of the game, with the four beeps one second apart
    void update(Sound& sound, double left);  // left: seconds until the start; 0 or less after it
    void reset() { last_ = 0; }

private:
    std::array<SoundEvent, 4> beeps_;  // 3, 2, 1 and the start
    int last_ = 0;  // second of the last beep; 0 when there is no countdown
};
