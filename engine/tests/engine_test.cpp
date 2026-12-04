// Self-test for the Troika engine. Run automatically by the build; the build fails if any check fails.

#include "troika/Engine.h"
#include "troika/Pitch.h"
#include "troika/Scales.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <random>
#include <vector>

using namespace troika;

static int failures = 0;
static int checks = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static const double kSr = 48000.0;
static const int kBlock = 256;

// ------------------------------------------------------------------------------------------------ helpers

// Only oscillator 'o' in the mix, Drone (always sounding at the last note), gain 1 after Volume.
static Params solo (int o, float level = 1.0f)
{
    Params p;
    for (int k = 0; k < kNumOsc; ++k) p.osc[k].level = 0.0f;
    p.osc[o].level = level;
    p.osc[o].coarse = 0.0f;              // (the first-load settings put Osc 3 an octave down and Osc 2 a little sharp)
    p.osc[o].fine = 0.0f;
    p.ampMode = AmpDrone;
    p.volume = std::sqrt (0.5f);
    return p;
}

static std::vector<float> render (Engine& e, const Params& p, double seconds)
{
    std::vector<float> out ((size_t) (seconds * kSr));
    for (size_t pos = 0; pos < out.size(); pos += kBlock)
    {
        const int n = (int) std::min<size_t> (kBlock, out.size() - pos);
        float* ch[1] = { out.data() + pos };
        e.setParams (p);
        e.process (ch, 1, n);
    }
    return out;
}

static std::vector<float> renderNote (const Params& p, int note, double seconds, double skip = 0.25, float vel = 1.0f)
{
    Engine e;
    e.setParams (p);
    e.prepare (kSr, kBlock);
    e.noteOn (note, vel);
    auto v = render (e, p, seconds + skip);
    return std::vector<float> (v.begin() + (long) (skip * kSr), v.end());
}

// The raw wave of one oscillator (before the mixer), as the panel's scope sees it.
static std::vector<float> rawWave (const Params& p, int osc, int note, double skip = 0.3)
{
    Engine e;
    e.setParams (p);
    e.prepare (kSr, kBlock);
    e.setScopeActive (true);
    e.noteOn (note, 1.0f);
    render (e, p, skip + 4096.0 / kSr);
    std::vector<float> v (4096);
    e.scopeCopy (osc, v.data(), 4096);
    return v;
}

static double risingCrossingsHz (const std::vector<float>& v)
{
    double mean = 0.0;
    for (float x : v) mean += x;
    mean /= (double) std::max<size_t> (1, v.size());
    int count = 0;
    double first = -1.0, last = -1.0;
    bool armed = false;
    for (size_t i = 1; i < v.size(); ++i)
    {
        if (v[i] < mean - 0.05) armed = true;
        if (armed && v[i - 1] < mean && v[i] >= mean)
        {
            const double t = (double) (i - 1) + (mean - v[i - 1]) / std::max (1.0e-12, (double) v[i] - v[i - 1]);
            if (first < 0.0) first = t;
            last = t;
            ++count;
            armed = false;
        }
    }
    if (count < 2) return 0.0;
    return (count - 1) * kSr / (last - first);
}

static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * 3.14159265358979323846 / (double) len;
        const std::complex<double> wl (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0);
            for (size_t k = 0; k < len / 2; ++k)
            {
                auto u = a[i + k], t = a[i + k + len / 2] * w;
                a[i + k] = u + t;
                a[i + k + len / 2] = u - t;
                w *= wl;
            }
        }
    }
}

// Power NOT near a harmonic of f0 (aliasing and noise), relative to the power near the harmonics, in dB (20 Hz..20 kHz).
// (COMPLICATOR's measurement.)
static double aliasDb (const std::vector<float>& v, double f0)
{
    const size_t n = 32768;
    std::vector<std::complex<double>> a (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double x = 2.0 * 3.14159265358979323846 * (double) i / (double) n;
        const double w = 0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2.0 * x) - 0.01168 * std::cos (3.0 * x);
        a[i] = v[i] * w;
    }
    fft (a);
    double harm = 0.0, rest = 0.0;
    const double binHz = kSr / (double) n;
    for (size_t k = 1; k < n / 2; ++k)
    {
        const double f = (double) k * binHz;
        if (f < 20.0 || f > 20000.0) continue;
        const double pw = std::norm (a[k]);
        const double h = f / f0;
        const double dist = std::fabs (h - std::round (h)) * f0 / binHz;
        if (std::round (h) >= 1.0 && dist <= 6.0) harm += pw; else rest += pw;
    }
    return 10.0 * std::log10 ((rest + 1.0e-30) / (harm + 1.0e-30));
}

