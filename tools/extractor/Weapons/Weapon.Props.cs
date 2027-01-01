using System.Numerics;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports.Animation;
using CUE4Parse.UE4.Assets.Exports.SkeletalMesh;
using CUE4Parse.UE4.Objects.Core.Math;

// Things of the maps with a bone of their own (the lever of the door switches).
sealed partial class Weapon {
    public sealed record Prop(Vector3[] Pos, Vector3[] Nor, Vector2[] Uv, uint[] Idx, (int Material, int Start, int Total)[] Sections, string[] Materials,
        Vector3 Pivot, Vector3 Axis, float Angle, float Seconds);

    // The model as it is at the start of the animation, and the single turn its only bone makes until the end.
    public static Prop? TurningProp(DefaultFileProvider game, USkeletalMesh mesh, UAnimSequence turn) {
        var m = new Weapon(game).Open(mesh.GetPathName().Split('.')[0]);
        if (m.Bones.Length != 1) return null;
        var (frames, _, seconds) = Animate(turn, m);
        var rest = Quaternion.Normalize(m.Base[0].R);
        var start = Quaternion.Normalize(frames[0][0].R);
        var way = Quaternion.Normalize(frames[^1][0].R) * Quaternion.Conjugate(start);
        if (way.W < 0) way = -way;
        var angle = 2 * MathF.Acos(Math.Clamp(way.W, -1, 1));
        Matrix4x4.Invert(Matrix4x4.CreateFromQuaternion(rest) * Matrix4x4.CreateTranslation(m.Base[0].T), out var loose);
        var place = loose * Matrix4x4.CreateFromQuaternion(start) * Matrix4x4.CreateTranslation(frames[0][0].T);
        var lod = mesh.LODModels!.First(l => !l.SkipLod);
        var vb = lod.VertexBufferGPUSkin;
        FSkelMeshVertexBase[] v = vb.VertsFloat.Length > 0 ? vb.VertsFloat : vb.VertsHalf;
        return new([.. v.Select(q => Vector3.Transform(new((float)q.Pos.X, (float)q.Pos.Y, (float)q.Pos.Z), place))], [.. v.Select(q => {
            var n = (FVector)q.Normal[2];
            return Vector3.TransformNormal(new((float)n.X, (float)n.Y, (float)n.Z), place);
        })], [.. v.Select(q => new Vector2(q.UVs[0].U, q.UVs[0].V))], [.. lod.Indices!.Buffer!.Select(i => (uint)i)],
            [.. lod.Sections.Select(s => ((int)s.MaterialIndex, (int)s.BaseIndex, (int)s.NumTriangles * 3))],
            [.. mesh.Materials.Select(x => x?.ResolvedObject?.GetPathName() ?? "")], frames[0][0].T,
            angle < 1e-4f ? Vector3.UnitZ : Vector3.Normalize(new Vector3(way.X, way.Y, way.Z)), angle, seconds);
    }
}
