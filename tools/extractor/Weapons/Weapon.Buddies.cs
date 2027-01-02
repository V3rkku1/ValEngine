using System.Numerics;
using System.Text.RegularExpressions;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets;
using CUE4Parse.UE4.Assets.Exports.SkeletalMesh;
using CUE4Parse.UE4.Assets.Exports.StaticMesh;
using CUE4Parse.UE4.Assets.Exports.Texture;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Objects.UObject;

// The gun buddies: the list of all of them with their pictures, and the model of one. Where it hangs is a point of each weapon, which the
// .weapon files already have.
// shortcut: their lights and effects stay out, and nothing of them moves by itself; read the particles and the animation when one misses them.
sealed partial class Weapon {
    const string OfBuddies = "/Equippables/Buddies/";

    static string InGame(string key) => "/Game" + key["ShooterGame/Content".Length..^".uasset".Length];

    // buddies/list.txt: name and path of the highest level of each one. Their pictures go in icons/Buddies.icons, by that path.
    public static int Buddies(DefaultFileProvider game, string data) {
        var files = game.Files.Keys.Where(k => k.Contains(OfBuddies, StringComparison.OrdinalIgnoreCase) && k.EndsWith("_PrimaryAsset.uasset", StringComparison.OrdinalIgnoreCase)).ToArray();
        static string Folder(string k) => k[..k.LastIndexOf('/')];
        static string Own(string k) => Regex.Replace(k, @"_Lv\d+(?=_PrimaryAsset)", "", RegexOptions.IgnoreCase);
        static int Level(string k) => Regex.Match(k, @"_Lv(\d+)_PrimaryAsset", RegexOptions.IgnoreCase) is { Success: true } m ? int.Parse(m.Groups[1].Value) : 0;
        var without = files.Where(k => Level(k) == 0).ToLookup(Folder, StringComparer.OrdinalIgnoreCase);
        var failed = 0;
        var all = files.Where(k => Level(k) > 0).GroupBy(Own, StringComparer.OrdinalIgnoreCase).Select(g => g.MaxBy(Level)!).AsParallel().WithDegreeOfParallelism(4).Select(level => {
            // the buddy has the name that is shown, and its level often only the name of the folder
            var of = without[Folder(level)];
            string? name = null, icon = null;
            foreach (var file in new[] { of.FirstOrDefault(k => k.Equals(Own(level), StringComparison.OrdinalIgnoreCase)) ?? of.FirstOrDefault(), level })
                try {
                    if (file == null || Stats.Package(Stats.Value(Stats.Inheritance(Stats.Standard(game, InGame(file))), "UIData")) is not {} data) continue;
                    var ui = Stats.Inheritance(Stats.Standard(game, data));
                    if (string.IsNullOrWhiteSpace(name)) name = Stats.Value(ui, "DisplayName")?.ToString();
                    icon ??= Stats.Package(Stats.Value(ui, "DisplayIcon")) ?? Stats.Package(Stats.Value(ui, "FullRender"));
                } catch (Exception e) {
                    Interlocked.Increment(ref failed);
                    Log.Step("Notice", $"{Brief(file!)}: {e.Message}");
                }
            return (Name: Regex.Replace(string.IsNullOrWhiteSpace(name) ? Brief(Folder(level)) : name, @"\s+", " ").Trim(), Level: InGame(level), Icon: icon);
        }).ToList();
        if (all.Count == 0) throw new InvalidDataException("no gun buddies in the game");
        var mats = new Materials(game) { OfWeapon = true };
        var pictures = new List<(string, int)>();
        foreach (var (_, level, icon) in all)
            if (icon != null && game.TryLoadPackageObject<UTexture2D>(icon, out var t) && mats.Tex(t) is >= 0 and var i) pictures.Add((level, i));
        var file = Path.Combine(Directory.CreateDirectory(Path.Combine(data, "icons")).FullName, "Buddies.icons");
        Icons.Save(file, mats, pictures, 256);
        Versions.Done(file);
        // the list comes last: it says the reading is complete
        var list = Path.Combine(Directory.CreateDirectory(Path.Combine(data, "buddies")).FullName, "list.txt");
        File.WriteAllLines(list + ".parcial", all.OrderBy(b => b.Name, StringComparer.OrdinalIgnoreCase).Select(b => $"{b.Name}\t{b.Level}"));
        File.Move(list + ".parcial", list, true);
        Versions.Done(list);
        Log.Step("Gun buddies ready", $"{all.Count}, {pictures.Count} pictures, {failed} files not read");
        return 0;
    }

    public static void Buddy(DefaultFileProvider game, string output, string level) => new Weapon(game).WriteBuddy(output, level);

    sealed record BuddyPart(string Mesh, string[] Wears, Matrix4x4 At);