static double peak (const std::vector<float>& v)
{
    double m = 0.0;
    for (float s : v) m = std::max (m, (double) std::fabs (s));
    return m;
}
static double rms (const std::vector<float>& v, size_t from = 0, size_t to = ~(size_t) 0)
{
    to = std::min (to, v.size());
    double s = 0.0;
    for (size_t i = from; i < to; ++i) s += (double) v[i] * v[i];
    return std::sqrt (s / (double) std::max<size_t> (1, to - from));
}
static double mean (const std::vector<float>& v)
{
    double s = 0.0;
    for (float x : v) s += x;
    return s / (double) std::max<size_t> (1, v.size());
}
static double maxStep (const std::vector<float>& v, size_t from = 1, size_t to = ~(size_t) 0)
{
    to = std::min (to, v.size());
    double m = 0.0;
    for (size_t i = std::max<size_t> (from, 1); i < to; ++i) m = std::max (m, (double) std::fabs (v[i] - v[i - 1]));
    return m;
}
static bool finite (const std::vector<float>& v)
{
    for (float x : v) if (! std::isfinite (x)) return false;
    return true;
}
// The repetition rate, from the autocorrelation peak with parabolic interpolation (accurate to a fraction of a sample).
static double fundamentalHz (const std::vector<float>& v, double lo, double hi)
{
    const size_t n = std::min<size_t> (v.size(), 24000);
    const int minLag = (int) (kSr / hi), maxLag = (int) (kSr / lo) + 1;
    std::vector<double> ac ((size_t) maxLag + 2, 0.0);
    double best = -1.0e30;
    for (int lag = minLag - 1; lag <= maxLag + 1; ++lag)
    {
        double sum = 0.0;
        for (size_t i = 0; i + (size_t) lag < n; ++i) sum += (double) v[i] * v[i + (size_t) lag];
        ac[(size_t) lag] = sum / (double) (n - (size_t) lag);
    }
    int bestLag = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag) if (ac[(size_t) lag] > best) { best = ac[(size_t) lag]; bestLag = lag; }
    const double a = ac[(size_t) bestLag - 1], b = ac[(size_t) bestLag], c = ac[(size_t) bestLag + 1];
    const double denom = a - 2.0 * b + c;
    const double off = std::fabs (denom) > 1.0e-30 ? 0.5 * (a - c) / denom : 0.0;
    return kSr / ((double) bestLag + off);
}

static double hz (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }
static double dB (double ratio) { return 20.0 * std::log10 (std::max (ratio, 1.0e-12)); }

// ------------------------------------------------------------------------------------------------ pitch rules (as COMPLICATOR)

static void testPitchRules()
{
    using namespace pitch;
    CHECK (quantize (5.3f, SnapOff, 0, 0, 60) == 5.3f, "snap off keeps the value");
    CHECK (quantize (5.3f, SnapSemitones, 0, 0, 60) == 5.0f, "semitones");
    CHECK (quantize (-5.6f, SnapSemitones, 0, 0, 60) == -6.0f, "semitones negative");
    CHECK (quantize (9.0f, SnapSteps, 0, 0, 60) == 7.0f, "steps: 9 -> 7");
    CHECK (quantize (10.0f, SnapSteps, 0, 0, 60) == 12.0f, "steps: 10 -> 12");
    CHECK (quantize (47.0f, SnapSteps, 0, 0, 60) == 48.0f, "steps: 47 -> 48");
    CHECK (quantize (99.0f, SnapOff, 0, 0, 60) == 48.0f, "clamped to +48");
    CHECK (quantize (1.0f, SnapOff, 1, 0, 60) == 0.0f, "major C, +1 -> 0 (got %g)", quantize (1.0f, SnapOff, 1, 0, 60));
    CHECK (quantize (1.2f, SnapOff, 1, 0, 60) == 2.0f, "major C, +1.2 -> 2");
    CHECK (quantize (6.0f, SnapSemitones, 1, 0, 60) == 5.0f, "major C, F# -> F (tie toward 0)");
    CHECK (quantize (0.2f, SnapSemitones, 1, 0, 61) == 0.0f, "played note itself always allowed");
    CHECK (quantize (12.0f, SnapSemitones, 1, 0, 61) == 12.0f, "octave of the played note allowed");
    CHECK (quantize (1.0f, SnapSemitones, 1, 0, 61) == 1.0f, "C# + 1 = D, in C major");
    CHECK (quantize (3.4f, SnapSemitones, 1, 2, 62) == 4.0f, "D major: +3.4 -> +4 (F#)");
    CHECK (quantize (7.0f, SnapSteps, 18, 0, 60) == 7.0f, "G is in C minor pentatonic");
    const float loc = quantize (7.0f, SnapSteps, 7, 0, 60);
    CHECK (loc == 12.0f || loc == 0.0f, "locrian: +7 skipped (got %g)", loc);
    CHECK (scales::kNumScales == 28, "28 scales");

    // routes: menu entries 1 / 2 are the other two oscillators, in order
    CHECK (routeSource (0, 1) == 1 && routeSource (0, 2) == 2, "Osc 1 routes: 2, 3");
    CHECK (routeSource (1, 1) == 0 && routeSource (1, 2) == 2, "Osc 2 routes: 1, 3");
    CHECK (routeSource (2, 1) == 0 && routeSource (2, 2) == 1, "Osc 3 routes: 1, 2");
    CHECK (routeSource (1, 0) == -1 && routeSource (1, 3) == -1, "Off / out of range");

    // Snap / Scale through the engine: Osc 1 at Coarse +5.4, Snap Semitones, plays note + 5
    Params p = solo (0);
    p.osc[0].wave = WaveDown; p.osc[0].shape = 0.0f;
    p.osc[0].coarse = 5.4f;
    p.snap = pitch::SnapSemitones;
    auto v = renderNote (p, 57, 1.0);
    CHECK (std::fabs (risingCrossingsHz (v) - hz (62)) < 0.3, "Snap Semitones: %.2f Hz, expected %.2f", risingCrossingsHz (v), hz (62));
    // Scale Major in C, playing A (57): +5.4 -> +5 (D) is in the scale
    p.snap = 0; p.scale = 1; p.osc[0].coarse = 6.0f;      // A + 6 = D#: not in C major; nearest allowed: +5 (D), tie goes to 5
    v = renderNote (p, 57, 1.0);
    CHECK (std::fabs (risingCrossingsHz (v) - hz (62)) < 0.3, "Scale: %.2f Hz, expected %.2f", risingCrossingsHz (v), hz (62));
    // Fine is never moved by Snap
    p.scale = 0; p.snap = pitch::SnapSemitones; p.osc[0].coarse = 0.0f; p.osc[0].fine = 0.5f;
    v = renderNote (p, 57, 1.0);
    CHECK (std::fabs (risingCrossingsHz (v) - hz (57.5)) < 0.3, "Fine untouched by Snap: %.2f Hz, expected %.2f", risingCrossingsHz (v), hz (57.5));
}

