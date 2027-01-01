using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports.Material;

// Study tool: shows which parameters and math a material's constants come from.
static class Expressions {
    public static void Show(DefaultFileProvider game, IEnumerable<string> materials) {
        game.ReadShaderMaps = true;
        foreach (var m in materials) {
            var u = game.LoadPackage(m).GetExports().OfType<UMaterialInterface>().First();
            Console.WriteLine($"== {m}: {u.LoadedMaterialResources?.Count ?? -1} resources");
            foreach (var r in u.LoadedMaterialResources ?? []) {
                if (r.LoadedShaderMap is not {} sm) {
                    Console.WriteLine("without map");
                    continue;
                }
                var c = (FMaterialShaderMapContent)sm.Content;
                var e = c.MaterialCompilationOutput.UniformExpressionSet;
                Console.WriteLine($"-- {sm.ShaderMapId.QualityLevel} {sm.ShaderMapId.FeatureLevel} hash {sm.ResourceHash}");
                for (var i = 0; i < e.UniformScalarParameters.Length; i++)
                    Console.WriteLine(
                        $"escalar {i} {e.UniformScalarParameters[i].ParameterInfo.Name} = {e.UniformScalarParameters[i].DefaultValue}");
                for (var i = 0; i < e.UniformVectorParameters.Length; i++)
                    Console.WriteLine(
                        $"vector {i} {e.UniformVectorParameters[i].ParameterInfo.Name} = {e.UniformVectorParameters[i].DefaultValue}");
                for (var k = 0; k < e.UniformTextureParameters.Length; k++)
                    for (var i = 0; i < e.UniformTextureParameters[k].Length; i++) {
                        var t = e.UniformTextureParameters[k][i];
                        Console.WriteLine(
                            $"texture {k}.{i} {t.ParameterInfo.Name} ref {t.TextureIndex} sample {t.SamplerSource}");
                    }
                Console.WriteLine(
                    $"collections {e.ParameterCollections.Length} names {string.Join(",", e.UniformPreshaderData.Names?.Select(n => n.Text) ?? [])}");
                for (var i = 0; i < e.UniformNumericParameters.Length; i++)
                    Console.WriteLine(
                        $"number {i} {e.UniformNumericParameters[i].ParameterInfo.Name} {e.UniformNumericParameters[i].ParameterType} = {e.UniformNumericParameters[i].Value}");
                for (var i = 0; i < e.UniformPreshaders.Length; i++) {
                    var h = (FMaterialUniformPreshaderHeader_5_1)e.UniformPreshaders[i];
                    Console.WriteLine(
                        $"P[{i}] {Convert.ToHexString(e.UniformPreshaderData.Data, (int)h.OpcodeOffset, (int)h.OpcodeSize)} -> {string.Join(" ", Enumerable.Range((int)h.FieldIndex, (int)h.NumFields).Select(k => e.UniformPreshaderFields![k]).Select(k => $"{k.BufferOffset}+{k.ComponentIndex}:{k.Type}"))}");
                }
                Console.WriteLine($"lines {e.UniformPreshaderBufferSize}");
                void P(string q, FMaterialUniformPreshaderHeader[] l) {
                    for (var i = 0; i < l.Length; i++)
                        Console.WriteLine(
                            $"{q}[{i}] {Convert.ToHexString(e.UniformPreshaderData.Data, (int)l[i].OpcodeOffset, (int)l[i].OpcodeSize)}");
                }
                P("V", e.UniformVectorPreshaders);
                P("S", e.UniformScalarPreshaders);
                var l = e.UniformBufferLayoutInitializer;
                Console.WriteLine("block " + Newtonsoft.Json.JsonConvert.SerializeObject(l));
                foreach (var mm in c.OrderedMeshShaderMaps)
                    foreach (var s in mm.Shaders)
                        Console.WriteLine(
                            $"shader {s.ResourceIndex} {s.Target} type {s.Type} factory {mm.VertexFactoryTypeName} blocks {string.Join(" ", s.UniformBufferParameters.Select((b, i) => s.UniformBufferParameterStructs[i] + "@" + b.BaseIndex))} map {Newtonsoft.Json.JsonConvert.SerializeObject(s.ParameterMapInfo)} loose {Newtonsoft.Json.JsonConvert.SerializeObject(s.Bindings.Parameters)}");
            }
        }
    }
}
