// Who moves the other players of a match: those of other computers go where they say they are; the bots of a practice look for somebody.
#pragma once
#include "game/drills/walker.h"
#include "game/maps/ways.h"
#include "net/session.h"
#include <future>

class MatchPilot : public BotPilot {
public:
    MatchPilot(const Session& s, const World& w, std::shared_future<std::shared_ptr<const Ways>> ways, unsigned seed) : session_(s), world_(w), ways_(std::move(ways)), rng_(seed) {}
    double clock = 0;  // of the step
    Vec3 player;
    void appeared(int seat, const Vec3& at);

    void tick(float) override {}
    std::optional<Vec3> appear(size_t, const std::vector<Bot>&, const Vec3&) override { return {}; }  // only when the match says so
    void prepare(size_t which, Bot& b, float dt) override;
    Command drive(size_t which, const Bot& b, float dt) override;
    bool arrived(size_t, const Bot&) override { return false; }
    void died(size_t) override {}
private:
    bool sets(SpikeRun& run, const Bot& b);
    struct Place {
        Vec3 at;
        double since = -9;
        bool reloads = false;
        std::optional<SpikeRun> run;
    };
    std::array<Place, kSeats> places_;
    const Session& session_;
    const World& world_;
    std::shared_future<std::shared_ptr<const Ways>> ways_;
    std::mt19937 rng_;
    double looked_ = 0;
};