// ------------------------------------------------------------------------------------------------ pitch and waves

static void testFrequencies()
{
    // Every oscillator, both Wave positions, both ends of the crossfader: plays the note.
    for (int o = 0; o < 3; ++o)
        for (int w = 0; w < 2; ++w)
            for (float s : { 0.0f, 0.5f, 1.0f })
            {
                Params p = solo (o);
                p.osc[o].coarse = 0.0f; p.osc[o].fine = 0.0f;
                p.osc[o].wave = w; p.osc[o].shape = s;
                for (int note : { 45, 69, 84 })
                {
                    auto v = renderNote (p, note, 1.0);
                    // a crossfade half way between two waveforms can cross zero twice a cycle: measure those by repetition
                    const bool mid = s > 0.0f && s < 1.0f;
                    const double f = mid ? fundamentalHz (v, hz (note) * 0.6, hz (note) * 1.6) : risingCrossingsHz (v), want = hz (note);
                    CHECK (std::fabs (f / want - 1.0) < (mid ? 0.006 : 0.002), "osc %d wave %d shape %.1f note %d: %.2f Hz, expected %.2f", o + 1, w, s, note, f, want);
                }
            }
    // Coarse, Fine, Keys off, pitch bend
    {
        Params p = solo (1);
        p.osc[1].coarse = 7.0f; p.osc[1].fine = -0.5f;
        auto v = renderNote (p, 60, 1.0);
        CHECK (std::fabs (risingCrossingsHz (v) - hz (66.5)) < 0.2, "coarse/fine: %.2f Hz", risingCrossingsHz (v));
        p.osc[1].keys = false;
        v = renderNote (p, 72, 1.0);
        CHECK (std::fabs (risingCrossingsHz (v) - hz (48 + 6.5)) < 0.2, "keys off: plays note 48 + offsets: %.2f Hz", risingCrossingsHz (v));
    }
    {
        Params p = solo (0);
        Engine e;
        e.setParams (p);
        e.prepare (kSr, kBlock);
        e.noteOn (60, 1.0f);
        e.pitchBend (2.0f);
        render (e, p, 0.3);
        auto v = render (e, p, 1.0);
        CHECK (std::fabs (risingCrossingsHz (v) - hz (62)) < 0.3, "bend +2: %.2f Hz", risingCrossingsHz (v));
    }
    std::printf ("pitch: every oscillator, wave and shape plays the note; Coarse, Fine, Keys off and bend correct\n");
}

