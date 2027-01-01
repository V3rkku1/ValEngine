using System.Numerics;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Exports.Animation;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.UObject;

// The finisher of a skin: what the last one to die in a round goes through. One file for each skin that has one.
// shortcut: the static models, the materials it puts on who dies, the screen and the scenes some take the place of are left out; read them
// from the logic of each one when the simple parts of it are not enough.
sealed partial class Weapon {
    // "TRF1"; textures; materials; paints; name, or "" when the skin has none (and nothing else); seconds until the body goes (below 0: it
    // stays); 1 if the body turns to who killed it; its clip, for the two bodies of the bots, and how fast it runs; models (model, place,
    // clip and how fast it runs); effects; the sound, as in Weapon.Spike.cs.
    const string BaseFinisher = "FXC_Finisher_Base_Victim";

    public static void Finisher(DefaultFileProvider game, string output, string color, string level) =>
        new Weapon(game, ofPerson: true).WriteFinisher(output, color, level);

    // The alternate color may bring one of its own. The one that plays on a defuse is another.
    string? FinisherOf(string color, string level) {
        static bool Suits(string u) => Brief(u) is var n && n.StartsWith("FXC_") && u.Contains("/Finishers/", StringComparison.OrdinalIgnoreCase)
            && n.Contains("Fini", StringComparison.OrdinalIgnoreCase) && !n.EndsWith("_Defuse") && n != BaseFinisher;
        return Climb(color, Suits) ?? Climb(level, Suits);
    }

    // A montage or the animation itself, and how fast it runs.
    (UAnimSequence? A, float Pace) AnimOf(string? path) {
        if (path == null || !game.TryLoadPackage(path, out var p)) return (null, 1);
        if (p.GetExports().OfType<UAnimSequence>().FirstOrDefault() is {} a) return (a, 1);
        var s = Segments(path).FirstOrDefault();
        return (s.A, s.A == null ? 1 : MathF.Abs(s.Pace));
    }

    // Where a part of a blueprint stands from its root: the nodes of the blueprint say what it hangs from.
    Matrix4x4 PlaceInside(string fxc, string part) {
        var parents = new Dictionary<string, string>();
        var at = new Dictionary<string, Matrix4x4>();
        foreach (var n in Stats.Inheritance(Stats.Standard(game, fxc)).SelectMany(o => o.Owner?.GetExports() ?? []).Where(e => e.ExportType == "SCS_Node")) {
            if (n.GetOrDefault<FPackageIndex>("ComponentTemplate")?.Load() is not {} c) continue;
            parents.TryAdd(c.Name, n.GetOrDefault<FName>("ParentComponentOrVariableName").Text + "_GEN_VARIABLE");
            foreach (var k in n.GetOrDefault<FPackageIndex[]>("ChildNodes", []))
                if (k.Load()?.GetOrDefault<FPackageIndex>("ComponentTemplate")?.Load() is {} inner) parents[inner.Name] = c.Name;
        }
        foreach (var e in Effects.Parts(fxc, game, "").Where(e => e.Name.EndsWith("_GEN_VARIABLE"))) {
            var l = Stats.Inheritance(e);
            FVector V(string f, FVector lacking) => Effects.Inside(Stats.Value(l, f)) is FVector v ? v : lacking;
            var q = (Effects.Inside(Stats.Value(l, "RelativeRotation")) is FRotator r ? r : default).Quaternion();
            FVector t = V("RelativeLocation", default), s = V("RelativeScale3D", FVector.OneVector);
            at.TryAdd(e.Name, Matrix4x4.CreateScale((float)s.X, (float)s.Y, (float)s.Z)
                * Matrix4x4.CreateFromQuaternion(new((float)q.X, (float)q.Y, (float)q.Z, (float)q.W)) * Matrix4x4.CreateTranslation((float)t.X, (float)t.Y, (float)t.Z));
        }
        var m = Matrix4x4.Identity;
        for (var (o, n) = ((string?)part, 0); o != null && n < 16; o = parents.GetValueOrDefault(o), n++) m *= at.GetValueOrDefault(o, Matrix4x4.Identity);
        return m;
    }

