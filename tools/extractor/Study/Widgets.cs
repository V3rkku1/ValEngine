using CUE4Parse.FileProvider;
using Newtonsoft.Json;
using Newtonsoft.Json.Linq;

// Study tool: a panel of the game's interface, as a tree: each part, how it sits in the one above and what is not the usual; then
// the animations, with the keys of each curve.
static class Widgets {
    static string Short(JToken? v) => v switch {
        null => "-",
        JObject o when o["ObjectPath"] != null => ((string)o["ObjectPath"]!).Split('/')[^1],
        JObject o => "{" + string.Join(" ", o.Properties().Where(p => Matters(p.Value)).Select(p => $"{p.Name}={Short(p.Value)}")) + "}",
        JArray a => "[" + string.Join(", ", a.Take(12).Select(Short)) + (a.Count > 12 ? $" ... {a.Count}" : "") + "]",
        JValue { Type: JTokenType.Float } f => ((double)f).ToString("0.####"),
        JValue s => s.ToString().Length > 90 ? s.ToString()[..90] : s.ToString() };
    static bool Matters(JToken v) => v.Type != JTokenType.Null && !(v is JArray { Count: 0 });

    public static void Show(DefaultFileProvider game, string file) {
        var all = JArray.Parse(JsonConvert.SerializeObject(game.LoadPackage(file).GetExports()));
        JObject? Find(JToken? r) => (string?)(r as JObject)?["ObjectPath"] is {} c && int.TryParse(c[(c.LastIndexOf('.') + 1)..], out var n)
            && c.StartsWith(file, StringComparison.OrdinalIgnoreCase) && n < all.Count ? (JObject)all[n] : null;
        Console.WriteLine("==== " + file);
        void Tree(JObject o, int depth, string socket) {
            var p = o["Properties"] as JObject ?? [];
            Console.WriteLine($"{new string(' ', depth * 2)}{o["Type"]} {o["Name"]}{socket}  "
                + string.Join(" ", p.Properties().Where(q => q.Name is not ("Slots" or "Slot" or "WidgetGeneratedBy") && Matters(q.Value))
                    .Select(q => $"{q.Name}={Short(q.Value)}")));
            foreach (var s in p["Slots"] ?? new JArray())
                if (Find(s)?["Properties"] is JObject sl && Find(sl["Content"]) is {} f)
                    Tree(f, depth + 1, " <" + string.Join(" ", sl.Properties().Where(q => q.Name is not ("Content" or "Parent"))
                        .Select(q => $"{q.Name}={Short(q.Value)}")) + ">");
            foreach (var s in p["NamedSlotBindings"] ?? new JArray())
                if (Find(s["Content"]) is {} f) Tree(f, depth + 1, $" <named {s["Name"]}>");
        }
        foreach (var t in all.OfType<JObject>().Where(x => (string?)x["Type"] == "WidgetTree" && x["Properties"]?["RootWidget"] != null))
            if (Find(t["Properties"]!["RootWidget"]) is {} r) Tree(r, 0, "");
        foreach (var d in all.OfType<JObject>().Where(x => ((string?)x["Name"])?.StartsWith("Default__") == true))
            Console.WriteLine($"DEFAULTS {Short(d["Template"])} {Short(d["Properties"])}");
        foreach (var x in all.OfType<JObject>().Where(x => (string?)x["Type"] == "WidgetAnimation")) {
            var scene = Find(x["Properties"]?["MovieScene"])?["Properties"];
            Console.WriteLine($"ANIMATION {x["Name"]} range {Range(scene?["PlaybackRange"])}");
            foreach (var b in scene?["ObjectBindings"] ?? new JArray()) {
                var who = string.Join(",", (x["Properties"]?["AnimationBindings"] ?? new JArray())
                    .Where(q => (string?)q["AnimationGuid"] == (string?)b["ObjectGuid"]).Select(q => (string?)q["WidgetName"]));
                foreach (var tr in b["Tracks"]!) {
                    var t = Find(tr);
                    foreach (var s in t?["Properties"]?["Sections"] ?? new JArray()) {
                        var sp = Find(s)?["Properties"] as JObject;
                        if (sp == null) continue;
                        Console.WriteLine($"   {who} {t!["Type"]} {Short(t["Properties"]!["PropertyBinding"]?["PropertyPath"])} {Range(sp["SectionRange"])}");
                        void Curves(string name, JToken v) {
                            if (v is JObject { } c && c["Times"] is JArray { Count: > 0 } ts)
                                Console.WriteLine($"      {name}: " + string.Join("  ", ts.Zip(c["Values"]!, (a, k) =>
                                    $"{Time(a["Value"])}={Short((k as JObject)?["Value"] ?? k)}{((k as JObject)?["InterpMode"]?.Value<int>() is {} m ? m == 1 ? "c" : m == 0 ? "l" : "" : "")}")));
                            else if (v is JObject { } e && e["bHasDefaultValue"]?.Value<bool>() == true)
                                Console.WriteLine($"      {name}: always {Short(e["DefaultValue"])}");
                            else if (v is JArray a) foreach (var i in a) Curves(name, i);
                            else if (v is JObject o) foreach (var i in o.Properties()) Curves(name + "." + i.Name, i.Value);
                        }
                        foreach (var q in sp.Properties()) Curves(q.Name, q.Value);
                    }
                }
            }
        }
    }
    static string Time(JToken? t) => ((double)(t ?? 0) / 60000).ToString("0.###");
    static string Range(JToken? r) => $"{Time(r?["Value"]?["LowerBound"]?["Value"]?["Value"])}..{Time(r?["Value"]?["UpperBound"]?["Value"]?["Value"])}";
}
