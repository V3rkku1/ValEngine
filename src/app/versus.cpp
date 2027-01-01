// The matches against others, or against bots: what the match says becomes what is seen and heard here, and what is done here is told to it.
#include "app/app.h"
#include "game/modes/ranks.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace {
    constexpr float kFree = 250;  // cm around its place where one can walk before it begins
    constexpr float kBarrier = kFree + 50, kBarrierHigh = 420, kFalls = .5f;  // ours: the one that is seen, and the seconds it takes to go
    constexpr float kFinisher = 2.5f;  // as long as a dead one stays on the ground

    // The deathmatch of every map has places of its own, that are not in its .map: one line each, with the map, the position and the yaw.
    std::vector<SpawnSpot> spotsOf(const std::filesystem::path& file, const std::string& map) {
        std::vector<SpawnSpot> r;
        std::ifstream f(file);
        for (std::string line; std::getline(f, line);) {
            std::istringstream l(line);
            std::string name;
            SpawnSpot s;
            if (l >> name >> s.pos.x >> s.pos.y >> s.pos.z >> s.yaw && name == map) r.push_back(s);
        }
        return r;
    }

    class VersusMode : public GameMode {
    public:
        explicit VersusMode(const MatchRules& rules) : rounds_(rules.rounds) {}
        bool hasBots(const Settings&) const override { return true; }
        BotRules botRules(const Settings& s, bool playerAlive) const override {
            BotRules r;
            r.living = kSeats;
            r.respawn = 1e9f;  // the match says when
            r.shootBack = playerAlive;
            r.lifelike = true;
            if (s.botsGun >= 0) r.guns = {BotGun(int(s.botsGun))};
            else {
                r.guns.clear();
                for (int g = 0; g < kBotGuns; g++) r.guns.push_back(BotGun(g));
            }
            applyRank(r, int(s.botsRank));
            return r;
        }
        float lifeAfterKill(float life) const override { return life; }
        bool endlessReserve(const Settings&) const override { return !rounds_; }
        double respawnDelay() const override { return 1e18; }
    private:
        bool rounds_;
    };
}

std::unique_ptr<GameMode> App::versusMode() const { return std::make_unique<VersusMode>(versus()->rules()); }

// After everything else of the place is ready.
void App::startVersus() {
    if (std::string e; !veil.init(renderer.dev(), e) && test.on) std::ofstream(test.folder / L"veil.txt") << e;
    Session& s = *versus();
    matchPilot = std::make_unique<MatchPilot>(s, level.world(), ways, test.on ? 7u : std::random_device{}());
    bots.pilot = matchPilot.get();
    bots.rules = mode->botRules(settings, true);
    std::vector<SpawnSpot> spots;
    if (s.setup().kind == MatchKind::Deathmatch) spots = spotsOf(spawnsFile, textOf(level.name));
    if (spots.empty())
        for (const auto& p : level.map.spawnPoints) spots.push_back({p.pos, p.yaw});
    if (spots.empty()) spots.push_back({level.start.pos, level.startYaw});
    s.open(std::move(spots));
}

Motion App::motion() const {
    Motion m;
    m.pos = player.pos;
    m.vel = player.vel;
    m.yaw = yaw;
    m.pitch = pitch;
    m.height = player.height;
    m.gun = int(gunInHand());
    m.ground = player.onGround;
    m.zoomed = weapon.ready() && weapon.hasScope() && weapon.aiming() > .5f;
    m.reloads = weapon.ready() && weapon.reloading();
    return m;
}

// Once per frame, also with a menu open: the others do not wait.
void App::stepVersus() {
    Session* s = program.session.get();
    if (!s || ui.quit) return;
    if (s->online() || playing()) s->step(now(), motion());
    if (!s->failure().empty()) {
        program.matchNotice = s->failure();
        if (level.isMenu) program.session.reset();
        else if (test.on) ui.quit = true;
        else go(L"Menu");
        return;
    }
    if (level.isMenu) {
        if (s->welcome()) enterMatch();
        return;
    }
    for (const MatchEvent& e : s->take()) matchEvent(e);
    if (!s->welcome()) return;
    const Session::Standing& now = s->now();
    if (!s->online())
        for (int k = 0; k < kSeats; k++) {
            if (k == s->me() || !now.seats[size_t(k)].alive || size_t(k) >= bots.list.size()) continue;
            const Bot& b = bots.list[size_t(k)];
            b.alive ? s->stands(k, b.j.pos) : falls(k);
        }
    if (const MatchPhase before = std::exchange(matchPhase, now.phase); before != now.phase) {
        const bool ended = now.phase == MatchPhase::After || now.phase == MatchPhase::Over;
        if (ended && gameHud.art.ready()) sound.play(gameHud.art.sounds[now.winner == s->me() ? HudArt::RoundWon : HudArt::RoundLost]);
        if (now.phase == MatchPhase::Buy) {
            stopRoundSounds();
            if (before != MatchPhase::After) {
                weapon.clearKills();
                scoreboard = {};
                deaths = 0;
            }
        }
        if (before == MatchPhase::Buy) barrierFell = time;
        if (!canShop()) ui.shopOpen = false;
    }
    countdown.update(sound, now.phase == MatchPhase::Buy ? now.clock : 0);
}

