using System.Numerics;
using System.Runtime.InteropServices;
using System.Text;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Exports.Animation;
using CUE4Parse.UE4.Assets.Exports.Animation.ACL;
using CUE4Parse.UE4.Assets.Exports.SkeletalMesh;
using CUE4Parse.UE4.Assets.Exports.StaticMesh;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Objects.UObject;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.Meshes;

// Animations: reading, segments of the montages, timing and the bones that logic moves.
sealed partial class Weapon {
    // Animation frames in the order of the model's bones. A bone without a track uses the base pose (or no change, if additive).
    // A model can use an animation made for another: the bone rotates as in the original, but the skeleton says, bone by bone,
    // where the position comes from (BoneTranslationRetargetingMode, as in the game's engine).
    static (Pose[][] Frames, bool Additive, float Dur) Animate(UAnimSequence a, Model m) {
        var (q, ad, dur, with) = AnimateRaw(a, m);
        var sk = a.Skeleton.Load<USkeleton>()!;
        var bones = sk.ReferenceSkeleton.FinalRefBoneInfo;
        var changed = new List<string>();
        // pose of the model the animation was made on
        var origin = a.RetargetSourceAssetReferencePose is { Length: > 0 } own ? own
            : sk.AnimRetargetSources.TryGetValue(a.RetargetSource, out var stored) ? stored.ReferencePose
            : sk.ReferenceSkeleton.FinalRefBonePose;
        var declared = a.RetargetSourceAssetReferencePose is { Length: > 0 }
            || sk.AnimRetargetSources.ContainsKey(a.RetargetSource);
        for (var i = 0; i < m.Bones.Length; i++) {
            var k = Array.FindIndex(bones, b => b.Name.Text == m.Bones[i]);
            if (k < 0 || !with.Contains(m.Bones[i])) continue;
            var mode = sk.BoneTree[k];
            if (mode == EBoneTranslationRetargetingMode.Animation) continue;
            // A bone the source model lacks is stored as nothing at all. Taken as its place, it moved the bone by its whole distance
            // from the parent: the side disc of the Prelude to Chaos Sheriff stood above the weapon.
            var known = k < origin.Length && (origin[k].Translation.Size() > 1e-3f || Math.Abs(origin[k].Rotation.W) < .9999f);
            var o = P(known ? origin[k] : sk.ReferenceSkeleton.FinalRefBonePose[k]).T;
            var b = m.Base[i].T;
            // Animation with no declared source model: is its position already in the model's place or in the generic skeleton's?
            // Whichever is closer to the track applies.
            if (!(declared && known) && !ad && mode is EBoneTranslationRetargetingMode.AnimationRelative && q.Length > 0
                && (q[0][i].T - b).Length() < (q[0][i].T - o).Length())
                o = b;
            Func<Vector3, Vector3> isNew = mode switch { EBoneTranslationRetargetingMode.Skeleton => _ => ad ? Vector3.Zero : b,
                EBoneTranslationRetargetingMode.AnimationScaled => t => o.Length() > 1e-3f ? t * (b.Length() / o.Length()) : t,
                EBoneTranslationRetargetingMode.AnimationRelative => t => ad ? t : t + (b - o),
                EBoneTranslationRetargetingMode.OrientAndScale => t => Rotate(o, b, t), _ => t => t };
            if (Environment.GetEnvironmentVariable("EXTRACTOR_BONE") == m.Bones[i])
                // study
                Console.WriteLine(
                    $"BONE {a.Name} em {m.Name}: {mode} track {q[0][i].T} origin {o} ({(a.RetargetSourceAssetReferencePose is { Length: > 0 } ? "own" : a.RetargetSource.Text + (sk.AnimRetargetSources.ContainsKey(a.RetargetSource) ? " stored" : " missing"))}) skeleton {sk.ReferenceSkeleton.FinalRefBonePose[k].Translation} model {b} additive {ad}");
            var distant = 0f;
            foreach (var f in q) {
                var t = isNew(f[i].T);
                distant = Math.Max(distant, (t - f[i].T).Length());
                f[i] = f[i] with { T = t };
            }
            if (distant > .2f) changed.Add($"{m.Bones[i]} {mode} {distant:0.0}");
        }
        if (changed.Count > 0) Log.Step("Bone matched to the model", $"{a.Name}: {string.Join(", ", changed)}");
        return (q, ad, dur);
    }