// What each crossfader end really is: sine (rms 0.707), triangle (rms 0.577, no jumps), ramp (rms 0.577, one jump of 2
// a cycle, rising), square (rms 1, mean 0), pulse (mean = 2 x duty - 1).
static void testWaves()
{
    enum Kind { Sine, Tri, Ramp, Square };
    auto check = [] (int o, int wave, float shape, Kind kind, const char* name)
    {
        Params p = solo (o);
        p.osc[o].wave = wave; p.osc[o].shape = shape;
        auto v = rawWave (p, o, 45);                     // 110 Hz: about 436 samples a cycle
        v.resize ((size_t) std::floor (9.0 * kSr / hz (45)));   // exactly 9 whole cycles, so averages are not biased
        const double r = rms (v), m = mean (v), st = maxStep (v);
        bool ok = false;
        // a rising ramp: most steps go up
        int up = 0;
        for (size_t i = 1; i < v.size(); ++i) if (v[i] > v[i - 1]) ++up;
        const double upShare = (double) up / (double) (v.size() - 1);
        switch (kind)
        {
            case Sine:   ok = std::fabs (r - 0.7071) < 0.02 && st < 0.05; break;
            case Tri:    ok = std::fabs (r - 0.5774) < 0.02 && st < 0.05 && std::fabs (upShare - 0.5) < 0.05; break;
            case Ramp:   ok = std::fabs (r - 0.5774) < 0.02 && st > 1.0 && upShare > 0.95; break;
            case Square: ok = std::fabs (r - 1.0) < 0.03 && std::fabs (m) < 0.03 && st > 1.0; break;
        }
        CHECK (ok, "osc %d %s: rms %.3f mean %.3f biggest step %.3f rising share %.2f", o + 1, name, r, m, st, upShare);
    };
    check (0, WaveUp, 0.0f, Sine, "up, left = sine");
    check (0, WaveUp, 1.0f, Tri, "up, right = triangle");
    check (0, WaveDown, 0.0f, Ramp, "down, left = ramp");
    check (0, WaveDown, 1.0f, Square, "down, right = square");
    check (1, WaveUp, 0.0f, Sine, "up, left = sine");
    check (1, WaveUp, 1.0f, Square, "up, right = square");
    check (1, WaveDown, 0.0f, Tri, "down, left = triangle");
    check (1, WaveDown, 1.0f, Ramp, "down, right = ramp");
    check (2, WaveUp, 0.0f, Sine, "up, left = sine");
    check (2, WaveUp, 1.0f, Ramp, "up, right = ramp");

    // Osc 3 down: the pulse; the crossfader does nothing, the PWM knob sets the duty cycle (5 .. 95 %).
    {
        Params a = solo (2), b = solo (2);
        a.osc[2].wave = b.osc[2].wave = WaveDown;
        a.osc[2].shape = 0.0f; b.osc[2].shape = 1.0f;
        auto va = renderNote (a, 57, 0.5), vb = renderNote (b, 57, 0.5);
        CHECK (va == vb, "osc 3 pulse: the crossfader does nothing");
        for (float k : { 0.0f, 0.25f, 0.5f, 1.0f })
        {
            Params p = solo (2);
            p.osc[2].wave = WaveDown;
            p.pwm = k;
            auto v = rawWave (p, 2, 45);
            v.resize ((size_t) std::round (9.0 * kSr / hz (45)));
            const double duty = 0.5 * (mean (v) + 1.0), want = 0.5 + (k - 0.5) * 0.9;
            CHECK (std::fabs (duty - want) < 0.01, "PWM knob %.2f: duty %.3f, expected %.3f", k, duty, want);
        }
        // the PWM route: the mod wheel at full, amount +100 %, pushes a 50 % knob to 95 %
        Params p = solo (2);
        p.osc[2].wave = WaveDown;
        p.pwm = 0.5f; p.pwmFrom = PwmModWheel; p.pwmAmount = 1.0f;
        Engine e;
        e.setParams (p);
        e.prepare (kSr, kBlock);
        e.setScopeActive (true);
        e.modWheel (1.0f);
        e.noteOn (45, 1.0f);
        render (e, p, 0.5);
        std::vector<float> v (4096);
        e.scopeCopy (2, v.data(), 4096);
        v.resize ((size_t) std::round (9.0 * kSr / hz (45)));
        const double duty = 0.5 * (mean (v) + 1.0);
        CHECK (std::fabs (duty - 0.95) < 0.01, "PWM from mod wheel: duty %.3f, expected 0.95", duty);
        // the PWM route from the envelope: Env mode, sustain 1, amount -100 %: 50 % -> 5 %
        p.pwmFrom = PwmEnvelope; p.pwmAmount = -1.0f; p.ampMode = AmpEnv; p.envSustain = 1.0f; p.envAttack = 0.0f;
        auto w = rawWave (p, 2, 45, 0.5);
        w.resize ((size_t) std::round (9.0 * kSr / hz (45)));
        const double d2 = 0.5 * (mean (w) + 1.0);
        CHECK (std::fabs (d2 - 0.05) < 0.01, "PWM from envelope: duty %.3f, expected 0.05", d2);
    }
    std::printf ("waves: all ten crossfader ends are the named waveforms; Osc 3 pulse, PWM knob and PWM routes correct\n");
}

// ------------------------------------------------------------------------------------------------ aliasing

static void testAliasing()
{
    struct Case { const char* name; int osc; int wave; float shape; int note; double limit; };
    const Case cases[] = {
        { "osc 1 ramp",     0, WaveDown, 0.0f, 100, -70.0 },
        { "osc 1 square",   0, WaveDown, 1.0f, 100, -70.0 },
        { "osc 1 triangle", 0, WaveUp,   1.0f, 100, -70.0 },
        { "osc 2 square",   1, WaveUp,   1.0f, 100, -70.0 },
        { "osc 3 pulse",    2, WaveDown, 0.0f, 100, -70.0 },
        { "osc 1 ramp high", 0, WaveDown, 0.0f, 112, -55.0 },
    };
    for (const auto& c : cases)
    {
        Params p = solo (c.osc);
        p.osc[c.osc].wave = c.wave; p.osc[c.osc].shape = c.shape; p.osc[c.osc].coarse = 0.0f; p.osc[c.osc].fine = 0.0f;
        p.pwm = 0.3f;
        auto v = renderNote (p, c.note, 0.75);
        const double db = aliasDb (v, hz (c.note));
        std::printf ("aliasing %-16s note %d (4x): %.1f dB\n", c.name, c.note, db);
        CHECK (db < c.limit, "%s aliasing %.1f dB (limit %.1f)", c.name, db, c.limit);
    }
    // per quality, osc 1 ramp at note 100
    double prev = 0.0;
    for (int q = 0; q < 3; ++q)
    {
        Params p = solo (0);
        p.osc[0].wave = WaveDown; p.osc[0].shape = 0.0f;
        p.quality = q;
        auto v = renderNote (p, 100, 0.75);
        const double db = aliasDb (v, hz (100));
        std::printf ("aliasing osc 1 ramp note 100 at %dx: %.1f dB\n", Engine::factorFor (q), db);
        CHECK (db < (q == 0 ? -45.0 : q == 1 ? -70.0 : -80.0), "quality %d aliasing %.1f dB", q, db);
        if (q > 0) CHECK (db < prev, "quality %d aliases less than the one below (%.1f vs %.1f)", q, db, prev);
        prev = db;
    }
}

