#include "net/session.h"
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>

namespace {
    constexpr uint32_t kMagic = 0x314D4556;  // "VEM1": another number for another way to talk
    enum Kind { Hello = 'H', Ask = 'A', Welcome = 'W', Refuse = 'R', Frame = 'F', Bye = 'B' };
    constexpr double kEach = 1. / 64, kHelloEach = .5, kHelloMost = 20, kSilent = 10, kOpening = 60;  // seconds; kOpening: for its map
    constexpr double kBlows = 100;  // in a second
    constexpr size_t kPending = 32;  // who asked to come and did not prove where it is

    uint64_t randomKey() {
        uint64_t k = 0;
        while (!k) BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&k), sizeof k, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
        return k;
    }

    Writer begin(Kind kind, uint64_t key) {
        Writer w;
        w.number(kMagic, 4);
        w.u8(kind);
        w.number(key, 8);
        return w;
    }
}

Session::Session(Setup s) : setup_(std::move(s)) {
    setup_.name = cleanName(setup_.name);
    if (!online()) return;
    const uint32_t here = setup_.onlyHere ? findAddress("127.0.0.1", 0)->ip : 0;
    if (setup_.role == Role::Host) {
        if (!socket_.open(setup_.port, here)) failure_ = "Port " + std::to_string(setup_.port) + " is in use. Choose another one.";
        else if (!setup_.onlyHere) router_ = std::make_unique<PortOpener>(setup_.port);
        return;
    }
    const auto host = findAddress(setup_.address, kPort);
    if (!host) failure_ = "This address was not found.";
    else if (!socket_.open(0, here)) failure_ = "This computer has no network.";
    else peers_.push_back({*host});
}

Session::~Session() {
    for (const Peer& p : peers_)
        for (int k = 0; k < 3; k++) socket_.send(p.at, begin(Bye, p.key).bytes);  // one may get lost
}

void Session::open(std::vector<SpawnSpot> spots) {
    open_ = true;
    if (setup_.role == Role::Guest) return;
    match_ = std::make_unique<Match>(setup_.kind, std::move(spots), unsigned(randomKey()));
    news_.clear();
    me_ = match_->join(setup_.name, setup_.agent);
    match_->ready(me_);
    for (size_t k = 0; k < setup_.bots.size() && !online(); k++)
        if (const int seat = match_->join("Bot " + std::to_string(k + 1), setup_.bots[k]); seat >= 0) match_->ready(seat);
    copyStanding();
}

std::optional<PortOpener::View> Session::router() const {
    if (!router_) return {};
    return router_->view();
}

Address Session::own() const {
    Address a = ownAddressTo(*findAddress("8.8.8.8", 53));
    a.port = setup_.port;
    return a;
}

int Session::present() const {
    return int(std::count_if(standing_.seats.begin(), standing_.seats.end(), [](const Contender& c) { return c.here; }));
}

void Session::copyStanding() {
    if (match_) standing_ = {match_->phase(), match_->clock(), match_->winner(), match_->seats()};
}

void Session::spread() {
    for (const MatchEvent& e : std::exchange(match_->events, {})) {
        if (e.kind == MatchEvent::Spawn || e.kind == MatchEvent::Left) trails_[size_t(e.who)].clear();
        news_.push_back(e);
        for (Peer& p : peers_)
            if (p.seat >= 0 && (e.kind != MatchEvent::Shot || match_->seats()[size_t(p.seat)].ready)) p.link.push(e);
    }
}

void Session::shot(const Vec3& from, const Vec3& dir, int gun) {
    if (me_ < 0) return;
    MatchEvent e;
    e.kind = MatchEvent::Shot;
    e.who = me_;
    e.at = from;
    e.dir = dir;
    e.gun = gun;
    if (match_) {
        match_->fired(me_);
        match_->events.push_back(e);
    } else peers_[0].link.push(e);
}

void Session::hit(MatchEvent h) {
    h.kind = MatchEvent::Hurt;
    if (match_) match_->hit(h);
    else if (me_ >= 0) peers_[0].link.push(h);
}

void Session::drop(size_t which) {
    const int seat = peers_[which].seat;
    socket_.send(peers_[which].at, begin(Bye, peers_[which].key).bytes);
    peers_.erase(peers_.begin() + std::ptrdiff_t(which));
    if (seat >= 0) match_->leave(seat);
}

