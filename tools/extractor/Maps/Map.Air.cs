using System.Numerics;
using CUE4Parse.UE4.Assets.Exports.BuildData;

// The light the game stored in the air of the map: thousands of points, each with the color that reaches it. Weapons and people take
// their light from the points around them.
sealed partial class Map {
    readonly List<(Vector3 Pos, float Radius, Vector3 Light)> air = [];

    void ReadAir(UMapBuildDataRegistry r) {
        const float average = .2820948f;  // the first spherical harmonic, to the average light from all sides
        foreach (var v in r.LevelPrecomputedLightVolumeBuildData?.Values.ToArray() ?? [])
            foreach (var s in v.HighQualitySamples)
                if (s.Lighting is { Length: 3 } l && l.All(c => c.Length > 0) && s.Radius > 0)
                    air.Add((new((float)s.Position.X, (float)s.Position.Y, (float)s.Position.Z), s.Radius,
                        new Vector3(l[0][0], l[1][0], l[2][0]) * average));
    }

    // Only the air light, for a map read before: seconds instead of minutes.
    public void ConvertAir(string output) {
        foreach (var n in Levels())
            foreach (var r in BuiltData(n)) ReadAir(r);
        SaveAir(output);
    }

    // "TRL1"; points: position, radius and color, all numbers of 4 bytes
    void SaveAir(string map) {
        var output = Path.ChangeExtension(map, ".air");
        using (var w = new BinaryWriter(new BufferedStream(File.Create(output + ".partial")))) {
            w.Write("TRL1"u8);
            w.Write(air.Count);
            foreach (var (p, r, l) in air)
                foreach (var n in new[] { p.X, p.Y, p.Z, r, l.X, l.Y, l.Z }) w.Write(n);
        }
        File.Move(output + ".partial", output, true);
        Log.Step("Light in the air", $"{air.Count} points in {output}");
    }
}
