using System.Collections.Concurrent;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Objects.Engine;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Assets.Objects.Properties;
using System.Text.RegularExpressions;
using CUE4Parse.UE4.Objects.UObject;

// Study: what each skin's sight declares (effects when aiming, opening, closing and idle, scope piece and reticle).
static class Sights {
    public static void ListAll(DefaultFileProvider game) {
        var files = game.Files.Keys.Where(k => k.Contains("/Guns/") && k.EndsWith(".uasset")
            && k[(k.LastIndexOf('/') + 1)..].StartsWith("Attachment_") && !k.Contains("/Materials/") && !k.Contains("Silencer")
            && !k.Contains("/Models/")).ToArray();
        var fields = new ConcurrentDictionary<string, int>();
        var comp = new ConcurrentDictionary<string, int>();
        var lines = new ConcurrentBag<string>();
        Parallel.ForEach(files, new ParallelOptions { MaxDegreeOfParallelism = 4 }, a => {
            try {
                var c = Stats.Inheritance(Stats.Standard(game, "/Game" + a["ShooterGame/Content".Length..^7]));
                if (Stats.Value(c, "1pReflexMesh") == null) return;
                foreach (var p in c[0].Properties) fields.AddOrUpdate(p.Name.Text, 1, (_, n) => n + 1);
                var l = c[0].Owner!.Name;
                foreach (var k in new[] { "Red Dot VFX", "Red Dot Idle VFX", "Red Dot Open", "Red Dot Close", "ScopeInFXC",
                    "ScopeOutFXC", "Zoomed Crosshair", "OverlayMesh" })
                    if (Stats.Package(Stats.Value(c, k)) is {} f) {
                        l += $"\t{k}={f[(f.LastIndexOf('/') + 1)..]}";
                        if (k is "Zoomed Crosshair" or "OverlayMesh") continue;
                        foreach (var o in Stats.Inheritance(Stats.Standard(game, f))) {
                            foreach (var p in o.Properties)
                                if (p.Name.Text != "UberGraphFrame")
                                    comp.AddOrUpdate($"{k} | field {p.Name.Text}", 1, (_, n) => n + 1);
                            foreach (var e in o.Owner!.GetExports().Where(e => e.Name.EndsWith("_GEN_VARIABLE")
                                && !e.ExportType.StartsWith("SceneComp")))
                                foreach (var p in e.Properties)
                                    comp.AddOrUpdate($"{k} | {e.ExportType}.{p.Name.Text}", 1, (_, n) => n + 1);
                        }
                    }
                lines.Add(l);
            } catch (Exception e) { lines.Add("FAILED " + a + " " + e.Message); }
        });
        foreach (var l in lines.Order()) Console.WriteLine(l);
        foreach (var d in new[] { fields, comp }) {
            Console.WriteLine("----");
            foreach (var (k, v) in d.OrderBy(x => x.Key)) Console.WriteLine($"{v}\t{k}");
        }
    }

    // Study: every parameter the weapon effects pass to their parts, with the most common values.
    public static void Parameters(DefaultFileProvider game) {
        var files = game.Files.Keys.Where(k => k.Contains("/Guns/") && k.EndsWith(".uasset")
            && k[(k.LastIndexOf('/') + 1)..].StartsWith("FXC") && !k.Contains("3P")).ToArray();
        var everything = new ConcurrentDictionary<string, ConcurrentDictionary<string, (int N, string Ex)>>();
        static object? D(object? v) => v is FScriptStruct s ? s.StructType : v;
        static string L(string n) => Regex.Replace(n, "_[0-9]+_[0-9A-F]{32}$", "");
        Parallel.ForEach(files, new ParallelOptions { MaxDegreeOfParallelism = 4 }, a => {
            void Per(string name, object? v, int background) {
                switch (D(v)) {
                    case FStructFallback f when background < 7:
                        foreach (var p in f.Properties)
                            Per(name + "." + L(p.Name.Text), p.Tag?.GenericValue, background + 1);
                        return;
                    case UScriptArray q:
                        if (q.Properties.Count == 0) {
                            Note(name, "[]");
                            return;
                        }
                        foreach (var p in q.Properties) Per(name + "[]", p.GenericValue, background + 1);
                        return;
                    case UScriptMap m:
                        foreach (var (k, x) in m.Properties) {
                            Note(name + ".key", k.GenericValue?.ToString() ?? "");
                            Per(name + ".value", x?.GenericValue, background + 1);
                        }
                        return;
                    case FPackageIndex p:
                        Note(name, p.IsNull ? "null" : "objeto");
                        return;
                    case FSoftObjectPath p:
                        Note(name, p.AssetPathName.Text is "None" or "" ? "null" : "objeto");
                        return;
                    case var x:
                        Note(name, x?.ToString() ?? "null");
                        return;
                }
            }
            void Note(string n, string v) => everything.GetOrAdd(n, _ => new()).AddOrUpdate(v.Length > 60 ? v[..60] : v,
                (1, a[(a.LastIndexOf('/') + 1)..^7]), (_, x) => (x.N + 1, x.Ex));
            try {
                if (game.TryLoadPackage(a[..^7], out var pac))
                    foreach (var e in pac.GetExports().Where(e => e.Name.EndsWith("_GEN_VARIABLE")
                        || e.Name.StartsWith("Default__")))
                        foreach (var p in e.Properties)
                            Per((e.Name.StartsWith("Default__") ? "DEFAULT" : e.ExportType) + "." + p.Name.Text,
                                p.Tag?.GenericValue, 0);
            } catch { Note("FAIL", a); }
        });
        Console.WriteLine(files.Length + " effects");
        foreach (var (k, v) in everything.OrderBy(x => x.Key))
            Console.WriteLine(
                $"{v.Values.Sum(x => x.N)}\t{k}\t{string.Join(" | ", v.OrderByDescending(x => x.Value.N).Take(7).Select(x => $"{x.Key} x{x.Value.N}"))}{(v.Count > 7 ? " ..." + v.Count : "")}\t({v.OrderBy(x => x.Value.N).First().Value.Ex})");
    }

