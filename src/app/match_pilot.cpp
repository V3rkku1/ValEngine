#include "app/match_pilot.h"
#include <cmath>

void MatchPilot::appeared(int seat, const Vec3& at) { places_[size_t(seat)] = {at, clock}; }

void MatchPilot::prepare(size_t which, Bot& b, float) {
    Place& p = places_[which];
    if (!b.puppet) {
        b.dozes = b.holdsFire = session_.now().phase != MatchPhase::Playing;
        b.zoomed = isSniper(b.gun) && b.seesPlayer && b.aware;
        if (p.run) b.faces = p.run->faces(b.j.pos);
        return;
    }
    const auto m = session_.of(int(which), clock);
    if (!m) return;
    // it may not know yet that it appeared, and still be telling of the place where it died
    constexpr double kLearns = .6;
    constexpr float kRuns = 500;
    if (const Vec3 d = m->pos - p.at; clock - p.since < kLearns && dot(d, d) > kRuns * kRuns) return;
    b.j.pos = m->pos;
    b.j.vel = m->vel;
    b.j.onGround = m->ground;
    b.j.height = m->height;
    b.yaw = m->yaw;
    b.motion.pitch = m->pitch;
    b.zoomed = m->zoomed;
    b.gun = BotGun(m->gun);
    if (std::exchange(p.reloads, m->reloads) != m->reloads && m->reloads) b.tReload = 0;
}

// Somewhere to go: where the player is, or any place. One search at a time, for the image not to stop.
bool MatchPilot::sets(SpikeRun& run, const Bot& b) {
    using namespace std::chrono_literals;
    constexpr double kEach = .05;
    if (clock - looked_ < kEach || !ways_.valid() || ways_.wait_for(0s) != std::future_status::ready || ways_.get()->empty()) return false;
    looked_ = clock;
    const Ways& ways = *ways_.get();
    const bool hunts = session_.rules().rounds || rng_() % 3 == 0;
    auto path = ways.walk(world_, b.j.pos, hunts ? player : ways.at(int(rng_() % ways.size())));
    return !path.empty() && run.begin(std::move(path), b.yaw);
}

Command MatchPilot::drive(size_t which, const Bot& b, float dt) {
    Place& p = places_[which];
    Command c;
    c.yaw = b.yaw;
    if (session_.now().phase != MatchPhase::Playing) return c;
    if (b.aware && b.seesPlayer) {
        // stands still to shoot, and goes to a side between two bursts
        p.run.reset();
        c.side = b.wait > .12f && b.nShot > 0 ? b.side : 0;
        return c;
    }
    if (!p.run || p.run->there() || p.run->stuck()) {
        p.run.reset();
        if (SpikeRun run; sets(run, b)) p.run = run;
        else return c;
    }
    return p.run->move(b, dt);
}
