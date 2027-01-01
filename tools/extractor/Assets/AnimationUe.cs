using System.Numerics;
using CUE4Parse.UE4.Assets.Exports.Animation;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Readers;
using F = CUE4Parse.UE4.Assets.Exports.Animation.AnimationCompressionFormat;

// Decompression of animations in Unreal's own format, used where the game does not use ACL.
// Each track keeps sparse rotation, position and scale keys; the full frames come out of here, interpolated.
static class AnimationUe {
    // Indices: [track][frame]. Null value: the track does not touch that part.
    public static (Quaternion[]? R, Vector3[]? T, Vector3[]? S)[] Read(FUECompressedAnimData d, int tracks, int frames) {
        var b = new FByteArchive("anim", d.CompressedByteStream);
        var o = d.CompressedTrackOffsets;
        var e = d.CompressedScaleOffsets;
        var hasScale = e.IsValid();
        var r = new (Quaternion[]?, Vector3[]?, Vector3[]?)[tracks];
        for (var t = 0; t < tracks; t++) {
            if (d.KeyEncodingFormat == AnimationKeyFormat.AKF_PerTrackCompression)
                r[t] = (Track(b, o[t * 2 + 1], frames, true).R, Track(b, o[t * 2], frames, false).V,
                    hasScale ? Track(b, e.OffsetData[t], frames, false).V : null);
            else {
                var time = d.KeyEncodingFormat == AnimationKeyFormat.AKF_VariableKeyLerp;
                var pos = Keys(b, o[t * 4], o[t * 4 + 1], d.TranslationCompressionFormat, 7, time, frames, false, false);
                var rot = Keys(b, o[t * 4 + 2], o[t * 4 + 3], d.RotationCompressionFormat, 7, time, frames, true, false);
                r[t] = (rot.R, pos.V, hasScale ? Keys(b, e.OffsetData[t * 2], e.OffsetData[t * 2 + 1], d.ScaleCompressionFormat,
                    7, time, frames, false, false).V : null);
            }
        }
        return r;
    }

    static (Quaternion[]? R, Vector3[]? V) Track(FArchive b, int where, int frames, bool rot) {
        if (where < 0) return (null, null);
        b.Position = where;
        var c = b.Read<uint>();
        var masc = (int)(c >> 24 & 15);
        return Keys(b, where + 4, (int)(c & 0xFFFFFF), (F)(c >> 28), masc & 7, (masc & 8) != 0, frames, rot, true);
    }

    static Quaternion Q(FQuat q) => new((float)q.X, (float)q.Y, (float)q.Z, (float)q.W);
    static Vector3 V(FVector v) => new((float)v.X, (float)v.Y, (float)v.Z);

    static (Quaternion[]? R, Vector3[]? V) Keys(FArchive b, int where, int n, F f, int masc, bool time, int frames, bool rot,
        bool perTrack) {
        if (n <= 0 || where < 0) return (null, null);
        b.Position = where;
        if (n == 1 && !perTrack) f = rot ? F.ACF_Float96NoW : F.ACF_None;
        float[] mn = new float[3], fx = new float[3];
        if (f == F.ACF_IntervalFixed32NoW) {
            if (perTrack) {
                for (var i = 0; i < 3; i++)
                    if ((masc >> i & 1) != 0) {
                        mn[i] = b.Read<float>();
                        fx[i] = b.Read<float>();
                    }
            } else {
                for (var i = 0; i < 3; i++) mn[i] = b.Read<float>();
                for (var i = 0; i < 3; i++) fx[i] = b.Read<float>();
            }
        }
        FVector m = new(mn[0], mn[1], mn[2]), g = new(fx[0], fx[1], fx[2]);
        var qs = new Quaternion[n];
        var vs = new Vector3[n];
        float Um(int i, Func<float> x) => (masc >> i & 1) != 0 ? x() : 0;
        for (var k = 0; k < n; k++) {
            if (rot)
                qs[k] = f switch { F.ACF_None when !perTrack => Q(b.Read<FQuat>()),
                    F.ACF_None or F.ACF_Float96NoW => Q(b.ReadQuatFloat96NoW()),
                    F.ACF_Fixed48NoW => Q(b.ReadQuatFixed48NoW(masc)), F.ACF_Fixed32NoW => Q(b.ReadQuatFixed32NoW()),
                    F.ACF_IntervalFixed32NoW => Q(b.ReadQuatIntervalFixed32NoW(m, g)),
                    F.ACF_Float32NoW => Q(b.ReadQuatFloat32NoW()), F.ACF_Identity => Quaternion.Identity,
                    _ => throw new InvalidDataException($"rotation in format {f}") };
            // Per track, the 16-bit value is an integer with zero at 255: checked in the files, where scale 1 appears as 256.
            else vs[k] = f switch { F.ACF_None or F.ACF_Float96NoW => perTrack
                && masc != 0 ? new(Um(0, b.Read<float>), Um(1, b.Read<float>), Um(2, b.Read<float>)) : V(b.Read<FVector>()),
                F.ACF_IntervalFixed32NoW => V(b.ReadVectorIntervalFixed32(m, g)), F.ACF_Fixed48NoW => perTrack
                ? new(Um(0, () => b.Read<ushort>() - 255f), Um(1, () => b.Read<ushort>() - 255f),
                Um(2, () => b.Read<ushort>() - 255f)) : V(b.ReadVectorFixed48()), F.ACF_Identity => Vector3.Zero,
                _ => throw new InvalidDataException($"position in format {f}") };
        }
        b.Position = b.Position + 3 & ~3L;
        var h = new float[n];
        for (var k = 0; k < n; k++)
            h[k] = time && n > 1 ? frames < 256 ? b.Read<byte>() : b.Read<ushort>() : n == 1 ? 0 : k * (frames - 1f) / (n - 1);
        var rq = rot ? new Quaternion[frames] : null;
        var rv = rot ? null : new Vector3[frames];
        for (int q = 0, k = 0; q < frames; q++) {
            while (k + 1 < n && h[k + 1] <= q) k++;
            var j = Math.Min(k + 1, n - 1);
            var x = j == k ? 0 : Math.Clamp((q - h[k]) / (h[j] - h[k]), 0, 1);
            if (rot) rq![q] = Quaternion.Slerp(qs[k], qs[j], x);
            else rv![q] = Vector3.Lerp(vs[k], vs[j], x);
        }
        return (rq, rv);
    }
}
