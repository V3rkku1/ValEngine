using System.Text.RegularExpressions;

// The sounds of the ropes. Which class plays them is not known, so they are found by the names of the events: what one hears taking a rope
// ("grab"), along it ("move") and letting it go ("leave").
static class RopeSounds {
    static readonly string[] Words = ["Ascender", "Zipline", "Rope"];  // the first one that any event has
    static readonly string[] Leaves = ["Detach", "Release", "Exit", "Leave", "Off", "End", "Dismount", "Drop", "Stop", "Jump"];
    static readonly string[] Grabs = ["Attach", "Grab", "Enter", "Mount", "On", "Start", "Begin", "Use", "Latch"];

    // files: of the whole game. All: every event found, for who has to correct the choice.
    public static (List<(string Moment, string Event)> Chosen, string[] All) Find(IEnumerable<string> files) {
        var named = files.Where(f => f.Contains("/WwiseAudio/Events/") && f.EndsWith(".uasset")).Select(f => Path.GetFileNameWithoutExtension(f))
            .Where(e => e.StartsWith("Play_", StringComparison.OrdinalIgnoreCase)).Distinct(StringComparer.OrdinalIgnoreCase)
            .Select(e => (Name: e, Parts: Regex.Matches(e, "[A-Z]+(?![a-z])|[A-Z]?[a-z]+|[0-9]+").Select(m => m.Value).ToArray()))
            .Where(e => !Has(e.Parts, ["VO"])).ToArray();
        static bool Has(string[] parts, string[] words) => parts.Any(p => words.Contains(p, StringComparer.OrdinalIgnoreCase));
        static string Moment(string[] parts) => Has(parts, ["Loop"]) ? "move" : Has(parts, Leaves) ? "leave" : Has(parts, Grabs) ? "grab" : "move";
        foreach (var word in Words) {
            var own = named.Where(e => Has(e.Parts, [word, word + "s"])).ToArray();
            if (own.Length == 0) continue;
            // the plainest name of each moment: the others are of the enemies, or of some kind of rope
            return ([.. own.GroupBy(e => Moment(e.Parts)).Select(g => (g.Key, g.OrderBy(e => e.Name.Contains("3P", StringComparison.OrdinalIgnoreCase))
                .ThenBy(e => e.Name.Length).ThenBy(e => e.Name, StringComparer.Ordinal).First().Name))], [.. own.Select(e => e.Name).Order(StringComparer.Ordinal)]);
        }
        return ([], []);
    }
}