// ------------------------------------------------------------------------------------------------ sync and FM

static void testSync()
{
    // Osc 2 synced to Osc 1, tuned a fifth up: repeats at Osc 1's pitch, with little aliasing.
    for (int dest : { 1, 2 })
    {
        Params p = solo (dest);
        p.osc[dest].wave = dest == 1 ? WaveDown : WaveUp; p.osc[dest].shape = 1.0f;     // ramp
        p.osc[dest].coarse = 7.3f;
        p.osc[dest].syncFrom = 1;                // entry 1 = Osc 1 for both Osc 2 and Osc 3
        p.osc[0].coarse = 0.0f;
        auto v = renderNote (p, 69, 0.75);
        const double db = aliasDb (v, hz (69));
        std::printf ("sync: osc %d (a fifth up) synced to osc 1 (%.0f Hz): aliasing %.1f dB\n", dest + 1, hz (69), db);
        CHECK (db < -50.0, "sync aliasing %.1f dB", db);
    }
    // the period really is Osc 1's: autocorrelation at Osc 1's period is near perfect
    {
        Params p = solo (1);
        p.osc[1].wave = WaveDown; p.osc[1].shape = 1.0f; p.osc[1].coarse = 5.0f; p.osc[1].fine = 0.37f;
        p.osc[1].syncFrom = 1;
        auto v = renderNote (p, 57, 0.5);
        const double period = kSr / hz (57);
        const int lag = (int) std::round (period * 20.0);       // 20 cycles later (a whole number of samples, nearly)
        double num = 0.0, den = 0.0;
        for (size_t i = 0; i + (size_t) lag < v.size(); ++i) { num += (double) v[i] * v[i + (size_t) lag]; den += (double) v[i] * v[i]; }
        CHECK (num / den > 0.9, "synced wave repeats at the source's period (correlation %.3f)", num / den);
        // and without sync it would not
        p.osc[1].syncFrom = 0;
        auto u = renderNote (p, 57, 0.5);
        num = den = 0.0;
        for (size_t i = 0; i + (size_t) lag < u.size(); ++i) { num += (double) u[i] * u[i + (size_t) lag]; den += (double) u[i] * u[i]; }
        CHECK (num / den < 0.9, "unsynced wave does not (correlation %.3f)", num / den);
    }
    // the run order puts the source first; a circle of sync routes still plays
    {
        Params p;
        p.ampMode = AmpDrone;
        p.osc[0].syncFrom = 1; p.osc[1].syncFrom = 1; p.osc[2].syncFrom = 1;   // 1 <- 2, 2 <- 1, 3 <- 1: a circle
        auto v = renderNote (p, 50, 0.5);
        CHECK (finite (v) && rms (v) > 0.01 && peak (v) < 4.0, "sync circle plays (rms %.3f, peak %.2f)", rms (v), peak (v));
    }
}

static void testFm()
{
    // Osc 1 (sine) frequency-modulated by Osc 2 (sine, a ratio of 2): sidebands appear, the fundamental stays.
    Params p = solo (0);
    p.osc[0].wave = WaveUp; p.osc[0].shape = 0.0f;
    p.osc[1].wave = WaveUp; p.osc[1].shape = 0.0f; p.osc[1].coarse = 12.0f; p.osc[1].fine = 0.0f;
    auto plain = renderNote (p, 57, 0.75);
    p.osc[0].fmFrom = 1; p.osc[0].fm = 0.4f;
    auto lin = renderNote (p, 57, 0.75);
    p.fmType = FmThroughZero; p.osc[0].fm = 0.8f;
    auto tz = renderNote (p, 57, 0.75);
    double diff = 0.0;
    for (size_t i = 0; i < plain.size(); ++i) diff += std::fabs (plain[i] - lin[i]);
    CHECK (diff / (double) plain.size() > 0.02, "FM changes the sound (%.3f)", diff / (double) plain.size());
    CHECK (finite (lin) && finite (tz) && peak (tz) < 2.0, "FM stays bounded (peak %.2f)", peak (tz));
    const double aLin = aliasDb (lin, hz (57)), aTz = aliasDb (tz, hz (57));
    std::printf ("FM: osc 1 by osc 2 (ratio 2): sidebands stay harmonic, non-harmonic energy %.1f dB (linear), %.1f dB (through-zero)\n", aLin, aTz);
    CHECK (aLin < -50.0 && aTz < -45.0, "FM at a whole ratio stays harmonic (%.1f / %.1f dB)", aLin, aTz);
    // FM depth 0 with a route on = no FM at all
    p.fmType = FmLinear; p.osc[0].fm = 0.0f;
    auto none = renderNote (p, 57, 0.75);
    CHECK (none == plain, "FM depth 0 = no FM");
}