    // Takes the displacement from the source skeleton to the direction and length of this model's bone.
    static Vector3 Rotate(Vector3 from, Vector3 to, Vector3 t) {
        float l1 = from.Length(), l2 = to.Length();
        if (l1 < 1e-3f || l2 < 1e-3f || (from - to).Length() < 1e-3f) return t;
        var x = from / l1;
        var y = to / l2;
        var e = Vector3.Cross(x, y);
        var c = Vector3.Dot(x, y);
        if (c < -.9999f) return t * (l2 / l1);
        return Vector3.Transform(t, Quaternion.Normalize(new Quaternion(e, 1 + c))) * (l2 / l1);
    }

    // With: bones the animation moves. The others stay in the model's own pose and do not go through the position fit (with it,
    // the Ruination silencer left its place during the shot and returned at once).
    static unsafe (Pose[][] Frames, bool Additive, float Dur, HashSet<string> With) AnimateRaw(UAnimSequence a, Model m) {
        var sk = a.Skeleton.Load<USkeleton>()!;
        var bones = sk.ReferenceSkeleton.FinalRefBoneInfo;
        bool ad = a.AdditiveAnimType != EAdditiveAnimationType.AAT_None;
        var nothing = new Pose(Quaternion.Identity, Vector3.Zero, Vector3.Zero);
        if (a.CompressedDataStructure is FUECompressedAnimData ue) {
            var mt = a.GetTrackMap();
            var tr = AnimationUe.Read(ue, mt.Length, a.NumFrames);
            var from = new Dictionary<string, int>();
            for (var i = 0; i < mt.Length; i++) from[bones[mt[i].BoneTreeIndex].Name.Text] = i;
            // Here too a part without keys is at rest at zero, not in the model's pose.
            var rest = ad ? nothing : new Pose(Quaternion.Identity, Vector3.Zero, Vector3.One);
            return ([.. Enumerable.Range(0, a.NumFrames).Select(q => m.Bones.Select((o, i) => from.TryGetValue(o, out var k)
                ? new Pose(tr[k].R?[q] ?? rest.R, tr[k].T?[q] ?? rest.T, tr[k].S?[q] ?? rest.S)
                : ad ? nothing : m.Base[i]).ToArray())], ad, a.SequenceLength, [.. from.Keys]);
        }
        using var t = ((FACLCompressedAnimData)a.CompressedDataStructure!).GetCompressedTracks();
        var h = t.GetTracksHeader();
        int n = (int)h.NumSamples;
        if (ad) t.SetDefaultScale(0);
        var map = a.GetTrackMap();
        var output = new FTransform[Math.Max(map.Length, (int)h.NumTracks) * n];
        // The game packs these animations leaving out only the tracks at rest at zero: a track equal to the skeleton's pose is
        // recorded like any other. So what is missing is zero, never the pose of the skeleton or of the model: with those, the
        // fans were held a quarter turn off and the target of the left hand was elsewhere.
        var refs = new FTransform[bones.Length];
        for (var i = 0; i < refs.Length; i++) refs[i] = FTransform.Identity;
        fixed (FTransform* rp = refs)
            fixed (FTrackToSkeletonMap* mp = map)
                fixed (FTransform* sp = output) nReadACLData(t.Handle, rp, mp, sp);
        var track = new Dictionary<string, int>();
        for (var i = 0; i < map.Length; i++) track[bones[map[i].BoneTreeIndex].Name.Text] = i;
        return ([.. Enumerable.Range(0, n).Select(q => m.Bones.Select((o, i) => track.TryGetValue(o, out var k)
            ? P(output[k * n + q]) : ad ? nothing : m.Base[i]).ToArray())], ad, a.SequenceLength, [.. track.Keys]);
    }

    static Matrix4x4 Global(Model m, Pose[] p, int i) {
        var r = Matrix4x4.Identity;
        for (; i >= 0; i = m.Parents[i]) r *= M(p[i]);
        return r;
    }

