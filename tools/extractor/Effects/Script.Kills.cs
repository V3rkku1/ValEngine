using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Kismet;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.UObject;

// What changes on each kill.
sealed partial class Script {
    readonly HashSet<string> hidden = [];

    // The weapon changed state: whoever listens (the ORA permanent one, the Deathwish gas) reacts. 2 equipping, 3 inspecting, 5
    // firing, 6 reloading.
    void Change(string action) {
        if (action == Names.Equip) Notify("OnItemEquipped");
        if (action == "") return;
        var e = action == Names.Equip ? 2.0 : action == Names.Inspect ? 3.0 : action.StartsWith(Names.Shoot) ? 5.0 : 6.0;
        Notify("OnEquippableVFXStateChanged", e);
        if (action.StartsWith(Names.Shoot)) Every("OnShot");
        TellParticles(e);
    }

    void TellParticles(double e) {
        foreach (var (v, f) in living.Where(v => v.C != null)
            .SelectMany(v => v.C!.F.Keys.Where(k => k.Item2.StartsWith("BndEvt__")
            && k.Item2.EndsWith("VFX State Changed Handled__DelegateSignature")).Select(k => (v, k.Item2)).Distinct()).ToArray())
            Call(v, f, [e]);
    }

    // Removes the still part at the end. The last frame gets the exact value where the curve stopped: 0.9999997 instead of 1 left
    // the Ayakashi silencer lit until the end of the reload.
    static void Trim(List<State> l) {
        var u = l[^1];
        while (l.Count > 1 && l[^2].Equal(u)) l.RemoveAt(l.Count - 1);
        l[^1] = u;
    }

    // A single kill, frame by frame, on the global values (the sweep of the ORA letters).
    // Pieces the permanent effect hides until the player leads in kills (Champions outlines).
    readonly Dictionary<int, bool> visible = [];
    public List<int> OnlyWithKill = [];
    List<int> cleared = [];

    void Every(string evt, params object?[] a) {
        foreach (var n in listeners.Keys.Where(k => k.Split('@')[0] == evt).ToArray()) Notify(n, a);
    }

    void Crown(bool yes) {
        leader = yes;
        Every("OnChampionUpdated", yes ? champion : null);
        // one leader per side (Champions 2026)
        Every("OnTeamChampionUpdated", yes ? champion : null, yes ? champion : null);
    }

    // A kill by whoever holds the weapon arrives by two paths: the effect's event component and the match's general notice
    // (OnPlayerKill), which Champions 2021 and 2023 listen to.
    const string EvKill = "Comp_FXC_Game_Event_LocalPlayerGotKill";
    (Thing, string)[] ofKill = [];

    bool HearsKill() {
        ofKill = [.. living.Where(v => v.C != null).SelectMany(v => v.C!.F.Keys.Where(k => k.Item2.StartsWith("BndEvt__")
            && k.Item2.EndsWith(EvKill + "__DelegateSignature")).Select(k => (v, k.Item2)).Distinct())];
        return ofKill.Length > 0 || listeners.Keys.Any(k => k.Split('@')[0] is EvKill or "OnPlayerKill");
    }

    void RegisterKill(int inRound) {
        object?[] a = [person, new Thing("Other") { Name = "Target" }, (double)inRound, 0.0, null, weapon, new List<object?>()];
        foreach (var (v, f) in ofKill) Call(v, f, a);
        Every(EvKill, a);
        Every("OnPlayerKill", a);
    }

    // Keeps how the permanent effects are, to try a situation (leading, aiming) and go back.
    Action Remember() {
        var who = living.Append(skin).ToArray();
        var were = who.Select(c => new Dictionary<string, object?>(c.V, StringComparer.OrdinalIgnoreCase)).ToArray();
        var a = now.ToDictionary(p => p.Key, p => p.Value.Copy());
        var vi = new Dictionary<int, bool>(visible);
        var (l0, z0) = (leader, whileAiming);
        return () => {
            foreach (var (c, v) in who.Zip(were)) {
                c.V.Clear();
                foreach (var (k, x) in v) c.V[k] = x;
            }
            now.Clear();
            foreach (var (k, x) in a) now[k] = x.Copy();
            visible.Clear();
            foreach (var (k, x) in vi) visible[k] = x;
            (leader, whileAiming) = (l0, z0);
            waits.Clear();
            durations.Clear();
        };
    }

    // How long a kill is followed until it settles: the Champions 2026 glass only goes out nine seconds later.
    const int Settling = (int)(12 / Step);

