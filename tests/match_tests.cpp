// The rules of the matches, what travels between the players, and two of them playing through a real socket of this computer.
#include "net/session.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <limits>
#include <winsock2.h>

static int failures = 0;

static void verifies(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "ok   " : "FAIL", name);
    failures += !ok;
}

static MatchEvent blow(int by, int who, float damage) {
    MatchEvent e;
    e.kind = MatchEvent::Hurt;
    e.by = by;
    e.who = who;
    e.damage = damage;
    e.dir = {1, 0, 0};
    return e;
}

static const std::vector<SpawnSpot> kSpots{{{-2000, 0, 0}, 0}, {{2000, 0, 0}, 3}, {{-1900, 100, 0}, 0}, {{1900, 100, 0}, 3}, {{0, 3000, 0}, 0}, {{0, -3000, 0}, 0}};

static void pass(Match& m, float seconds) { for (float t = 0; t < seconds; t += .05f) m.step(.05f); }

static void deathmatch() {
    Match m(MatchKind::Deathmatch, kSpots, 1);
    const int a = m.join("A", ""), b = m.join("B", "");
    m.ready(a);
    m.step(.01f);
    verifies("alone: waits, alive", m.phase() == MatchPhase::Waiting && m.seats()[0].alive);
    m.ready(b);
    m.step(.01f);
    verifies("two: the time to buy", m.phase() == MatchPhase::Buy && m.seats()[1].alive);
    m.hit(blow(a, b, 200));
    verifies("nobody is hurt before it starts", m.seats()[1].life == 150);
    pass(m, 5.1f);
    verifies("it starts", m.phase() == MatchPhase::Playing && m.clock() > 539);
    m.hit(blow(a, b, 100));
    verifies("the damage is taken", m.seats()[1].life == 50);
    m.hit(blow(b, a, 30));
    m.hit(blow(a, b, 60));
    verifies("a kill counts, and heals", !m.seats()[1].alive && m.seats()[0].kills == 1 && m.seats()[1].deaths == 1 && m.seats()[0].life == 150);
    m.hit(blow(b, a, 60));
    verifies("the dead do not shoot", m.seats()[0].life == 150);
    pass(m, 1.2f);
    verifies("not back yet", !m.seats()[1].alive);
    pass(m, .5f);
    verifies("back after 1.5 s, far from the other", m.seats()[1].alive && std::fabs(m.seats()[1].pos.x - m.seats()[0].pos.x) + std::fabs(m.seats()[1].pos.y - m.seats()[0].pos.y) > 1000);
    m.hit(blow(a, b, 200));
    verifies("who has just appeared is safe", m.seats()[1].life == 150);
    m.fired(b);
    m.hit(blow(a, b, 200));
    verifies("until it shoots", !m.seats()[1].alive);
    m.hit(blow(a, 99, 10));
    m.hit(blow(a, a, std::numeric_limits<float>::quiet_NaN()));
    m.hit(blow(a, a, 200));
    verifies("who falls dies, and nobody wins it", !m.seats()[0].alive && m.seats()[0].kills == 2 && m.seats()[1].kills == 0);
    for (int k = 2; k < 40; k++) {
        pass(m, 1.6f);
        m.fired(b);
        m.hit(blow(a, b, 200));
    }
    verifies("forty kills win", m.phase() == MatchPhase::Over && m.winner() == a);
    pass(m, 7);
    verifies("and another one begins", m.phase() == MatchPhase::Buy && m.seats()[0].kills == 0);
    pass(m, 5.1f);
    pass(m, 541);
    verifies("time over with a tie: nobody", m.phase() == MatchPhase::Over && m.winner() == -1);
    m.leave(b);
    m.step(.01f);
    verifies("alone again", m.phase() == MatchPhase::Waiting);
}

static void skirmish() {
    Match m(MatchKind::Skirmish, kSpots, 1);
    for (int k = 0; k < 2; k++) m.ready(m.join("P", ""));
    verifies("only two fit", m.join("C", "") == -1);
    m.step(.01f);
    verifies("each at its end", m.seats()[0].pos.x <= 0 && m.seats()[1].pos.x > 1000 && m.clock() == 15);
    for (int k = 0; k < 10; k++) {
        pass(m, k ? 4.1f : 15.1f);
        if (m.phase() != MatchPhase::Playing) verifies("the round starts", false);
        if (k == 3) {
            m.hit(blow(1, 0, 20));
            pass(m, 90 + .5f + 1.5f * 12.5f);  // the overtime takes 130 from the one and not yet 150 from the other
            verifies("who has less life loses the overtime", m.phase() == MatchPhase::After && m.winner() == 1);
        } else m.hit(blow(0, 1, 200));
        if (k < 9) pass(m, 5.1f);
    }
    verifies("nine to one goes on", m.phase() == MatchPhase::After && m.seats()[0].rounds == 9 && m.seats()[1].rounds == 1);
    pass(m, 5.1f + 4.1f);
    m.hit(blow(0, 1, 200));
    verifies("ten rounds win", m.phase() == MatchPhase::Over && m.winner() == 0);
}

