// A match between people, or against bots: deathmatch, and the skirmish of one against one. This is the side that decides: who is alive, how
// much life each one has left, where they appear and who wins. It runs in the computer of who hosts; the others are told by events
// (game/match/wire.h). Only rules: no video, sound, window or network.
#pragma once
#include "game/bots/bots.h"
#include <cstdint>
#include <string>

enum class MatchKind : uint8_t { Deathmatch, Skirmish };
enum class MatchPhase : uint8_t { Waiting, Buy, Playing, After, Over };  // After: of a round; Over: of the match

inline constexpr int kSeats = 14;
inline constexpr int kKnifeGun = kBotGuns;  // in place of a BotGun

// The numbers of DeathmatchGameMode and SkirmishGameMode. Seconds.
struct MatchRules {
    const char* title;
    int seats, wins;  // wins: kills, or rounds
    float firstBuy, buy, length, after, over;
    bool rounds;
};
const MatchRules& rulesOf(MatchKind kind);

struct SpawnSpot {
    Vec3 pos;
    float yaw = 0;
};

// What happened, to be seen and heard by everybody.
struct MatchEvent {
    enum Kind : uint8_t { Seat, Left, Spawn, Hurt, Shot, kKinds } kind = Seat;
    int who = -1, by = -1;  // seats; by -1: nobody, as the end of the time or a fall
    int region = Body, gun = 0;  // gun: a BotGun or kKnifeGun
    float damage = 0, left = 0, yaw = 0;  // left: life after the damage; zero: it died
    Vec3 at, dir;  // of the bullet, or of who appears
    bool wall = false;  // through one
    std::string name, agent;  // of who sits; agent: the name of its file
};

struct Contender {
    std::string name, agent;
    bool here = false, ready = false, alive = false;  // ready: its map is open
    float life = 0, down = 0;  // down: seconds since it died
    float safe = 0;  // seconds in which nothing hurts it: who has just appeared and did not shoot yet
    int kills = 0, deaths = 0, rounds = 0;
    Vec3 pos;
};

class Match {
public:
    Match(MatchKind kind, std::vector<SpawnSpot> spots, unsigned seed);
    int join(const std::string& name, const std::string& agent);  // its seat; -1: full
    void ready(int who);
    void leave(int who);
    void stands(int who, const Vec3& at);  // where it is now: nobody appears next to another
    void fired(int who) { seats_[size_t(who)].safe = 0; }
    void hit(MatchEvent h);  // what one player says it did to another, or to itself
    void step(float dt);
    std::vector<MatchEvent> events;  // since the last read; the reader empties it

    const MatchRules& rules() const { return rules_; }
    MatchKind kind() const { return kind_; }
    MatchPhase phase() const { return phase_; }
    float clock() const { return clock_; }  // seconds left; below zero in the overtime of a round
    int winner() const { return winner_; }  // of the round or of the match that just ended; -1: nobody
    int score(int who) const { return rules_.rounds ? seats_[size_t(who)].rounds : seats_[size_t(who)].kills; }
    const std::array<Contender, kSeats>& seats() const { return seats_; }
private:
    void restart();
    void round(float buy);
    void spawn(int who);
    void hurt(const MatchEvent& h);
    void finish(int winner);
    int living() const;
    SpawnSpot place(int who);

    const MatchKind kind_;
    const MatchRules& rules_;
    std::vector<SpawnSpot> spots_, sides_[2];
    std::array<Contender, kSeats> seats_;
    std::mt19937 rng_;
    MatchPhase phase_ = MatchPhase::Waiting;
    float clock_ = 0, drain_ = 0;
    int winner_ = -1;
};