    void Settle(Action? each = null) {
        for (var i = 0; i < Settling && (i == 0 || waits.Count > 0 || durations.Any(t => t.T!.Walks && !t.T.Loop)); i++) {
            Walk(Step);
            each?.Invoke();
        }
    }

    void Aim(bool yes) {
        whileAiming = yes;
        Every("OnEquippableZoomVFXStateChanged", yes);
        // the sight component of the weapon itself: when it starts to open or close and when it gets there (Evori faces)
        Every(yes ? "OnZoomInStarted" : "OnUnZoomStarted", null, 1.0, true);
        Settle();
        Every(yes ? "OnZoomInCompleted" : "OnUnZoomCompleted", null, 1.0, true);
        Settle();
    }

    public State Basic((int, int) k) => basic.GetValueOrDefault(k) ?? new();
    public bool HearsLeader => listeners.Keys.Any(k => k.Split('@')[0] is "OnChampionUpdated" or "OnTeamChampionUpdated");

    public bool HearsSight => listeners.Keys.Any(k => k.Split('@')[0] is "OnEquippableZoomVFXStateChanged" or "OnZoomInStarted"
        or "OnZoomInCompleted") || asksSight;
    bool asksSight;  // the logic of a kill looks at whether the sight is open

    public List<Recovery> OneKill(bool everything = false, bool leading = false,
        bool crown = false, bool aiming =
        false) // aiming: the kill is made with the sight open. crown: instead of the kill, the instant the player takes the lead. everything: also the materials, and only the numbers that go back to what they were; what stays belongs to the kill count (Kill)
        {
        var r = new List<Recovery>();
        if (!HearsKill() && !crown || ofKill.Length == 0 && !everything) return r;
        deaths = everything ? 1 : 0;
        Read(() => {
            waits.Clear();
            durations.Clear();
            foreach (var k in now.Keys.ToArray()) now[k] = basic.TryGetValue(k, out var b) ? b.Copy() : new();
            var recovery = Remember();
            if (leading) {
                Crown(true);
                Settle();
                waits.Clear();
                durations.Clear();
            }
            if (aiming) Aim(true);
            moves.Clear();
            var qs = new List<Dictionary<(int, int), State>>();
            void Photo() => qs.Add(now.ToDictionary(p => p.Key, p => p.Value.Copy()));
            if (everything && !crown) {
                RegisterKill(1);
                Settle();
                deaths = 2;
                moves.Clear();
            }
            if (everything) Photo();
            if (crown) Crown(true);
            else RegisterKill(everything ? 2 : 1);
            Photo();
            for (var i = 0; i < Settling && (waits.Count > 0 || durations.Any(t => t.T!.Walks && !t.T.Loop)); i++) {
                Walk(Step);
                Photo();
            }
            if (everything)
                foreach (var k in moves.Keys.ToArray()) {
                    var l = qs.Select(q => q.GetValueOrDefault(k)?.Copy() ?? new()).ToList();
                    float V(State e, string n) => e.E.TryGetValue(n, out var x) ? x : Number(k.Item1, k.Item2, n) ?? 0;
                    var m = moves[k].Copy();
                    foreach (var n in m.E.Keys.ToArray())
                        if (!crown && Math.Abs(V(l[0], n) - V(l[^1], n)) > .02f
                            || l.All(e => Math.Abs(V(e, n) - V(l[0], n)) < 1e-4f)) {
                            m.E.Remove(n);
                            var v0 = V(l[0], n);
                            foreach (var e in l) e.E[n] = v0;
                        }
                    foreach (var n in m.C.Keys.ToArray())
                        if (!crown && !Equals(l[0].C.TryGetValue(n, out var c0) ? c0 : null, l[^1].C.TryGetValue(n, out var c1)
                            ? c1 : null)) {
                            m.C.Remove(n);
                            foreach (var e in l)
                                if (l[0].C.TryGetValue(n, out var c)) e.C[n] = c;
                                else e.C.Remove(n);
                        }
                    if (m.E.Count + m.C.Count > 0) r.Add(new(k.Item1, k.Item2, 0, l, -1, l[^1].Copy(), [], m));
                }
            else
                foreach (var k in moves.Keys.Where(k => k.Item1 == -1).ToArray())
                    r.Add(new(k.Item1, k.Item2, 0, [.. qs.Select(q => q.GetValueOrDefault(k) ?? new())], -1, now[k].Copy(), [],
                        moves[k]));
            recovery();
        });
        deaths = 0;
        return r;
    }