// Who wants to come first has to say again a number sent to its address: nobody takes a place in the name of another computer.
void Session::greet(Peer& p, Reader& r, double now) {
    const std::string name = cleanName(r.text()), agent = r.text();
    if (!r.good()) return;
    p.heard = now;
    if (p.seat < 0) {
        spread();
        p.seat = match_->join(name, agent);
        if (p.seat < 0) return socket_.send(p.at, begin(Refuse, p.key).bytes);
        trails_[size_t(p.seat)].clear();
        blows_[size_t(p.seat)] = kBlows;
        for (int k = 0; k < kSeats; k++) {
            const Contender& c = match_->seats()[size_t(k)];
            if (!c.here) continue;
            MatchEvent e;
            e.who = k;
            e.name = c.name;
            e.agent = c.agent;
            p.link.push(e);
            e.kind = MatchEvent::Spawn;
            e.at = c.pos;
            if (c.alive) p.link.push(e);
        }
        spread();
    }
    Writer w = begin(Welcome, p.key);
    w.u8(p.seat);
    w.u8(int(setup_.kind));
    w.text(setup_.map);
    socket_.send(p.at, w.bytes);
}

void Session::fromGuest(const Address& from, Reader& r, int kind, double now) {
    if (!match_) return;
    const uint64_t key = r.number(8);
    auto p = std::find_if(peers_.begin(), peers_.end(), [&](const Peer& q) { return q.at == from; });
    if (p == peers_.end()) {
        if (kind != Hello || !r.good()) return;
        const auto waits = [](const Peer& q) { return q.seat < 0; };
        if (size_t(std::count_if(peers_.begin(), peers_.end(), waits)) >= kPending) peers_.erase(std::find_if(peers_.begin(), peers_.end(), waits));
        peers_.push_back({from, randomKey(), -1, now});
        return socket_.send(from, begin(Ask, peers_.back().key).bytes);
    }
    if (key != p->key) {
        if (kind == Hello) socket_.send(from, begin(Ask, p->key).bytes);
        return;
    }
    if (kind == Hello) return greet(*p, r, now);
    if (p->seat < 0) return;
    if (kind == Bye) return drop(size_t(p - peers_.begin()));
    if (kind != Frame) return;
    const uint32_t number = uint32_t(r.number(4));
    const bool ready = r.u8() != 0;
    Motion m;
    std::vector<MatchEvent> said;
    if (!read(r, m) || !p->link.read(r, said)) return;
    p->heard = now;
    const int seat = p->seat;
    if (ready) match_->ready(seat);
    if (int32_t(number - p->last) > 0) {
        p->last = number;
        motions_[size_t(seat)] = m;
        trails_[size_t(seat)].heard(m, now);
        if (match_->seats()[size_t(seat)].alive) match_->stands(seat, m.pos);
    }
    for (MatchEvent& e : said) {
        if (e.kind == MatchEvent::Shot) {
            e.who = seat;
            match_->fired(seat);
            match_->events.push_back(e);
        } else if (e.kind == MatchEvent::Hurt && blows_[size_t(seat)] >= 1) {
            blows_[size_t(seat)]--;
            e.by = seat;  // it only speaks for itself
            match_->hit(e);
        }
    }
}

void Session::fromHost(Reader& r, int kind, double now) {
    Peer& host = peers_[0];
    const uint64_t key = r.number(8);
    if (!r.good()) return;
    if (kind == Ask && me_ < 0) {
        host.key = key;
        asked_ = -9;  // answers right away
        return;
    }
    if (key != host.key || !key) return;
    if (kind == Refuse && me_ < 0) failure_ = "The match is full.";
    if (kind == Bye && me_ >= 0) failure_ = "The host closed the match.";
    if (kind == Welcome && me_ < 0) {
        const int seat = r.within(0, kSeats - 1), which = r.within(0, int(MatchKind::Skirmish));
        const std::string map = r.text();
        if (!r.good()) return;
        me_ = seat;
        setup_.kind = MatchKind(which);
        setup_.map = map;
        host.heard = now;
    }
    if (kind != Frame || me_ < 0) return;
    const uint32_t number = uint32_t(r.number(4));
    Standing s;
    s.phase = MatchPhase(r.within(0, int(MatchPhase::Over)));
    s.clock = r.real(1e5f);
    s.winner = r.within(0, kSeats) - 1;
    const int here = int(r.number(2));
    std::array<Motion, kSeats> moves;
    for (int k = 0; k < kSeats && r.good(); k++) {
        if (!(here >> k & 1)) continue;
        Contender& c = s.seats[size_t(k)];
        c.here = true;
        c.alive = r.u8() != 0;
        c.kills = int(r.number(2));
        c.deaths = int(r.number(2));
        c.rounds = r.u8();
        read(r, moves[size_t(k)]);
        c.pos = moves[size_t(k)].pos;
    }
    std::vector<MatchEvent> said;
    if (!r.good() || !host.link.read(r, said)) return;
    host.heard = now;
    for (const MatchEvent& e : said) {
        Contender& c = standing_.seats[size_t(e.who)];
        if (e.kind == MatchEvent::Seat) c.name = e.name, c.agent = e.agent;
        if (e.kind == MatchEvent::Spawn || e.kind == MatchEvent::Left) trails_[size_t(e.who)].clear();
        news_.push_back(e);
    }
    if (int32_t(number - host.last) <= 0) return;
    host.last = number;
    for (int k = 0; k < kSeats; k++) {
        Contender& c = s.seats[size_t(k)];
        c.name = standing_.seats[size_t(k)].name;
        c.agent = standing_.seats[size_t(k)].agent;
        if (c.here && moves[size_t(k)].at) trails_[size_t(k)].heard(moves[size_t(k)], now);
    }
    standing_ = s;
}

