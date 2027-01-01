using System.Numerics;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Exports.Animation;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.UObject;

// What moves by itself on an agent's arms (the floating beads of Hush, the keys of Raze), read from the agent's animation program.
// Only what goes on with any weapon in hand; what an ability starts stays out.
sealed partial class Weapon {
    // Bones held in another place than the model's; animations that never stop, added to the pose; loose pieces; bones that copy
    // the turn of another; effects. Each list starts with its count.
    void WriteOwnMoves(BinaryWriter w, Agent a, Model m) {
        var g = a.Graph == "" ? null : new Graph(game, a.Graph);
        var given = g == null ? [] : Script.Delivered(game, a.Graph);
        float N(Graph.Node n, FStructFallback d, string field, float lacking) =>
            given.TryGetValue((field, n.Name), out var x) ? (float)x : d.GetOrDefault(field, lacking);
        string Bone(FStructFallback d, string field) => d.GetOrDefault<FStructFallback>(field)?.GetOrDefault<FName>("BoneName").Text ?? "";
        int At(string bone) => Array.FindIndex(m.Bones, b => b.Equals(bone, StringComparison.OrdinalIgnoreCase));

        var still = new SortedDictionary<int, Pose>();
        var idle = new List<(float Dur, Pose[][] Q, int[] Bones)>();
        foreach (var n in g?.Playing() ?? []) {
            if (n.Data.GetOrDefault<FPackageIndex>("Sequence")?.Load<UAnimSequence>() is not {} s) continue;
            var (q, additive, dur) = Animate(s, m);
            var moved = Enumerable.Range(0, m.Bones.Length).Where(i => q.Any(p => MathF.Abs(Quaternion.Dot(p[i].R, q[0][i].R)) < .99999f
                || (p[i].T - q[0][i].T).Length() > .02f)).ToArray();
            if (!additive || moved.Length == 0) continue;
            idle.Add((dur, q, moved));
            // the pose the animation was made over, which the game plays under it
            if (s.GetOrDefault<FPackageIndex>("RefPoseSeq")?.Load<UAnimSequence>() is {} under && Animate(under, m).Frames is { Length: > 0 } pose)
                foreach (var i in moved) still[i] = pose[0][i];
        }
        foreach (var n in g?.Always().Where(n => n.Type is "ModifyBone" or "ModifyBones") ?? []) {
            var d = n.Data;
            if (N(n, d, "Alpha", 1) < 1) continue;
            bool Replaces(string part) => d.GetOrDefault<FName>(part + "Mode").Text.EndsWith("Replace")
                && d.GetOrDefault<FName>(part + "Space").Text.EndsWith("ParentBoneSpace");
            FVector First(string one, FVector lacking) => d.TryGetValue(out FVector v, one) ? v
                : d.GetOrDefault<FVector[]>(one + "s", []) is { Length: > 0 } l ? l[0] : lacking;
            var t = First("Translation", new(0, 0, 0));
            var scale = First("Scale", new(1, 1, 1));
            foreach (var bone in d.GetOrDefault<FStructFallback[]>("BonesToModify", []).Select(b => b.GetOrDefault<FName>("BoneName").Text)
                .Append(Bone(d, "BoneToModify"))) {
                var i = At(bone);
                if (i < 0) continue;
                var o = still.TryGetValue(i, out var q) ? q : m.Base[i];
                still[i] = new(o.R, Replaces("Translation") ? new((float)t.X, (float)t.Y, (float)t.Z) : o.T,
                    Replaces("Scale") ? new((float)scale.X, (float)scale.Y, (float)scale.Z) : o.S);
            }
        }
        w.Write(still.Count);
        foreach (var (i, p) in still) {
            Text(w, m.Bones[i]);
            Write(w, p);
        }
        w.Write(idle.Count);
        foreach (var (dur, q, bones) in idle) {
            w.Write(dur);
            w.Write(q.Length);
            w.Write(bones.Length);
            foreach (var i in bones) {
                Text(w, m.Bones[i]);
                foreach (var p in q) Write(w, p[i]);
            }
        }

        var loose = new List<(string Bone, int Kind, float[] Numbers)>();
        foreach (var n in g?.Nodes ?? []) {
            if (n?.Type == "KawaiiPhysics" && n.Data.GetOrDefault<FStructFallback>("PhysicsSettings") is {} ps) {
                var plane = n.Data.GetOrDefault<FName>("PlanarConstraint").Text;
                loose.Add((Bone(n.Data, "RootBone"), 0, [N(n, ps, "Damping", .1f), N(n, ps, "Stiffness", .05f),
                    N(n, ps, "WorldDampingLocation", .8f), N(n, ps, "WorldDampingRotation", .8f), N(n, ps, "LimitAngle", 0),
                    N(n, n.Data, "Alpha", 1), n.Data.GetOrDefault("DummyBoneLength", 0f)
                    * (n.Data.GetOrDefault<FName>("BoneForwardAxis").Text.EndsWith("Negative") ? -1 : 1),
                    plane.EndsWith("::X") ? 1 : plane.EndsWith("::Y") ? 2 : plane.EndsWith("::Z") ? 3 : 0]));
            }
            if (n?.Type == "AnimDynamics") foreach (var p in n.Data.GetOrDefault<FStructFallback[]>("PhysicsBodyDefinitions", [])) {
                var box = p.GetOrDefault<FVector>("BoxExtents");
                var joint = p.GetOrDefault<FVector>("LocalJointOffset");
                var c = p.GetOrDefault<FStructFallback>("ConstraintSetup");
                loose.Add((Bone(p, "BoundBone"), 1, Hangs(-joint, box, c.GetOrDefault<FVector>("AngularLimitsMin"),
                    c.GetOrDefault<FVector>("AngularLimitsMax"), N(n, n.Data, "GravityScale", 1),
                    n.Data.GetOrDefault("bOverrideAngularDamping", false) ? n.Data.GetOrDefault("AngularDampingOverride", 0f) : .7f)));
            }
            // physics bodies: the one held by a joint, with the limits of the joint
            if (n?.Type == "RigidBody" && n.Data.GetOrDefault<FPackageIndex>("OverridePhysicsAsset")?.ResolvedObject?.Package?.Name is {} asset) {
                var parts = game.LoadPackage(asset).GetExports().ToArray();
                foreach (var j in parts.Where(e => e.ExportType == "PhysicsConstraintTemplate")) {
                    var held = j.GetOrDefault<FStructFallback>("DefaultInstance");
                    var name = held.GetOrDefault<FName>("ConstraintBone1").Text;
                    var own = parts.FirstOrDefault(e => e.ExportType == "SkeletalBodySetup" && e.GetOrDefault<FName>("BoneName").Text == name);
                    var shape = own?.GetOrDefault<FStructFallback>("AggGeom")?.GetOrDefault<FStructFallback[]>("SphylElems", []).FirstOrDefault();
                    if (shape == null || held.GetOrDefault<FStructFallback>("ProfileInstance") is not {} limits) continue;
                    var twist = limits.GetOrDefault<FStructFallback>("TwistLimit")?.GetOrDefault("TwistLimitDegrees", 45f) ?? 45;
                    var cone = limits.GetOrDefault<FStructFallback>("ConeLimit");
                    var limit = new FVector(twist, cone?.GetOrDefault("Swing2LimitDegrees", 45f) ?? 45, cone?.GetOrDefault("Swing1LimitDegrees", 45f) ?? 45);
                    var wide = 2 * shape.GetOrDefault("Radius", 1f);
                    loose.Add((name, 1, Hangs(shape.GetOrDefault<FVector>("Center"), new(shape.GetOrDefault("Length", 1f) + wide, wide, wide),
                        -limit, limit, 1,
                        // this one is a rate, not what is lost in a second
                        1 - MathF.Exp(-(own!.GetOrDefault<FStructFallback>("DefaultInstance")?.GetOrDefault("AngularDamping", 0f) ?? 0)))));
                }
            }
        }
        // a piece held by another moves after it, as in the program
        loose = [.. loose.Where(l => At(l.Bone) >= 0).OrderBy(l => At(l.Bone))];
        w.Write(loose.Count);
        foreach (var (bone, kind, numbers) in loose) {
            Text(w, bone);
            w.Write(kind);
            foreach (var x in numbers) w.Write(x);
        }

        var driven = (g?.Nodes ?? []).Where(n => n?.Type == "BoneDrivenController" && n.Data.GetOrDefault("bAffectTargetRotationZ", false)
            && n.Data.GetOrDefault<FName>("SourceComponent").Text.EndsWith("RotationZ")).ToArray();
        w.Write(driven.Length);
        foreach (var n in driven) {
            Text(w, Bone(n!.Data, "TargetBone"));
            Text(w, Bone(n.Data, "SourceBone"));
            w.Write(n.Data.GetOrDefault("Multiplier", 1f));
        }
        // what goes on around them for good (the water of the bracelet of Harbor), each on the bone the agent's logic attaches it to
        var part = new Effects(game);
        var bones1P = Script.AttachedTo(game, a.Character);
        foreach (var n in game.LoadPackage(a.Character).GetExports().Where(e => e.ExportType == "SCS_Node")) {
            var c = n.GetOrDefault<FPackageIndex>("ComponentTemplate")?.Load();
            if (c?.ExportType != "ParticleSystemComponent" || n.GetOrDefault<FName>("ParentComponentOrVariableName").Text != "CosmeticCharacterMesh1P"
                || Stats.Package(c.GetOrDefault<FPackageIndex>("Template")) is not {} file) continue;
            part.Newer(Names.OfHands, file, Names.HandsPrefix + bones1P.GetValueOrDefault(n.GetOrDefault<FName>("InternalVariableName").Text, ""),
                [0, 0, 0], [0, 0, 0, 1], [1, 1, 1], 0, 0, -1, null);
        }
        w.Write(0);
        part.Write(w, Text, OfParticle, WriteMesh);
        w.Write(0);
        w.Write(0);
        if (still.Count + idle.Count + loose.Count + driven.Length > 0)
            Log.Step("Own moves", $"{a.Name}: {still.Count} placed, {idle.Count} playing ({string.Join(" ", idle.Select(i => $"{i.Bones.Length} bones {i.Dur:0.0}s"))}), "
                + $"{loose.Count} loose ({string.Join(" ", loose.Select(l => l.Bone))}), {driven.Length} driven");
    }

    // Piece that hangs from its bone: where its weight is, how hard it is to turn around each axis (a box), the angles it can reach
    // its gravity and how much speed it loses in a second.
    static float[] Hangs(FVector weight, FVector box, FVector min, FVector max, float gravity, float loses) {
        float X(FVector v) => (float)v.X; float Y(FVector v) => (float)v.Y; float Z(FVector v) => (float)v.Z;
        float Turn(float a, float b) => (a * a + b * b) / 12;
        return [X(weight), Y(weight), Z(weight), Turn(Y(box), Z(box)), Turn(X(box), Z(box)), Turn(X(box), Y(box)),
            X(min), Y(min), Z(min), X(max), Y(max), Z(max), gravity, loses];
    }
}
