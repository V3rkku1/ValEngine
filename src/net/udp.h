// A socket that never waits, and where the others are. Windows only, IPv4 only.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct Address {
    uint32_t ip = 0;  // as the network writes it
    uint16_t port = 0;  // as people write it
    bool operator==(const Address&) const = default;
    std::string text() const;
    bool isPrivate() const;  // of a house, or shared by a provider: nobody reaches it from the internet
};
std::optional<Address> findAddress(const std::string& text, uint16_t port);  // "1.2.3.4", "1.2.3.4:5000" or a name; port: when it says none
Address ownAddressTo(const Address& other);  // of this computer, in the network that leads there

class UdpSocket {
public:
    UdpSocket();
    ~UdpSocket();
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    bool open(uint16_t port, uint32_t ip = 0);  // port 0: any; ip 0: from everywhere
    uint16_t port() const;
    void send(const Address& to, const std::vector<uint8_t>& bytes);
    bool receive(Address& from, std::vector<uint8_t>& bytes);  // false: nothing more for now
private:
    uintptr_t socket_;
};
