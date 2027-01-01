// The version of what each file holds, from data_versions.txt, which the application reads too. Next to each file, "<file>.version" says which one
// it was made with: one for each, so that several readers never write in the same place. Without it, the file counts as version 1.
static class Versions {
    static readonly (string Pattern, int Number)[] lines = Read();

    static (string, int)[] Read() {
        using var text = new StreamReader(typeof(Versions).Assembly.GetManifestResourceStream("data_versions.txt")!);
        return [.. text.ReadToEnd().Split('\n').Select(l => l.Trim().Split(' ')).Where(l => l.Length == 2 && !l[0].StartsWith('#') && l[0] != "extractor")
            .Select(l => (l[0], int.Parse(l[1])))];
    }

    // The name of a file inside the data folder, with "/".
    static string NameOf(string file) {
        var full = Path.GetFullPath(file);
        var folder = Path.GetFileName(Path.GetDirectoryName(full)) ?? "";
        return lines.Any(l => l.Pattern.StartsWith(folder + "/", StringComparison.OrdinalIgnoreCase)) ? folder + "/" + Path.GetFileName(full) : Path.GetFileName(full);
    }

    static bool Fits(string pattern, string name) => System.Text.RegularExpressions.Regex.IsMatch(name,
        "^" + System.Text.RegularExpressions.Regex.Escape(pattern).Replace("\\*", "[^/]*") + "$", System.Text.RegularExpressions.RegexOptions.IgnoreCase);

    public static int Of(string file) {
        var name = NameOf(file);
        return lines.Where(l => Fits(l.Pattern, name)).Sum(l => l.Number);
    }

    public static bool IsCurrent(string file) {
        var made = 1;
        try { made = int.Parse(File.ReadAllText(file + ".version")); } catch (Exception e) when (e is IOException or FormatException or UnauthorizedAccessException) {}
        return made >= Of(file);
    }

    // Once the file is whole and in its place.
    public static void Done(string file) {
        var fresh = $"{file}.{Environment.ProcessId}.{Environment.CurrentManagedThreadId}.version";
        File.WriteAllText(fresh, Of(file).ToString());
        File.Move(fresh, file + ".version", true);
    }
}
