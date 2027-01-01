using System.Numerics;
using CUE4Parse.UE4.Assets.Exports.Texture;

// Scene reflection: rotates the game's cube and blurs each level according to the roughness the game's shader expects in it.
static class Reflection {
    const int Side = 128, Levels = 8, Samples = 96;

    public static float Average, Glow;  // recorded next to the cube: average brightness and glow of the reflection point

    static Vector3 Direction(int f, float u, float v) => Vector3.Normalize(f switch { 0 => new(1, -v, -u), 1 => new(-1, -v, u),
        2 => new(u, 1, v), 3 => new(u, -1, -v), 4 => new(u, -v, 1), _ => new(-u, -v, -1) });

    static (int F, float U, float V) Face(Vector3 d) {
        var a = Vector3.Abs(d);
        if (a.X >= a.Y && a.X >= a.Z) return d.X > 0 ? (0, -d.Z / a.X, -d.Y / a.X) : (1, d.Z / a.X, -d.Y / a.X);
        if (a.Y >= a.Z) return d.Y > 0 ? (2, d.X / a.Y, d.Z / a.Y) : (3, d.X / a.Y, -d.Z / a.Y);
        return d.Z > 0 ? (4, d.X / a.Z, -d.Y / a.Z) : (5, -d.X / a.Z, -d.Y / a.Z);
    }

    // The game itself already brings the cube blurred in eight levels in the map's light data (R11G11B10, one record per
    // reflection point). It beats our own blur, which left the shine too sharp.
    public static float[][]? IsReady(CUE4Parse.FileProvider.DefaultFileProvider game, string data,
        CUE4Parse.UE4.Objects.Core.Misc.FGuid id) {
        if (!game.TrySaveAsset(data, out var b)) return null;
        var lookupKey = new byte[36];
        BitConverter.TryWriteBytes(lookupKey.AsSpan(0), id.A);
        BitConverter.TryWriteBytes(lookupKey.AsSpan(4), id.B);
        BitConverter.TryWriteBytes(lookupKey.AsSpan(8), id.C);
        BitConverter.TryWriteBytes(lookupKey.AsSpan(12), id.D);
        var total = Enumerable.Range(0, Levels).Sum(k => (Side >> k) * (Side >> k) * 24);
        var p = 0;
        while (true) {
            var i = b.AsSpan(p).IndexOf(lookupKey.AsSpan(0, 16));
            if (i < 0) return null;
            p += i + 16;
            if (p + 20 + total <= b.Length && BitConverter.ToInt32(b, p) == Side && BitConverter.ToInt32(b, p + 12) == 0
                && BitConverter.ToInt32(b, p + 16) == total) {
                Average = BitConverter.ToSingle(b, p + 4);
                Glow = BitConverter.ToSingle(b, p + 8);
                p += 20;
                break;
            }
        }
        static float F(uint x, int m) {
            var e = (int)(x >> m);
            var q = (x & ((1u << m) - 1)) / (float)(1 << m);
            return e == 0 ? q * MathF.Pow(2, -14) : (1 + q) * MathF.Pow(2, e - 15);
        }
        var output = new float[Levels][];
        for (var k = 0; k < Levels; k++) {
            var l = Side >> k;
            var r = output[k] = new float[l * l * 24];
            for (var i = 0; i < r.Length; i += 4, p += 4) {
                var x = BitConverter.ToUInt32(b, p);
                r[i] = F(x & 2047, 6);
                r[i + 1] = F(x >> 11 & 2047, 6);
                r[i + 2] = F(x >> 22, 5);
                r[i + 3] = 1;
            }
        }
        return output;
    }

