// Asks the router of the house, by UPnP, to let the players in by one port while this lives, and closes it at the end. The router also
// forgets it by itself after a while, for when the program does not get to close it.
#pragma once
#include "net/udp.h"
#include <condition_variable>
#include <mutex>
#include <thread>

class PortOpener {
public:
    enum class State { Asking, Open, Failed };
    struct View {
        State state = State::Asking;
        std::string why;  // it failed
        Address outside;  // where the others find this computer; zero: the router did not say
    };
    explicit PortOpener(uint16_t port, std::optional<Address> router = {});  // router: where to ask, instead of to the whole network; for the tests
    ~PortOpener();
    View view() const;
private:
    void run();
    bool pause(double seconds);  // false: it is time to end
    const uint16_t port_;
    const Address asks_;
    mutable std::mutex lock_;
    std::condition_variable wake_;
    bool ends_ = false;
    View view_;
    std::thread thread_;
};
