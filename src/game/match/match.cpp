#include "game/match/match.h"
#include <algorithm>
#include <cmath>

namespace {
    constexpr float kRespawn = 1.5f, kSafe = 5;  // Comp_RespawnAfterDeath, with the numbers of the deathmatch
    // SkirmishGameMode: half a second after the time is over, Debuff_OvertimePenalty takes life from everybody until somebody dies
    constexpr float kGrace = .5f, kDrainEvery = 1.5f, kDrain = 10;
    constexpr float kMostDamage = 1000;

    float away(const Vec3& a, const Vec3& b) { return std::sqrt(dot(a - b, a - b)); }
}

const MatchRules& rulesOf(MatchKind kind) {
    static constexpr MatchRules kDeathmatch{"DEATHMATCH", kSeats, 40, 5, 5, 540, 0, 6.9f, false};
    static constexpr MatchRules kSkirmish{"SKIRMISH 1V1", 2, 10, 15, 4, 90, 5, 5, true};
    return kind == MatchKind::Skirmish ? kSkirmish : kDeathmatch;
}

Match::Match(MatchKind kind, std::vector<SpawnSpot> spots, unsigned seed) : kind_(kind), rules_(rulesOf(kind)), spots_(std::move(spots)), rng_(seed) {
    if (spots_.empty()) spots_.emplace_back();
    // the two ends of the map: what is closer to the first spot, and what is closer to the one farthest from it
    const Vec3 one = spots_[0].pos;
    const Vec3 other = std::max_element(spots_.begin(), spots_.end(), [&](const auto& a, const auto& b) { return away(a.pos, one) < away(b.pos, one); })->pos;
    for (const SpawnSpot& s : spots_) sides_[away(s.pos, other) < away(s.pos, one)].push_back(s);
    if (sides_[1].empty()) sides_[1] = sides_[0];
}

int Match::join(const std::string& name, const std::string& agent) {
    for (int k = 0; k < rules_.seats; k++) {
        Contender& c = seats_[size_t(k)];
        if (c.here) continue;
        c = {};
        c.here = true;
        c.name = name;
        c.agent = agent;
        c.down = kRespawn;
        MatchEvent e;
        e.kind = MatchEvent::Seat;
        e.who = k;
        e.name = name;
        e.agent = agent;
        events.push_back(e);
        return k;
    }
    return -1;
}

void Match::ready(int who) { seats_[size_t(who)].ready = seats_[size_t(who)].here; }

void Match::leave(int who) {
    if (!seats_[size_t(who)].here) return;
    seats_[size_t(who)] = {};
    MatchEvent e;
    e.kind = MatchEvent::Left;
    e.who = who;
    events.push_back(e);
}

void Match::stands(int who, const Vec3& at) { seats_[size_t(who)].pos = at; }

int Match::living() const { return int(std::count_if(seats_.begin(), seats_.end(), [](const Contender& c) { return c.alive; })); }

