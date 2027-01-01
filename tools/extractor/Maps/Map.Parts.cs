using System.Numerics;
using System.Text;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Exports.Animation;
using CUE4Parse.UE4.Assets.Exports.Component;
using CUE4Parse.UE4.Assets.Exports.SkeletalMesh;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.UObject;

// What moves or breaks in a map: doors with their switches, glass and plates. In the files they are closed and whole.
sealed partial class Map {
    sealed class Part {
        public required string Name;
        public Vector3 Opens;  // from closed to open; zero: it only breaks
        public float OpenTime, CloseTime, Life, Wait;  // Wait: seconds until the switch works again
        public bool Touch;  // breaks when somebody goes through it
        public Matrix4x4? Switch;  // where it is and how it is turned
        public int Lamp = -1, Lever = -1;  // pieces of the switch
        public Vector3 Pivot, Axis;  // of the lever, in the world
        public float Angle, LeverTime;
        public bool Door;
        public Matrix4x4 At = Matrix4x4.Identity;  // where its particles come out, closed
        public string Effect = "", Breaks = "", Starts = "", Ends = "";  // particles and sounds
        public readonly List<Vector3> Faces = [];
        public readonly List<(byte Who, byte Surface)> Who = [];  // of each triangle, as in the collision of the map
    }

    readonly List<Part> parts = [];
    readonly Dictionary<string, int> partIndex = [];

    // The piece that blocks the way of a door is an actor of its own, hanging from it.
    static UObject? Whole(UObject? actor) {
        while (actor?.GetOrDefault<FPackageIndex?>("ParentComponent") is { IsNull: false } up) actor = up.Load()?.Outer?.Load();
        return actor;
    }

    int PartOf(USceneComponent c) {
        if (Whole(c.Outer?.Load()) is not {} actor) return -1;
        var door = actor.ExportType == "WindowShield_C";
        if (!door && actor.ExportType is not ("RespawningDestructible_C" or "RespawningWallPlate_C")) return -1;
        if (partIndex.TryGetValue(actor.Name, out var i)) return i;
        var opens = door ? actor.GetOrDefault("DoorOpen", FVector.ZeroVector) : FVector.ZeroVector;
        var part = new Part { Name = actor.Name, Opens = new((float)opens.X, (float)opens.Y, (float)opens.Z),
            OpenTime = (float)actor.GetOrDefault("DoorOpenTime", 3.0), CloseTime = (float)actor.GetOrDefault("DoorCloseTime", 3.0),
            // the life of the doors is in a component their logic creates
            Life = door ? 500 : actor.GetOrDefault<FPackageIndex?>("HealthSection")?.Load()?.GetOrDefault("Life", 0f) ?? 0,
            Touch = !door && actor.GetOrDefault("ShouldBreakOnOverlap", false), Effect = actor.GetOrDefault<FPackageIndex?>("DeathVFX")?.Name ?? "",
            // the sounds of the doors are in the effects WindowShield calls
            Breaks = door ? "Play_HFX_Wood_Shutter_Crash_Debris" : actor.GetOrDefault<FPackageIndex?>("Ak Event Destruction")?.Name ?? "",
            Starts = door ? "Play_HFX_GarageDoor_Open_Start" : "", Ends = door ? "Play_HFX_GarageDoor_Open_End" : "" };
        part.Door = door;
        // the doors and the plates have a component just to say where they burst; the glass does it half its height above its own place
        if ((actor.GetOrDefault<FPackageIndex?>(door ? "DeathFXTransform" : "ExplosionAnchor")
            ?? actor.GetOrDefault<FPackageIndex?>("RootComponent"))?.Load<USceneComponent>() is {} from) part.At = Upright(InWorld(from));
        parts.Add(part);
        return partIndex[actor.Name] = parts.Count - 1;
    }

    // Without the size: particles do not grow with what bursts.
    static Matrix4x4 Upright(Matrix4x4 m) {
        for (var i = 0; i < 3; i++) {
            var row = Vector3.Normalize(new Vector3(m[i, 0], m[i, 1], m[i, 2]));
            (m[i, 0], m[i, 1], m[i, 2]) = (row.X, row.Y, row.Z);
        }
        return m;
    }

    // What glows with the life of the part: the door that rolls and the plates (Emissive Mult of their materials).
    static bool ShowsLife(USceneComponent c) => c.Outer?.Load()?.ExportType switch {
        "WindowShield_C" => c.Name == "DoorPiece1",
        "RespawningWallPlate_C" => c.Name == "GameObjectMesh",
        _ => false,
    };

    // The lamp of a switch is in its box, and the lever is a model with one bone.
    void SwitchPiece(USceneComponent c, int piece) {
        if (c.Outer?.Load() is not {} actor || !actor.ExportType.StartsWith("Switch_BlackMarket")) return;
        ReadSwitch(actor);
        foreach (var p in parts.Where(p => p.Switch != null && switchOf.GetValueOrDefault(p.Name) == actor.Name)) p.Lamp = piece;
    }