    // The sight of some skins has its own animation on equip, inspect and reload (Cyrax).
    List<(string Action, Pose[][] Q, float Dur)> LiveSights(Dictionary<string, string> effects) {
        var r = new List<(string, Pose[][], float)>();
        if (crosshairs.Count == 0) return r;
        foreach (var (name, fxc) in Actions())
            if (effects.GetValueOrDefault(Brief(fxc)) is {} mine) {
                var e = Stats.Inheritance(Stats.Standard(game, mine)).SelectMany(o => o.Owner?.GetExports() ?? [])
                    .FirstOrDefault(e => e.ExportType.StartsWith("Comp_FXC_ReflexAttachment_Play")
                    && e.Name.EndsWith("_GEN_VARIABLE"));
                if (e == null) continue;
                var fx = First(Stats.Inheritance(e), "Reload FXC", "Equip FXC", "Inspect FXC") is {} v ? Stats.Package(v) : null;
                if (fx == null || Stats.Package(Stats.Value(Stats.Inheritance(Stats.Standard(game, fx)),
                    "RedDot_Montage")) is not {} mo || !game.TryLoadPackage(mo, out _)) {
                    Log.Step("Notice", $"animated sight without montage in {name}");
                    continue;
                }
                var (q, ad, dur, _) = Assemble(mo, crosshairs[0], false);
                if (ad || q.Length < 2) continue;
                // The sight is bolted to the weapon by its root. Some of these animations were recorded with it lying in another
                // direction (Glitchpop, Araxys, Magepunk), and the scope stood upright on the Operator while they played.
                if (q.All(f => MathF.Abs(Quaternion.Dot(f[0].R, q[0][0].R)) > .9999f))
                    foreach (var f in q) f[0] = crosshairs[0].Base[0];
                r.Add((name, q, dur));
                Log.Step("Animated sight", $"{name}: {Brief(mo)}, {q.Length} frames at {dur:0.00}s");
            }
        return r;
    }

    UAnimSequence? Sequence(string montage) => Segments(montage).FirstOrDefault().A;

    // Segments of the montage's first track: where it starts, which part of the animation plays and at what rate.
    List<(UAnimSequence A, float Pos, float From, float Until, float Pace, int Laps)> Segments(string montage) {
        var mo = Montage(game.LoadPackage(montage));
        var seg = mo?.GetOrDefault<FStructFallback[]>("SlotAnimTracks",
            []).FirstOrDefault()?.GetOrDefault<FStructFallback>("AnimTrack")?.GetOrDefault<FStructFallback[]>("AnimSegments", [])
            ?? [];
        return [.. seg.Select(s => (A: s.GetOrDefault<FPackageIndex>("AnimReference")?.Load<UAnimSequence>()!,
            s.GetOrDefault<float>("StartPos"), s.GetOrDefault<float>("AnimStartTime"), s.GetOrDefault<float>("AnimEndTime"),
            s.GetOrDefault("AnimPlayRate", 1f) is var r && r != 0 ? r : 1f, Math.Max(1, s.GetOrDefault("LoopingCount", 1))))
            .Where(s => s.A != null)];
    }

    // Order in which the montage's parts play: each segment goes From and To in montage time. Return: where time goes back to at
    // the end, or -1 when the montage finishes.
    sealed record Route(List<(float From, float Until)> L, float Recovery) { public float Dur => L.Sum(x => x.Until - x.From); }

    Route PathOf(string montage, bool follow) {
        var end = Segments(montage).Select(s => s.Pos + (s.Until - s.From) * s.Laps / Math.Abs(s.Pace)).DefaultIfEmpty(0).Max();
        var mo = Montage(game.LoadPackage(montage))!;
        var ps = mo.GetOrDefault<FStructFallback[]>("CompositeSections",
            []).Select(c => (Name: c.GetOrDefault<FName>("SectionName").Text, Goes: c.GetOrDefault<FName>("NextSectionName").Text,
            T: c.GetOrDefault<float>("LinkValue"))).OrderBy(c => c.T).ToArray();
        if (!follow || ps.Length == 0) return new([(0, end)], -1);
        var l = new List<(float, float)>();
        var where = new Dictionary<int, float>();
        var t = 0f;
        // parts that begin together: the last one is the one with length, whatever the order they were saved in
        int Real(int i) {
            while (i >= 0 && i + 1 < ps.Length && ps[i + 1].T <= ps[i].T) i++;
            return i;
        }
        for (var i = Real(0); i >= 0;) {
            if (where.TryGetValue(i, out var recovery)) return new(l, recovery);
            where[i] = t;
            var (from, until) = (ps[i].T, i + 1 < ps.Length ? ps[i + 1].T : end);
            if (until > from) {
                l.Add((from, until));
                t += until - from;
            }
            i = Real(Array.FindIndex(ps, q => q.Name == ps[i].Goes));
        }
        return new(l.Count > 0 ? l : [(0, end)], -1);
    }

