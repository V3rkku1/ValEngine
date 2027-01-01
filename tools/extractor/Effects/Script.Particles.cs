using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Kismet;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.UObject;

// Particles the logic spawns.
sealed partial class Script {
    // Particles the logic spawns on the spot, with the action, the roll result and the instant: the Deathwish faces, the snake of
    // the Champions 2026 kill.
    public sealed record Spawned(int Turn, float T, string FilePath, bool Body, string Point, double[] Pos, double[] Spin,
        double[] Scale);
    readonly List<Spawned> spawned = [];

    void Spawns(Spawned n) {
        if (!spawned.Any(x => x.Turn == n.Turn && x.T == n.T && x.FilePath == n.FilePath && x.Body == n.Body && x.Point == n.Point
            && x.Pos.SequenceEqual(n.Pos) && x.Spin.SequenceEqual(n.Spin)))
            spawned.Add(n);
    }

    // Permanent effects the last action turned off and only turns back on when it ends
    readonly HashSet<string> off = new(StringComparer.OrdinalIgnoreCase);
    public IEnumerable<string> TurnedOff => Permanent().Select(x => x.FilePath).Where(off.Contains);
    bool spawning;
    int spawnTurn;
    /* extra pieces of the sight (3) and of the silencer (4): the logic paints their outline with the weapon's outline material */
    public List<(int Piece, int Who)> AttachedOnes = [];
    readonly Dictionary<(int, int), List<(int, int)>> siblings = [];
    public List<string> Systems = [];  // Systems: each effect whose material the logic paints; its owner is 200 + the position

    Thing Psc(string file) {
        var i = Systems.IndexOf(file);
        if (i < 0) {
            i = Systems.Count;
            Systems.Add(file);
        }
        var k = "psc" + i;
        return weapon.V.TryGetValue(k, out var c) ? (Thing)c!
            : (Thing)(weapon.V[k] = new Thing("Psc") { Who = 200 + i, Name = file })!;
    }

    readonly Dictionary<(string, string), int[]> slots = [];

    // Emitters of an effect whose material goes by this name.
    int[] Slot(string file, string slot) {
        if (slots.TryGetValue((file, slot), out var r)) return r;
        r = !game.TryLoadPackage(file, out var p) ? [] : [.. (p.GetExports().FirstOrDefault(e => e.ExportType == "ParticleSystem")
            ?.GetOrDefault<FPackageIndex[]>("Emitters", []) ?? []).Select((e, i) => (I: i, Named: e.Load()
            ?.GetOrDefault<FPackageIndex[]>("LODLevels", []).FirstOrDefault()?.Load()?.GetOrDefault<FPackageIndex>("RequiredModule")
            ?.Load()?.GetOrDefault<FName[]>("NamedMaterialOverrides", []) ?? []))
            .Where(x => x.Named.Any(n => n.Text.Equals(slot, StringComparison.OrdinalIgnoreCase))).Select(x => x.I)];
        return slots[(file, slot)] = r;
    }

    // ofSight: the sight effects start on the weapon, not on whoever holds it.
    public (List<Spawned> L, int Times) Spawn(string fxc, string action, float until, bool ofSight = false) {
        Permanent();
        spawned.Clear();
        off.Clear();
        spawning = true;
        var times = 1;
        for (spawnTurn = 0; spawnTurn < times; spawnTurn++)
            Read(() => {
                var v = spawnTurn;
                last = 0;
                luck = n => {
                    last = n;
                    return v % n;
                };
                waits.Clear();
                durations.Clear();
                moments.Clear();
                clock = 0;
                var player = new Thing("Eu") { C = Open(fxc) };
                Change(action);
                Call(player, "StartEffect", [ofSight ? weapon : person, new Thing("Context"), 0.0, true]);
                Spawn();
                Call(player, "UpdateEffectPerspective", [0.0, true]);
                for (var i = 0; i < until / Step && (waits.Count > 0 || moments.Any(h => !h.Loop && !h.Stopped)
                    || durations.Any(t => t.T!.Walks)); i++)
                    Walk(Step);
                if (v == 0 && last > 1 && spawned.Count > 0) times = Math.Min(last, 8);
            });
        spawning = false;
        var r = spawned.ToList();
        if (times > 1 && r.GroupBy(x => x.Turn).Select(g => string.Join("|", g.Select(x => $"{x.T:0.00} {x.FilePath} {x.Point}")))
            .Distinct().Count() < 2) {
            r.RemoveAll(x => x.Turn > 0);
            times = 1;
        }
        return (r, times);
    }