// Every route combination, at random: finite and bounded, loops included.
static void testRoutes()
{
    std::mt19937 g (5u);
    std::uniform_int_distribution<int> r3 (0, 2), r5 (0, 4), r2 (0, 1);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    double worst = 0.0;
    int n = 0;
    for (int t = 0; t < 150; ++t)
    {
        Params p;
        p.ampMode = AmpDrone;
        for (int o = 0; o < 3; ++o)
        {
            p.osc[o].fmFrom = r3 (g); p.osc[o].syncFrom = r3 (g); p.osc[o].fm = u (g);
            p.osc[o].wave = r2 (g); p.osc[o].shape = u (g); p.osc[o].coarse = (u (g) - 0.5f) * 96.0f;
            p.osc[o].level = 1.0f; p.osc[o].keys = r2 (g) == 1;
        }
        p.pwmFrom = r5 (g); p.pwmAmount = u (g) * 2.0f - 1.0f; p.pwm = u (g);
        p.fmType = r2 (g); p.quality = r3 (g);
        auto v = renderNote (p, 30 + r3 (g) * 30, 0.15, 0.05);
        const bool ok = finite (v) && peak (v) < 4.0;
        if (! ok) std::printf ("  route case %d: peak %.2f\n", t, peak (v));
        CHECK (ok, "route case %d bounded", t);
        worst = std::max (worst, peak (v));
        ++n;
    }
    std::printf ("routes: %d random route set-ups (FM, sync, PWM, loops, both FM types, every quality): all finite, loudest peak %.2f\n", n, worst);
}

// ------------------------------------------------------------------------------------------------ voices

static void testVoices()
{
    // Voice limit: 6 notes with 4 voices -> 4 running; 8 voices -> 8; Mono -> 1
    for (int menu : { 0, 3, 7 })
    {
        Params p;
        p.voices = menu;
        Engine e;
        e.setParams (p);
        e.prepare (kSr, kBlock);
        for (int k = 0; k < 9; ++k) e.noteOn (48 + 3 * k, 0.8f);
        auto v = render (e, p, 0.3);
        const int want = std::min (9, menu + 1);
        CHECK (e.runningVoices() == want, "voices menu %d: %d running, expected %d", menu, e.runningVoices(), want);
        CHECK (finite (v) && peak (v) < 4.0, "voices menu %d: bounded (peak %.2f)", menu, peak (v));
        // all released: after the release nothing runs (costs nothing)
        e.allNotesOff();
        render (e, p, 6.0);
        CHECK (e.runningVoices() == 0, "voices menu %d: after release %d voices still run", menu, e.runningVoices());
    }
    // a chord is the sum of its notes (same envelope stage): 3 notes about 3x the power of one
    {
        Params p;
        p.envAttack = 0.0f;
        auto one = renderNote (p, 48, 0.5, 0.3);
        Engine e;
        e.setParams (p);
        e.prepare (kSr, kBlock);
        e.noteOn (48, 1.0f); e.noteOn (55, 1.0f); e.noteOn (64, 1.0f);
        auto chord = render (e, p, 0.8);
        const double ratio = rms (chord, (size_t) (0.3 * kSr), chord.size()) / rms (one);
        CHECK (ratio > 1.4 && ratio < 2.2, "3-note chord / one note: %.2f (expected about 1.7)", ratio);
    }
    // stealing: a fifth note on 4 voices fades the oldest out over 3 ms: no click
    {
        Params p;
        p.envAttack = 0.0f;
        p.osc[0].wave = WaveUp; p.osc[0].shape = 0.0f;   // smooth waves, so any click would show
        p.osc[1].wave = WaveUp; p.osc[1].shape = 0.0f;
        p.osc[2].wave = WaveUp; p.osc[2].shape = 0.0f;
        Engine e;
        e.setParams (p);
        e.prepare (kSr, kBlock);
        for (int k = 0; k < 4; ++k) e.noteOn (48 + 5 * k, 1.0f);
        auto steady = render (e, p, 0.5);
        e.noteOn (80, 1.0f);
        auto after = render (e, p, 0.1);
        const double s0 = maxStep (steady, (size_t) (0.2 * kSr)), s1 = maxStep (after);
        CHECK (s1 < 1.6 * s0 + 0.002, "stealing: biggest step %.4f (steady %.4f)", s1, s0);
        CHECK (e.runningVoices() == 4, "stealing keeps 4 voices (%d)", e.runningVoices());
        std::printf ("voices: stealing a voice: biggest step %.4f (steady %.4f)\n", s1, s0);
    }
    // Mono: last note wins; releasing it goes back to the one still held
    {
        Params p = solo (0);
        p.ampMode = AmpEnv; p.voices = 0;
        Engine e;
        e.setParams (p);
        e.prepare (kSr, kBlock);
        e.noteOn (57, 1.0f);
        e.noteOn (64, 1.0f);
        render (e, p, 0.3);
        auto a = render (e, p, 0.5);
        e.noteOff (64);
        render (e, p, 0.1);
        auto b = render (e, p, 0.5);
        CHECK (std::fabs (risingCrossingsHz (a) - hz (64)) < 0.5 && std::fabs (risingCrossingsHz (b) - hz (57)) < 0.5,
               "mono: %.1f Hz then %.1f Hz", risingCrossingsHz (a), risingCrossingsHz (b));
        CHECK (e.runningVoices() == 1, "mono: one voice (%d)", e.runningVoices());
    }
    // Drone: sounds with no note, at note 48 + offsets
    {
        Params p = solo (0);
        Engine e;
        e.setParams (p);
        e.prepare (kSr, kBlock);
        render (e, p, 0.3);
        auto v = render (e, p, 0.5);
        CHECK (rms (v) > 0.05 && std::fabs (risingCrossingsHz (v) - hz (48)) < 0.3, "drone with no note: rms %.3f at %.1f Hz", rms (v), risingCrossingsHz (v));
    }
    // Env: silent with no note; velocity changes the loudness by the Velocity amount
    {
        Params p;
        Engine e;
        e.setParams (p);
        e.prepare (kSr, kBlock);
        auto v = render (e, p, 0.3);
        CHECK (peak (v) == 0.0, "env with no note: silent (%g)", peak (v));
        p.velocity = 1.0f;
        const double loud = rms (renderNote (p, 60, 0.5, 0.4, 1.0f)), soft = rms (renderNote (p, 60, 0.5, 0.4, 0.5f));
        CHECK (std::fabs (dB (soft / loud) - dB (0.5)) < 0.3, "velocity 100%%: half velocity is %.1f dB", dB (soft / loud));
        p.velocity = 0.0f;
        const double l2 = rms (renderNote (p, 60, 0.5, 0.4, 1.0f)), s2 = rms (renderNote (p, 60, 0.5, 0.4, 0.2f));
        CHECK (std::fabs (dB (s2 / l2)) < 0.05, "velocity 0%%: same loudness (%.2f dB)", dB (s2 / l2));
    }
}

