using CUE4Parse.UE4.Wwise;

// The glide of Jett while she turns: the game moves four effects of the sound with one parameter, which only rests at its two ends. The
// sound at the far end is made here, and the game plays the two at the same time, going from one to the other.
sealed partial class Sounds {
    public const uint KnivesLeft = 3168115619;
    public static uint Hash(string name) => WwiseFnv.GetHash(name);

    const double NotchAt = 3741, NotchQ = .5;  // of the equalizer; the far end leaves the 716 Hz of the other one
    const double FlangerDelay = .005, FlangerTurns = 10.14, FlangerDepth = .5, FlangerMix = .5;
    const double ShiftCents = 250, ShiftWindow = .05, ShiftGain = .31622776;

    public static Voice WhileTurning(Voice v) => v with { Variants = [.. v.Variants.Select(Turned)] };

    // The sound goes around, so what is late comes from its end, and the cycles are fitted to it: the seam is not heard.
    static Variant Turned(Variant s) {
        var frames = s.Pcm.Length / s.Channels;
        var lasts = frames / (double)s.Rate;
        double Whole(double perSecond) => Math.Max(1, Math.Round(perSecond * lasts)) / lasts;
        var turns = Whole(FlangerTurns);
        var ratio = Math.Pow(2, ShiftCents / 1200);
        var grains = Whole((ratio - 1) / ShiftWindow);
        var r = new short[s.Pcm.Length];
        for (var c = 0; c < s.Channels; c++) {
            var v = Enumerable.Range(0, frames).Select(i => (double)s.Pcm[i * s.Channels + c]).ToArray();
            v = Notch(v, NotchAt / s.Rate);
            var flanged = new double[frames];
            for (var i = 0; i < frames; i++) {
                var late = FlangerDelay * (1 + FlangerDepth * Math.Sin(2 * Math.PI * turns * i / s.Rate));
                flanged[i] = v[i] + FlangerMix * At(v, i - late * s.Rate);
            }
            for (var i = 0; i < frames; i++) {
                // two readers that catch up with the sound, half a window apart, each one silent when it jumps back
                double shifted = 0;
                foreach (var half in new[] { 0, .5 }) {
                    var u = (grains * i / s.Rate + half) % 1;
                    shifted += Math.Pow(Math.Sin(Math.PI * u), 2) * At(flanged, i - (1 - u) * ShiftWindow * s.Rate);
                }
                r[i * s.Channels + c] = (short)Math.Clamp(flanged[i] + ShiftGain * shifted, short.MinValue, short.MaxValue);
            }
        }
        return new(r, s.Channels, s.Rate);
    }

    static double At(double[] v, double x) {
        x = (x % v.Length + v.Length) % v.Length;
        var k = (int)x;
        return v[k % v.Length] + (v[(k + 1) % v.Length] - v[k % v.Length]) * (x - k);
    }

    static double[] Notch(double[] v, double frequency) {
        double w = 2 * Math.PI * frequency, cos = Math.Cos(w), alpha = Math.Sin(w) / (2 * NotchQ), a0 = 1 + alpha;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        var r = new double[v.Length];
        // the second lap is the one that stays, when the filter already knows the end of the sound
        for (var i = 0; i < 2 * v.Length; i++) {
            var x = v[i % v.Length];
            var y = (x - 2 * cos * x1 + x2 + 2 * cos * y1 - (1 - alpha) * y2) / a0;
            (x2, x1, y2, y1) = (x1, x, y1, y);
            r[i % v.Length] = y;
        }
        return r;
    }
}