    void WriteFinisher(string output, string color, string level) {
        mats.Largest = 1024;
        using var body = new MemoryStream();
        using var w = new BinaryWriter(body);
        var fxc = FinisherOf(color, level);
        Text(w, fxc == null ? "" : Brief(fxc));
        if (fxc != null) WriteFinisher(w, fxc, color, level);
        else Log.Step("Finisher", $"{Brief(color)} has none");
        Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(output))!);
        var tmp = output + ".parcial";
        using (var o = new BinaryWriter(File.Create(tmp))) {
            o.Write("TRF1"u8);
            Map.WriteMaterials(o, mats.Textures, allReady);
            Paints.Write(o, paints);
            o.Write(body.ToArray());
        }
        File.Move(tmp, output, true);
        foreach (var (k, n) in mats.Notices.Concat(original.Notices)) Log.Step("Notice", $"{k}: {n}");
        Log.Step("Finisher ready", $"{(fxc == null ? "none" : Brief(fxc))}, {new FileInfo(output).Length / 1048576.0:0.0} MB in {output}");
    }

    void WriteFinisher(BinaryWriter w, string fxc, string color, string level) {
        var all = Stats.Inheritance(Stats.Standard(game, fxc));
        w.Write(Stats.Value(all, "HideCorpse") is true ? Stats.Num(all, "HideCorpseTime", 1.15f) : -1f);
        w.Write(Stats.Num(all, "Victim Rotate Delay", 0) > 0 ? 1 : 0);

        var bodies = Bodies.Select(Open).ToArray();
        bodies[1] = Like(bodies[0], bodies[1]);
        var moves = Effects.Parts(fxc, game, "Comp_FXC_PlayAnimation_ShooterCharacter").Select(Stats.Inheritance).FirstOrDefault() ?? [];
        var (clip, pace) = AnimOf(Stats.Package(Stats.Value(moves, "3P_Animation")));
        w.Write(clip == null ? 0 : 1);
        if (clip != null) {
            WriteClip(w, clip, bodies);
            w.Write(pace * Stats.Num(moves, "3P_PlayRate", 1));
        }
        Log.Step("Finisher of the body", clip?.Name ?? "none");

        static bool Shows(List<UObject> l) => Stats.Value(l, "bVisible") is not false && Stats.Value(l, "bHiddenInGame") is not true;
        var props = new List<(Model M, string[] Paints, Matrix4x4 At, UAnimSequence A, float Pace)>();
        foreach (var e in Effects.Parts(fxc, game, "SkeletalMeshComponent")) {
            var l = Stats.Inheritance(e);
            // a body of an agent is there for the logic to dress it
            if ((Stats.Package(Stats.Value(l, "SkeletalMesh")) ?? Stats.Package(Stats.Value(l, "SkinnedAsset"))) is not {} mesh || !Shows(l)
                || Brief(mesh).StartsWith("TP_Core_New")) continue;
            var play = Effects.Inside(Stats.Value(l, "AnimationData")) as FStructFallback;
            var (a, run) = AnimOf(Stats.Package(play == null ? null : Effects.Field(play, "AnimToPlay")));
            if (a == null) continue;
            var m = Open(mesh);
            if (m.Bones.Length > 160) {  // kMaxBones
                Log.Step("Notice", $"{Brief(mesh)} has too many bones: {m.Bones.Length}");
                continue;
            }
            var over = Stats.Value(l, "OverrideMaterials") is UScriptArray o
                ? o.Properties.Select(p => (p.GenericValue as FPackageIndex)?.ResolvedObject?.GetPathName() ?? "").ToArray() : [];
            props.Add((m, over, PlaceInside(fxc, e.Name), a, run * (play!.GetOrDefault("SavedPlayRate", 1f))));
        }
        w.Write(props.Count);
        foreach (var p in props) {
            Write(w, p.M, p.Paints);
            Write(w, PoseOf(p.At));
            WriteClip(w, p.A, [p.M]);
            w.Write(p.Pace);
            Log.Step("Model of the finisher", $"{p.M.Name}: {p.A.Name}");
        }

        var ofColor = Stats.Value(Stats.Inheritance(Stats.Standard(game, color)), "Variant Color")?.ToString() is { Length: > 0 } v && int.TryParse(v[^1..], out var n)
            ? n == 5 ? 4 : n == 4 ? 0 : n : 0;  // as in Weapon.Convert.cs
        var part = new Effects(game, ofColor);
        part.OfVictim(Finish, fxc);
        foreach (var e in Effects.Parts(fxc, game, "ParticleSystemComponent")) {
            var l = Stats.Inheritance(e);
            if (Stats.Package(Stats.Value(l, "Template")) is not {} file || Stats.Value(l, "bAutoActivate") is false || !Shows(l)) continue;
            var p = PoseOf(PlaceInside(fxc, e.Name));
            part.Newer(Finish, file, "", [p.T.X, p.T.Y, p.T.Z], [p.R.X, p.R.Y, p.R.Z, p.R.W], [p.S.X, p.S.Y, p.S.Z], 0, 0);
        }
        var known = part.Files().ToHashSet(StringComparer.OrdinalIgnoreCase);
        try {
            foreach (var x in new Script(game, level, color, 0) { Variant = ofColor }.Spawn(fxc, Finish, 6).L.Where(x => x.Turn == 0 && !known.Contains(x.FilePath)))
                part.Newer(Finish, x.FilePath, x.Point, x.Pos, x.Spin, x.Scale, 0, x.T);
        } catch (Exception e) { Log.Step("Notice", $"what the logic of {Brief(fxc)} spawns was not read: {e.Message}"); }
        WritePoints(w, ("", bodies[0]));
        part.Write(w, Text, OfParticle, WriteMesh);
        w.Write(0);
        w.Write(0);
        Log.Step("Effects of the finisher", string.Join(", ", part.Places.Zip(part.Files(), (p, f) => $"{Brief(f)}@{p.Point} {p.Lag:0.0} s")));

        var sound = Effects.Parts(fxc, game, "Comp_FXC_AudioBasic").Select(e => Stats.Package(Stats.Value(Stats.Inheritance(e), "PlayOnStart"))).FirstOrDefault(x => x != null);
        var voices = sound == null ? [] : new Sounds(game) { Surface = 0, Enemy = true }.Voices(Brief(sound)).Where(x => x.Variants.Count > 0).ToList();
        Text(w, sound == null ? "" : Brief(sound));
        WriteVoices(w, voices);
        foreach (var x in voices) {
            w.Write(x.Quieter);
            w.Write(x.Louder);
            foreach (var g in x.Curve) w.Write(g);
        }
        Log.Step("Sound of the finisher", $"{(sound == null ? "none" : Brief(sound))}, {voices.Count} voices");
    }

    const string Finish = "finisher";

    static Pose PoseOf(Matrix4x4 m) {
        if (!Matrix4x4.Decompose(m, out var s, out var r, out var t)) (s, r) = (Vector3.One, Quaternion.Identity);
        return new(r, t, s);
    }
}
