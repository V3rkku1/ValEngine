// The page of the matches, in the main menu: against bots, hosting for others, or joining who hosts; and the page of the one being played.
#include "app/app.h"
#include "game/modes/ranks.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace {
    void put(char* to, size_t size, const std::string& from) { std::snprintf(to, size, "%s", from.c_str()); }
}

// The level with the one in the session, which goes on meanwhile.
void App::enterMatch() {
    const Session& s = *program.session;
    findMaps();
    // the name came from another computer: only one that is here is opened
    const auto map = std::find_if(mapCards.begin(), mapCards.end(), [&](const MapCard& m) { return m.isHere && !updates(m.map) && textOf(m.map) == s.setup().map; });
    if (map == mapCards.end()) {
        program.matchNotice = "The host plays " + mapTitle(pathOf(s.setup().map).wstring()) + ", which is not ready in this computer yet: add it in MAPS.";
        program.session.reset();
        return;
    }
    say(HudArt::MapEntered);
    program.next = Program::Next{map->map, {}, false, true};
    ui.quit = true;
}

std::filesystem::path App::readMatchChoice() {
    Program::MatchChoice& c = program.choice;
    const auto file = options.exe.parent_path() / L"match.txt";
    if (!std::exchange(c.read, true)) {
        std::string name = "Player", address;
        if (std::ifstream f(file); f) std::getline(f, name), std::getline(f, address);
        put(c.name, sizeof c.name, name);
        put(c.address, sizeof c.address, address);
    }
    return file;
}

void App::beginMatch(Session::Role role) {
    readMatchChoice();
    const Program::MatchChoice& c = program.choice;
    Session::Setup s;
    s.role = role;
    s.kind = MatchKind(c.kind);
    s.map = textOf(c.map);
    s.name = c.name;
    s.agent = agentInUse;
    s.port = uint16_t(c.port);
    s.address = c.address;
    std::vector<std::string> faces;
    for (const Agent& a : agents) faces.push_back(a.file);
    std::shuffle(faces.begin(), faces.end(), std::mt19937{std::random_device{}()});
    s.bots.push_back(faces.empty() ? "" : faces[0]);
    program.matchNotice.clear();
    program.session = std::make_unique<Session>(std::move(s));
    if (!program.session->failure().empty()) return;  // told in the next frame
    if (role != Session::Role::Guest) enterMatch();
}

void App::versusPage() {
    Program::MatchChoice& c = program.choice;
    const auto file = readMatchChoice();
    findMaps();
    std::vector<std::wstring> maps;
    std::vector<std::string> titles;
    for (const auto& [map, title, isHere] : mapCards)
        if (isHere && !updates(map) && isArena(map) == (c.kind == int(MatchKind::Skirmish))) maps.push_back(map), titles.push_back(title);
    int which = std::max(0, int(std::find(maps.begin(), maps.end(), c.map) - maps.begin()));
    if (which >= int(maps.size())) which = 0;
    c.map = maps.empty() ? L"" : maps[size_t(which)];
    const bool joining = program.session != nullptr;

    kit.beginList("versus", MenuKit::kUnderSubtabs);
    if (!program.matchNotice.empty()) kit.note(program.matchNotice);
    kit.enabled(!joining);
    kit.section("MATCH");
    kit.dropdown("Mode", c.kind, {"Deathmatch", "Skirmish 1v1"}, "Deathmatch: everybody against everybody, the first to 40 kills. Skirmish: one against one, the first to 10 rounds.");
    if (titles.empty()) kit.note("No map of this mode is here yet: add one in MAPS.");
    else if (kit.dropdown("Map", which, titles)) c.map = maps[size_t(which)];
    const unsigned noMap = maps.empty();
    bool keep = kit.text("Your Name", c.name, sizeof c.name, "Player");

    kit.section("AGAINST BOTS");
    std::vector<std::string> ranks;
    for (const RankSkill& r : kRanks) ranks.push_back(r.name);
    if (int rank = int(settings.botsRank); kit.dropdown("Difficulty of the Bots", rank, ranks)) settings.botsRank = float(rank);
    if (kit.actions("Play in this computer", "", {"PLAY"}, noMap | unsigned(joining)) == 0) {
        if (c.kind == int(MatchKind::Deathmatch)) go(c.map, {}, true);
        else beginMatch(Session::Role::Practice);
    }

    kit.section("HOST");
    kit.slider("Port", c.port, 1024, 65535, "Of UDP. Another one if it is in use, or if somebody else hosts behind the same router.");
    if (kit.actions("Host for your friends", "opens this port in your router while you host", {"HOST"}, noMap | unsigned(joining)) == 0) beginMatch(Session::Role::Host);

    kit.section("JOIN");
    keep |= kit.text("Address of the Host", c.address, sizeof c.address, "1.2.3.4:27815");
    kit.enabled(true);
    if (kit.actions(joining ? "Looking for the host" : "Join a friend", "", {joining ? "CANCEL" : "JOIN"}, unsigned(!joining && !c.address[0])) == 0) {
        if (joining) program.session.reset();
        else beginMatch(Session::Role::Guest);
    }
    kit.endList();
    if (keep) std::ofstream(file) << c.name << '\n' << c.address << '\n';
}

void App::versusRows() {
    const Session& s = *versus();
    kit.beginList("match", MenuKit::kUnderSubtabs);
    if (const auto router = s.router()) {
        const std::string port = std::to_string(s.setup().port), own = s.own().text();
        std::string address = own;
        kit.section("FOR YOUR FRIENDS TO JOIN");
        switch (router->state) {
        case PortOpener::State::Asking: kit.note("Asking your router to open port " + port + "."); break;
        case PortOpener::State::Failed: kit.note("The port could not be opened: " + router->why + ". Open UDP port " + port + " to this computer by hand in your router."); break;
        case PortOpener::State::Open:
            if (router->outside.isPrivate()) kit.note("Your router opened the port, but it is behind another one: friends from outside may not get in.");
            else address = router->outside.text();
            break;
        }
        if (address != own && kit.actions("From anywhere", address, {"COPY"}) == 0) ImGui::SetClipboardText(address.c_str());
        if (kit.actions("In your house", own, {"COPY"}) == 0) ImGui::SetClipboardText(own.c_str());
        kit.note("If nobody gets in, let AimHaven through the Windows firewall.");
    }
    kit.section("PLAYERS");
    for (int k = 0; k < kSeats; k++)
        if (const Contender& c = s.now().seats[size_t(k)]; c.here) kit.note(c.name + (k == s.me() ? " (you)" : ""));
    kit.section("SCREEN");
    kit.onOff("Show Hitboxes", settings.botsHitboxes);
    kit.endList();
}