static void wire() {
    Motion m, n;
    m.pos = {1, 2, 3};
    m.yaw = 1.5f;
    m.gun = 7;
    m.zoomed = true;
    m.at = 123456;
    Writer w;
    write(w, m);
    Reader r(w.bytes.data(), w.bytes.size());
    verifies("a motion comes back", read(r, n) && n.pos.z == 3 && n.yaw == 1.5f && n.gun == 7 && n.zoomed && n.ground && !n.reloads && n.at == m.at);
    bool any = false;
    for (size_t k = 0; k < w.bytes.size(); k++) {
        Reader cut(w.bytes.data(), k);
        any |= read(cut, n);
    }
    verifies("half a packet is none", !any);
    m.pos.x = std::numeric_limits<float>::infinity();
    w.bytes.clear();
    write(w, m);
    Reader nowhere(w.bytes.data(), w.bytes.size());
    verifies("nor one from nowhere", !read(nowhere, n));

    // whatever comes, nothing outside its limits goes on; the sanitizers and the debug iterators see the rest
    std::mt19937 rng(1);
    bool inside = true;
    for (int k = 0; k < 200000; k++) {
        Packet junk(rng() % 60);
        for (uint8_t& b : junk) b = uint8_t(rng());
        MatchEvent e;
        Reader j(junk.data(), junk.size());
        if (read(j, e)) inside &= e.who >= 0 && e.who < kSeats && e.by >= -1 && e.by < kSeats && e.region <= Leg && e.gun <= kKnifeGun && std::isfinite(e.damage) && std::isfinite(e.at.x);
    }
    verifies("rubbish stays out", inside);
    verifies("names have only letters", cleanName("\x1b[31mBob\n") == "[31mBob" && cleanName(" ") == "Player" && cleanName(std::string(99, 'a')).size() == kLongestName);

    // one packet of each three gets there
    Link a, b;
    std::vector<MatchEvent> got, none;
    for (int k = 0; k < 200; k++) {
        a.push(blow(0, 1, float(k)));
        Writer there, back;
        a.write(there);
        b.write(back);
        Reader rt(there.bytes.data(), there.bytes.size()), rb(back.bytes.data(), back.bytes.size());
        if (k % 3 == 0) b.read(rt, got);
        if (k % 3 == 1) a.read(rb, none);
    }
    bool ordered = got.size() > 190;
    for (size_t k = 0; k < got.size(); k++) ordered &= got[k].damage == float(k);
    verifies("the events get there once and in order", ordered && none.empty());

    Trail t;
    for (int k = 0; k < 20; k++) {
        Motion q;
        q.at = uint32_t(1000 + k * 16);
        q.pos.x = float(k * 10);
        t.heard(q, 50 + k * .016 + (k % 2) * .01);  // some packets late
    }
    const auto half = t.at(50 + 10 * .016 + Trail::kLate);
    verifies("between two positions", half && std::fabs(half->pos.x - 100) < 3);
}

static void twoPlayers() {
    Session::Setup s;
    s.role = Session::Role::Host;
    s.kind = MatchKind::Skirmish;
    s.map = "Skirmish_A";
    s.name = "Host";
    s.port = 0;
    s.onlyHere = true;
    // a free port, by the system
    UdpSocket any;
    any.open(0, findAddress("127.0.0.1", 0)->ip);
    s.port = any.port();
    Session taken(s);
    verifies("a port in use is said", !taken.failure().empty());
    any.open(0, findAddress("127.0.0.1", 0)->ip);
    Session host(s);
    Session::Setup g = s;
    g.role = Session::Role::Guest;
    g.name = "Guest";
    g.agent = "Sova";
    g.address = "127.0.0.1:" + std::to_string(s.port);
    auto guest = std::make_unique<Session>(g);
    Session third(g);
    double now = 100;
    Motion mh, mg;
    mh.pos = {-500, 0, 0};
    mg.pos = {700, 0, 0};
    std::vector<MatchEvent> hn, gn;
    const auto run = [&](double seconds) {
        for (double t = 0; t < seconds; t += .01, now += .01) {
            host.step(now, mh);
            if (guest) guest->step(now, mg);
            for (auto& e : host.take()) hn.push_back(e);
            if (guest) for (auto& e : guest->take()) gn.push_back(e);
            if (int(t * 100) % 10 == 0) Sleep(1);
        }
    };
    run(.3);
    verifies("nobody comes in before the map is open", !guest->welcome());
    host.open(kSpots);
    run(1.2);
    verifies("the guest has a seat and the map", guest->welcome() && guest->me() == 1 && guest->setup().map == "Skirmish_A" && guest->setup().kind == MatchKind::Skirmish);
    for (int k = 0; k < 60; k++) third.step(now + k * .1, mg), host.step(now, mh), Sleep(1);
    verifies("a third one does not fit", third.failure() == "The match is full.");
    guest->open({});
    run(1);
    verifies("the match begins for both", host.now().phase == MatchPhase::Buy && guest->now().phase == MatchPhase::Buy && guest->now().seats[0].name == "Host" && host.now().seats[1].agent == "Sova");
    run(15);
    const auto seen = host.of(1, now), other = guest->of(0, now);
    verifies("they see each other", seen && std::fabs(seen->pos.x - 700) < 1 && other && std::fabs(other->pos.x + 500) < 1);
    hn.clear(), gn.clear();
    guest->shot({0, 0, 100}, {1, 0, 0}, 13);
    guest->hit(blow(0, 0, 40));  // whoever it says it was, it is the one that sends it
    run(.3);
    const auto find = [](const std::vector<MatchEvent>& v, MatchEvent::Kind k) { return std::find_if(v.begin(), v.end(), [&](const auto& e) { return e.kind == k; }); };
    verifies("the shot is heard", find(hn, MatchEvent::Shot) != hn.end() && find(hn, MatchEvent::Shot)->who == 1);
    verifies("the blow gets to both", find(hn, MatchEvent::Hurt) != hn.end() && find(gn, MatchEvent::Hurt) != gn.end() && find(hn, MatchEvent::Hurt)->by == 1 && find(hn, MatchEvent::Hurt)->left == 110);
    host.hit(blow(0, 1, 999));
    run(.3);
    verifies("the round is of the host, for both", host.score(0) == 1 && guest->score(0) == 1 && guest->now().phase == MatchPhase::After && guest->now().winner == 0);
    guest.reset();
    run(.3);
    verifies("who leaves is not there", host.present() == 1 && host.now().phase == MatchPhase::Waiting);
}