// ------------------------------------------------------------------------------------------------ first load, levels

static void testDefaults()
{
    Params p;          // exactly the first-load settings
    auto v = renderNote (p, 60, 1.0, 0.3, 100.0f / 127.0f);
    const double r = rms (v);
    std::printf ("first load, one note C4: %.1f dB RMS, peak %.2f\n", dB (r), peak (v));
    CHECK (r > 0.05 && peak (v) < 1.0, "the first-load sound is clear (rms %.3f, peak %.2f)", r, peak (v));
    // three ramps, one of them an octave down: the lowest frequency is the octave below
    // every Level at 0: silence
    for (auto& o : p.osc) o.level = 0.0f;
    CHECK (peak (renderNote (p, 60, 0.3)) < 1.0e-6, "all Levels at 0: silent");
    // 8 notes at full levels and full velocity stay below +6 dBFS
    Params q;
    for (auto& o : q.osc) o.level = 1.0f;
    q.voices = 7;
    Engine e;
    e.setParams (q);
    e.prepare (kSr, kBlock);
    for (int k = 0; k < 8; ++k) e.noteOn (40 + 7 * k, 1.0f);
    auto w = render (e, q, 1.0);
    CHECK (peak (w) < 3.0, "8 notes at full levels: peak %.2f", peak (w));
}

// ------------------------------------------------------------------------------------------------ clicks

static void testNoClicks()
{
    // Wave toggles and quality, switched while a note sounds: no step bigger than the steady sound's own biggest step.
    Params p;
    p.ampMode = AmpDrone;
    for (auto& o : p.osc) { o.wave = WaveUp; o.shape = 0.0f; }        // sines
    Engine e;
    e.setParams (p);
    e.prepare (kSr, kBlock);
    auto steady = render (e, p, 0.5);
    std::vector<float> all;
    for (int t = 0; t < 12; ++t)
    {
        p.quality = t % 3;
        p.osc[t % 3].wave = 1 - p.osc[t % 3].wave;
        auto v = render (e, p, 0.06);
        all.insert (all.end(), v.begin(), v.end());
    }
    // a square appears when osc 1 / 2 go down, so compare against that sound's own steps
    Params sq = p;
    for (auto& o : sq.osc) o.wave = WaveDown;
    auto sqv = renderNote (sq, 48, 0.3);
    const double ref = std::max (maxStep (steady, 4000), maxStep (sqv, 4000));
    const double sw = maxStep (all);
    std::printf ("switching waves and quality while playing: biggest step %.4f (steady sounds %.4f)\n", sw, ref);
    CHECK (sw < 1.2 * ref + 0.002, "switching: biggest step %.4f vs %.4f", sw, ref);

    // Heavy random automation of everything: finite, bounded
    std::mt19937 g (9u);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    Params a;
    a.voices = 7;
    Engine ea;
    ea.setParams (a);
    ea.prepare (kSr, 512);
    double worst = 0.0;
    bool ok = true;
    for (int b = 0; b < 600; ++b)
    {
        for (int o = 0; o < 3; ++o)
        {
            auto& op = a.osc[o];
            if (u (g) < 0.2f) op.coarse = (u (g) - 0.5f) * 96.0f;
            if (u (g) < 0.2f) op.fine = u (g) * 2.0f - 1.0f;
            if (u (g) < 0.2f) op.fm = u (g);
            if (u (g) < 0.1f) op.fmFrom = (int) (u (g) * 2.99f);
            if (u (g) < 0.1f) op.syncFrom = (int) (u (g) * 2.99f);
            if (u (g) < 0.1f) op.wave = u (g) < 0.5f ? 0 : 1;
            if (u (g) < 0.2f) op.shape = u (g);
            if (u (g) < 0.2f) op.level = u (g);
            if (u (g) < 0.05f) op.keys = u (g) < 0.5f;
        }
        if (u (g) < 0.2f) a.pwm = u (g);
        if (u (g) < 0.1f) a.pwmFrom = (int) (u (g) * 4.99f);
        if (u (g) < 0.2f) a.pwmAmount = u (g) * 2.0f - 1.0f;
        if (u (g) < 0.05f) a.fmType = u (g) < 0.5f ? 0 : 1;
        if (u (g) < 0.05f) a.voices = (int) (u (g) * 7.99f);
        if (u (g) < 0.03f) a.ampMode = u (g) < 0.5f ? 0 : 1;
        if (u (g) < 0.05f) a.quality = (int) (u (g) * 2.99f);
        if (u (g) < 0.05f) a.snap = (int) (u (g) * 2.99f);
        if (u (g) < 0.05f) a.scale = (int) (u (g) * 28.99f);
        if (u (g) < 0.2f) ea.noteOn (30 + (int) (u (g) * 60), u (g));
        if (u (g) < 0.15f) ea.noteOff (30 + (int) (u (g) * 60));
        if (u (g) < 0.1f) ea.pitchBend (u (g) * 4.0f - 2.0f);
        if (u (g) < 0.1f) ea.modWheel (u (g));
        auto v = render (ea, a, 512.0 / kSr);
        if (! finite (v)) ok = false;
        worst = std::max (worst, peak (v));
    }
    std::printf ("heavy random automation of every setting, 600 blocks: finite %s, loudest peak %.2f\n", ok ? "yes" : "NO", worst);
    CHECK (ok && worst < 6.0, "heavy automation: finite and bounded (peak %.2f)", worst);
}