// In the skirmish one only buys before the round.
bool App::canShop() const {
    const Session* s = versus();
    return !s || !s->rules().rounds || s->now().phase != MatchPhase::Playing;
}

bool App::waitsForMatch() const { return versus() && versus()->now().phase == MatchPhase::Buy; }

void App::confine() {
    Vec3 d = player.pos - level.start.pos;
    d.z = 0;
    const float n = std::sqrt(dot(d, d));
    if (n <= kFree) return;
    player.pos = player.pos - d * (1 - kFree / n);
    player.vel.x = player.vel.y = 0;
}

// The finishers of the skins in hand: read from the game once each, in the background, and from the disk between two rounds.
void App::pollFinishers() {
    static double checked = 0;
    if (!hasWeapons || test.on || time - checked < .5) return;
    checked = time;
    if (const int r = readingFinisher.empty() ? 0 : finisherReader.check()) {
        if (r == 2) finisherError = readingFinisher + " could not be read from the game (finisher.log)";
        readingFinisher.clear();
    }
    // what the last one plays may still be fading
    const bool loads = versus() && versus()->rules().rounds && waitsForMatch() && !finisher.view && time - finisherEnded > 1 && !bots.skeleton.names.empty();
    for (size_t k = 0; k < finishers.size(); k++) {
        const std::string n = k == 2 ? std::string(kKnife) : loadout[k];
        const auto worn = skinInUse.find(n);
        const Skin* s = worn == skinInUse.end() || worn->second.empty() ? nullptr : findSkin(n, worn->second);
        const std::string name = s ? textOf(skinFile(dataFolder, *s).stem()) : "";
        const std::filesystem::path file = dataFolder / L"finishers" / (name + ".finisher");
        const bool has = s && isCurrent(file, FinisherView::kVersion);
        if (loads && finishersOf[k] != (has ? name : "")) {
            finishersOf[k] = has ? name : "";
            finishers[k].clear();
            if (has) finishers[k].init(renderer, file, bots.skeleton.names.size(), finisherError);
            return;  // one at a time
        }
        if (s && !has && readingFinisher.empty() && !request.reading && finishersTried.insert(name).second
            && finisherReader.init({"finisher", textOf(file), s->color, s->level})) readingFinisher = name;
    }
}

void App::finish(FinisherView& view, size_t who) {
    if (!view.isReady()) return;
    Bot& b = bots.list[who];
    finisher.view = &view;
    finisher.who = who;
    if (view.turns()) {
        const Vec3 d = player.pos - b.j.pos;
        b.motion.look = b.before.look = b.motion.feet = b.before.feet = std::atan2(d.y, d.x);
    }
    if (const BotClip* c = view.clip()) {
        static constexpr const char* kName = "Finisher";
        BotSkeleton& s = bots.skeleton;
        if (const auto had = s.clipNames.find(kName); had == s.clipNames.end()) s.add(kName, *c);
        else s.clips[had->second] = *c;
        b.motion.deathClip = kName;
        b.lean = 0;
    }
    b.stays = view.hides() < 0 ? 1e9f : view.hides();
    view.begin(b.j.pos, b.motion.feet, hasSound ? &sound : nullptr, spikeEar());
}

