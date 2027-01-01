// A match and who is in it: against bots, hosted in this computer for others to come, or hosted by somebody else. Who hosts is the server:
// it runs the Match and tells the others. Everything happens in step(), once per frame; nothing here waits.
#pragma once
#include "game/match/wire.h"
#include "net/port_opener.h"
#include <memory>

class Session {
public:
    enum class Role { Practice, Host, Guest };
    static constexpr uint16_t kPort = 27815;
    struct Setup {
        Role role = Role::Practice;
        MatchKind kind = MatchKind::Deathmatch;
        std::string map, name, agent;  // map: the name of its file; a guest is told by the host
        std::vector<std::string> bots;  // of a practice: the agent of each one
        uint16_t port = kPort;
        std::string address;  // of the host, for a guest
        bool onlyHere = false;  // nobody from another computer, and the router is left alone: for the tests
    };
    explicit Session(Setup s);
    ~Session();  // says goodbye

    void open(std::vector<SpawnSpot> spots);  // the map is ready in this computer: from here on one can play
    void step(double now, const Motion& mine);
    void shot(const Vec3& from, const Vec3& dir, int gun);  // of this player
    void hit(MatchEvent h);  // of this player, or of a bot; by: who did it
    void stands(int seat, const Vec3& at) { if (match_) match_->stands(seat, at); }  // of a bot
    std::vector<MatchEvent> take() { return std::exchange(news_, {}); }
    std::optional<Motion> of(int seat, double now) const { return trails_[size_t(seat)].at(now); }

    const Setup& setup() const { return setup_; }
    const MatchRules& rules() const { return rulesOf(setup_.kind); }
    bool online() const { return setup_.role != Role::Practice; }
    bool welcome() const { return me_ >= 0; }  // of a guest: the host has a place for it, and said which map it is
    const std::string& failure() const { return failure_; }  // it is over, and why
    int me() const { return me_; }
    std::optional<PortOpener::View> router() const;
    Address own() const;  // for those in the same house

    struct Standing {
        MatchPhase phase = MatchPhase::Waiting;
        float clock = 0;
        int winner = -1;
        std::array<Contender, kSeats> seats;
    };
    const Standing& now() const { return standing_; }
    int score(int seat) const { const Contender& c = standing_.seats[size_t(seat)]; return rules().rounds ? c.rounds : c.kills; }
    int present() const;
private:
    struct Peer {
        Address at;
        uint64_t key = 0;
        int seat = -1;  // -1: still has to prove that it is where it says
        double heard = 0;
        uint32_t last = 0;  // number of the last packet
        Link link;
    };
    void receive(double now);
    void fromGuest(const Address& from, Reader& r, int kind, double now);
    void fromHost(Reader& r, int kind, double now);
    void greet(Peer& p, Reader& r, double now);
    void spread();  // what the match says, to everybody
    void frames(const Motion& mine, double now);
    void drop(size_t which);
    void copyStanding();

    Setup setup_;
    std::unique_ptr<Match> match_;  // not in a guest
    UdpSocket socket_;
    std::unique_ptr<PortOpener> router_;
    std::vector<Peer> peers_;  // of a guest, only the host
    std::array<Trail, kSeats> trails_;
    std::array<Motion, kSeats> motions_;
    std::array<double, kSeats> blows_{};  // how many hits each one may still say: nobody shoots faster than that
    Standing standing_;
    std::vector<MatchEvent> news_;
    std::string failure_;
    int me_ = -1;
    bool open_ = false;
    double began_ = -1, last_ = -1, sent_ = -9, asked_ = -9;
    uint32_t count_ = 0;
};