// A router of a house, in this computer: answers the search, gives its description and does what it is asked.
static void router() {
    const uint32_t here = findAddress("127.0.0.1", 0)->ip;
    UdpSocket ssdp;
    ssdp.open(0, here);
    const SOCKET web = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_addr.s_addr = here;
    int size = sizeof at;
    bind(web, reinterpret_cast<sockaddr*>(&at), size);
    listen(web, 4);
    getsockname(web, reinterpret_cast<sockaddr*>(&at), &size);
    const std::string base = "127.0.0.1:" + std::to_string(ntohs(at.sin_port));
    std::atomic<bool> ends = false;
    std::string asked;
    std::thread finds([&] {
        Address who;
        Packet bytes;
        while (!ends) {
            while (ssdp.receive(who, bytes)) {
                // the first one sends to another computer, and is not followed
                for (const std::string& l : {std::string("http://10.255.255.1/x.xml"), "http://" + base + "/desc.xml"}) {
                    const std::string m = "HTTP/1.1 200 OK\r\nST: x\r\nLocation: " + l + "\r\n\r\n";
                    ssdp.send(who, {m.begin(), m.end()});
                }
            }
            Sleep(5);
        }
    });
    std::thread serves([&] {
        for (SOCKET c; (c = accept(web, nullptr, nullptr)) != INVALID_SOCKET; closesocket(c)) {
            std::string q;
            char part[2048];
            for (int n; (n = recv(c, part, sizeof part, 0)) > 0;) {
                q.append(part, size_t(n));
                const size_t head = q.find("\r\n\r\n"), length = q.find("Content-Length: ");
                if (head != q.npos && (length == q.npos || q.size() >= head + 4 + size_t(std::atoi(q.c_str() + length + 16)))) break;
            }
            std::string body = "<root><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType><controlURL>/ctl</controlURL></service></root>", status = "200 OK";
            if (q.starts_with("POST")) {
                body = "<ok/>";
                if (q.find("#AddPortMapping") != q.npos) {
                    asked += "add ";
                    if (q.find("<NewLeaseDuration>0<") == q.npos) body = "<errorCode>725</errorCode>", status = "500 Error";
                    else if (q.find("<NewInternalClient>127.0.0.1<") == q.npos || q.find("<NewExternalPort>27815<") == q.npos) asked += "wrong ";
                }
                if (q.find("#GetExternalIPAddress") != q.npos) body = "<NewExternalIPAddress>85.76.1.2</NewExternalIPAddress>";
                if (q.find("#DeletePortMapping") != q.npos) asked += "delete ";
            }
            const std::string m = "HTTP/1.1 " + status + "\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
            send(c, m.data(), int(m.size()), 0);
            shutdown(c, SD_SEND);
        }
    });
    {
        PortOpener p(27815, Address{here, ssdp.port()});
        for (int k = 0; k < 100 && p.view().state == PortOpener::State::Asking; k++) Sleep(50);
        verifies("the router opens the port", p.view().state == PortOpener::State::Open && p.view().outside.text() == "85.76.1.2:27815");
    }
    ends = true;
    closesocket(web);
    finds.join();
    serves.join();
    verifies("first for a while, then for good, and closed at the end", asked == "add add delete ");
    verifies("addresses of a house", findAddress("192.168.1.5", 0)->isPrivate() && findAddress("100.70.0.1", 0)->isPrivate() && !findAddress("85.76.1.2", 0)->isPrivate());
}

int main() {
    deathmatch();
    skirmish();
    wire();
    twoPlayers();
    router();
    std::printf("%s\n", failures ? "FAILURES" : "all good");
    return failures != 0;
}