    static bool Lock(UAnimSequence a, string field) => a.GetOrDefault(field, false);

    // An animation that moves the character gives its root to the movement when played by a montage, and one with the root locked
    // never uses it: in both the root stays in the model's own pose. Without this the arms turned away (Kuronami inspection).
    static (Pose[][] Frames, bool Additive, float Dur) Locked(UAnimSequence a, (Pose[][] Frames, bool Additive, float Dur) x,
        Model m, bool moves) {
        if (x.Frames.Length == 0 || !(moves && Lock(a, "bEnableRootMotion") || Lock(a, "bForceRootLock"))) return x;
        var way = a.GetOrDefault<FName>("RootMotionRootLock").Text;
        var root = way.EndsWith("AnimFirstFrame") ? x.Frames[0][0]
            : x.Additive ? new Pose(Quaternion.Identity, Vector3.Zero, Vector3.Zero)
            : way.EndsWith("Zero") ? new Pose(Quaternion.Identity, Vector3.Zero, Vector3.One) : m.Base[0];
        return (x.Frames.Select(f => f.Select((p, i) => i == 0 ? root : p).ToArray()).ToArray(), x.Additive, x.Dur);
    }

    // Frames of the whole montage. A single animation, played from start to end, keeps the original frames.
    (Pose[][] Frames, bool Additive, float Dur, float Recovery) Assemble(string montage, Model m, bool follow) {
        var ts = Segments(montage);
        var r = PathOf(montage, follow);
        var moves = ts.Any(s => Lock(s.A, "bEnableRootMotion"));
        (Pose[][] Frames, bool Additive, float Dur) Read(UAnimSequence a) => Locked(a, Animate(a, m), m, moves);
        if (ts.Count == 1 && ts[0] is { From: 0, Pace: 1, Laps: 1, Pos: 0 } u && r.L.Count == 1
            && (r.Recovery < 0 || r.Recovery == 0)) {
            var (q0, ad0, dur0) = Read(u.A);
            return (q0, ad0, dur0, r.Recovery);
        }
        var loaded = ts.Select(s => Read(s.A)).ToArray();
        var rate = Math.Clamp(loaded.Zip(ts).Max(x => (x.First.Frames.Length - 1) / Math.Max(x.First.Dur, 1e-3f)
            * Math.Abs(x.Second.Pace)), 30, 60);
        var n = Math.Max(2, (int)MathF.Ceiling(r.Dur * rate) + 1);
        var output = new Pose[n][];
        for (var k = 0; k < n; k++) {
            var t = r.Dur * k / (n - 1);
            var mt = r.L[^1].Until - 1e-4f;
            foreach (var (from, until) in r.L) {
                if (t < until - from) {
                    mt = from + t;
                    break;
                }
                t -= until - from;
            }
            var i = ts.FindLastIndex(s => s.Pos <= mt + 1e-5f);
            if (i < 0) i = 0;
            var g = ts[i];
            var (q, _, dur) = loaded[i];
            var len = Math.Max(1e-3f, g.Until - g.From);
            var w = Math.Min((mt - g.Pos) * Math.Abs(g.Pace), len * g.Laps - 1e-4f);
            w = Math.Max(0, w) % len;
            if (g.Pace < 0) w = len - w;
            var x = Math.Clamp((g.From + w) / Math.Max(dur, 1e-3f), 0, 1) * (q.Length - 1);
            var a = (int)x;
            var b = Math.Min(a + 1, q.Length - 1);
            var f = x - a;
            output[k] = f < 1e-4f ? q[a] : [.. q[a].Select((p, o) =>
                new Pose(Quaternion.Slerp(Quaternion.Normalize(p.R), Quaternion.Normalize(q[b][o].R), f),
                Vector3.Lerp(p.T, q[b][o].T, f), Vector3.Lerp(p.S, q[b][o].S, f)))];
        }
        return (output, loaded[0].Additive, r.Dur, r.Recovery);
    }