    void ReadLever(USceneComponent c) {
        if (c.Outer?.Load() is not {} actor || !actor.ExportType.StartsWith("Switch_BlackMarket")
            || c.GetOrDefault<FPackageIndex?>("SkeletalMesh")?.Load<USkeletalMesh>() is not {} mesh
            || c.GetOrDefault<FStructFallback?>("AnimationData")?.GetOrDefault<FPackageIndex?>("AnimToPlay")?.Load<UAnimSequence>() is not {} turn
            || Weapon.TurningProp(game, mesh, turn) is not {} prop) return;
        ReadSwitch(actor);
        var name = mesh.GetPathName();
        if (!meshIndex.TryGetValue(name, out var i)) {
            meshes.Add(new Mesh { Name = name, Pos = prop.Pos, Nor = prop.Nor, Uv = prop.Uv, LightUv = new Vector2[prop.Uv.Length], Colors = -1,
                Idx = prop.Idx, Sections = [.. prop.Sections.Select(s => new Section(s.Material, s.Start, s.Total))], Materials = prop.Materials });
            meshIndex[name] = i = meshes.Count - 1;
        }
        var world = InWorld(c);
        foreach (var p in parts.Where(p => p.Switch != null && switchOf.GetValueOrDefault(p.Name) == actor.Name)) {
            p.Lever = pieces.Count;
            p.Pivot = Vector3.Transform(prop.Pivot, world);
            p.Axis = Vector3.Normalize(Vector3.TransformNormal(prop.Axis, world));
            p.Angle = prop.Angle;
            p.LeverTime = prop.Seconds;
        }
        pieces.Add(new Piece(i, world, [.. prop.Materials.Select(Material)], -1, null, Vector4.Zero, new Vector4[4], null, new byte[prop.Materials.Length]));
    }

    readonly Dictionary<string, string> switchOf = [];  // of each door, by name

    // The switches point to the doors they open.
    void ReadSwitch(UObject actor) {
        if (!actor.ExportType.StartsWith("Switch_BlackMarket") || switchOf.ContainsValue(actor.Name)) return;
        foreach (var target in actor.GetOrDefault<FPackageIndex[]>("InteractableObjects", []))
            if (target.Load() is {} door && door.GetOrDefault<FPackageIndex?>("RootComponent")?.Load<USceneComponent>() is {} root && PartOf(root) is var i and >= 0
                && actor.GetOrDefault<FPackageIndex?>("RootComponent")?.Load<USceneComponent>() is {} place) {
                parts[i].Switch = InWorld(place);
                switchOf[parts[i].Name] = actor.Name;
                parts[i].Wait = (float)actor.GetOrDefault("TimeBetweenPresses", 5.0);
            }
    }

    // How many; each: name, movement, times, life, breaks on touch, if it is a door, switch (0 or 1, its place, the pieces of its lamp and of its lever, and how the lever
    // turns), where its particles come out, effect and sounds by name, its pieces (and
    // whether each shows its life), its triangles with who they stop and their surface. Then the sounds, as in the weapons, each voice with its volume by distance.
    void SaveParts(BinaryWriter w) {
        void Text(string s) {
            var b = Encoding.UTF8.GetBytes(s);
            w.Write(b.Length);
            w.Write(b);
        }
        void V3(Vector3 v) {
            w.Write(v.X);
            w.Write(v.Y);
            w.Write(v.Z);
        }
        void M(Matrix4x4 m) {
            for (var l = 0; l < 4; l++)
                for (var c = 0; c < 4; c++) w.Write(m[l, c]);
        }
        w.Write(parts.Count);
        for (var i = 0; i < parts.Count; i++) {
            var p = parts[i];
            Text(p.Name);
            V3(p.Opens);
            foreach (var x in new[] { p.OpenTime, p.CloseTime, p.Wait, p.Life }) w.Write(x);
            w.Write(p.Touch ? 1 : 0);
            w.Write(p.Door ? 1 : 0);
            w.Write(p.Switch == null ? 0 : 1);
            M(p.Switch ?? Matrix4x4.Identity);
            w.Write(p.Lamp);
            w.Write(p.Lever);
            V3(p.Pivot);
            V3(p.Axis);
            w.Write(p.Angle);
            w.Write(p.LeverTime);
            M(p.At);
            foreach (var s in new[] { p.Effect, p.Breaks, p.Starts, p.Ends }) Text(s);
            var own = Enumerable.Range(0, pieces.Count).Where(k => pieces[k].Part == i).ToArray();
            w.Write(own.Length);
            foreach (var k in own) {
                w.Write(k);
                w.Write(pieces[k].ShowsLife ? 1 : 0);
            }
            w.Write(p.Who.Count);
            foreach (var v in p.Faces) V3(v);
            foreach (var (who, surface) in p.Who) {
                w.Write(who);
                w.Write(surface);
            }
        }
        Weapon.SaveSounds(game, w, [.. parts.SelectMany(p => new[] { p.Breaks, p.Starts, p.Ends }).Where(s => s != "").Distinct()], true);
    }
}