    // What spawns on each kill, from the first onwards. aiming: with the sight open some skins spawn nothing.
    // What the permanent effect spawns when equipping and stays on all the time (the Champions 2024 laser). Only what does not
    // end by itself; turning one of them on again mid action does not spawn another.
    public Func<string, bool>? NoEnd;
    public int KillsSoFar { init => deaths = value; }  // how many the player already had when drawing the weapon
    List<Spawned>? permanent;
    public List<Spawned> Permanent() => permanent ??= [.. spawned.GroupBy(n => (n.FilePath, n.Point, n.Body))
        .Select(g => g.Last())];
    bool whileAiming;

    public List<List<Spawned>> SpawnOnKill(int until, bool aiming = false,
        bool last = false) // last: the kill that ends the round, with no living enemy
        {
        whileAiming = aiming;
        latest = last;
        try { return Killing(until); } finally { whileAiming = latest = false; }
    }

    List<List<Spawned>> Killing(int until) {
        Permanent();
        var r = new List<List<Spawned>>();
        if (!HearsKill()) return r;
        for (var n = 1; n <= until; n++) {
            spawned.Clear();
            spawnTurn = 0;
            deaths = n;
            Read(() => {
                waits.Clear();
                clock = 0;
                RegisterKill(n);
                for (var i = 0; i < 60; i++) Walk(Step);
            });
            r.Add([.. spawned]);
        }
        deaths = 0;
        return r;
    }

    // Numbers the logic writes on the effect itself, not on its material (SetFloatParameter): the emitters read them in their
    // parameters. The Blackspyre sight dissolves with them when aiming and reloading, and comes back afterwards.
    readonly Dictionary<(string FilePath, string Name), float> numbers = [];

    // Each number from the start of each state (equip, inspect, reload, aim) and from its end ("-"), frame by frame.
    public Dictionary<string, Dictionary<string, Dictionary<string, float[]>>> Numbers(
        IEnumerable<(string Name, string? Fxc)> actions) {
        var r = new Dictionary<string, Dictionary<string, Dictionary<string, float[]>>>(StringComparer.OrdinalIgnoreCase);
        void Watch(string when, float until, Action does) => Read(() => {
            waits.Clear();
            durations.Clear();
            moments.Clear();
            clock = 0;
            numbers.Clear();
            var l = new List<Dictionary<(string, string), float>>();
            does();
            Walk(1e-3f);
            l.Add(new(numbers));
            for (var i = 0; i < until / Step && (waits.Count > 0 || moments.Any(h => !h.Loop && !h.Stopped)
                || durations.Any(t => t.T!.Walks && !eternal.Contains(t))); i++) {
                Walk(Step);
                l.Add(new(numbers));
            }
            foreach (var k in numbers.Keys) {
                var first = l.First(x => x.ContainsKey(k))[k];
                var v = l.Select(x => x.GetValueOrDefault(k, first)).ToList();
                while (v.Count > 1 && v[^1] == v[^2]) v.RemoveAt(v.Count - 1);
                if (!r.TryGetValue(k.FilePath, out var a)) r[k.FilePath] = a = new(StringComparer.OrdinalIgnoreCase);
                if (!a.TryGetValue(k.Name, out var b)) a[k.Name] = b = [];
                b[when] = [.. v];
            }
        });
        foreach (var (name, fxc) in actions) {
            Watch(name, name == Names.Inspect ? 15 : 7, () => {
                Change(name);
                if (fxc != null)
                    Call(new Thing("Eu") { C = Open(fxc) }, "StartEffect", [person, new Thing("Context"), 0.0, true]);
                Spawn();
            });
            Watch(name + "-", 5, () => TellParticles(1));
        }
        Watch(Names.Aim, 5, () => TellParticles(7));
        Watch(Names.Aim + "-", 5, () => TellParticles(1));
        return r;
    }

    // Permanent effects that vanish while aiming.
    public List<string> VanishWhenAiming() {
        hidden.Clear();
        Read(() => {
            Every("OnEquippableZoomVFXStateChanged", true);
            Walk(Step);
        });
        return [.. hidden];
    }
}
