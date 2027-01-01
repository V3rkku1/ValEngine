using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Objects.UObject;
using CUE4Parse.UE4.Objects.Engine;

// Animation program (AnimGraph) of a skin: the tree that says where each bone's pose comes from.
// The nodes are in the class default object; each link (LinkID) is the node's position in the class property list.
sealed class Graph {
    public sealed record Node(string Type, FStructFallback Data, string Name = "");
    public readonly List<Node?> Nodes = [];
    public readonly string Name;
    readonly FStructFallback[] machines;

    public Graph(DefaultFileProvider game, string package) {
        Name = package[(package.LastIndexOf('/') + 1)..];
        var ex = game.LoadPackage(package).GetExports().ToArray();
        var category = ex.OfType<UClass>().First(c => c.Name.EndsWith("_C"));
        var standard = ex.First(e => e.Name.StartsWith("Default__"));
        var chain = Stats.Inheritance(standard);
        machines = category.GetOrDefault<FStructFallback[]>("BakedStateMachines", []);
        foreach (var p in category.ChildProperties)
            if (p is FStructProperty s && s.Name.Text.StartsWith("AnimGraphNode_")) {
                FStructFallback? d = null;
                foreach (var o in chain)
                    if (o.TryGetValue(out FStructFallback f, s.Name.Text)) {
                        d = f;
                        break;
                    }
                Nodes.Add(d == null ? null : new(s.Struct.Name.Replace("AnimNode_", ""), d, s.Name.Text));
            }
    }

    public static int TurnsOn(FStructFallback d, string field) => d.GetOrDefault<FStructFallback>(field)?.GetOrDefault("LinkID",
        -1) ?? -1;
    // The nodes that always take part, whatever the character is doing: all but those behind a choice. From the first applied to the last.
    public List<Node> Always() {
        var r = new List<Node>();
        void Walk(int i) {
            if (At(i) is not {} n || r.Contains(n) || n.Type.StartsWith("BlendList") || n.Type == "TwoWayBlend") return;
            foreach (var p in n.Data.Properties)
                if (p.Tag?.GenericValue is FScriptStruct { StructType: FStructFallback f } && f.TryGetValue(out int link, "LinkID")) Walk(link);
            foreach (var b in n.Data.GetOrDefault<FStructFallback[]>("BlendPoses", [])) Walk(b.GetOrDefault("LinkID", -1));
            r.Add(n);
        }
        Walk(Nodes.FindIndex(n => n?.Type == "Root"));
        return r;
    }

    // The animations that play all the time while nothing happens: choices as they start, state machines left out.
    public List<Node> Playing() {
        var r = new List<Node>();
        var seen = new HashSet<int>();
        void Walk(int i) {
            if (At(i) is not {} n || !seen.Add(i) || n.Type == "StateMachine") return;
            if (n.Type == "SequencePlayer") r.Add(n);
            if (n.Type == "BlendListByBool") {
                var paths = n.Data.GetOrDefault<FStructFallback[]>("BlendPose", []);
                var on = n.Data.GetOrDefault("bActiveValue", false) ? 0 : 1;
                if (on < paths.Length) Walk(paths[on].GetOrDefault("LinkID", -1));
                return;
            }
            foreach (var p in n.Data.Properties)
                if (p.Tag?.GenericValue is FScriptStruct { StructType: FStructFallback f } && f.TryGetValue(out int link, "LinkID")) Walk(link);
            foreach (var b in n.Data.GetOrDefault<FStructFallback[]>("BlendPoses", [])) Walk(b.GetOrDefault("LinkID", -1));
        }
        Walk(Nodes.FindIndex(n => n?.Type == "Root"));
        return r;
    }

    public Node? At(int i) => i >= 0 && i < Nodes.Count ? Nodes[i] : null;

    // The pose a state machine starts in, before anything happens to the character.
    public int Starts(Node machine) {
        var k = machine.Data.GetOrDefault("StateMachineIndexInClass", 0);
        if (machine.Type != "StateMachine" || k < 0 || k >= machines.Length) return -1;
        var states = machines[k].GetOrDefault<FStructFallback[]>("States", []);
        var first = machines[k].GetOrDefault("InitialState", 0);
        // unlike the links, these positions count from the end of the list
        return first >= 0 && first < states.Length
            && At(Nodes.Count - 1 - states[first].GetOrDefault("StateRootNodeIndex", -1)) is { Type: "StateResult" } root
            ? TurnsOn(root.Data, "Result") : -1;
    }