void Session::receive(double now) {
    Address from;
    Packet bytes;
    // no more than this in one frame, whoever sends it
    for (int k = 0; k < 2000 && failure_.empty() && socket_.receive(from, bytes); k++) {
        Reader r(bytes.data(), bytes.size());
        if (uint32_t(r.number(4)) != kMagic) continue;
        const int kind = r.u8();
        if (setup_.role == Role::Host) fromGuest(from, r, kind, now);
        else if (from == peers_[0].at) fromHost(r, kind, now);
    }
}

void Session::frames(const Motion& mine, double now) {
    if (now - sent_ < kEach) return;
    sent_ = std::max(sent_ + kEach, now - kEach);
    count_++;
    if (setup_.role == Role::Guest) {
        Writer w = begin(Frame, peers_[0].key);
        w.number(count_, 4);
        w.u8(open_);
        write(w, mine);
        peers_[0].link.write(w);
        return socket_.send(peers_[0].at, w.bytes);
    }
    motions_[size_t(me_)] = mine;
    Writer all;
    all.number(count_, 4);
    all.u8(int(match_->phase()));
    all.real(match_->clock());
    all.u8(match_->winner() + 1);
    int here = 0;
    for (int k = 0; k < kSeats; k++) here |= match_->seats()[size_t(k)].here << k;
    all.number(uint64_t(here), 2);
    for (int k = 0; k < kSeats; k++) {
        const Contender& c = match_->seats()[size_t(k)];
        if (!c.here) continue;
        all.u8(c.alive);
        all.number(uint64_t(c.kills), 2);
        all.number(uint64_t(c.deaths), 2);
        all.u8(c.rounds);
        write(all, motions_[size_t(k)]);
    }
    for (Peer& p : peers_) {
        if (p.seat < 0) continue;
        Writer w = begin(Frame, p.key);
        w.bytes.insert(w.bytes.end(), all.bytes.begin(), all.bytes.end());
        p.link.write(w);
        socket_.send(p.at, w.bytes);
    }
}

void Session::step(double now, const Motion& mine) {
    if (!failure_.empty()) return;
    if (began_ < 0) began_ = last_ = now;
    const double gap = now - last_;
    last_ = now;
    // while this computer opens a map it hears nobody: that is not their silence
    if (gap > 1) for (Peer& p : peers_) p.heard += gap;
    Motion m = mine;
    m.at = uint32_t((now - began_) * 1000) + 1;
    if (online()) receive(now);
    if (setup_.role == Role::Guest) {
        if (!failure_.empty()) return;
        Peer& host = peers_[0];
        if (me_ >= 0) {
            if (now - host.heard > kSilent || host.link.lost()) failure_ = "The connection to the host was lost.";
            else frames(m, now);
        } else if (now - began_ > kHelloMost) failure_ = "Nobody answered there. The host may be closed, or its port.";
        else if (now - asked_ > kHelloEach) {
            asked_ = now;
            Writer w = begin(Hello, host.key);
            w.text(setup_.name);
            w.text(setup_.agent);
            socket_.send(host.at, w.bytes);
        }
        return;
    }
    if (!match_) return;
    match_->stands(me_, m.pos);
    for (double& b : blows_) b = std::min(kBlows, b + gap * kBlows);
    for (size_t k = peers_.size(); k--;)
        if (const Peer& p = peers_[k]; now - p.heard > (p.seat >= 0 && !match_->seats()[size_t(p.seat)].ready ? kOpening : kSilent) || p.link.lost()) drop(k);
    match_->step(float(std::min(gap, .25)));
    spread();
    copyStanding();
    if (online()) frames(m, now);
}