    // Pieces the animation program spins by code. Only the turbines of the Hazard family: the speeds come from the file; the
    // limits (4.5 and 2.2) and the rates (0.9 and 0.7) are in its logic.
    // Idle in degrees per second; when firing, Idle times a factor that goes from Start to Firing applies and, once released,
    // returns to Released. Return: how fast the piece goes back to the idle speed.
    record struct Spin(string Bone, float Still, float Start, float Shooting, float Rises, float Loose, float Descends,
        float Recovery);
    // Loose pieces that trail the camera and weapon movement (KawaiiPhysics node): the holding bone, how much speed is lost, how
    // much returns to place, how much of the world movement is ignored, the maximum angle and the weight.
    record struct Loose(string Bone, float Loses, float Recovery, float WorldPos, float WorldSpin, float Limit, float Weight);

    List<Loose> LooseOnes(string graph) {
        var r = new List<Loose>();
        var g = new Graph(game, graph);
        if (!g.Nodes.Any(n => n?.Type == "KawaiiPhysics")) return r;
        var data = Script.Delivered(game, graph);
        foreach (var n in g.Nodes)
            if (n?.Type == "KawaiiPhysics" && n.Data.GetOrDefault<FStructFallback>("PhysicsSettings") is {} ps) {
                float N(FStructFallback d, string c, float lacking) => data.TryGetValue((c, n.Name), out var x) ? (float)x
                    : d.GetOrDefault(c, lacking);
                r.Add(new(n.Data.GetOrDefault<FStructFallback>("RootBone").GetOrDefault<FName>("BoneName").Text,
                    N(ps, "Damping", .1f), N(ps, "Stiffness", .05f), N(ps, "WorldDampingLocation", .8f),
                    N(ps, "WorldDampingRotation", .8f), N(ps, "LimitAngle", 0), N(n.Data, "Alpha", 1)));
            }
        return r;
    }

    List<Spin> Spins(string graph) {
        var c = Stats.Inheritance(Stats.Standard(game, graph));
        var r = new List<Spin>();
        float N(string k) => Convert.ToSingle(Stats.Value(c, k) ?? 0);
        // Cryostasis drill: 100 degrees per second for each unit of RotationAdd, times how much of the ice is broken; the inner
        // cylinder goes the other way (its logic). Recovery -1 says the piece follows the ice, around the model's X axis.
        if (Stats.Value(c, "RotationAdd") != null) {
            foreach (var p in c.SelectMany(o => o.Properties).Where(p => p.Name.Text.Contains("ModifyBone")).DistinctBy(p => p.Name.Text))
                if ((p.Tag?.GenericValue as FScriptStruct)?.StructType is FStructFallback f && f.GetOrDefault<FName>("RotationMode").Text
                    .EndsWith("Additive") && f.GetOrDefault<FStructFallback>("BoneToModify")?.GetOrDefault<FName>("BoneName").Text is {} b)
                    r.Add(new(b, 0, 0, 100 * N("RotationAdd") * (b.StartsWith("Internal") ? -1 : 1), 0, 0, 0, -1));
            return r;
        }
        if (Stats.Value(c, "OuterTurbineIdleSpeed") == null) return r;
        r.Add(new("HZ_Turbine", N("OuterTurbineIdleSpeed"), N("FiringRotSpeedMult"), 4.5f, .9f, 2.2f, .7f,
            N("OuterTurbineSlowDown")));
        r.Add(new("HZ_Inner_Turbine", N("InnerTurbineIdleSpeed"), N("FiringRotSpeedMult"), 4.5f, .9f, 2.2f, .7f, 60));
        return r;
    }
}
