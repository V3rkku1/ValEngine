using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Kismet;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.Engine.Curves;
using CUE4Parse.UE4.Objects.UObject;

// Glow that changes during an action: the effect's blueprint plays a timeline and, on each frame, passes its curves to material
// parameters.
// Who: 1 weapon, 2 magazine. Value(t) returns a number or a color.
sealed record Change(int Who, int Material, string Parameter, bool Color, float Duration, Func<float, float[]> Value);

sealed class Lines(DefaultFileProvider game) {
    public readonly SortedDictionary<string, int> Outside = [];
    void Leave(string m) => Outside[m] = Outside.GetValueOrDefault(m) + 1;

    // Curve value: before the first and after the last key it stays still.
    public static float Curve(FRichCurveKey[] k, float t) {
        if (k.Length == 0) return 0;
        if (t <= k[0].Time) return k[0].Value;
        if (t >= k[^1].Time) return k[^1].Value;
        var i = 0;
        while (t >= k[i + 1].Time) i++;
        var (a, b) = (k[i], k[i + 1]);
        var d = b.Time - a.Time;
        if (d <= 0 || a.InterpMode == ERichCurveInterpMode.RCIM_Constant) return a.Value;
        var x = (t - a.Time) / d;
        if (a.InterpMode != ERichCurveInterpMode.RCIM_Cubic) return a.Value + (b.Value - a.Value) * x;
        float p1 = a.Value + a.LeaveTangent * d / 3, p2 = b.Value - b.ArriveTangent * d / 3, y = 1 - x;
        return y * y * y * a.Value + 3 * y * y * x * p1 + 3 * y * x * x * p2 + x * x * x * b.Value;
    }
    public static FRichCurveKey[] Keys(object? v) => (v is FScriptStruct s ? s.StructType : v) is FStructFallback f
        && f.Properties.FirstOrDefault(p => p.Name.Text == "Keys")?.Tag?.GenericValue is UScriptArray a
        ? [.. a.Properties.Select(p => (p.GenericValue as FScriptStruct)?.StructType).OfType<FRichCurveKey>()] : [];
    static string? Name(KismetExpression? e) => e is EX_VariableBase v ? v.Variable.New?.Path.LastOrDefault().Text : null;
    static (string F, KismetExpression[] P, KismetExpression? From)? Call(KismetExpression? e, KismetExpression? from = null) =>
        e switch { EX_Context c => Call(c.ContextExpression, c.ObjectExpression),
        EX_FinalFunction f => (f.StackNode.Name, f.Parameters, from),
        EX_VirtualFunction f => (f.VirtualFunctionName.Text, f.Parameters, from), _ => null };

    // Inspection that changes with each press (Kuronami, faster every time): the animations its logic hands to the players, one set
    // per press. Empty when it always plays the same one.
    public List<(string Arms, string? Weapon, string? Other, float Pace)> Steps(string fxc) {
        var r = new List<(string Arms, string? Weapon, string? Other, float Pace)>();
        game.ReadScriptData = true;
        try {
            if (!game.TryLoadPackage(fxc, out var p)) return r;
            var all = Stats.Inheritance(Stats.Standard(game, fxc));
            var now = new Dictionary<string, object?>();
            void Close() {
                if (now.TryGetValue("arms", out var a) && a is string arms && r.All(x => x.Arms != arms))
                    r.Add((arms, now.GetValueOrDefault("weapon") as string, now.GetValueOrDefault("other") as string,
                        now.GetValueOrDefault("pace") is float f && f > 0 ? f : 1));
                now.Clear();
            }
            foreach (var e in p.GetExports().OfType<UStruct>().SelectMany(s => s.ScriptBytecode ?? [])) {
                var (v, a) = e switch { EX_Let l => (l.Variable, l.Assignment), EX_LetBase l => (l.Variable, l.Assignment),
                    _ => ((KismetExpression?)null, (KismetExpression?)null) };
                if (v is not EX_Context c || Name(c.ObjectExpression) is not {} who || Name(c.ContextExpression) is not {} field) continue;
                var part = who.StartsWith("CharacterAnimation") ? "arms" : who.Contains("Attachment_Component") ? "other"
                    : who.StartsWith("Comp_FXC_PlayAnimation_Equippable") ? "weapon" : null;
                if (part == null) continue;
                if (field == "1P_Animation" && a is EX_ObjectConst o) {
                    if (part == "arms") Close();
                    now[part] = o.Value.ResolvedObject?.Package?.Name;
                } else if (field == "1P_PlayRate" && part == "arms" && Name(a) is {} rate && !now.ContainsKey("pace"))
                    now["pace"] = Stats.Num(all, rate, 1);
            }
            Close();
        } finally { game.ReadScriptData = false; }
        return r.Count > 1 && r.All(x => x.Weapon != null) ? r : [];
    }