void App::drawVersus(const SpikeView::Frame& f) {
    const auto ring = [&](const Vec3& at, float radius, float height, Vec3 color, float strength, float streaks) {
        veil.draw(renderer.ctx(), renderer.aspect(), viewCamera(), {at, radius, height, {color.x, color.y, color.z}, strength, streaks}, float(time));
    };
    if (const float left = waitsForMatch() ? 1 : 1 - float(time - barrierFell) / kFalls; left > 0)
        ring(level.start.pos - Vec3{0, 0, 100}, kBarrier, 100 + kBarrierHigh * left, {.2f, .85f, .8f}, left, 0);
    if (finisher.view && finisher.who < bots.list.size()) {
        finisher.view->draw(renderer, f, bots.skeleton.names, bots.bones(bots.list[finisher.who], drawAlpha));
        if (finisher.view->hasLooks()) return;
    } else
        for (FinisherView& view : finishers) view.draw(renderer, f, {}, {});  // gets its paints ready
    const float t = float(time - finisher.since);
    if (t >= kFinisher) return;
    const Vec3 color = finisher.mine ? Vec3{1, .7f, .25f} : Vec3{1, .2f, .25f};
    const float on = std::min(1.f, t / .15f) * std::min(1.f, (kFinisher - t) / .8f);
    ring(finisher.at, 75 - 8 * t, 700 * std::min(1.f, t / .4f), color, on, 1);
    if (t < .8f) ring(finisher.at, 60 + 500 * t, 50, color, 1 - t / .8f, 1);
}

void App::falls(int seat) {
    MatchEvent e;
    e.who = seat;
    e.damage = 999;
    e.dir = {0, 0, -1};
    e.at = player.pos;
    versus()->hit(e);
}

void App::tellHit(const Hit& hit, const Vec3& from, const Vec3& dir, int gun, bool wall) {
    MatchEvent e;
    e.who = hit.who;
    e.by = versus()->me();
    e.region = hit.region;
    e.damage = hit.damage;
    e.gun = gun;
    e.at = from;
    e.dir = dir;
    e.wall = wall;
    versus()->hit(e);
}

void App::matchEvent(const MatchEvent& e) {
    Session& s = *versus();
    const int me = s.me();
    const size_t who = size_t(e.who);
    switch (e.kind) {
    case MatchEvent::Seat:
        if (std::exchange(seated[who], e.name) != e.name && e.who != me && s.online()) chat.say(ChatLog::Channel::Match, e.name + " joined", time);
        return;
    case MatchEvent::Left:
        chat.say(ChatLog::Channel::Match, std::exchange(seated[who], "") + " left", time);
        if (who < bots.list.size()) bots.list[who].alive = bots.list[who].exists = false;
        return;
    case MatchEvent::Spawn: {
        if (finisher.view) {
            finisher.view->end(hasSound ? &sound : nullptr);
            finisherEnded = time;
        }
        finisher = {};
        if (e.who != me) {
            bots.put(who, e.at, e.yaw, e.who, s.online());
            matchPilot->appeared(e.who, e.at);
            return;
        }
        level.start = {};
        level.start.pos = e.at + Vec3{0, 0, 2};
        level.startYaw = e.yaw;
        backToStart();
        life = kFullLife;
        alive = true;
        Weapon::match.inRound = 0;
        if (weapon.ready()) weapon.reset();
        return;
    }
    case MatchEvent::Shot: {
        if (e.who == me || who >= bots.list.size() || e.gun >= kBotGuns) return;
        BotShot b;
        b.from = e.at;
        b.dir = e.dir;
        b.dist = 10000;  // until the first wall that stops it
        b.who = b.agent = e.who;
        b.gun = BotGun(e.gun);
        b.blind = true;  // the one that leaves marks
        bots.shots.push_back(b);
        bots.list[who].tFlash = 0;
        bots.list[who].nShot++;
        return;
    }
    default: break;
    }
    const bool dies = e.left <= 0;
    const std::string gun = e.by < 0 ? "" : gunName(BotGun(e.gun));
    if (e.who == me) {
        const Vec3 d = e.at - camera.eye;
        BotShot b;
        b.from = e.at;
        b.dist = std::sqrt(dot(d, d));
        b.damage = e.damage;
        b.region = e.region;
        b.who = b.agent = e.by;
        b.gun = BotGun(e.gun);
        b.wall = e.wall;
        life = e.left + e.damage;
        wounded(b, e.dir);
        if (dies && e.by >= 0) chatDeath(b);
    } else if (dies || e.by != me) bots.wound(who, e.region, e.dir, dies);
    if (!dies) return;
    // one against one, the first to die ends the round
    if (s.rules().rounds && e.by >= 0) {
        const bool here = e.who != me && who < bots.list.size();
        finisher = {here ? bots.list[who].j.pos : player.pos, time, e.by == me};
        if (here && finisher.mine) finish(finishers[e.gun == kKnifeGun ? 2 : size_t(slotOf(gun))], who);
    }
    if (e.by != me || e.who == me) return gameHud.killed({fighter(e.by < 0 ? e.who : e.by), fighter(e.who), gun, e.region == Head, e.wall}, time);
    const bool knifed = e.gun == kKnifeGun;
    Hit h;
    h.found = h.killed = true;
    h.region = e.region;
    h.agent = h.who = e.who;
    scoreboard.kill(h);
    Weapon::match.victim = botRenderer.agents.portrait(e.who);
    // what the skins keep for the last kill of a round
    const bool last = std::exchange(Weapon::match.last, Weapon::match.last || s.rules().rounds);
    celebrateKill(knifed ? knife : weapon, h.region == Head);
    Weapon::match.last = last;
    feedKill(h, gun, e.wall);
    narrateKill(h, knifed);
    if (s.rules().rounds || life <= 0) return;
    life = kFullLife;
    if (weapon.ready()) weapon.bullets = weapon.num().magazine;
}

