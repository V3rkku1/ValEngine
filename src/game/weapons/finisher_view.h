// The finisher of a skin: what the last one to die in a round goes through. Everything comes from finishers/<skin>.finisher (format in
// tools/extractor/Weapons/Weapon.Finishers.cs).
#pragma once
#include "game/spike/spike_view.h"

class FinisherView {
public:
    static constexpr const char* kVersion = "TRF1";
    bool init(Renderer& v, const std::filesystem::path& file, size_t bones, std::string& error);  // bones: of the bodies of the bots
    bool isReady() const { return data_ != nullptr; }  // false too for a skin without one
    bool hasLooks() const;  // something of it is seen besides the body
    void clear();

    // Who dies: what its body does, how long it stays and whether it turns to who killed it.
    const BotClip* clip() const;
    float hides() const;  // seconds; below 0: it stays
    bool turns() const;

    void begin(const Vec3& at, float yaw, Sound* sound, const SpikeView::Ear& ear);
    void end(Sound* sound);
    void draw(Renderer& v, const SpikeView::Frame& f, const std::vector<std::string>& names, const std::vector<Matrix>& victim);
private:
    struct Data;
    std::shared_ptr<Data> data_;
    Painter pi_;
    Particles fx_;
    bool on_ = false;
    float t_ = 0;
    Matrix ground_{};
};