    public List<Change> Read(string fxc) {
        var r = new List<Change>();
        game.ReadScriptData = true;
        try {
            var seen = new HashSet<string>();
            for (var pac = fxc; pac != null && seen.Add(pac);) {
                if (!game.TryLoadPackage(pac, out var p)) break;
                var ex = p.GetExports().ToArray();
                foreach (var m in OfOne(ex))
                    if (!r.Any(q => q.Who == m.Who && q.Material == m.Material && q.Parameter == m.Parameter)) r.Add(m);
                pac = ex.OfType<CUE4Parse.UE4.Objects.Engine.UBlueprintGeneratedClass>()
                    .FirstOrDefault()?.SuperStruct?.ResolvedObject?.Package?.Name is {} parent && parent.StartsWith("/Game")
                    ? parent : null;
            }
        } finally { game.ReadScriptData = false; }
        return r;
    }

    IEnumerable<Change> OfOne(UObject[] ex) {
        var spans = new Dictionary<string, (float Dur, Func<float, float[]> F)>();
        // Riot leaves behind timelines that nothing starts (the inspection of Kuronami): those never write anything.
        var started = ex.OfType<UStruct>().SelectMany(s => s.ScriptBytecode ?? [])
            .Select(e => Call(e is EX_Let l ? l.Assignment : e)).Where(q => q is { F: "Play" or "PlayFromStart" or "Reverse" or
            "ReverseFromEnd" or "SetPlaybackPosition" or "SetNewTime" }).Select(q => Name(q!.Value.From)).ToHashSet();
        foreach (var t in ex.Where(e => e.ExportType == "TimelineTemplate" && (e.GetOrDefault("bAutoPlay", false)
            || started.Contains(e.Name.EndsWith("_Template") ? e.Name[..^9] : e.Name))))
            foreach (var (field, dice) in new[] { ("FloatTracks", "CurveFloat"), ("VectorTracks", "CurveVector"),
                ("LinearColorTracks", "CurveLinearColor") })
                foreach (var f in t.GetOrDefault<FStructFallback[]>(field, [])) {
                    var c = f.GetOrDefault<FPackageIndex>(dice)?.Load();
                    if (c == null) continue;
                    var k = c.Properties.Where(q => q.Name.Text is "FloatCurve" or "FloatCurves").OrderBy(q => q.ArrayIndex)
                        .Select(q => (q.ArrayIndex, K: Keys(q.Tag?.GenericValue))).ToArray();
                    var n = field == "FloatTracks" ? 1 : field == "VectorTracks" ? 3 : 4;
                    var cs = Enumerable.Range(0, n).Select(i => k.FirstOrDefault(q => q.ArrayIndex == i).K ?? []).ToArray();
                    spans[f.GetOrDefault<FName>("PropertyName").Text] =
                        (cs.SelectMany(q => q).Select(q => q.Time).DefaultIfEmpty(0).Max(),
                        x => [.. cs.Select(q => Curve(q, x))]);
                }
        if (spans.Count == 0) yield break;
        var voiceLines = ex.OfType<UStruct>().SelectMany(s => s.ScriptBytecode ?? []).ToArray();
        var valid = new Dictionary<string, List<KismetExpression>>();
        var outputs = new Dictionary<string, (int, int)>();
        var lists = new HashSet<string>();
        foreach (var e in voiceLines) {
            var (v, a) = e switch { EX_Let l => (l.Variable, l.Assignment), EX_LetBase l => (l.Variable, l.Assignment),
                _ => ((KismetExpression?)null, e) };
            if (Name(v) is {} n && a is not EX_NoObject) {
                if (!valid.TryGetValue(n, out var l)) valid[n] = l = [];
                l.Add(a!);
            }
            if (Call(a) is not {} q) continue;
            if (q.F is "GetFirstPersonMaterial" or "GetFirstPersonMagazineMaterial" && Whole(q.P[0]) is {} i) {
                foreach (var s in q.P.Skip(1))
                    if (Name(s) is {} x) outputs[x] = (q.F.Contains("Magazine") ? 2 : 1, i);
            } else if (q.F == "GetMagazine") {
                foreach (var s in q.P)
                    if (Name(s) is {} x) lists.Add(x);
            }
        }
        foreach (var e in voiceLines)
            if (Call(e is EX_Let l0 ? l0.Assignment : e) is { F: "Array_Get" } q && q.P.Length > 2 && Name(q.P[0]) is {} from
                && lists.Contains(from) && Whole(q.P[1]) is {} i && Name(q.P[2]) is {} x)
                outputs[x] = (2, i);
        int? Whole(KismetExpression e) => e switch { EX_IntConst c => c.Value, EX_IntZero => 0, EX_IntOne => 1,
            EX_IntConstByte c => c.Value, EX_VariableBase when Name(e) is {} n && valid.TryGetValue(n, out var l)
            && l.Count == 1 => Whole(l[0]), _ => null };
        (int, int)? Owner(KismetExpression? e, int f = 0) {
            if (e == null || f > 6) return null;
            if (e is EX_CastBase k) return Owner(k.Target, f + 1);
            if (e is EX_InterfaceContext ic) return Owner(ic.InterfaceValue, f + 1);
            if (Name(e) is {} n) {
                if (outputs.TryGetValue(n, out var s)) return s;
                foreach (var a in valid.GetValueOrDefault(n) ?? [])
                    if (Owner(a, f + 1) is {} r) return r;
                return null;
            }
            if (Call(e) is { F: "CreateDynamicMaterialInstance" } q) {
                if (q.From != null && Whole(q.P[0]) is {} i)
                    return (Name(q.From) is {} d && lists.Contains(d) ? 2 : 1, i);
                return q.P.Length > 1 ? Owner(q.P[1], f + 1) : null;
            }
            return null;
        } (float Dur, Func<float, float[]> F)? Tally(KismetExpression e, int f = 0) {
            if (f > 8) return null;
            Func<float, float[]> Anchored(params float[] v) => _ => v;
            switch (e) {
                case EX_FloatConst c:
                    return (-1, Anchored(c.Value));
                case EX_DoubleConst c:
                    return (-1, Anchored((float)c.Value));
                case EX_IntZero:
                    return (-1, Anchored(0));
                case EX_IntOne:
                    return (-1, Anchored(1));
                case EX_IntConst c:
                    return (-1, Anchored(c.Value));
                case EX_Cast c:
                    return Tally(c.Target, f + 1);
                case EX_StructConst s:
                    {
                        var v = s.Properties.Select(q => Tally(q, f + 1)).ToArray();
                        return v.Any(q => q == null) ? null
                            : (v.Max(q => q!.Value.Dur), x => [.. v.Select(q => q!.Value.F(x)[0])]);
                    }
            }
            if (Name(e) is {} n) {
                if (spans.TryGetValue(n, out var t)) return (Math.Max(t.Dur, 0), t.F);
                return valid.GetValueOrDefault(n) is { Count: 1 } l ? Tally(l[0], f + 1) : null;
            }
            if (Call(e) is not {} q2) return null;
            var p = q2.P.Select(a => Tally(a, f + 1)).ToArray();
            if (p.Length == 0 || p.Any(a => a == null)) return null;
            var dur = p.Max(a => a!.Value.Dur);
            float[] A(int i, float x) => p[i]!.Value.F(x);
            float B(float[] v, int i) => v.Length == 1 ? v[0] : i < v.Length ? v[i] : 1;
            Func<float, float[]>? Two(Func<float, float, float> g) => p.Length < 2 ? null : x => {
                var (a, b) = (A(0, x), A(1, x));
                return [.. Enumerable.Range(0, Math.Max(a.Length, b.Length)).Select(i => g(B(a, i), B(b, i)))];
            };
            var r = q2.F.Split('_')[0] switch { "Multiply" => Two((a, b) => a * b), "Add" => Two((a, b) => a + b),
                "Subtract" => Two((a, b) => a - b), "Divide" => Two((a, b) => b == 0 ? 0 : a / b), "Conv" => x => A(0, x),
                "MakeColor" or "MakeVector" => x => [.. p.Select(a => a!.Value.F(x)[0])],
                "Lerp" or "LinearColorLerp" or "VLerp" when p.Length == 3 => x => {
                var (a, b, k) = (A(0, x), A(1, x), A(2, x)[0]);
                return [.. Enumerable.Range(0, Math.Max(a.Length, b.Length)).Select(i => B(a, i) + (B(b, i) - B(a, i)) * k)];
            }, "FClamp" when p.Length == 3 => x => [Math.Clamp(A(0, x)[0], A(1, x)[0], Math.Max(A(1, x)[0], A(2, x)[0]))],
                "SelectFloat" => null, _ => (Func<float, float[]>?)null };
            if (r == null) {
                Leave("tally " + q2.F);
                return null;
            }
            return (dur, r);
        }
        foreach (var e in voiceLines) {
            if (Call(e) is not {} q || q.F is not ("SetScalarParameterValue" or "SetVectorParameterValue") || q.P.Length < 2)
                continue;
            if (Tally(q.P[1]) is not {} v) {
                Leave("value from outside the timeline");
                continue;
            }
            if (v.Dur < 0) continue;
            if (q.P[0] is not EX_NameConst name) {
                Leave("parameter without a fixed name");
                continue;
            }
            if (Owner(q.From) is not {} d) {
                Leave("material not identified");
                if (Environment.GetEnvironmentVariable("EXTRACTOR_LOGIC") == "2")
                    Console.WriteLine(
                        $"   ? {ex[0].Owner?.Name}: {Name(q.From)} = {string.Join(" | ", (valid.GetValueOrDefault(Name(q.From) ?? "") ?? []).Select(a => Call(a) is { } z ? $"{Name(z.From)}.{z.F}({string.Join(",", z.P.Select(y => Name(y) ?? y.GetType().Name))})" : Name(a) ?? a.GetType().Name))}");
                continue;
            }
            yield return new Change(d.Item1, d.Item2, name.Value.Text, q.F.Contains("Vector"), v.Dur, v.F);
        }
    }

    // Study: how many weapon effects change materials and what I still cannot read.
    public void Count(int step, int rest) {
        var n = 0;
        var with = 0;
        var tot = 0;
        foreach (var f in game.Files.Keys.Where(k => k.Contains("/Equippables/Guns/") && k.Contains("FXC_") && !k.Contains("_3P")
            && k.EndsWith(".uasset")).Order().Where((_, i) => i % step == rest).ToArray())
            try {
                n++;
                var l = Read("/Game" + f["ShooterGame/Content".Length..^".uasset".Length]);
                if (l.Count > 0) {
                    with++;
                    tot += l.Count;
                }
            } catch (Exception e) { Leave("error " + e.Message.Split('\n')[0]); }
        Console.WriteLine($"{n} effects, {with} with material timeline, {tot} mudancas");
        foreach (var (k, v) in Outside.OrderByDescending(x => x.Value)) Console.WriteLine($"{v}\t{k}");
    }
}