// Every seat wears the agent its player chose.
void App::dressSeats() {
    std::vector<std::string> files;
    for (const Contender& c : versus()->now().seats) files.push_back(c.here ? c.agent : "");
    if (const int me = versus()->me(); me >= 0) files[size_t(me)].clear();
    botRenderer.agents.cast(files, test.on && elapsed() < 1);
    for (size_t k = 0; k < bots.list.size(); k++)
        if (const AgentBody* a = botRenderer.agents.at(int(k))) bots.list[k].body = a->body;
}

void App::versusTop(GameHud::Top& top) const {
    const Session& s = *versus();
    const Session::Standing& now = s.now();
    const int me = s.me();
    top.clock = std::ceil(std::max(0.f, now.clock));
    if (me < 0) return;
    top.mine.score = s.score(me);
    for (int k = 0; k < kSeats; k++) {
        const Contender& c = now.seats[size_t(k)];
        if (k == me || !c.here) continue;
        top.theirs.score = std::max(top.theirs.score, s.score(k));  // the best of the others
        if (c.alive) top.theirs.alive.push_back(c.agent);
    }
}

void App::versusNews() {
    const Session& s = *versus();
    const Session::Standing& now = s.now();
    const bool won = now.winner == s.me();
    if (now.phase == MatchPhase::Waiting && s.online())
        gameHud.art.centered(HudArt::Medium, 14, {gameHud.art.width() / 2, 120}, "WAITING FOR PLAYERS", {1, 1, 1, .9f}, {0, 0, 0, 0}, 1);
    if (now.phase != MatchPhase::After && now.phase != MatchPhase::Over) return;
    const bool over = now.phase == MatchPhase::Over;
    const std::string who = now.winner < 0 || won ? "" : now.seats[size_t(now.winner)].name + " won";
    gameHud.drawOutcome({over ? now.winner < 0 ? "DRAW" : won ? "VICTORY" : "DEFEAT" : now.winner < 0 ? "ROUND DRAW" : won ? "ROUND WON" : "ROUND LOST", who, won,
        (over ? s.rules().over : s.rules().after) - now.clock, now.clock});
}

void App::versusBoard() {
    const Session& s = *versus();
    std::vector<int> order;
    for (int k = 0; k < kSeats; k++)
        if (s.now().seats[size_t(k)].here) order.push_back(k);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return s.score(a) > s.score(b); });
    std::vector<GameHud::Board> rows;
    for (const int k : order) {
        const Contender& c = s.now().seats[size_t(k)];
        GameHud::Board b{c.agent, c.name, std::string(s.rules().title) + "  [ " + mapTitle(level.name) + " ]", c.alive, {}, k == s.me()};
        if (s.rules().rounds) b.columns.push_back({"ROUNDS", 0, {std::to_string(c.rounds)}});
        b.columns.push_back({"KILLS", 0, {std::to_string(c.kills)}});
        b.columns.push_back({"DEATHS", 0, {std::to_string(c.deaths)}});
        for (GameHud::Column& q : b.columns) q.width = GameHud::Board::kColumns / float(b.columns.size());
        rows.push_back(std::move(b));
    }
    if (!rows.empty()) gameHud.drawBoard(rows);
}