    // Weight of the attachments layer on each bone: 1 comes from the skin's animation, 0 from the common weapon's.
    public float[] Weights(string[] bones, int[] parents) => Weights(Nodes.FirstOrDefault(n => n?.Type == "LayeredBoneBlend"
        && Show(Nodes.IndexOf(n)).StartsWith("Layers(Weapon")), bones, parents);

    public float[] Weights(Node? layer, string[] bones, int[] parents) {
        var r = new float[bones.Length];
        if (layer == null) {
            if (!Nodes.Any(n => n?.Type == "CopyPoseFromMesh")) Array.Fill(r, 1f);
            return r;
        }
        foreach (var f in layer.Data.GetOrDefault<FStructFallback[]>("LayerSetup", []).Take(1)
            .SelectMany(c => c.GetOrDefault<FStructFallback[]>("BranchFilters", []))) {
            var root = Array.FindIndex(bones, o => o.Equals(f.GetOrDefault<FName>("BoneName").Text,
                StringComparison.OrdinalIgnoreCase));
            var background = f.GetOrDefault("BlendDepth", 0);
            if (root < 0) continue;
            for (var i = root; i < bones.Length; i++) {
                var steps = 1;
                var k = i;
                for (; k >= 0 && k != root; k = parents[k]) steps++;
                if (k != root)
                    continue;  // only this bone's branch
                r[i] = background < 0 ? 0 : background == 0 ? 1 : Math.Clamp(r[i] + (float)steps / background, 0, 1);
            }
        }
        return r;
    }

    // Short text of the tree, for study.
    public string Show(int i, int background = 0) {
        if (background > 12) return "...";
        if (At(i) is not {} n) return i < 0 ? "base" : "?" + i;
        var d = n.Data;
        string L(string c) => Show(TurnsOn(d, c), background + 1);
        string Several(string c) => string.Join(", ", d.GetOrDefault<FStructFallback[]>(c,
            []).Select(x => Show(x.GetOrDefault("LinkID", -1), background + 1)));
        return n.Type switch { "Root" => L("Result"), "ConvertLocalToComponentSpace" => L("LocalPose"),
            "ConvertComponentToLocalSpace" => L("ComponentPose"),
            "Slot" => $"Slot[{d.GetOrDefault<FName>("SlotName").Text}]({L("Source")})", "CopyPoseFromMesh" => "Weapon",
            "SequencePlayer" => $"Plays[{d.GetOrDefault<FPackageIndex>("Sequence")?.Name}]",
            "SequenceEvaluator" => $"Frame[{d.GetOrDefault<FPackageIndex>("Sequence")?.Name}]",
            "ApplyAdditive" => $"Sum({L("Base")} + {L("Additive")} x{d.GetOrDefault("Alpha", 1f)})",
            "ApplyMeshSpaceAdditive" => $"SumMesh({L("Base")} + {L("Additive")})",
            "LayeredBoneBlend" =>
            $"Layers({L("BasePose")} | {Several("BlendPoses")} em {string.Join("/", d.GetOrDefault<FStructFallback[]>("LayerSetup", []).Select(c => c.GetOrDefault<FStructFallback[]>("BranchFilters", []).Length))} bones, weights {string.Join(" ", d.GetOrDefault<float[]>("BlendWeights", []))})",
            "TwoWayBlend" => $"Blend({L("A")} , {L("B")} x{d.GetOrDefault("Alpha", 1f)})",
            "BlendListByBool" => $"Choose({Several("BlendPose")})", "SaveCachedPose" => $"Keeps({L("Pose")})",
            "StateMachine" => $"Starts({Show(Starts(n), background + 1)})",
            _ => n.Type + "(" + string.Join(", ", d.Properties.Where(p =>
            p.Tag?.GenericValue is FScriptStruct { StructType: FStructFallback f } && f.TryGetValue(out int _, "LinkID"))
            .Select(p => L(p.Name.Text))) + ")" };
    }
}
