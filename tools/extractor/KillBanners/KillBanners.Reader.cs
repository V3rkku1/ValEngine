using System.Globalization;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports.Texture;
using CUE4Parse.UE4.Assets.Objects;
using Newtonsoft.Json;
using Newtonsoft.Json.Linq;

// Conversion of a collection to the .banner file.
static partial class KillBanners {
    // ---- a collection
    sealed class Reader(DefaultFileProvider game, string texFolder) {
        readonly Packages pk = new(game);
        readonly Dictionary<string, Roll> rolls = [];
        readonly Dictionary<string, (int L, int A)> measures = [];
        public readonly Dictionary<string, (List<(string, double, bool, double)> E,
            List<(string, double, bool, double)> S)> Wings = [];
        const int Fps = 240;
        double TMonta, TWalks;
        public string Report => $"assemble {TMonta:0.0}s, assemble and walk {TWalks:0.0}s, rolls {TRoll:0.0}s";
        double TRoll;

        // Stores the texture only once, in a file of its own, and returns the size.
        public (int L, int A) Texture(string t, string end = "") {
            if (measures.TryGetValue(t, out var m)) return m;
            var file = Path.Combine(texFolder, Brief(t) + end + ".tex");
            var u = game.LoadPackageObject<UTexture2D>(t);
            m = (u.PlatformData.SizeX, u.PlatformData.SizeY);
            var mats = new Materials(game) { OfWeapon = true };
            if (mats.Tex(u) < 0) {
                Notice($"texture not read: {t} {u.Format}");
                return measures[t] = m;
            }
            var x = mats.Textures[0];
            Save(file, x.Format, x.Srgb, x.W, x.H, x.Mips);
            return measures[t] = m;
        }
        static void Save(string file, int f, bool srgb, int l, int a, byte[][] mips) {
            if (File.Exists(file) && !Again) return;
            var tmp = $"{file}.{Environment.CurrentManagedThreadId}.tmp";
            using (var w = new BinaryWriter(File.Create(tmp))) {
                w.Write("TRT1"u8);
                w.Write(f);
                w.Write(srgb ? 1 : 0);
                w.Write(l);
                w.Write(a);
                w.Write(mips.Length);
                foreach (var b in mips) {
                    w.Write(b.Length);
                    w.Write(b);
                }
            }
            try { File.Move(tmp, file, Again); } catch (IOException) when (!Again && File.Exists(file)) { File.Delete(tmp); }
        }
        readonly HashSet<string> soundsDone = [];
        void Sound1(string n) {
            var file = Path.Combine(texFolder, "..", "sound", n + ".sound");
            if (!soundsDone.Add(n) || File.Exists(file) && !Again) return;
            var tmp = $"{file}.{Environment.CurrentManagedThreadId}.tmp";
            using (var w = new BinaryWriter(File.Create(tmp))) {
                w.Write("TRS1"u8);
                Weapon.SaveSounds(game, w, [n]);
            }
            try { File.Move(tmp, file, Again); } catch (IOException) when (!Again && File.Exists(file)) { File.Delete(tmp); }
        }
        Roll ReadRoll(string fb) {
            if (rolls.TryGetValue(fb, out var r)) return r;
            var r0 = System.Diagnostics.Stopwatch.GetTimestamp();
            var o = pk.Read(fb).OfType<JObject>().First(x => (string?)x["Type"] == "PaperFlipbook")["Properties"];
            r = new(N(o?["FramesPerSecond"], 15), []);
            foreach (var k in o?["KeyFrames"] ?? new JArray()) {
                if (pk.Find(k["Sprite"])?["Properties"] is not {} s || Packages.File(s["BakedSourceTexture"]) is not {} t) {
                    for (var i = 0; i < (int)N(k["FrameRun"], 1); i++) r.F.Add(("", [0, 0, 1, 1]));
                    continue;
                }
                var (l, a) = Texture(t);
                float x = N(s["BakedSourceUV"]?["X"]), y = N(s["BakedSourceUV"]?["Y"]),
                    dx = N(s["BakedSourceDimension"]?["X"], l), dy = N(s["BakedSourceDimension"]?["Y"], a);
                for (var i = 0; i < (int)N(k["FrameRun"], 1); i++)
                    r.F.Add((t, [x / l, y / a, (x + dx) / l, (y + dy) / a]));
            }
            TRoll += System.Diagnostics.Stopwatch.GetElapsedTime(r0).TotalSeconds;
            return rolls[fb] = r;
        }
        static byte[] OpenBc3(byte[] d, int l, int a) {
            var exits = new byte[l * a * 4];
            for (int by = 0, o = 0; by < a; by += 4)
                for (var bx = 0; bx < l; bx += 4, o += 16) {
                    int a0 = d[o], a1 = d[o + 1];
                    ulong ai = 0;
                    for (var i = 0; i < 6; i++) ai |= (ulong)d[o + 2 + i] << (8 * i);
                    int c0 = d[o + 8] | d[o + 9] << 8, c1 = d[o + 10] | d[o + 11] << 8;
                    var ci = BitConverter.ToUInt32(d, o + 12);
                    static int[] C(int c) => [(c & 31) * 255 / 31, (c >> 5 & 63) * 255 / 63, (c >> 11) * 255 / 31];
                    int[] p0 = C(c0), p1 = C(c1);
                    for (var i = 0; i < 16; i++) {
                        int x = bx + i % 4, y = by + i / 4;
                        if (x >= l || y >= a) continue;
                        var t = (y * l + x) * 4;
                        var k = (int)(ci >> 2 * i & 3);
                        for (var q = 0; q < 3; q++)
                            exits[t + q] = (byte)(k switch { 0 => p0[q], 1 => p1[q], 2 => (2 * p0[q] + p1[q]) / 3,
                                _ => (p0[q] + 2 * p1[q]) / 3 });
                        var z = (int)(ai >> 3 * i & 7);
                        exits[t + 3] = (byte)(z == 0 ? a0 : z == 1 ? a1 : a0 > a1 ? ((8 - z) * a0 + (z - 1) * a1) / 7 : z == 6 ? 0
                            : z == 7 ? 255 : ((6 - z) * a0 + (z - 1) * a1) / 5);
                    }
                }
            return exits;
        }
        // Phaseguard portrait: the only emblem that is a material, with the agent of who died in the main color of the banner. The
        // math is that of the game's shader, done once here for the agent the material brings. The application does the same for the
        // others and takes the color from the name.
        string PoseSnapshot(string mi, float[] c) {
            var name = "/mat/Portrait_" + string.Concat(c.Take(3).Select(x => Gamma(x).ToString("X2")));
            if (measures.ContainsKey(name)) return name;
            var o = pk.Read(mi)[0]["Properties"]!;
            var tex = Packages.File(o["TextureParameterValues"]!.First(v => (string?)v["ParameterInfo"]?["Name"]
                == "PortraitTex")["ParameterValue"])!;
            var ms = new Materials(game) { OfWeapon = true };
            if (ms.Tex(game.LoadPackageObject<UTexture2D>(tex)) < 0)
                throw new InvalidDataException("portrait not read");
            var r = ms.Textures[0];
            var raw = r.Format == 87 ? r.Mips[0] : r.Format == 3 ? OpenBc3(r.Mips[0], r.W, r.H)
                : throw new InvalidDataException($"portrait in format {r.Format}");
            const int L = 256;
            var exits = new byte[L * L * 4];
            static float Lin(byte b) {
                var x = b / 255f;
                return x <= .04045f ? x / 12.92f : MathF.Pow((x + .055f) / 1.055f, 2.4f);
            }
            static byte Gamma(float x) {
                x = Math.Clamp(x, 0, 1);
                return (byte)MathF.Round(255 * (x <= .0031308f ? x * 12.92f : 1.055f * MathF.Pow(x, 1 / 2.4f) - .055f));
            }
            for (var y = 0; y < L; y++)
                for (var x = 0; x < L; x++) {
                    float u = (x + .5f) / L, v = (y + .5f) / L;
                    if ((u - .5f) * (u - .5f) + (v - .5f) * (v - .5f) > .25f) continue;
                    float px = (1 - u) * r.W - .5f, py = v * r.H - .5f;
                    int x0 = (int)MathF.Floor(px), y0 = (int)MathF.Floor(py);
                    var q = new float[4];
                    for (var j = 0; j < 2; j++)
                        for (var i = 0; i < 2; i++) {
                            var o4 = (Math.Clamp(y0 + j, 0, r.H - 1) * r.W + Math.Clamp(x0 + i, 0, r.W - 1)) * 4;
                            var w = (i == 0 ? 1 - px + x0 : px - x0) * (j == 0 ? 1 - py + y0 : py - y0);
                            var b = raw;
                            q[0] += w * Lin(b[o4 + 2]);
                            q[1] += w * Lin(b[o4 + 1]);
                            q[2] += w * Lin(b[o4]);
                            q[3] += w * b[o4 + 3] / 255f;
                        }
                    if (q[3] < .25f) continue;
                    var light = (.3f * q[0] + .59f * q[1] + .11f * q[2]) * q[3];
                    var d = (y * L + x) * 4;
                    exits[d + 3] = 255;
                    for (var k = 0; k < 3; k++) {
                        var c8 = MathF.Pow(c[k], .8f);
                        var s = light * light * c8 * 14;
                        var sel = light >= .5f ? 1 - 2 * (1 - light) * (1 - c8) : 2 * light * c8;
                        exits[d + 2 - k] = Gamma(c8 * sel + .5f * s);
                    }
                }
            Save(Path.Combine(texFolder, Brief(name) + ".tex"), 87, true, L, L, [exits]);
            measures[name] = (L, L);
            return name;
        }

