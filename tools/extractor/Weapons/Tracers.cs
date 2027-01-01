using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Objects.UObject;

// What a bullet leaves in the air: an actor of the game with a beam that starts at the muzzle. Detached: it
// reaches Length ahead, up to the hit, and flies there at Speed; otherwise it stays at the muzzle. Life: seconds after the hit. -1 where
// the files leave the number to the code of the game. Cycle: how strong it is at each shot of a burst, over and over. Effects: one,
// or one for each color the skin rolls (RGX).
sealed record Tracer(string[] Effects, bool Detached, float Speed, float Length, float Forward, float Life, float[] Cycle);

static class Tracers {
    // The class of the tracer of a projectile, as seen by who shoots.
    public static string? Of(DefaultFileProvider game, List<UObject> firing) =>
        Stats.Package(Stats.Value(firing, "ProjectileTuning.ProjectileFired")) is {} projectile
            ? Stats.Package(Stats.Value(Stats.Component(Stats.Inheritance(Stats.Standard(game, projectile)),
                "TracerProjectileEffectComponent"), "TracerEffects.Template")) : null;

    public static Tracer? Read(List<UObject> c) {
        var native = c.Select(o => o.Class?.Load<UStruct>()).Where(s => s != null).SelectMany(Parents)
            .FirstOrDefault(n => n.StartsWith("Ares"));
        if (native == null) return null;
        var effect = Stats.Package(Stats.Value(Stats.Inner(c, "BeamComponent"), "Template"));
        string[] ofColor = [.. c.SelectMany(o => o.Owner?.GetExports() ?? []).Where(e => e.ExportType.StartsWith("Comp_Tracer"))
            .Select(e => Enumerable.Range(1, 4).Select(i => Stats.Package(Stats.Value([e], "Template" + i))).OfType<string>())
            .FirstOrDefault(l => l.Any()) ?? []];
        if (effect == null && ofColor.Length == 0) return null;
        var cycle = Stats.Value(c, "IntensityCycleArray") is UScriptArray a
            ? a.Properties.Select(p => Convert.ToSingle(p.GenericValue)).ToArray() : [];
        return new(ofColor.Length > 0 ? ofColor : [effect!], native.Contains("Detached"), Stats.Num(c, "InitialSpeed", -1),
            Stats.Num(c, "BeamLength", -1), Stats.Num(c, "AdjustForwardDistance", 0), Stats.Num(c, "PostImpactLife", -1), cycle);
    }

    static IEnumerable<string> Parents(UStruct? s) {
        for (var k = 0; s != null && k < 12; k++) {
            yield return s.Name;
            var up = s.SuperStruct;
            s = up?.Load<UStruct>();
            if (s == null && up?.ResolvedObject is {} r) yield return r.Name.Text;
        }
    }
}
