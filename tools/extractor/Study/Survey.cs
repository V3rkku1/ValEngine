using System.Collections.Concurrent;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports.Material;

// Study tool: what the weapon materials use, to know what the engine needs to offer.
static class Survey {
    public static void Make(DefaultFileProvider game, string list) {
        game.ReadShaderMaps = true;
        var types = new ConcurrentDictionary<string, int>();
        var ops = new ConcurrentDictionary<string, int>();
        var blend = new ConcurrentDictionary<string, int>();
        var failures = 0;
        var ok = 0;
        var seen = new ConcurrentDictionary<string, bool>();
        Parallel.ForEach(File.ReadAllLines(list), new ParallelOptions { MaxDegreeOfParallelism = 4 }, m => {
            try {
                UMaterialInterface? u = game.LoadPackage(m).GetExports().OfType<UMaterialInterface>().FirstOrDefault();
                var x = u;
                while (x != null && (x.LoadedMaterialResources?.Count ?? 0) == 0)
                    x = (x as UMaterialInstance)?.Parent?.Load<UMaterialInterface>();
                if (x == null) {
                    Interlocked.Increment(ref failures);
                    Console.WriteLine("WITHOUT " + m);
                    return;
                }
                Interlocked.Increment(ref ok);
                var r = Paints.ForLow(x)!;
                if (!seen.TryAdd(r.ResourceHash!.ToString()!, true)) return;
                var c = (FMaterialShaderMapContent)r.Content;
                var e = c.MaterialCompilationOutput.UniformExpressionSet;
                UMaterialInterface? b = x;
                while (b is UMaterialInstance mi) b = mi.Parent?.Load<UMaterialInterface>();
                blend.AddOrUpdate(((UMaterial)b!).BlendMode + " " + ((UMaterial)b).ShadingModel, 1, (_, n) => n + 1);
                foreach (var mm in c.OrderedMeshShaderMaps)
                    foreach (var s in mm.Shaders)
                        types.AddOrUpdate(
                            $"{mm.VertexFactoryTypeName} {s.Type} blocks {string.Join(" ", s.UniformBufferParameterStructs.Select(z => z.ToString()[..4]))} loose {string.Join(",", s.ParameterMapInfo.LooseParameterBuffers.Select(z => z.Size))} srv {s.ParameterMapInfo.SRVs.Length}",
                            1, (_, n) => n + 1);
                for (var i = 0; i < e.UniformPreshaders.Length; i++) {
                    var h = e.UniformPreshaders[i];
                    var d = e.UniformPreshaderData.Data;
                    var p = (int)h.OpcodeOffset;
                    var f = p + (int)h.OpcodeSize;
                    while (p < f) {
                        var o = d[p++];
                        ops.AddOrUpdate(o.ToString(), 1, (_, n) => n + 1);
                        if (o == 2) {
                            var t = d[p++];
                            if (t is < 1 or > 4) {
                                ops.AddOrUpdate("const type " + t, 1, (_, n) => n + 1);
                                break;
                            }
                            p += t * 4;
                        } else if (o == 3) p += 2;
                        else if (o == 36) p += 5;
                        else if (o > 37) {
                            ops.AddOrUpdate(
                                $"parou em {o}: {Convert.ToHexString(d, (int)h.OpcodeOffset, (int)h.OpcodeSize)} {x.Name}", 1,
                                (_, n) => n + 1);
                            break;
                        }
                    }
                }
                foreach (var k in e.UniformTextureParameters.Select((l, i) => (l.Length, i)).Where(k => k.Length > 0 && k.i > 0))
                    ops.AddOrUpdate($"texture type {k.i} {x.Name}", 1, (_, n) => n + 1);
                if (e.ParameterCollections.Length > 0) ops.AddOrUpdate("collection " + x.Name, 1, (_, n) => n + 1);
            } catch (Exception e) {
                Interlocked.Increment(ref failures);
                Console.WriteLine($"FAILED {m} {e.Message}");
            }
        });
        Console.WriteLine($"{ok} read, {failures} failures, {seen.Count} conjuntos diferentes");
        foreach (var d in new[] { blend, types, ops }) {
            Console.WriteLine("----");
            foreach (var (k, v) in d.OrderByDescending(q => q.Value).Take(70)) Console.WriteLine($"{v}\t{k}");
        }
    }
}