    public static float[][]? Filter(UTextureCube cube, float angle) {
        var mips = cube.PlatformData.Mips;
        if (cube.Format.ToString() != "PF_FloatRGBA") return null;
        var source = new List<(int L, Vector3[] P)>();
        foreach (var m in mips) {
            var d = m.BulkData?.Data;
            if (d == null || d.Length < m.SizeX * m.SizeX * 6 * 8) break;
            var p = new Vector3[m.SizeX * m.SizeX * 6];
            for (var i = 0; i < p.Length; i++)
                p[i] = new((float)BitConverter.ToHalf(d, i * 8), (float)BitConverter.ToHalf(d, i * 8 + 2),
                    (float)BitConverter.ToHalf(d, i * 8 + 4));
            source.Add((m.SizeX, p));
        }
        if (source.Count == 0) return null;
        var (sa, ca) = MathF.SinCos(angle * MathF.PI / 180);
        Vector3 Read(Vector3 d, float level) {
            d = new(d.X * ca - d.Y * sa, d.X * sa + d.Y * ca, d.Z);
            var (f, u, v) = Face(d);
            var (l, p) = source[Math.Clamp((int)MathF.Round(level), 0, source.Count - 1)];
            float x = (u * .5f + .5f) * l - .5f, y = (v * .5f + .5f) * l - .5f;
            int x0 = (int)MathF.Floor(x), y0 = (int)MathF.Floor(y);
            float fx = x - x0, fy = y - y0;
            Vector3 T(int a, int b) => p[(f * l + Math.Clamp(b, 0, l - 1)) * l + Math.Clamp(a, 0, l - 1)];
            return Vector3.Lerp(Vector3.Lerp(T(x0, y0), T(x0 + 1, y0), fx), Vector3.Lerp(T(x0, y0 + 1), T(x0 + 1, y0 + 1), fx),
                fy);
        }
        var output = new float[Levels][];
        for (var m = 0; m < Levels; m++) {
            var l = Side >> m;
            var r = new float[l * l * 6 * 4];
            output[m] = r;
            var asp = Math.Min(1, MathF.Pow(2, (m - 6) / 1.2f));
            var a2 = MathF.Pow(asp, 4);
            var level0 = MathF.Log2(source[0].L / (float)l);
            Parallel.For(0, l * l * 6, i => {
                var n = Direction(i / (l * l), (i % l + .5f) / l * 2 - 1, (i / l % l + .5f) / l * 2 - 1);
                Vector3 sum = default;
                float weight = 0;
                if (m == 0) {
                    sum = Read(n, level0);
                    weight = 1;
                } else {
                    var t = Vector3.Normalize(Vector3.Cross(MathF.Abs(n.Z) < .99f ? Vector3.UnitZ : Vector3.UnitX, n));
                    var b = Vector3.Cross(n, t);
                    for (var k = 0; k < Samples; k++) {
                        var e = (k + .5f) / Samples;
                        var fi = k * 2.3999632f;
                        var c = MathF.Sqrt((1 - e) / (1 + (a2 - 1) * e));
                        var s = MathF.Sqrt(1 - c * c);
                        var h = t * (s * MathF.Cos(fi)) + b * (s * MathF.Sin(fi)) + n * c;
                        var d = 2 * c * h - n;
                        var nl = Vector3.Dot(n, d);
                        if (nl <= 0) continue;
                        var q = (c * c) * (a2 - 1) + 1;
                        var pdf = a2 / (MathF.PI * q * q) / 4;
                        var ang = 1 / (Samples * pdf);
                        var tx = 4 * MathF.PI / (6f * source[0].L * source[0].L);
                        sum += Read(d, MathF.Max(0, .5f * MathF.Log2(ang / tx) + 1)) * nl;
                        weight += nl;
                    }
                }
                sum /= MathF.Max(weight, 1e-6f);
                r[i * 4] = MathF.Min(sum.X, 60000);
                r[i * 4 + 1] = MathF.Min(sum.Y, 60000);
                r[i * 4 + 2] = MathF.Min(sum.Z, 60000);
                r[i * 4 + 3] = 1;
            });
        }
        return output;
    }
}
