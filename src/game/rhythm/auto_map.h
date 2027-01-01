// The first version of a new beatmap, made by listening to the song: finds the BPM and the first beat, puts taps on the beats and
// other strong attacks, and holds on long notes, such as a voice. The person goes on from there in the editor.
#pragma once
#include "engine/audio/sound_track.h"
#include "game/rhythm/beatmap.h"

struct AutoMap {
    float bpm = 0, firstBeat = 0;  // bpm 0: no beat was found
    std::vector<Orb> orbs;
};

// look: preparation and size of the orbs. Takes a moment: call it away from the main thread.
AutoMap listenToSong(const SoundTrack& sound, const Beatmap& look);
