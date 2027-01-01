using CUE4Parse.Compression;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.IO;
using CUE4Parse.UE4.Shaders;

// Study tool: saves a material's shaders to check the formulas against what the game does. Not used in the conversion.
static class Shaders {
    public static void Save(DefaultFileProvider game, string folder, IEnumerable<string> materials) {
        Directory.CreateDirectory(folder);
        var files = game.Files.Values.Where(f => f.Extension == "ushaderbytecode" && f.Path.Contains("SM5")).AsParallel()
            .Select(f => {
            using var a = f.CreateReader();
            return new FShaderCodeArchive(a).SerializedShaders as FIoStoreShaderCodeArchive;
        }).OfType<FIoStoreShaderCodeArchive>().ToArray();
        var map = new Dictionary<string, (FIoStoreShaderCodeArchive A, int I)>();
        foreach (var a in files)
            for (var i = 0; i < a.ShaderMapHashes.Length; i++) map.TryAdd(a.ShaderMapHashes[i].ToString(), (a, i));
        Console.WriteLine($"{files.Length} files of shader, {map.Count} conjuntos");
        var readers = game.MountedVfs.OfType<IoStoreReader>().ToArray();
        foreach (var m in materials) {
            var path = "ShooterGame/Content/" + m["/Game/".Length..] + ".uasset";
            if (!game.TrySaveAsset(path, out var d)) {
                Console.WriteLine("did not open " + m);
                continue;
            }
            var seen = new HashSet<string>();
            var name = m[(m.LastIndexOf('/') + 1)..];
            for (var o = 0; o + 20 <= d.Length; o++) {
                var h = Convert.ToHexString(d, o, 20);
                if (!map.TryGetValue(h, out var q) || !seen.Add(h)) continue;
                var e = q.A.ShaderMapEntries[q.I];
                Console.WriteLine($"{name}: set {seen.Count} com {e.NumShaders} shaders");
                for (var k = 0; k < e.NumShaders; k++) {
                    var s = q.A.ShaderEntries[q.A.ShaderIndices[e.ShaderIndicesOffset + k]];
                    var g = q.A.ShaderGroupEntries[s.ShaderGroupIndex];
                    var id = q.A.ShaderGroupIoHashes[s.ShaderGroupIndex];
                    var l = readers.FirstOrDefault(r => r.DoesChunkExist(id));
                    if (l == null) continue;
                    var c = l.Read(id);
                    var b = g.CompressedSize == g.UncompressedSize ? c : Compression.Decompress(c, (int)g.UncompressedSize,
                        CompressionMethod.Oodle);
                    var ini = b.AsSpan((int)s.UncompressedOffsetInGroup).IndexOf("DXBC"u8);
                    if (ini < 0) continue;
                    ini += (int)s.UncompressedOffsetInGroup;
                    var tam = BitConverter.ToInt32(b, ini + 24);
                    File.WriteAllBytes(Path.Combine(folder, $"{name}_{seen.Count}_{k:000}_{s.Frequency}.dxbc"),
                        b[ini..(ini + tam)]);
                }
            }
            if (seen.Count == 0) Console.WriteLine(name + ": no set of its own");
        }
    }

    // Searches the global shaders for those that use all the given constants.
    public static void Search(DefaultFileProvider game, string folder, float[] values) {
        Directory.CreateDirectory(folder);
        var targets = Array.ConvertAll(values, BitConverter.GetBytes);
        var f = game.Files.Values.First(f => f.Extension == "ushaderbytecode" && f.Path.Contains("Global-PCD3D_SM5"));
        using var ar = f.CreateReader();
        var a = (FIoStoreShaderCodeArchive)new FShaderCodeArchive(ar).SerializedShaders;
        var readers = game.MountedVfs.OfType<IoStoreReader>().ToArray();
        var n = 0;
        Parallel.For(0, a.ShaderGroupEntries.Length, i => {
            var g = a.ShaderGroupEntries[i];
            var id = a.ShaderGroupIoHashes[i];
            var l = readers.FirstOrDefault(r => r.DoesChunkExist(id));
            if (l == null) return;
            var c = l.Read(id);
            var b = g.CompressedSize == g.UncompressedSize ? c : Compression.Decompress(c, (int)g.UncompressedSize,
                CompressionMethod.Oodle);
            for (var o = 0; ;) {
                var k = b.AsSpan(o).IndexOf("DXBC"u8);
                if (k < 0) break;
                k += o;
                var tam = BitConverter.ToInt32(b, k + 24);
                if (tam <= 32 || k + tam > b.Length) {
                    o = k + 4;
                    continue;
                }
                var s = b.AsSpan(k, tam);
                var has = true;
                foreach (var v in targets) has &= s.IndexOf(v) >= 0;
                if (has)
                    File.WriteAllBytes(Path.Combine(folder, $"g{Interlocked.Increment(ref n):000}_{i}_{tam}.dxbc"), s.ToArray());
                o = k + tam;
            }
        });
        Console.WriteLine($"{a.ShaderEntries.Length} shaders globals, {n} with the constants");
    }
}