// In the skirmish, each one at its end. In the deathmatch, one of the places farthest from everybody.
SpawnSpot Match::place(int who) {
    if (rules_.rounds) {
        const auto& side = sides_[who & 1];
        return side[rng_() % side.size()];
    }
    std::vector<std::pair<float, size_t>> far;
    for (size_t i = 0; i < spots_.size(); i++) {
        float nearest = 1e9f;
        for (int k = 0; k < kSeats; k++)
            if (k != who && seats_[size_t(k)].alive) nearest = std::min(nearest, away(seats_[size_t(k)].pos, spots_[i].pos));
        far.emplace_back(-nearest, i);
    }
    std::shuffle(far.begin(), far.end(), rng_);
    std::stable_sort(far.begin(), far.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return spots_[far[rng_() % std::max<size_t>(1, far.size() / 4)].second];
}

void Match::spawn(int who) {
    Contender& c = seats_[size_t(who)];
    const SpawnSpot s = place(who);
    c.alive = true;
    c.life = 150;
    c.safe = rules_.rounds ? 0 : kSafe;
    c.pos = s.pos;
    MatchEvent e;
    e.kind = MatchEvent::Spawn;
    e.who = who;
    e.at = s.pos;
    e.yaw = s.yaw;
    events.push_back(e);
}

void Match::restart() {
    for (Contender& c : seats_) c.kills = c.deaths = c.rounds = 0;
    round(rules_.firstBuy);
}

void Match::round(float buy) {
    phase_ = MatchPhase::Buy;
    clock_ = buy;
    drain_ = 0;
    winner_ = -1;
    for (Contender& c : seats_) c.alive = false;
    for (int k = 0; k < kSeats; k++)
        if (seats_[size_t(k)].ready) spawn(k);
}

void Match::finish(int winner) {
    winner_ = winner;
    if (rules_.rounds && winner >= 0) seats_[size_t(winner)].rounds++;
    const bool ends = !rules_.rounds || (winner >= 0 && seats_[size_t(winner)].rounds >= rules_.wins);
    phase_ = ends ? MatchPhase::Over : MatchPhase::After;
    clock_ = ends ? rules_.over : rules_.after;
}

void Match::hurt(const MatchEvent& h) {
    Contender& c = seats_[size_t(h.who)];
    MatchEvent e = h;
    e.kind = MatchEvent::Hurt;
    c.life = std::max(0.f, c.life - h.damage);
    e.left = c.life;
    events.push_back(e);
    if (c.life > 0) return;
    c.alive = false;
    c.down = 0;
    c.deaths++;
    if (h.by < 0) return;
    Contender& k = seats_[size_t(h.by)];
    k.kills++;
    if (!rules_.rounds && k.alive) k.life = 150;  // what the health pack of the dead one gives
}

// Whoever shoots says whom it hit.
// shortcut: its word is taken for the aim and the damage, which is enough among friends; the host has to cast the bullets again before strangers play
void Match::hit(MatchEvent h) {
    const auto sits = [](int k) { return k >= 0 && k < kSeats; };
    if (phase_ != MatchPhase::Playing || !sits(h.who) || !seats_[size_t(h.who)].alive) return;
    if (!(h.damage > 0) || h.damage > kMostDamage) return;
    if (h.by == h.who) h.by = -1;
    if (h.by >= 0 && (!sits(h.by) || !seats_[size_t(h.by)].alive)) return;
    if (h.by >= 0) fired(h.by);
    if (h.by >= 0 && seats_[size_t(h.who)].safe > 0) return;
    hurt(h);
    if (seats_[size_t(h.who)].alive) return;
    if (!rules_.rounds) {
        if (h.by >= 0 && seats_[size_t(h.by)].kills >= rules_.wins) finish(h.by);
        return;
    }
    for (int k = 0; k < rules_.seats; k++)
        if (seats_[size_t(k)].alive) return finish(k);
    finish(-1);
}

void Match::step(float dt) {
    const auto present = std::count_if(seats_.begin(), seats_.end(), [](const Contender& c) { return c.ready; });
    for (Contender& c : seats_) {
        if (!c.alive) c.down += dt;
        c.safe = std::max(0.f, c.safe - dt);
    }
    const auto bringBack = [&] {
        for (int k = 0; k < kSeats; k++)
            if (const Contender& c = seats_[size_t(k)]; c.ready && !c.alive && c.down >= kRespawn) spawn(k);
    };
    if (present < 2) {
        // alone: walks around until somebody comes
        phase_ = MatchPhase::Waiting;
        clock_ = 0;
        return bringBack();
    }
    if (phase_ == MatchPhase::Waiting) return restart();
    clock_ -= dt;
    switch (phase_) {
    case MatchPhase::Buy:
        if (!rules_.rounds) bringBack();
        if (clock_ > 0) return;
        phase_ = MatchPhase::Playing;
        clock_ = rules_.length;
        return;
    case MatchPhase::Playing:
        if (!rules_.rounds) {
            if (clock_ > 0) return bringBack();
            int best = -1, second = -1;  // a tie at the top has no winner
            for (int k = 0; k < kSeats; k++)
                if (const Contender& c = seats_[size_t(k)]; c.here && (best < 0 || c.kills >= seats_[size_t(best)].kills)) second = best, best = k;
            return finish(second >= 0 && seats_[size_t(second)].kills == seats_[size_t(best)].kills ? -1 : best);
        }
        if (clock_ > -kGrace || (drain_ -= dt) > 0) return;
        drain_ = kDrainEvery;
        for (int k = 0; k < rules_.seats; k++) {
            if (!seats_[size_t(k)].alive) continue;
            MatchEvent e;
            e.who = k;
            e.at = seats_[size_t(k)].pos;
            e.dir = {0, 0, -1};
            e.damage = kDrain;
            hurt(e);
        }
        if (living() < 2) {
            const auto last = std::find_if(seats_.begin(), seats_.end(), [](const Contender& c) { return c.alive; });
            finish(last == seats_.end() ? -1 : int(last - seats_.begin()));
        }
        return;
    case MatchPhase::After:
        if (clock_ <= 0) round(rules_.buy);
        return;
    case MatchPhase::Over:
        if (clock_ <= 0) restart();
        return;
    default: return;
    }
}
