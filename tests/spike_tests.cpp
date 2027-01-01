#include "game/spike/spike.h"
#include "game/player/movement.h"
#include <cmath>
#include <cstdio>
static int failures = 0;

static void verifies(const char* name, float v, float lo, float hi) {
    const bool ok = v >= lo && v <= hi;
    std::printf("%s %-58s %.3f (expected %.3f to %.3f)\n", ok ? "ok   " : "FAIL", name, v, lo, hi);
    failures += !ok;
}

static void run(Spike& s, float seconds, int who = Spike::kNobody) {
    for (int i = 0; i < int(std::lround(seconds / kStep)); i++) {
        if (who != Spike::kNobody) s.hold(who);
        s.step(kStep);
    }
}

int main() {
    const SpikeSpot spot{{100, 0, 0}, 1, 45};
    {
        Spike s(spot, false);
        run(s, kStep);
        verifies("beeps as soon as it is there", float(s.beeps()), 1, 1);
        run(s, 24.9f);
        verifies("one beep a second until 20 are left", float(s.beeps()), 25, 26);
        const int before = s.beeps();
        run(s, 10);
        verifies("   two a second until 10", float(s.beeps() - before), 19, 21);
        run(s, 9);
        const int last = s.beeps();
        verifies("still there one second before", float(s.state() == Spike::Planted), 1, 1);
        run(s, 1);
        verifies("   without short beeps in that second", float(s.beeps() - last), 0, 1);
        run(s, .2f);
        verifies("explodes at 45 seconds", float(s.state() == Spike::Exploded), 1, 1);
        run(s, 1);
        verifies("the explosion grows", s.blast(), 2800, 3499);
        run(s, 1);
        verifies("   up to 35 meters", s.blast(), 3500, 3500);
        run(s, 6);
        verifies("   and is gone", s.blast(), 0, 0);
    }
    {
        Spike s(spot, false);
        run(s, 3.4f, Spike::kPlayer);
        run(s, .1f);
        verifies("letting go before half loses it all", s.progress(), 0, 0);
        run(s, 3.6f, Spike::kPlayer);
        run(s, .1f);
        verifies("   after half keeps half", s.progress(), 3.5f, 3.5f);
        run(s, 1, 4);
        verifies("   for anybody", s.progress(), 4.4f, 4.6f);
        s.hold(Spike::kPlayer);
        s.hold(4);
        s.step(kStep);
        verifies("whoever has it keeps it", float(s.holder()), 4, 4);
        run(s, 2.6f, 4);
        verifies("defused", float(s.state() == Spike::Defused), 1, 1);
        run(s, 40);
        verifies("   and never explodes", s.blast(), 0, 0);
    }
    {
        Spike s({{}, 0, 7.05f}, false), late({{}, 0, 6.9f}, false);
        run(s, 7.2f, Spike::kPlayer);
        run(late, 7.2f, Spike::kPlayer);
        verifies("7 seconds are enough", float(s.state() == Spike::Defused), 1, 1);
        verifies("   and less are not", float(late.state() == Spike::Exploded), 1, 1);
    }
    {
        const Spike s(spot, true);
        verifies("within reach", float(s.reaches({260, 0, 0})), 1, 1);
        verifies("   and out of it", float(s.reaches({280, 0, 0})), 0, 0);
        verifies("   and on another floor", float(s.reaches({100, 0, 200})), 0, 0);
    }
    {
        const BombSite b{"Ascent", "B", {-4000, -8700, -100}, {-2300, -6850, -25}};
        verifies("inside the bomb site", float(b.holds({-3600, -8100, -100})), 1, 1);
        verifies("   beside it", float(b.holds({-4100, -8100, -100})), 0, 0);
        verifies("   on a box in it, too high", float(b.holds({-3600, -8100, 60})), 0, 0);
    }
    std::printf("%s\n", failures ? "FAILURES" : "all good");
    return failures ? 1 : 0;
}
