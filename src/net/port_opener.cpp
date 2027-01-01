#include "net/port_opener.h"
#include <winsock2.h>
#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <chrono>
#include <cctype>
#include <memory>

namespace {
    constexpr int kLease = 3600;  // seconds until the router forgets
    constexpr size_t kLargest = 256 * 1024;  // of what a router may answer

    struct Closes { void operator()(void* h) const { WinHttpCloseHandle(h); } };
    using Handle = std::unique_ptr<void, Closes>;

    struct Gateway {
        std::string host, path, service;
        uint16_t port = 80;
    };
    struct Answer { int status = 0; std::string body; };

    std::wstring wide(const std::string& s) { return {s.begin(), s.end()}; }

    std::string lower(std::string s) {
        for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    Answer ask(const Gateway& g, const std::string& action, const std::string& body) {
        const Handle session(WinHttpOpen(L"ValEngine", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0));
        if (!session) return {};
        WinHttpSetTimeouts(session.get(), 2000, 2000, 3000, 3000);
        const Handle link(WinHttpConnect(session.get(), wide(g.host).c_str(), g.port, 0));
        const Handle request(link ? WinHttpOpenRequest(link.get(), action.empty() ? L"GET" : L"POST", wide(g.path).c_str(), nullptr, nullptr, nullptr, 0) : nullptr);
        if (!request) return {};
        DWORD no = WINHTTP_DISABLE_REDIRECTS;
        WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &no, sizeof no);
        const std::wstring head = action.empty() ? L"" : L"Content-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" + wide(g.service + "#" + action) + L"\"";
        if (!WinHttpSendRequest(request.get(), head.empty() ? nullptr : head.c_str(), DWORD(-1), const_cast<char*>(body.data()), DWORD(body.size()), DWORD(body.size()), 0)
            || !WinHttpReceiveResponse(request.get(), nullptr)) return {};
        Answer a;
        DWORD status = 0, size = sizeof status;
        WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr);
        a.status = int(status);
        char part[4096];
        for (DWORD n = 0; a.body.size() < kLargest && WinHttpReadData(request.get(), part, sizeof part, &n) && n;) a.body.append(part, n);
        return a;
    }

    // The text of the first <tag> from there on.
    std::string inside(const std::string& xml, const std::string& tag, size_t from = 0) {
        const size_t a = xml.find("<" + tag + ">", from);
        if (a == xml.npos) return {};
        const size_t start = a + tag.size() + 2, b = xml.find("</" + tag + ">", start);
        return b == xml.npos ? "" : xml.substr(start, b - start);
    }

    // "http://1.2.3.4:5000/path". Only of who answered: another one could send the requests of this computer anywhere.
    bool follow(Gateway& g, std::string url, const Address& who) {
        if (url.starts_with("http://")) {
            url = url.substr(7);
            const size_t slash = std::min(url.find('/'), url.size());
            const auto at = findAddress(url.substr(0, slash), 80);
            if (!at || at->ip != who.ip) return false;
            g.host = Address{at->ip, 0}.text();
            g.port = at->port;
            url = url.substr(slash);
        }
        g.path = url.starts_with("/") ? url : "/" + url;
        return !g.host.empty();
    }

    std::optional<Gateway> read(const std::string& location, const Address& who) {
        Gateway g;
        if (!follow(g, location, who)) return {};
        const std::string xml = ask(g, "", "").body;
        for (size_t at = 0; (at = xml.find("<service>", at)) != xml.npos; at++) {
            const std::string one = xml.substr(at, xml.find("</service>", at) - at), type = inside(one, "serviceType");
            if (type.find(":WANIPConnection:") == type.npos && type.find(":WANPPPConnection:") == type.npos) continue;
            if (type.find_first_of("\r\n\"<>&") != type.npos) continue;
            g.service = type;
            if (follow(g, inside(one, "controlURL"), who)) return g;
        }
        return {};
    }

    Answer call(const Gateway& g, const std::string& action, const std::string& arguments) {
        return ask(g, action, "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
            "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" + action + " xmlns:u=\"" + g.service + "\">" + arguments
            + "</u:" + action + "></s:Body></s:Envelope>\r\n");
    }

    std::string argument(const char* name, const std::string& value) { return std::string("<") + name + ">" + value + "</" + name + ">"; }

    std::string which(uint16_t port) {
        return argument("NewRemoteHost", "") + argument("NewExternalPort", std::to_string(port)) + argument("NewProtocol", "UDP");
    }

    Answer add(const Gateway& g, uint16_t port, const Address& own, int lease) {
        return call(g, "AddPortMapping", which(port) + argument("NewInternalPort", std::to_string(port)) + argument("NewInternalClient", own.text())
            + argument("NewEnabled", "1") + argument("NewPortMappingDescription", "ValEngine") + argument("NewLeaseDuration", std::to_string(lease)));
    }
}