    // What the permanent logic leaves in the materials after each kill by whoever holds the weapon (Champions 2022 crystal,
    // counter, gold), in four situations: 0 normal, 1 leading in kills, 2 aiming, 3 both. Call last: it changes the state of the
    // effects.
    public List<int> OnlyLeading = [];

    public List<Dictionary<(int, int), State>[]> Kill(int until) {
        var r = new List<Dictionary<(int, int), State>[]>();
        if (living.Count == 0) return r;
        Dictionary<(int, int), State> Photo() => now.ToDictionary(p => p.Key, p => p.Value.Copy());
        var (hears, leads, sight) = (HearsKill(), HearsLeader, HearsSight);
        if (!hears && !leads && !sight) return r;
        Read(() => {
            luck = _ => 0;
            waits.Clear();
            durations.Clear();
            foreach (var k in now.Keys.ToArray()) now[k] = basic.TryGetValue(k, out var b) ? b.Copy() : new();
            var before = cleared;
            // Drawing the weapon while already leading writes some global values that taking the lead with it in hand does not
            // (IsChampion of the Champions 2025, which lights the outline of the whole weapon): what differs from a common draw.
            var drawn = new Dictionary<(int, int), State>();
            if (leads) {
                Dictionary<(int, int), State> Redraw(bool leading) {
                    var recovery = Remember();
                    var heard = listeners.ToDictionary(p => p.Key, p => p.Value.ToList());
                    (leader, asksMatch) = (leading, true);
                    foreach (var v in living.Where(v => v.C != null).ToArray())
                        Call(v, "StartEffect", [person, new Thing("Context"), 0.0, true]);
                    Notify("Comp_FXC_Game_Event_InitEffect");
                    Settle();
                    var f = Photo();
                    asksMatch = false;
                    listeners.Clear();
                    foreach (var (k, l) in heard) listeners[k] = l;
                    recovery();
                    return f;
                }
                var (common, crowned) = (Redraw(false), Redraw(true));
                foreach (var (k, e) in crowned.Where(p => p.Key.Item1 == -1)) {
                    var other = common.GetValueOrDefault(k) ?? new();
                    var only = new State();
                    foreach (var (n, x) in e.E)
                        if (!other.E.TryGetValue(n, out var y) || Math.Abs(x - y) > 1e-4f) only.E[n] = x;
                    foreach (var (n, x) in e.C)
                        if (!other.C.TryGetValue(n, out var y) || !Equals(x, y)) only.C[n] = x;
                    if (only.E.Count + only.C.Count > 0) drawn[k] = only;
                }
            }
            Dictionary<(int, int), State> Leading() {
                var f = Photo();
                foreach (var (k, e) in drawn) {
                    var to = f[k] = f.GetValueOrDefault(k) ?? new();
                    foreach (var (n, x) in e.E) to.E[n] = x;
                    foreach (var (n, x) in e.C) to.C[n] = x;
                }
                return f;
            }
            void Four() {
                var f = new Dictionary<(int, int), State>[4];
                f[0] = Photo();
                var recovery = Remember();
                if (sight) {
                    Aim(true);
                    f[2] = Photo();
                    recovery();
                } else f[2] = f[0];
                if (leads) {
                    Crown(true);
                    Settle();
                    f[1] = Leading();
                    if (deaths == 0) OnlyLeading = [.. before.Where(q => visible.GetValueOrDefault(q))];
                    if (sight) {
                        Aim(true);
                        f[3] = Leading();
                    } else f[3] = f[1];
                    recovery();
                } else (f[1], f[3]) = (f[0], f[2]);
                r.Add(f);
                if (Environment.GetEnvironmentVariable("EXTRACTOR_LOGIC") is "3")
                    foreach (var (k, e) in f[0])
                        Console.WriteLine(
                            $"   KILLS {deaths} who {k.Item1} place {k.Item2} {string.Join(' ', e.E.Select(z => $"{z.Key}={z.Value:0.##}"))} {string.Join(' ', e.C.Select(z => $"{z.Key}={z.Value.Hex}"))}");
            }
            deaths = 0;
            Four();
            for (deaths = 1; hears && deaths <= until; deaths++) {
                RegisterKill((deaths - 1) % 5 + 1);
                Settle();
                Four();
                if (deaths == 1) OnlyWithKill = [.. before.Where(q => visible.GetValueOrDefault(q))];
            }
            deaths = 0;
        });
        return r;
    }
}
