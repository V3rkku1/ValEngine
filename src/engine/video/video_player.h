// Plays a video file, with its sound, into a texture. Decoding, sound output and synchronization are done by Windows (Media
// Foundation); the application only asks for the image of each frame.
#pragma once
#include "engine/audio/sound_track.h"
#include <d3d11.h>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

class VideoPlayer {
public:
    VideoPlayer();
    ~VideoPlayer();
    bool init(ID3D11Device* device, std::string& error);
    // Paused at the start; follow with isReady and error. onlySound: nothing of the image is decoded, so it is light and moves to
    // another moment at once.
    void open(const std::filesystem::path& file, bool onlySound = false);
    bool isOnlySound() const;
    void close();
    void update(bool wantsImage = true);  // once per frame: brings the newest image. Without it, only the first one, and the sound goes on

    void play();
    void pause();
    void seek(double seconds);
    void setRate(double rate);
    void setVolume(float volume);

    bool isReady() const;  // there is an image to show, or sound to play when only that was asked
    bool isPlaying() const;
    bool isSeeking() const;
    bool hasEnded() const;
    double time() const;
    double duration() const;
    float aspect() const;
    ID3D11ShaderResourceView* image() const;  // null until isReady
    const std::string& error() const;

private:
    struct Data;
    std::unique_ptr<Data> d_;
};

// Loudest sample of each slice of the sound, from 0 to 1. Takes a while: call it away from the main thread.
std::vector<float> readAudioPeaks(const std::filesystem::path& file, int slicesPerSecond);
// All the sound, with about 24000 samples per second. The same goes for it.
SoundTrack readSoundTrack(const std::filesystem::path& file);