PortOpener::PortOpener(uint16_t port, std::optional<Address> router)
    : port_(port), asks_(router.value_or(*findAddress("239.255.255.250", 1900))), thread_([this] { run(); }) {}

PortOpener::~PortOpener() {
    {
        const std::lock_guard hold(lock_);
        ends_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

PortOpener::View PortOpener::view() const {
    const std::lock_guard hold(lock_);
    return view_;
}

bool PortOpener::pause(double seconds) {
    std::unique_lock hold(lock_);
    return !wake_.wait_for(hold, std::chrono::duration<double>(seconds), [this] { return ends_; });
}

void PortOpener::run() {
    const auto tell = [this](State state, const std::string& why = {}, Address outside = {}) {
        const std::lock_guard hold(lock_);
        view_ = {state, why, outside};
    };
    // the network that leads to the internet, and not the one of a virtual machine
    const Address own = ownAddressTo(asks_.ip == findAddress("239.255.255.250", 0)->ip ? *findAddress("8.8.8.8", 53) : asks_);
    UdpSocket search;
    std::optional<Gateway> gateway;
    if (!own.ip || !search.open(0, own.ip)) return tell(State::Failed, "this computer has no network");
    for (int turn = 0; turn < 3 && !gateway; turn++) {
        for (const char* what : {"urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2"}) {
            const std::string m = std::string("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: ") + what + "\r\n\r\n";
            search.send(asks_, {m.begin(), m.end()});
        }
        for (int k = 0; k < 15 && !gateway; k++) {
            if (!pause(.1)) return;
            Address who;
            std::vector<uint8_t> bytes;
            while (!gateway && search.receive(who, bytes)) {
                const std::string text(bytes.begin(), bytes.end()), low = lower(text);
                const size_t at = low.find("\nlocation:");
                // only from this house
                if (at == low.npos || !who.isPrivate()) continue;
                std::string url = text.substr(at + 10, text.find_first_of("\r\n", at + 10) - at - 10);
                url.erase(0, url.find_first_not_of(' '));
                gateway = read(url, who);
            }
        }
    }
    if (!gateway) return tell(State::Failed, "no router answered: UPnP may be off in it");

    int lease = kLease;
    bool open = false;
    do {
        Answer a = add(*gateway, port_, own, lease);
        if (a.status != 200 && lease && inside(a.body, "errorCode") == "725") a = add(*gateway, port_, own, lease = 0);  // it only keeps them for good
        if (a.status != 200) {
            const std::string code = inside(a.body, "errorCode");
            tell(State::Failed, code == "718" ? "another computer already uses this port" : "the router refused" + (code.empty() ? "" : " (error " + code.substr(0, 8) + ")"));
            break;
        }
        open = true;
        const auto outside = findAddress(inside(call(*gateway, "GetExternalIPAddress", "").body, "NewExternalIPAddress"), port_);
        tell(State::Open, "", outside.value_or(Address{}));
    } while (pause(kLease / 2));
    if (open) call(*gateway, "DeletePortMapping", which(port_));
}