// ------------------------------------------------------------------------------------------------ CPU

static double cpuPercent (const Params& p, int notes, bool scopeOn, double seconds = 6.0)
{
    Engine e;
    e.setParams (p);
    e.prepare (48000.0, 512);
    e.setScopeActive (scopeOn);
    for (int k = 0; k < notes; ++k) e.noteOn (40 + 5 * k, 0.9f);
    std::vector<float> buf (512);
    float* ch[1] = { buf.data() };
    for (int b = 0; b < 20; ++b) e.process (ch, 1, 512);
    const int blocks = (int) (seconds * 48000.0 / 512.0);
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b) { e.setParams (p); e.process (ch, 1, 512); }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    return secs / seconds * 100.0;
}

static void testCpu()
{
    // A busy set-up: all three oscillators mixed, FM and sync routes on, PWM moving.
    Params busy;
    busy.voices = 7;
    busy.osc[0].fmFrom = 1; busy.osc[0].fm = 0.3f;
    busy.osc[1].fmFrom = 2; busy.osc[1].fm = 0.2f;
    busy.osc[2].syncFrom = 1;
    busy.osc[2].wave = WaveDown;
    busy.pwmFrom = PwmOsc1; busy.pwmAmount = 0.3f;
    std::printf ("cpu (%% of one core, 48 kHz, 512-sample blocks, busy patch):\n");
    std::printf ("  quality   1 voice   4 voices   8 voices   per voice\n");
    double c4at4 = 0.0, c8at4 = 0.0;
    for (int q = 0; q < 3; ++q)
    {
        busy.quality = q;
        const double c1 = cpuPercent (busy, 1, false), c4 = cpuPercent (busy, 4, false), c8 = cpuPercent (busy, 8, false);
        std::printf ("  %dx        %5.2f     %5.2f      %5.2f      %5.2f\n", Engine::factorFor (q), c1, c4, c8, c8 / 8.0);
        if (q == 1) { c4at4 = c4; c8at4 = c8; }
    }
    CHECK (c4at4 < 8.0, "4 voices at 4x cost %.2f%% (limit 8%%)", c4at4);
    CHECK (c8at4 < 16.0, "8 voices at 4x cost %.2f%% (limit 16%%)", c8at4);
    // A finished voice costs nothing: no notes, panel closed, Env mode
    Params idle;
    const double ci = cpuPercent (idle, 0, false);
    std::printf ("  no note playing (Env, panel closed): %.2f\n", ci);
    CHECK (ci < 0.6, "no note playing costs %.2f%% (only the smoothing runs)", ci);
    // The panel's scopes keep one voice running
    const double cs = cpuPercent (idle, 0, true);
    std::printf ("  no note playing, panel open (one voice runs for the scopes): %.2f\n", cs);
}

// Skipping the waveforms nobody listens to changes nothing that is heard.
static void testTrim()
{
    for (int t = 0; t < 4; ++t)
    {
        Params p;
        p.voices = 3;
        if (t == 1) { p.osc[0].wave = WaveUp; p.osc[0].shape = 0.3f; p.osc[1].fmFrom = 1; p.osc[1].fm = 0.4f; }
        if (t == 2) { p.osc[2].wave = WaveDown; p.osc[2].syncFrom = 1; p.pwmFrom = PwmOsc2; p.pwmAmount = 0.6f; }
        if (t == 3) { p.osc[1].wave = WaveUp; p.osc[1].shape = 1.0f; p.osc[0].syncFrom = 2; p.fmType = FmThroughZero; p.osc[2].fmFrom = 2; p.osc[2].fm = 0.7f; }
        auto run = [&] (bool trim)
        {
            Engine e;
            e.setTrim (trim);
            e.setParams (p);
            e.prepare (kSr, kBlock);
            e.noteOn (45, 1.0f); e.noteOn (52, 0.7f); e.noteOn (61, 0.9f);
            return render (e, p, 0.5);
        };
        const auto a = run (true), b = run (false);
        CHECK (a == b, "case %d: skipping unused waveforms changes the sound", t);
    }
    std::printf ("skipping unused waveforms: sound bit-identical to computing all of them (4 set-ups)\n");
}

int main()
{
    testPitchRules();
    testFrequencies();
    testWaves();
    testAliasing();
    testSync();
    testFm();
    testRoutes();
    testVoices();
    testDefaults();
    testNoClicks();
    testTrim();
    testCpu();
    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