    // Study: size of each part of a boneless model.
    public static void Mesh(DefaultFileProvider game, string name) {
        var sm = game.LoadPackage(name).GetExports().OfType<CUE4Parse.UE4.Assets.Exports.StaticMesh.UStaticMesh>().First();
        var lod = sm.RenderData!.LODs!.First(l => l.PositionVertexBuffer != null && l.IndexBuffer?.Buffer != null);
        var v = lod.PositionVertexBuffer!.Verts;
        var idx = lod.IndexBuffer!.Buffer!;
        var uv = lod.VertexBuffer!.UV;
        foreach (var s in lod.Sections) {
            var q = Enumerable.Range(s.FirstIndex, s.NumTriangles * 3).Select(i => (int)idx[i]).Distinct().ToArray();
            string F(Func<int, double> f) => $"{q.Min(f):0.00}..{q.Max(f):0.00}";
            Console.WriteLine(
                $"{sm.Name} part {s.MaterialIndex} {s.NumTriangles} tri, x {F(i => v[i].X)} y {F(i => v[i].Y)} z {F(i => v[i].Z)} radius yz {F(i => Math.Sqrt(v[i].Y * v[i].Y + v[i].Z * v[i].Z))} u {F(i => uv[i].UV[0].U)} v {F(i => uv[i].UV[0].V)}  {sm.StaticMaterials![s.MaterialIndex].MaterialSlotName} {sm.StaticMaterials[s.MaterialIndex].MaterialInterface?.ResolvedObject?.GetPathName()}");
        }
    }

    // Study: the reticle each scope draws and with which material.
    public static void Reticles(DefaultFileProvider game) {
        var bases = new SortedDictionary<string, int>();
        var done = new HashSet<string>();
        foreach (var k in game.Files.Keys.Where(k => k.Contains("rosshair") && k.EndsWith(".uasset")
            && (k.Contains("/Guns/") || k.Contains("/Crosshairs/"))).Order()) {
            try {
                if (!game.TryLoadPackage(k[..^7], out var pac)
                    || pac.GetExports().FirstOrDefault(e => e.Name.StartsWith("Default__")) is not {} d)
                    continue;
                var c = Stats.Inheritance(d);
                var l = Stats.Value(c, "SniperCrosshairMaterialsToDraw") as UScriptArray;
                if (l == null) continue;
                Console.WriteLine(k["ShooterGame/Content".Length..^7] + "  fields " + string.Join(",",
                    c[0].Properties.Select(p => p.Name.Text)));
                foreach (var f in l.Properties.Select(p => (p.GenericValue as FScriptStruct)?.StructType)
                    .OfType<FStructFallback>()) {
                    var m = f.Properties.FirstOrDefault(p => p.Name.Text.StartsWith("Material")
                        && p.Tag?.GenericValue is FPackageIndex)?.Tag?.GenericValue as FPackageIndex;
                    var name = m?.ResolvedObject?.GetPathName() ?? "nothing";
                    Console.WriteLine("    " + string.Join(" ",
                        f.Properties.Select(p => p.Name.Text + "=" + (p.Tag?.GenericValue is FPackageIndex i ? i.Name
                        : p.Tag?.GenericValue is FScriptStruct s ? s.StructType : p.Tag?.GenericValue))));
                    var x = m?.Load() as CUE4Parse.UE4.Assets.Exports.Material.UMaterialInterface;
                    if (!done.Add(name)) continue;
                    while (x is CUE4Parse.UE4.Assets.Exports.Material.UMaterialInstanceConstant mi) {
                        Console.WriteLine(
                            $"        {mi.Name} esc {string.Join(",", mi.ScalarParameterValues.Select(v => v.Name + "=" + v.ParameterValue))} color {string.Join(",", mi.VectorParameterValues.Select(v => v.Name + "=" + v.ParameterValue))} tex {string.Join(",", mi.TextureParameterValues.Select(v => v.Name + "=" + v.ParameterValue.Name))}");
                        x = mi.Parent?.Load() as CUE4Parse.UE4.Assets.Exports.Material.UMaterialInterface;
                    }
                    if (x is CUE4Parse.UE4.Assets.Exports.Material.UMaterial b) {
                        bases[b.GetPathName()] = bases.GetValueOrDefault(b.GetPathName()) + 1;
                        Console.WriteLine(
                            $"        base {b.Name} {b.BlendMode} tex {string.Join(",", b.ReferencedTextures.Select(t => t?.Name))}");
                    }
                }
            } catch (Exception e) { Console.WriteLine("FAILED " + k + " " + e.Message); }
        }
        foreach (var (k, v) in bases) Console.WriteLine($"{v}\t{k}");
    }
}
