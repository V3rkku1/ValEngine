// What travels between the players of a match, in packets that may get lost, repeated or out of order, and that anybody can send: what
// comes out of a Reader was checked, and what does not make sense is not used.
#pragma once
#include "game/match/match.h"
#include <deque>

using Packet = std::vector<uint8_t>;
inline constexpr size_t kLargestPacket = 1200;  // fits in every connection without being cut in two
inline constexpr size_t kLongestName = 16;

class Writer {
public:
    Packet bytes;
    void u8(int v) { bytes.push_back(uint8_t(v)); }
    void number(uint64_t v, int size) { for (int k = 0; k < size; k++) u8(int(v >> 8 * k & 255)); }
    void real(float v);
    void vec(const Vec3& v) { real(v.x), real(v.y), real(v.z); }
    void text(const std::string& s);
};

class Reader {
public:
    Reader(const uint8_t* from, size_t size) : at_(from), end_(from + size) {}
    bool good() const { return good_; }
    bool fail() { return good_ = false; }
    int u8() { return int(number(1)); }
    uint64_t number(int size);
    int within(int least, int most);  // one byte
    float real(float most);  // from -most to most
    Vec3 vec(float most);
    std::string text();  // only letters that can be seen
private:
    const uint8_t *at_, *end_;
    bool good_ = true;
};

std::string cleanName(const std::string& s);

// How a player is at one instant.
struct Motion {
    Vec3 pos, vel;
    float yaw = 0, pitch = 0, height = 196;
    int gun = 0;  // BotGun
    bool ground = true, zoomed = false, reloads = false;
    uint32_t at = 0;  // ms, in the clock of who moves
};
void write(Writer& w, const Motion& m);
bool read(Reader& r, Motion& m);
void write(Writer& w, const MatchEvent& e);
bool read(Reader& r, MatchEvent& e);

// Somebody far away, between what was heard of it: a little late, so that there is always something to go to.
class Trail {
public:
    static constexpr double kLate = .05;  // seconds
    void heard(const Motion& m, double now);
    std::optional<Motion> at(double now) const;
    void clear() { heard_.clear(); }
private:
    std::deque<Motion> heard_;
    double offset_ = 0, last_ = 0;  // of the other clock; of the last one heard
};

// The events get there all of them, once and in order: each packet carries again the ones the other side did not say it has.
class Link {
public:
    static constexpr size_t kMost = 2000;
    void push(const MatchEvent& e);
    bool lost() const { return waiting_.size() > kMost; }  // the other side stopped answering
    void write(Writer& w, size_t largest = kLargestPacket) const;
    bool read(Reader& r, std::vector<MatchEvent>& fresh);
private:
    std::deque<Packet> waiting_;
    uint32_t first_ = 1, had_ = 0;  // number of the oldest one waiting; the last one that came
};