        public void ConvertAsset(string dice, string output) {
            pk.Relieve();
            var c = new List<JObject>();
            for (var o = pk.Read(dice).OfType<JObject>().First(x => ((string)x["Name"]!).StartsWith("Default__")); o != null
                && c.Count < 8; o = pk.Find(o["Template"]))
                if (o["Properties"]?["KillBannerData"] is JObject d) c.Add(d);
            JToken? V(string n) {
                foreach (var o in c)
                    if (Field(o, n) is {} v) return v;
                return null;
            }
            string? FilePath(string n) => V(n) is { Type: not JTokenType.Null } v ? Packages.File(v) : null;
            var special = Field(V("Special_Overrides"), "SpecialOverrides")?.Value<bool>() == true;
            var swaps = Field(V("Special_Overrides"), "Overrides") as JArray ?? [];
            var primary = Color(V("PrimaryColor")!);
            var fxs = (V("FlipBookFX") ?? new JArray()).Select(Packages.File).ToList();
            var views = new List<(float Lasts, List<Sheet> F)>();
            for (var hs = 0; hs < 2; hs++)
                for (var ab = 1; ab <= 6; ab++) views.Add(Play(ab, hs == 1));
            // Sounds: on appearing, the headshot extra and, when the collection has them, the six headshot kill ones. The six
            // common ones are already in the skin's file.
            var whichOnes = new[] { "Kill", "DoubleKill", "TripleKill", "QuadraKill", "PentaKill", "OverKill" };
            var sounds = new List<string>();
            int Sound(string? s) {
                if (s == null) return -1;
                var n = Brief(s);
                if (!sounds.Contains(n)) sounds.Add(n);
                return sounds.IndexOf(n);
            }
            var ids = new List<int> { Sound(FilePath("Sound_Appear")), Sound(FilePath("HeadShot_Sound_kill")) };
            ids.AddRange(whichOnes.Select(q => Sound(FilePath($"Sound_{q}_Headshot"))));
            var tmp = output + ".parcial";
            using (var w = new BinaryWriter(File.Create(tmp))) {
                w.Write("TRV1"u8);
                var texs = new List<string>();
                int T(string t) {
                    if (t == "") return -1;
                    var n = Brief(t);
                    if (!texs.Contains(n)) texs.Add(n);
                    return texs.IndexOf(n);
                }
                using var ms = new MemoryStream();
                using var b = new BinaryWriter(ms);
                b.Write(views.Count);
                foreach (var (lasts, fs) in views) {
                    b.Write(lasts);
                    b.Write(fs.Count);
                    foreach (var f in fs) {
                        b.Write(T(f.Tex));
                        b.Write(T(f.Dissolve));
                        b.Write(T(f.Cover));
                        b.Write(f.RollStart);
                        b.Write(f.Roll?.Fps ?? 0);
                        b.Write(f.Roll?.F.Count ?? 0);
                        if (f.Roll != null)
                            foreach (var (t, uv) in f.Roll.F) {
                                b.Write(T(t));
                                foreach (var x in uv) b.Write(x);
                            }
                        var ks = Compact(f);
                        b.Write(ks.Count);
                        foreach (var (t, v) in ks) {
                            b.Write(t);
                            foreach (var x in v) b.Write(x);
                        }
                    }
                }
                w.Write(texs.Count);
                foreach (var t in texs) Weapon.Text(w, t);
                b.Flush();
                w.Write(ms.ToArray());
                foreach (var i in ids) w.Write(i);
                w.Write(sounds.Count);
                foreach (var n in sounds) {
                    Weapon.Text(w, n);
                    Sound1(n);
                }
            }
            File.Move(tmp, output, true);

            (float, List<Sheet>) Play(int ab, bool head) {
                var r0 = System.Diagnostics.Stopwatch.GetTimestamp();
                var root = Assemble(pk, Common + "KillBanner_Base");
                var wheel = root["KillBanner_Wheel"];
                var fx = root["KillBanner_FX"];
                var emblem = root["BadgeDefault"];
                var background = root["FrameTexture"];
                var matE = root["KillBadgeMaterial"];
                var matF = root["FrameMaterial"];
                var part = root["HeadShotParticles"];
                foreach (var n in new[] { "Assister1", "Assister2", "Assister3", "Assister4", "Assister5", "AssistersTitle" })
                    root[n].Vis = "Collapsed";
                var sounding = new List<Sounding>();
                double now = 0;
                void Plays(Part d, string n, double pace = 1, bool recovery = false, double from = 0) {
                    var t = Prepare(pk, d, n, now, pace, recovery, from);
                    sounding.RemoveAll(x => x.Owner == d && x.Tracks.Count == t.Tracks.Count
                        && x.Tracks.Zip(t.Tracks).All(y => y.First.S.S == y.Second.S.S));
                    sounding.Add(t);
                }
                void Tints(Part s, float[] color) => s["FrameImage"].Color = color;
                void Material(Part p, bool forward) {
                    p.Fx!.Forward = forward;
                    p.Fx.Ini = (float)now;
                }
                void Image(Part i, string? t) {
                    if (t == null) {
                        i.Tex = null;
                        i.L = i.A = 0;
                        return;
                    }
                    var (l, a) = Texture(t);
                    i.Tex = t;
                    i.L = l;
                    i.A = a;
                }
                void Rolls(Part s, string state) {
                    if (s.Roll!.States.TryGetValue(state, out var fb)) {
                        s.Roll.Plays = fb;
                        s.Roll.Ini = (float)now;
                    }
                }
                // PassDataToWidgets
                void Emblem(string? t) {
                    if (t?.EndsWith("_MI") == true) {
                        emblem.Tex = PoseSnapshot(t, primary);
                        emblem.L = emblem.A = 100;
                    } else Image(emblem, t);
                }
                // what AnimatedUMG_Mat uses when nobody says which dissolve it is
                const string AlwaysBackground = Root + "HypeBeast/HypeBeast_FrameDissolve";
                // The skin puts the portrait in the banner of every color, also in those that bring a drawing of their own.
                var folderOf = dice[..dice.LastIndexOf('/')];
                var portrait = $"{folderOf}/{Brief(folderOf)}_Dynamic_Portrait_MI";
                Emblem(head && !special && FilePath("HeadShot_Badge") is {} bh ? bh
                    : game.Files.ContainsKey("ShooterGame/Content" + portrait["/Game".Length..] + ".uasset") ? portrait
                    : FilePath("Badge_Default_TXT"));
                matE.Fx!.Dissolve = AlwaysBackground;
                var asa = (string?)null;
                if (special && swaps.Count > 0) {
                    var swap = swaps[Math.Min(ab, swaps.Count) - 1];
                    if (Packages.File(Field(swap, "KillBanner_Override")) is {} e) {
                        Emblem(e);
                        matE.Fx.Dissolve = FilePath("Badge_DSLV") ?? AlwaysBackground;
                    }
                    if (Packages.File(Field(swap, "BackGround_Override")) is {} g) {
                        Image(background, g);
                        matF.Fx!.Dissolve = Packages.File(Field(swap, "BackGroundDissolve_Override")) ?? matF.Fx.Dissolve;
                    }
                    asa = Packages.File(Field(swap, "KillBannerWings"));
                    if (Packages.File(Field(swap, "Glow_Override")) != null)
                        Notice(Brief(dice) + ": own glow not drawn");
                } else if (FilePath("BackgroundFrame_TXT") is {} g) {
                    Image(background, g);
                    matF.Fx!.Dissolve = FilePath("BackgroundFrame_DSLV") ?? matF.Fx.Dissolve;
                }
                matF.Fx!.Cover = background.Tex!;
                var targetH = root["HeadShot_Base"];
                targetH.Tx = N(V("Badge_HeadshotOffset")?["X"]);
                targetH.Ty = N(V("Badge_HeadshotOffset")?["Y"]);
                foreach (var s in part["Overlay_41"].Children) Tints(s.F, primary);
                Tints(root["Tier1FireEffect"], primary);
                Tints(root["Tier2Sparks"], primary);
                foreach (var l in new[] { "Left", "Right" }) {
                    Tints(fx[l], primary);
                    for (var i = 0; i < fxs.Count; i++)
                        if (fxs[i] != null) fx[l].Roll!.States["Tier" + i] = fxs[i]!;
                }
                Part? extra = null;
                List<(string, double, bool, double)> enters = [], exits = [];
                if (asa != null) {
                    extra = Assemble(pk, asa);
                    root["OptionalEffects"].Children.Add((extra, new([])));
                    if (!Wings.TryGetValue(asa, out var es))
                        Wings[asa] = es = (Requests(game, asa, "OnFadeIn"), Requests(game, asa, "OnFadeOut"));
                    (enters, exits) = es;
                    if (enters.Count == 0 || exits.Count == 0)
                        Notice(Brief(asa) + ": without entry or exit animation");
                }
                // Wheel: one pin per kill, around the center.
                Image(wheel["Ring"], FilePath("KillWheel-TXT") ?? Root + "Base/assets/Base_FrameBG");
                var rotates = wheel["SpinHolder"];
                var pins = new List<Part>();
                for (var i = 0; i < Math.Min(ab, 7); i++) {
                    var p = Assemble(pk, Common + "KillBanner_PieSlice");
                    Image(p["Up"], FilePath("KillWheel_Slice_Default"));
                    Image(p["hover"], FilePath("KillWheel_Slice_Hover"));
                    p["SpaceMaker"].L = 1;
                    p["SpaceMaker"].A = N(V("KillWheel_Slice_Radius"));
                    p.Spin = -i * 360f / Math.Clamp(ab, 1, 6) + (ab == 2 ? 90 : 0);
                    rotates.Children.Add((p, new([])));
                    pins.Add(p);
                    Pin(p, 0);
                }
                void Pin(Part p, int state) {
                    Plays(p, new[] { "State1_NotLit", "State2_CurrentlyLit", "State3_PreviouslyLit" }[state]);
                    p["hover"].Color = state == 0 ? [.2f, .2f, .2f, .9f] : state == 1
                        ? [.. primary.Select(x => 1 + (x - 1) * .25f)] : primary;
                    if (state == 1) p["Up"].Color = [1, 1, 1, 1];
                }
                var pace = ab >= 5 ? .3f : 1;
                Plays(root, "IntroAnimation", pace);
                Material(matE, false);
                Material(matF, false);
                if (extra != null)
                    foreach (var (n, from, v, r) in enters) Plays(extra, n, r, v, from);
                Plays(root, "HeadshotCleanup");
                // Events of the entry animation.
                var scene = root.Anims["IntroAnimation"]["Properties"]!;
                var (ini0, end0) = Span(scene["PlaybackRange"]);
                var ev = new List<(double T, string Q)>();
                foreach (var s in pk.Read(Common + "KillBanner_Base").OfType<JObject>()
                    .Where(x => (string?)x["Type"] == "MovieSceneEventTriggerSection")) {
                    var ch = s["Properties"]!["EventChannel"]!;
                    foreach (var (t, k) in ch["KeyTimes"]!.Zip(ch["KeyValues"]!))
                        if ((string?)k["Ptrs"]?["Function"]?["ObjectName"] is {} q)
                            ev.Add(((N(t["Value"]) - ini0) / Tick / pace, q[(q.LastIndexOf(':') + 1)..].TrimEnd('\'')));
                }
                ev = [.. ev.OrderBy(x => x.T)];
                var end = end0 / Tick / pace + .01;
                float target = 0;
                var sheets = new List<Sheet>();
                var ofPart = new Dictionary<Part, Sheet>();
                var n0 = (int)(end * Fps);
                TMonta += System.Diagnostics.Stopwatch.GetElapsedTime(r0).TotalSeconds;
                for (var i = 0; i <= n0; i++) {
                    now = i / (double)Fps;
                    while (ev.Count > 0 && ev[0].T <= now) {
                        var q = ev[0].Q;
                        ev.RemoveAt(0);
                        switch (q) {
                            case "SequenceEvent__ENTRYPOINTKillBanner_Base":
                                Material(wheel["AnimatedMaterialWidget"], false);
                                rotates.Spin = 0;
                                foreach (var p in pins) Pin(p, 1);
                                break;  // PlayAnimationForKill
                            case "SequenceEvent__ENTRYPOINTKillBanner_Base_0":
                                if (ab > 1) target = ab < 5 ? -360f / ab : 720;
                                break;
                            case "SequenceEvent__ENTRYPOINTKillBanner_Base_1":
                                root["Tier1FireEffect"].Op = 1;
                                fx.Op = 1;
                                Rolls(root["Tier1FireEffect"], "Trigger");
                                if (ab > 1)
                                    foreach (var l in new[] { "Left", "Right" })
                                        Rolls(fx[l], "Tier" + (ab >= 5 ? 2 : ab == 4 ? 1 : 0));
                                if (ab >= 5) {
                                    foreach (var s in part["Overlay_41"].Children) Rolls(s.F, "Trigger");
                                    Rolls(root["Tier2Sparks"], "Trigger");
                                }
                                if (head) Plays(root, "HeadshotFlicker");
                                break;
                            case "SequenceEvent__ENTRYPOINTKillBanner_Base_2":
                                if (extra != null)
                                    foreach (var (n, d, v, r) in exits) Plays(extra, n, r, v, d);
                                Plays(root, "HeadshotCleanup");
                                break;
                            case "SequenceEvent__ENTRYPOINTKillBanner_Base_3":
                                Material(matE, true);
                                Material(matF, true);
                                break;
                            default:
                                Notice("unknown event: " + q);
                                break;
                        }
                    }
                    foreach (var t in sounding.ToArray())
                        if (Advance(t, now)) sounding.Remove(t);
                    if (target != 0) {
                        var d = target - rotates.Spin;
                        rotates.Spin = Math.Abs(d) < .1f ? target : rotates.Spin + d * Math.Min(1, (ab < 5 ? 8 : 5) / (float)Fps);
                    }
                    foreach (var f in new[] { matE.Fx, matF.Fx, wheel["AnimatedMaterialWidget"].Fx! })
                        if (f!.Ini < 1e8f) {
                            // LinearFloatCurve is a straight line from 0 to 1
                            var dur = f.Forward ? f.Exits : f.Enters;
                            var k = Math.Clamp(((float)now - f.Ini + .01f) / (dur != 0 ? dur : 1e-4f), 0, 1);
                            f.Amount = f.Forward ? k : 1 - k;
                        }
                    step++;
                    var (rl, ra) = Wanted(root);
                    foreach (var f in sheets) f.V.Add([]);
                    Draw(root, new M(.85f, 0, 0, .85f, -.85f * rl / 2, -.85f * ra / 2), rl, ra, 1, null, (p, m, l, a, op, cx) => {
                        var roll = default(Roll);
                        var rini = 0f;
                        if (p.Name == "FrameImage") {
                            var owner = Owner(p);
                            if (owner.Roll!.Plays == null) return;
                            roll = ReadRoll(owner.Roll.Plays);
                            rini = owner.Roll.Ini;
                        } else if (p.Tex == null) return;
                        else Texture(p.Tex);
                        if (!ofPart.TryGetValue(p, out var f)) {
                            ofPart[p] = f = new() { Tex = roll == null ? p.Tex! : "", Dissolve = cx?.Fx.Dissolve ?? "",
                                Cover = cx?.Fx.Cover ?? "", Roll = roll, RollStart = rini, Since = i };
                            f.V.Add([]);
                            sheets.Add(f);
                            if (cx != null) {
                                Texture(cx.Fx.Dissolve);
                                Texture(cx.Fx.Cover);
                            }
                        }
                        var q = cx == null ? M.I : cx.Inv.Times(m);
                        f.V[^1] = [m.a * l, m.b * l, m.c * a, m.d * a, m.e, m.f, Math.Clamp(p.Color[0], 0, 1),
                            Math.Clamp(p.Color[1], 0, 1), Math.Clamp(p.Color[2], 0, 1), Math.Clamp(p.Color[3] * op, 0, 1),
                            cx?.Fx.Amount ?? 0, q.a * l, q.d * a, q.e, q.f, cx?.Op ?? 1];
                    });
                }
                TWalks += System.Diagnostics.Stopwatch.GetElapsedTime(r0).TotalSeconds;
                // The drawing order is the panel's, not that of when each one appeared.
                var order = new List<Part>();
                void Walks(Part p) {
                    order.Add(p);
                    foreach (var (f, _) in p.Children) Walks(f);
                }
                Walks(root);
                return ((float)end, [.. ofPart.OrderBy(x => order.IndexOf(x.Key)).Select(x => x.Value)
                    .Where(f => f.V.Any(v => v.Length > 0 && v[9] * v[15] > .002f
                    && Math.Abs(v[0] * v[3] - v[1] * v[2]) > .5f))]);
                Part Owner(Part im) {
                    foreach (var d in new[] { root["Tier1FireEffect"], root["Tier2Sparks"], fx["Left"],
                        fx["Right"] }.Concat(part["Overlay_41"].Children.Select(s => s.F)))
                        if (d["FrameImage"] == im) return d;
                    throw new InvalidDataException("frame without owner");
                }
            }
        }
        // Only the instants a straight line between the neighbors cannot handle.
        static List<(float, float[])> Compact(Sheet f) {
            var v = f.V;
            float[]? seen = null;
            for (var i = 0; i < v.Count; i++)
                if (v[i].Length > 0) seen = v[i];
                else if (seen != null) {
                    v[i] = [.. seen];
                    v[i][9] = 0;
                }
            seen = null;
            for (var i = v.Count - 1; i >= 0; i--)
                if (v[i].Length > 0) seen = v[i];
                else {
                    v[i] = [.. seen!];
                    v[i][9] = 0;
                }
            float[] tol = [.12f, .12f, .12f, .12f, .12f, .12f, .004f, .004f, .004f, .004f, .004f, .002f, .002f, .002f, .002f,
                .004f];
            float Ts(int i) => (f.Since + i) / (float)Fps;
            var r = new List<(float, float[])> { (Ts(0), v[0]) };
            var a = 0;
            var lo = new float[16];
            var hi = new float[16];
            void Opens() {
                Array.Fill(lo, float.MinValue);
                Array.Fill(hi, float.MaxValue);
            }
            Opens();
            for (var i = 1; i < v.Count; i++) {
                var fits = true;
                for (var k = 0; k < 16 && fits; k++) {
                    var s = (v[i][k] - v[a][k]) / (i - a);
                    fits = s >= lo[k] && s <= hi[k];
                }
                if (!fits) {
                    a = i - 1;
                    r.Add((Ts(a), v[a]));
                    Opens();
                }
                for (var k = 0; k < 16; k++) {
                    lo[k] = Math.Max(lo[k], (v[i][k] - v[a][k] - tol[k]) / (i - a));
                    hi[k] = Math.Min(hi[k], (v[i][k] - v[a][k] + tol[k]) / (i - a));
                }
            }
            if (v.Count > 1) r.Add((Ts(v.Count - 1), v[^1]));
            return r;
        }
    }
}
