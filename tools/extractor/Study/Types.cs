using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports.Animation;
using CUE4Parse.UE4.Assets.Exports.Component;
using CUE4Parse.UE4.Assets.Exports.SkeletalMesh;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.UObject;

// Query commands: actors of a sublevel and summary of skeletal meshes and animations.
static class Types {
    public static void ListAll(DefaultFileProvider p, string path) {
        CUE4Parse.UE4.Assets.Exports.PropertyUtil.SearchPropertyInTemplate = true;
        foreach (var o in p.LoadPackage(path).GetExports())
            if (o.GetOrDefault<FPackageIndex?>("RootComponent")?.Load<USceneComponent>() is {} r)
                Console.WriteLine(
                    $"{o.ExportType} {o.Name} {r.GetOrDefault("RelativeLocation", FVector.ZeroVector)} {r.GetOrDefault("RelativeRotation", FRotator.ZeroRotator)}");
    }

    public static void Summarize(DefaultFileProvider p, string path) {
        foreach (var o in p.LoadPackage(path).GetExports()) {
            if (o is USkeletalMesh s) {
                Console.WriteLine(
                    $"MESH {s.Name} lods={s.LODModels?.Length} vert={s.LODModels?[0].NumVertices} bones={s.ReferenceSkeleton.FinalRefBoneInfo.Length} mats={string.Join(",", s.SkeletalMaterials.Select(m => m.MaterialInterface?.Name))} skeleton={s.Skeleton.Name}");
                foreach (var l in s.LODModels ?? [])
                    Console.WriteLine($"  lod: skip={l.SkipLod} vert={l.NumVertices} triangles={l.Sections.Sum(q => q.NumTriangles)} uvs={l.NumTexCoords} fulluv={l.VertexBufferGPUSkin?.bUseFullPrecisionUVs}");
                for (var i = 0; i < s.ReferenceSkeleton.FinalRefBoneInfo.Length; i++)
                    Console.Write(
                        $"{i}:{s.ReferenceSkeleton.FinalRefBoneInfo[i].Name}<{s.ReferenceSkeleton.FinalRefBoneInfo[i].ParentIndex} ");
                Console.WriteLine();
                foreach (var k in s.Sockets)
                    if (k.Load() is USkeletalMeshSocket q)
                        Console.Write($"[{q.SocketName}@{q.BoneName} {q.RelativeLocation} {q.RelativeRotation}] ");
                Console.WriteLine();
            } else if (o is UAnimSequence a)
                Console.WriteLine(
                    $"ANIM {a.Name} frames={a.NumFrames} dur={a.SequenceLength} additive={a.AdditiveAnimType} tracks={a.GetNumTracks()} skeleton={a.Skeleton.Name} data={a.CompressedDataStructure?.GetType().Name}");
            else
                Console.WriteLine($"{o.ExportType} {o.Name}: " + string.Join(" ",
                    o.Properties.Select(q => $"{q.Name}={q.Tag?.GenericValue}")));
        }
    }
}
