#include "game/match/wire.h"
#include <algorithm>
#include <bit>
#include <cmath>

namespace {
    constexpr float kFar = 1e6f, kFast = 1e5f, kTurn = 7;
}

void Writer::real(float v) { number(std::bit_cast<uint32_t>(v), 4); }

void Writer::text(const std::string& s) {
    const size_t n = std::min<size_t>(s.size(), 255);
    u8(int(n));
    bytes.insert(bytes.end(), s.begin(), s.begin() + std::ptrdiff_t(n));
}

uint64_t Reader::number(int size) {
    if (!good_ || end_ - at_ < size) {
        fail();
        return 0;
    }
    uint64_t v = 0;
    for (int k = 0; k < size; k++) v |= uint64_t(*at_++) << 8 * k;
    return v;
}

int Reader::within(int least, int most) {
    const int v = u8();
    if (v < least || v > most) fail();
    return good_ ? v : least;
}

float Reader::real(float most) {
    const float v = std::bit_cast<float>(uint32_t(number(4)));
    if (!(std::fabs(v) <= most)) fail();  // also what is not a number
    return good_ ? v : 0;
}

Vec3 Reader::vec(float most) {
    const float x = real(most), y = real(most), z = real(most);
    return {x, y, z};
}

std::string Reader::text() {
    const int n = u8();
    if (!good_ || end_ - at_ < n) {
        fail();
        return {};
    }
    std::string s(at_, at_ + n);
    at_ += n;
    std::erase_if(s, [](char c) { return c < ' ' || c > '~'; });
    return s;
}

std::string cleanName(const std::string& s) {
    std::string r = s;
    std::erase_if(r, [](char c) { return c < ' ' || c > '~'; });
    r = r.substr(0, kLongestName);
    return r.find_first_not_of(' ') == r.npos ? "Player" : r;
}

void write(Writer& w, const Motion& m) {
    w.vec(m.pos);
    w.vec(m.vel);
    w.real(m.yaw);
    w.real(m.pitch);
    w.real(m.height);
    w.u8(m.gun);
    w.u8(int(m.ground) | m.zoomed << 1 | m.reloads << 2);
    w.number(m.at, 4);
}

bool read(Reader& r, Motion& m) {
    m.pos = r.vec(kFar);
    m.vel = r.vec(kFast);
    m.yaw = r.real(kTurn);
    m.pitch = r.real(kTurn);
    m.height = std::clamp(r.real(1000), 100.f, 200.f);
    m.gun = r.within(0, kBotGuns - 1);
    const int flags = r.u8();
    m.ground = flags & 1;
    m.zoomed = flags & 2;
    m.reloads = flags & 4;
    m.at = uint32_t(r.number(4));
    return r.good();
}

void write(Writer& w, const MatchEvent& e) {
    w.u8(e.kind);
    w.u8(e.who + 1);
    switch (e.kind) {
    case MatchEvent::Seat:
        w.text(e.name);
        w.text(e.agent);
        break;
    case MatchEvent::Spawn:
        w.vec(e.at);
        w.real(e.yaw);
        break;
    case MatchEvent::Hurt:
        w.u8(e.by + 1);
        w.u8(e.region);
        w.real(e.damage);
        w.real(e.left);
        w.u8(e.wall);
        [[fallthrough]];
    case MatchEvent::Shot:
        w.u8(e.gun);
        w.vec(e.at);
        w.vec(e.dir);
        break;
    default: break;
    }
}

bool read(Reader& r, MatchEvent& e) {
    e = {};
    e.kind = MatchEvent::Kind(r.within(0, MatchEvent::kKinds - 1));
    e.who = r.within(1, kSeats) - 1;
    switch (e.kind) {
    case MatchEvent::Seat:
        e.name = cleanName(r.text());
        e.agent = r.text();
        break;
    case MatchEvent::Spawn:
        e.at = r.vec(kFar);
        e.yaw = r.real(kTurn);
        break;
    case MatchEvent::Hurt:
        e.by = r.within(0, kSeats) - 1;
        e.region = r.within(Body, Leg);
        e.damage = r.real(1000);
        e.left = r.real(1000);
        e.wall = r.u8() != 0;
        [[fallthrough]];
    case MatchEvent::Shot: {
        e.gun = r.within(0, kKnifeGun);
        e.at = r.vec(kFar);
        e.dir = r.vec(2);
        const float n = std::sqrt(dot(e.dir, e.dir));
        if (n < .1f) return r.fail();
        e.dir = e.dir * (1 / n);
        break;
    }
    default: break;
    }
    return r.good();
}

void Trail::heard(const Motion& m, double now) {
    if (!heard_.empty() && int32_t(m.at - heard_.back().at) <= 0) return;  // late, or again
    const double behind = now - m.at * .001;
    // the quickest packet says how far the clocks are; slowly forgotten, as they do not run exactly alike
    offset_ = heard_.empty() ? behind : std::min(behind, offset_ + (now - last_) * .005);
    last_ = now;
    heard_.push_back(m);
    while (heard_.size() > 64) heard_.pop_front();
}

std::optional<Motion> Trail::at(double now) const {
    if (heard_.empty()) return {};
    const double t = (now - offset_ - kLate) * 1000;
    const auto next = std::find_if(heard_.begin(), heard_.end(), [&](const Motion& m) { return m.at >= t; });
    if (next == heard_.begin()) return *next;
    if (next == heard_.end()) {
        // nothing newer: goes on a little the way it was going
        Motion m = heard_.back();
        m.pos = m.pos + m.vel * float(std::min(.1, (t - m.at) * .001));
        return m;
    }
    const Motion &a = *(next - 1), &b = *next;
    const Vec3 d = b.pos - a.pos;
    Motion m = b;
    if (dot(d, d) > 300 * 300) return m;  // appeared somewhere else
    const float k = float((t - a.at) / (double(b.at) - a.at));
    m.pos = a.pos + d * k;
    m.vel = a.vel + (b.vel - a.vel) * k;
    m.yaw = a.yaw + std::remainder(b.yaw - a.yaw, 6.28318531f) * k;
    m.pitch = a.pitch + (b.pitch - a.pitch) * k;
    m.height = a.height + (b.height - a.height) * k;
    return m;
}

void Link::push(const MatchEvent& e) {
    Writer w;
    ::write(w, e);
    waiting_.push_back(std::move(w.bytes));
}

void Link::write(Writer& w, size_t largest) const {
    w.number(had_, 4);
    w.number(first_, 4);
    const size_t count = w.bytes.size();
    w.u8(0);
    for (const Packet& e : waiting_) {
        if (w.bytes.size() + e.size() > largest || w.bytes[count] == 255) break;
        w.bytes.insert(w.bytes.end(), e.begin(), e.end());
        w.bytes[count]++;
    }
}

bool Link::read(Reader& r, std::vector<MatchEvent>& fresh) {
    const uint32_t has = uint32_t(r.number(4)), first = uint32_t(r.number(4));
    const int count = r.u8();
    std::vector<MatchEvent> all;
    for (int k = 0; k < count && r.good(); k++) ::read(r, all.emplace_back());
    if (!r.good()) return false;
    while (!waiting_.empty() && int32_t(has - first_) >= 0) waiting_.pop_front(), first_++;
    for (size_t k = 0; k < all.size(); k++)
        if (first + uint32_t(k) == had_ + 1) had_++, fresh.push_back(all[k]);
    return true;
}
