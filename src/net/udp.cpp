#include "net/udp.h"
#include <winsock2.h>
#include <ws2tcpip.h>

namespace {
    sockaddr_in place(const Address& a) {
        sockaddr_in s{};
        s.sin_family = AF_INET;
        s.sin_addr.s_addr = a.ip;
        s.sin_port = htons(a.port);
        return s;
    }

    void startNetwork() {
        static const int started = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d); }();
        (void)started;
    }
}

std::string Address::text() const {
    char b[INET_ADDRSTRLEN]{};
    in_addr a{};
    a.s_addr = ip;
    inet_ntop(AF_INET, &a, b, sizeof b);
    return std::string(b) + (port ? ":" + std::to_string(port) : "");
}

bool Address::isPrivate() const {
    const uint32_t a = ntohl(ip);
    const auto in = [&](uint32_t net, int bits) { return a >> (32 - bits) == net >> (32 - bits); };
    return !a || in(0x0A000000, 8) || in(0xAC100000, 12) || in(0xC0A80000, 16) || in(0x64400000, 10) || in(0x7F000000, 8) || in(0xA9FE0000, 16);
}

std::optional<Address> findAddress(const std::string& text, uint16_t port) {
    startNetwork();
    std::string host = text;
    if (const size_t colon = host.rfind(':'); colon != host.npos) {
        const int n = std::atoi(host.c_str() + colon + 1);
        if (n <= 0 || n > 65535) return {};
        port = uint16_t(n);
        host.resize(colon);
    }
    addrinfo hints{}, *found = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (host.empty() || getaddrinfo(host.c_str(), nullptr, &hints, &found) || !found) return {};
    const Address a{reinterpret_cast<sockaddr_in*>(found->ai_addr)->sin_addr.s_addr, port};
    freeaddrinfo(found);
    return a;
}

// Joining a datagram socket sends nothing: it only makes Windows choose the way.
Address ownAddressTo(const Address& other) {
    startNetwork();
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    const sockaddr_in to = place(other);
    sockaddr_in own{};
    int size = sizeof own;
    if (connect(s, reinterpret_cast<const sockaddr*>(&to), sizeof to) || getsockname(s, reinterpret_cast<sockaddr*>(&own), &size)) own = {};
    closesocket(s);
    return {own.sin_addr.s_addr, 0};
}

UdpSocket::UdpSocket() {
    startNetwork();
    socket_ = INVALID_SOCKET;
}

UdpSocket::~UdpSocket() {
    if (socket_ != INVALID_SOCKET) closesocket(socket_);
}

bool UdpSocket::open(uint16_t port, uint32_t ip) {
    if (socket_ != INVALID_SOCKET) closesocket(socket_);
    socket_ = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_ == INVALID_SOCKET) return false;
    u_long yes = 1;
    ioctlsocket(socket_, FIONBIO, &yes);
    // SIO_UDP_CONNRESET, which the headers leave out: without it, a packet to who has just left makes the next ones unreadable
    BOOL no = FALSE;
    DWORD read = 0;
    WSAIoctl(socket_, _WSAIOW(IOC_VENDOR, 12), &no, sizeof no, nullptr, 0, &read, nullptr, nullptr);
    const sockaddr_in at = place({ip, port});
    if (!bind(socket_, reinterpret_cast<const sockaddr*>(&at), sizeof at)) return true;
    closesocket(socket_);
    socket_ = INVALID_SOCKET;
    return false;
}

uint16_t UdpSocket::port() const {
    sockaddr_in own{};
    int size = sizeof own;
    return getsockname(socket_, reinterpret_cast<sockaddr*>(&own), &size) ? uint16_t(0) : ntohs(own.sin_port);
}

void UdpSocket::send(const Address& to, const std::vector<uint8_t>& bytes) {
    const sockaddr_in s = place(to);
    sendto(socket_, reinterpret_cast<const char*>(bytes.data()), int(bytes.size()), 0, reinterpret_cast<const sockaddr*>(&s), sizeof s);
}

bool UdpSocket::receive(Address& from, std::vector<uint8_t>& bytes) {
    if (socket_ == INVALID_SOCKET) return false;
    bytes.resize(2048);
    sockaddr_in s{};
    int size = sizeof s;
    const int n = recvfrom(socket_, reinterpret_cast<char*>(bytes.data()), int(bytes.size()), 0, reinterpret_cast<sockaddr*>(&s), &size);
    if (n == SOCKET_ERROR) {
        bytes.clear();
        return WSAGetLastError() == WSAEMSGSIZE;  // too large to be ours: comes out empty
    }
    bytes.resize(size_t(n));
    from = {s.sin_addr.s_addr, ntohs(s.sin_port)};
    return true;
}