    IEnumerable<BuddyFile> FilesNear(string level) {
        // what it names, and what those name: the ones in its folder first, because the others are what all buddies share
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { level };
        for (var (turn, now) = (0, new List<string> { level }); turn < 3 && now.Count > 0; turn++) {
            var next = new List<string>();
            foreach (var file in now) {
                if (!game.TryLoadPackage(file, out var p)) continue;
                var hasDefault = p.GetExports().Any(e => e.Name.StartsWith("Default__"));
                yield return new(file, p, hasDefault);
                var soft = hasDefault ? Stats.Inheritance(Stats.Standard(game, file)).SelectMany(o => o.Properties).SelectMany(q => Stats.Packages(q.Tag?.GenericValue).Append(Stats.Package(q.Tag?.GenericValue) ?? "")) : [];
                next.AddRange(Uses(file).Concat(soft).Where(u => u.Contains(OfBuddies, StringComparison.OrdinalIgnoreCase) && seen.Add(u)));
            }
            var own = level[..(level.LastIndexOf('/') + 1)];
            now = [.. next.OrderBy(u => u.StartsWith(own, StringComparison.OrdinalIgnoreCase) ? 0 : 1)];
        }
    }
    sealed record BuddyFile(string Name, IPackage Package, bool HasDefault);

    // The parts of the blueprint that hangs; without one that says its model, the model it uses or the one in its folder. What is not in its
    // folder is shared, and may bring a model that only stands in for the real one.
    List<BuddyPart> PartsOf(string level) {
        var own = level[..(level.LastIndexOf('/') + 1)];
        bool IsOwn(string file) => file.StartsWith(own, StringComparison.OrdinalIgnoreCase);
        static bool IsModel(IPackage p) => p.GetExports().Any(e => e is USkeletalMesh or UStaticMesh);
        var near = FilesNear(level).ToList();
        List<BuddyPart> Model(string? file) => file == null ? [] : [new(file, [], Matrix4x4.Identity)];
        foreach (var find in new Func<List<BuddyPart>>[] {
            () => OfBlueprint(near.Where(f => IsOwn(f.Name))),
            () => Model(near.FirstOrDefault(f => IsOwn(f.Name) && IsModel(f.Package))?.Name),
            () => Model(game.Files.Keys.Where(k => k.EndsWith(".uasset") && k.StartsWith("ShooterGame/Content") && IsOwn(InGame(k))).Order().Select(InGame)
                .FirstOrDefault(k => game.TryLoadPackage(k, out var p) && IsModel(p))),
            () => OfBlueprint(near),
            () => Model(near.FirstOrDefault(f => IsModel(f.Package))?.Name) })
            if (find() is { Count: > 0 } parts) return parts;
        return [];
    }

    List<BuddyPart> OfBlueprint(IEnumerable<BuddyFile> files) {
        foreach (var f in files.Where(f => f.HasDefault)) {
            var parts = new List<BuddyPart>();
            foreach (var e in Effects.Parts(f.Name, game, "").Where(e => !e.Name.StartsWith("Default__"))) {
                var l = Stats.Inheritance(e);
                if ((Stats.Package(Stats.Value(l, "SkeletalMesh")) ?? Stats.Package(Stats.Value(l, "SkinnedAsset")) ?? Stats.Package(Stats.Value(l, "StaticMesh"))) is not {} mesh
                    || Stats.Value(l, "bVisible") is false || Stats.Value(l, "bHiddenInGame") is true) continue;
                var over = Stats.Value(l, "OverrideMaterials") is UScriptArray o
                    ? o.Properties.Select(p => (p.GenericValue as FPackageIndex)?.ResolvedObject?.GetPathName() ?? "").ToArray() : [];
                parts.Add(new(mesh, over, PlaceInside(f.Name, e.Name)));
            }
            if (parts.Count > 0) return parts;
        }
        return [];
    }

    // "TRG1"; textures; materials; paints; models, each after a 1 and with its place from the point of the weapon.
    void WriteBuddy(string output, string level) {
        mats.Largest = 1024;
        // what it says of itself stays in the log: enough to find out why one comes out wrong
        foreach (var q in Stats.Inheritance(Stats.Standard(game, level)).SelectMany(o => o.Properties)) Log.Step("Gun buddy says", $"{q.Name.Text}={Study.T(q.Tag?.GenericValue)}");
        var parts = PartsOf(level);
        if (parts.Count == 0) throw new InvalidDataException($"no model for the gun buddy {Brief(level)}");
        using var body = new MemoryStream();
        using var w = new BinaryWriter(body);
        w.Write(parts.Count);
        foreach (var p in parts) {
            if (game.LoadPackage(p.Mesh).GetExports().Any(e => e is USkeletalMesh)) {
                w.Write(1);
                var m = Open(p.Mesh);
                Write(w, m, p.Wears, m.Bones.Length > 160 ? Used(m) : null);  // kMaxBones
            } else WriteMagazine(w, p.Mesh, p.Wears, 10);
            Write(w, PoseOf(p.At));
            Log.Step("Gun buddy model", $"{p.Mesh} at {PoseOf(p.At)}");
        }
        Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(output))!);
        var tmp = output + ".parcial";
        using (var o = new BinaryWriter(File.Create(tmp))) {
            o.Write("TRG1"u8);
            Map.WriteMaterials(o, mats.Textures, allReady);
            Paints.Write(o, paints);
            o.Write(body.ToArray());
        }
        File.Move(tmp, output, true);
        foreach (var (k, n) in mats.Notices.Concat(original.Notices)) Log.Step("Notice", $"{k}: {n}");
        Log.Step("Gun buddy ready", $"{Brief(level)}, {new FileInfo(output).Length / 1048576.0:0.0} MB in {output}");
    }
}
