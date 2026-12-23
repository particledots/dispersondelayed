// Disperson Delayed engine self-test. Plain C++, no Logic, no JUCE. Exits with an error if any check fails.
// "--match" prints the Out level that would level-match each preset.

#include <dispersondelayed/Engine.h>
#include <dispersondelayed/Presets.h>

#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
#include <string>

using namespace dd;

static int checks = 0, failures = 0;
#define CHECK(cond, ...)                                          \
    do {                                                          \
        ++checks;                                                 \
        if (! (cond)) {                                           \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond); \
            std::printf (__VA_ARGS__);                            \
            std::printf ("\n");                                   \
            ++failures;                                           \
        }                                                         \
    } while (0)

static constexpr double kPi = 3.14159265358979323846;
using V = std::vector<float>;
struct Out { V l, r; };

// ------------------------------------------------------------------------------------------ helpers

// Only path 1, clean, not moving, centred, no feedback, only the paths heard.
static Params plain()
{
    Params p;
    for (auto& x : p.path)
    {
        x.on = false; x.freqSource = x.delaySource = MoveOff; x.freqMove = x.delayMove = 0.0f; x.sync = false;
        x.mode = ModeNormal; x.feedback = 0.0f; x.level = kLevelUnity; x.pan = 0.0f; x.freq = 0.5f; x.delay = delayKnobFor (0.2);
    }
    p.path[0].on = true;
    p.damage = 0.0f; p.lag = 0.0f; p.mix = 1.0f;
    return p;
}

static Out run (Engine& e, const V& l, const V& r, int block = 512, const std::function<void (long)>& before = {})
{
    Out o; o.l.assign (l.size(), 0.0f); o.r.assign (l.size(), 0.0f);
    for (std::size_t i = 0; i < l.size(); i += (std::size_t) block)
    {
        if (before) before ((long) i);
        const int n = (int) std::min<std::size_t> ((std::size_t) block, l.size() - i);
        e.process (l.data() + i, r.data() + i, o.l.data() + i, o.r.data() + i, n);
    }
    return o;
}
static Out once (const Params& p, double sr, const V& in, int block = 512)
{
    Engine e; e.setParams (p); e.prepare (sr);
    return run (e, in, in, block);
}
static V sine (double sr, double seconds, double hz, float amp)
{
    V v ((std::size_t) (sr * seconds));
    for (std::size_t i = 0; i < v.size(); ++i) v[i] = amp * (float) std::sin (2.0 * kPi * hz * (double) i / sr);
    return v;
}
static V noise (double sr, double seconds, float amp, unsigned seed)
{
    V v ((std::size_t) (sr * seconds));
    std::mt19937 g (seed); std::uniform_real_distribution<float> u (-amp, amp);
    for (auto& x : v) x = u (g);
    return v;
}
static double rms (const V& v, std::size_t a = 0, std::size_t b = (std::size_t) -1)
{
    b = std::min (b, v.size());
    double s = 0.0;
    for (std::size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
    return b > a ? std::sqrt (s / (double) (b - a)) : 0.0;
}
static double dB (double x) { return 20.0 * std::log10 (std::max (1.0e-12, x)); }
static double amplitudeAt (const V& v, std::size_t a, std::size_t b, double hz, double sr)
{
    b = std::min (b, v.size());
    double re = 0.0, im = 0.0, ws = 0.0;
    for (std::size_t i = a; i < b; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) (i - a) / (double) (b - a - 1));
        re += w * v[i] * std::cos (2.0 * kPi * hz * (double) i / sr);
        im += w * v[i] * std::sin (2.0 * kPi * hz * (double) i / sr);
        ws += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / ws;
}
static double peakOf (const Out& o)
{
    double m = 0.0;
    for (std::size_t i = 0; i < o.l.size(); ++i)
    {
        if (! std::isfinite (o.l[i]) || ! std::isfinite (o.r[i])) return 1.0e9;
        m = std::max (m, (double) std::max (std::fabs (o.l[i]), std::fabs (o.r[i])));
    }
    return m;
}
// Energy above "hz" (a click on a low tone shows up here).
static double highest (const V& v, double sr, double hz, std::size_t from)
{
    double worst = 0.0, x1[4] = {}, y1[4] = {};
    const double c = std::exp (-2.0 * kPi * hz / sr);
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        double x = v[i];
        for (int k = 0; k < 4; ++k) { const double y = c * (y1[k] + x - x1[k]); x1[k] = x; y1[k] = y; x = y; }
        if (i >= from) worst = std::max (worst, std::fabs (x));
    }
    return worst;
}

// Test material for level matching, each at -18 dB RMS: pink noise, a drum loop and a bass line (120 bpm).
static V material (int which, double sr, double seconds)
{
    const long n = (long) (seconds * sr);
    V v ((std::size_t) n);
    std::mt19937 g (1234u + (unsigned) which);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    double b[7] = {}, hx = 0.0, hy = 0.0, kick = 0.0, phase = 0.0;
    for (long i = 0; i < n; ++i)
    {
        const double t = (double) i / sr;
        double x = 0.0;
        if (which == 0)
        {
            const double w = u (g);
            b[0] = 0.99886 * b[0] + w * 0.0555179; b[1] = 0.99332 * b[1] + w * 0.0750759; b[2] = 0.96900 * b[2] + w * 0.1538520;
            b[3] = 0.86650 * b[3] + w * 0.3104856; b[4] = 0.55000 * b[4] + w * 0.5329522; b[5] = -0.7616 * b[5] - w * 0.0168980;
            const double p = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362;
            b[6] = w * 0.115926;
            hy = 0.9974 * (hy + p - hx); hx = p; x = hy;
        }
        else if (which == 1)
        {
            const double beat = std::fmod (t, 0.5), eighth = std::fmod (t, 0.25);
            const int no = (int) (t / 0.5) % 4;
            if (no == 0 || no == 2) { kick += (45.0 + 80.0 * std::exp (-beat / 0.03)) / sr; x += 0.9 * std::sin (2.0 * kPi * kick) * std::exp (-beat / 0.18); }
            else x += (0.45 * u (g) + 0.3 * std::sin (2.0 * kPi * 185.0 * beat)) * std::exp (-beat / 0.09);
            const double hat = u (g);
            hy = 0.95 * (hy + hat - hx); hx = hat;
            x += 0.25 * hy * std::exp (-eighth / 0.025);
        }
        else
        {
            static const int notes[8] = { 33, 33, 45, 40, 36, 36, 48, 43 };
            const double in = std::fmod (t, 0.25);
            phase += 440.0 * std::exp2 ((notes[(int) (t / 0.25) % 8] - 69) / 12.0) / sr; phase -= std::floor (phase);
            x = (2.0 * phase - 1.0) * std::exp (-in / 0.12) * std::min (1.0, in / 0.003);
        }
        v[(std::size_t) i] = (float) x;
    }
    const float k = (float) (std::pow (10.0, -18.0 / 20.0) / rms (v));
    for (auto& x : v) x *= k;
    return v;
}

// ------------------------------------------------------------------------------------------ 1. curves

static void testCurves()
{
    CHECK (std::fabs (freqHz (0.0f) - 30.0f) < 0.01f && std::fabs (freqHz (1.0f) - 16000.0f) < 1.0f, "Freq 30 Hz to 16 kHz");
    CHECK (std::fabs (sharpnessQ (0.5f) - 5.0f) < 1.0e-4f, "Sharpness at 12:00 is the module's Q 5 (%.3f)", sharpnessQ (0.5f));
    for (double s : { 0.03, 0.21, 0.64, 2.0 }) CHECK (std::fabs (delaySeconds (delayKnobFor (s)) - s) < 1.0e-5, "delay knob and time agree at %.3f s", s);
    for (int i = 0; i < kNumNotes; ++i)
    {
        CHECK (noteIndex (noteKnob (i)) == i, "note %d", i);
        const double t = delaySecondsUsed (noteKnob (i), true, 120.0);
        CHECK (std::fabs (t - kNoteBeats[i] * 0.5) < 1.0e-9, "%s at 120 bpm is %.4f s", kNoteNames[i], t);
    }
    CHECK (std::string (kNoteNames[noteIndexUsed (noteKnob (13), 60.0)]) == "1/2", "1 bar at 60 bpm (4 s) falls back to the longest that fits: 1/2 (%s)", kNoteNames[noteIndexUsed (noteKnob (13), 60.0)]);
    CHECK (std::string (kNoteNames[noteIndexUsed (noteKnob (0), 300.0)]) == "1/16 T", "1/32 at 300 bpm (25 ms) moves up to 1/16 T (%s)", kNoteNames[noteIndexUsed (noteKnob (0), 300.0)]);
    const Params d;
    CHECK (std::string (kNoteNames[noteIndex (d.path[0].delay)]) == "1/8 D" && std::fabs (delaySeconds (d.path[1].delay) - 0.21) < 0.001
           && std::fabs (delaySeconds (d.path[2].delay) - 0.64) < 0.002, "first-load delays are the approved draft's (1/8 D, 210 ms, 640 ms)");
    CHECK (std::fabs (freqHz (d.path[0].freq) - 280.0f) < 3.0f && std::fabs (freqHz (d.path[1].freq) - 950.0f) < 6.0f && std::fabs (freqHz (d.path[2].freq) - 3400.0f) < 30.0f,
           "first-load filters are the approved draft's (280 Hz, 950 Hz, 3.40 kHz)");
    CHECK (dryGain (0.0f) == 1.0f && wetGain (0.0f) == 0.0f && dryGain (1.0f) == 0.0f && wetGain (1.0f) == 1.0f && dryGain (0.5f) == 1.0f && wetGain (0.5f) == 1.0f, "Mix");
    CHECK (std::fabs (levelDb (kLevelUnity)) < 1.0e-4f && std::fabs (levelDb (1.0f) - 12.0f) < 1.0e-3f && levelGain (0.0f) == 0.0f, "Level");
    CHECK (feedbackGain (1.0f) == 1.0f && feedbackGain (0.5f) == 0.5f, "F/back");
}

// ------------------------------------------------------------------------------------------ 2. the filter, against the schematic

static void testFilter()
{
    // The schematic's filter: 100 nF, 1 nF and two equal light sensors R give f = 1 / (2 pi R sqrt (C1 C2)), Q = sqrt (C1 / C2) / 2.
    const double c1 = 100.0e-9, c2 = 1.0e-9;
    CHECK (std::fabs (0.5 * std::sqrt (c1 / c2) - kModuleQ) < 1.0e-9, "the module's Q from its parts is %.2f", 0.5 * std::sqrt (c1 / c2));
    double worstF = 0.0, worstQ = 0.0, lo = 1.0e9, hi = 0.0;
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (double ohms : { 500.0e3, 100.0e3, 20.0e3, 5.0e3, 2.0e3 })
        {
            const double f0 = 1.0 / (2.0 * kPi * ohms * std::sqrt (c1 * c2));
            auto p = plain();
            p.path[0].freq = freqKnobFor ((float) f0);
            auto gainAt = [&] (double f)
            {
                const double seconds = 0.4 + std::max (0.5, 40.0 / f);
                const V in = sine (sr, seconds, f, 0.05f);
                const auto o = once (p, sr, in);
                return amplitudeAt (o.l, (std::size_t) (0.4 * sr), o.l.size(), f, sr) / 0.05;
            };
            const double top = gainAt (f0);
            // the band edges of an ideal band-pass of Q 5 (3 dB down)
            const double q = kModuleQ, below = f0 * (std::sqrt (1.0 + 1.0 / (4.0 * q * q)) - 1.0 / (2.0 * q)), above = f0 * f0 / below;
            const double eLo = dB (gainAt (below) / top), eHi = dB (gainAt (above) / top);
            worstF = std::max (worstF, std::fabs (eLo - eHi));
            worstQ = std::max (worstQ, std::max (std::fabs (eLo + 3.01), std::fabs (eHi + 3.01)));
            lo = std::min (lo, top); hi = std::max (hi, top);
        }
    CHECK (worstF < 0.5 && worstQ < 0.4, "filter centred and as sharp as the schematic's from 32 Hz to 8 kHz, 44.1 to 192 kHz (edges within %.2f dB of -3 dB, balance %.2f dB)", worstQ, worstF);
    CHECK (dB (hi / lo) < 0.5, "the same loudness at its peak at every frequency (%.2f dB apart)", dB (hi / lo));
    CHECK (std::fabs (dB (hi) - dB (kPeakGain)) < 0.5, "peak gain %.2f dB", dB (hi));
    std::printf ("filter: edges within %.2f dB of the schematic's, peak level within %.2f dB from 32 Hz to 8 kHz\n", worstQ, dB (hi / lo));

    // Noise keeps its level when Sharpness changes.
    double least = 1.0e9, most = -1.0e9;
    for (float s : { 0.2f, 0.5f, 0.8f, 1.0f })
    {
        auto p = plain(); p.sharpness = s; p.path[0].freq = freqKnobFor (1000.0f);
        const auto o = once (p, 48000.0, noise (48000.0, 6.0, 0.05f, 3));
        const double l = dB (rms (o.l, 24000)); least = std::min (least, l); most = std::max (most, l);
    }
    CHECK (most - least < 1.0, "Sharpness changes the width, not the level of noise (%.2f dB apart)", most - least);
}

// ------------------------------------------------------------------------------------------ 3. delay times

// The delay time measured from a burst: where the repeats line up with one another.
static double measureDelay (const V& v, double sr, double expected)
{
    const long d0 = (long) std::lround (expected * sr);
    double best = -1.0; long at = 0;
    auto score = [&] (long d) { double s = 0.0; for (std::size_t i = 0; i + (std::size_t) d < v.size(); ++i) s += (double) v[i] * v[i + (std::size_t) d]; return s; };
    const long span = std::max<long> (12, (long) (0.004 * sr));
    for (long d = d0 - span; d <= d0 + span; ++d) { const double s = score (d); if (s > best) { best = s; at = d; } }
    const double a = score (at - 1), c = score (at + 1);
    return ((double) at + 0.5 * (a - c) / (a - 2.0 * best + c)) / sr;
}

static void testDelay()
{
    double worst = 0.0;
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (double t : { 0.030, 0.1234567, 0.375, 1.3 })
        {
            if (sr > 100000.0 && t > 1.0) continue;
            auto p = plain();
            p.path[0].delay = delayKnobFor (t); p.path[0].feedback = 0.6f; p.path[0].freq = freqKnobFor (3000.0f);
            V in ((std::size_t) (sr * (2.2 * t + 0.02)), 0.0f);
            for (int i = 0; i < 8; ++i) in[(std::size_t) (100 + i)] = i % 2 ? -0.2f : 0.2f;
            const auto o = once (p, sr, in);
            worst = std::max (worst, std::fabs (measureDelay (o.l, sr, t) - t) * sr);
        }
    CHECK (worst < 0.1, "delay times are exact (worst %.3f samples off)", worst);
    std::printf ("delay times: 30 ms to 1.3 s at 44.1 to 192 kHz, worst %.3f samples off\n", worst);

    worst = 0.0;
    for (double bpm : { 71.3, 97.0, 120.0, 174.0 })
        for (int note : { 5, 7, 8 })
        {
            auto p = plain();
            p.path[0].sync = true; p.path[0].delay = noteKnob (note); p.path[0].feedback = 0.6f; p.path[0].freq = freqKnobFor (3000.0f);
            const double t = kNoteBeats[note] * 60.0 / bpm;
            Engine e; e.setTransport (bpm, true, 0.0); e.setParams (p); e.prepare (48000.0);
            V in ((std::size_t) (48000.0 * (2.2 * t + 0.02)), 0.0f);
            in[100] = 0.3f; in[101] = -0.3f;
            const auto o = run (e, in, in);
            worst = std::max (worst, std::fabs (measureDelay (o.l, 48000.0, t) - t) * 48000.0);
        }
    CHECK (worst < 0.1, "synced delays follow the tempo exactly at 71.3 to 174 bpm (worst %.3f samples off)", worst);

    // The first repeat arrives one delay after the dry sound.
    {
        auto p = plain(); p.mix = 0.5f; p.path[0].delay = delayKnobFor (0.1); p.path[0].freq = freqKnobFor (8000.0f); p.sharpness = 0.0f;
        V in (12000, 0.0f); in[1000] = 0.5f;
        const auto o = once (p, 48000.0, in);
        std::size_t dry = 0, wet = 6000;
        for (std::size_t i = 0; i < 4000; ++i) if (std::fabs (o.l[i]) > std::fabs (o.l[dry])) dry = i;
        for (std::size_t i = 5000; i < 7500; ++i) if (std::fabs (o.l[i]) > std::fabs (o.l[wet])) wet = i;
        CHECK (std::labs ((long) wet - (long) dry - 4800) <= 2, "the first repeat comes 100 ms after the dry sound (%ld samples)", (long) wet - (long) dry);
    }

    // A changing delay bends the pitch, up when it gets shorter and down when it gets longer, and never clicks.
    {
        auto p = plain(); p.lag = 0.6f; p.path[0].freq = freqKnobFor (200.0f); p.sharpness = 0.2f; p.path[0].delay = delayKnobFor (0.4);
        Engine e; e.setParams (p); e.prepare (48000.0);
        const V in = sine (48000.0, 6.0, 200.0, 0.2f);
        const auto o = run (e, in, in, 64, [&] (long i) { p.path[0].delay = delayKnobFor (i < 96000 ? 0.4 : (i < 192000 ? 0.3 : 0.5)); e.setParams (p); });
        auto crossings = [&] (std::size_t a, std::size_t b) { int n = 0; for (std::size_t i = a + 1; i < b; ++i) if (o.l[i - 1] < 0.0f && o.l[i] >= 0.0f) ++n; return (double) n / ((double) (b - a) / 48000.0); };
        const double still = crossings (48000, 96000), shorter = crossings (96000, 105600), longer = crossings (192000, 211200);
        CHECK (std::fabs (still - 200.0) < 3.0 && shorter > 215.0 && longer < 190.0, "pitch while the delay stands still, shortens, lengthens: %.0f, %.0f, %.0f Hz", still, shorter, longer);
        CHECK (highest (o.l, 48000.0, 5000.0, 24000) < 0.004, "no clicks while the delay time moves (%.5f)", highest (o.l, 48000.0, 5000.0, 24000));
    }
}

// ------------------------------------------------------------------------------------------ 4. feedback and safety

static void testFeedback()
{
    // Each repeat is as loud as F/back says, into the delay and into the filter.
    for (int into : { IntoDelay, IntoFilter })
    {
        auto p = plain(); p.feedbackInto = into; p.path[0].delay = delayKnobFor (0.25); p.path[0].feedback = 0.5f; p.path[0].freq = freqKnobFor (1000.0f);
        V in (72000, 0.0f);
        for (int i = 0; i < 9600; ++i) in[(std::size_t) i] = 0.1f * (float) std::sin (2.0 * kPi * 1000.0 * i / 48000.0);
        const auto o = once (p, 48000.0, in);
        // (0.25 s delay, 0.2 s burst: the steady middle of each repeat)
        const double a = rms (o.l, 15600, 19200), b = rms (o.l, 27600, 31200), c = rms (o.l, 39600, 43200);
        CHECK (std::fabs (b / a - 0.5) < 0.05 && std::fabs (c / b - 0.5) < 0.06, "F/back 50%% into the %s: each repeat half as loud (%.3f, %.3f)", into == IntoDelay ? "delay" : "filter", b / a, c / b);
    }
    // Into the filter, every repeat gets narrower; into the delay it keeps its tone.
    {
        double drop[2];
        for (int into : { IntoDelay, IntoFilter })
        {
            auto p = plain(); p.feedbackInto = into; p.path[0].delay = delayKnobFor (0.25); p.path[0].feedback = 0.9f; p.path[0].freq = freqKnobFor (1000.0f);
            V in (72000, 0.0f);
            for (int i = 0; i < 9600; ++i) in[(std::size_t) i] = 0.05f * (float) (std::sin (2.0 * kPi * 1000.0 * i / 48000.0) + std::sin (2.0 * kPi * 1500.0 * i / 48000.0));
            const auto o = once (p, 48000.0, in);
            auto ratio = [&] (std::size_t from) { return dB (amplitudeAt (o.l, from, from + 4800, 1500.0, 48000.0) / amplitudeAt (o.l, from, from + 4800, 1000.0, 48000.0)); };
            drop[into] = ratio (13200) - ratio (37200);
        }
        CHECK (std::fabs (drop[IntoDelay]) < 1.0 && drop[IntoFilter] > 12.0, "two repeats later the off-centre tone has dropped %.1f dB (delay), %.1f dB (filter)", drop[IntoDelay], drop[IntoFilter]);
    }
    // Endless is endless: still there after a minute.
    {
        auto p = plain(); p.path[0].feedback = 1.0f; p.path[0].delay = delayKnobFor (0.5); p.path[0].freq = freqKnobFor (500.0f);
        V in (48000 * 60, 0.0f);
        for (int i = 0; i < 19200; ++i) in[(std::size_t) i] = 0.1f * (float) std::sin (2.0 * kPi * 500.0 * i / 48000.0);
        const auto o = once (p, 48000.0, in);
        const double early = dB (rms (o.l, 48000, 96000)), late = dB (rms (o.l, 48000 * 58, 48000 * 59));
        CHECK (std::fabs (late - early) < 1.0, "F/back at full: a minute later the repeats are as loud (%.2f dB)", late - early);
    }
    // Five minutes of loud noise with everything at full: always below full scale, never stuck, never broken numbers.
    for (int into : { IntoDelay, IntoFilter })
        for (int mode : { ModeNormal, ModeBroken })
        {
            Params p; p.mix = 0.7f; p.out = 1.0f; p.damage = 1.0f; p.sharpness = 1.0f; p.feedbackInto = into; p.quality = 0;
            for (auto& x : p.path) { x.feedback = 1.0f; x.level = 1.0f; x.mode = mode; x.freqMove = 1.0f; x.delaySource = MoveLfo2; x.delayMove = 1.0f; }
            Engine e; e.setParams (p); e.prepare (48000.0);
            double mx = 0.0; std::mt19937 g (5); std::uniform_real_distribution<float> u (-1.0f, 1.0f);
            for (int s = 0; s < 300; ++s)
            {
                V in (48000); for (auto& x : in) x = u (g);
                mx = std::max (mx, peakOf (run (e, in, in)));
            }
            CHECK (mx < 1.0, "five minutes of full-scale noise, everything at full, %s, into the %s: peak %.3f of full scale", mode ? "Broken" : "Normal", into ? "filter" : "delay", mx);
            std::printf ("safety: 5 min of full-scale noise, all at full, %s, into the %s: peak %.3f\n", mode ? "Broken" : "Normal", into ? "filter" : "delay", mx);
        }
}

// ------------------------------------------------------------------------------------------ 5. the broken chip

static void testChip()
{
    const double sr = 48000.0;
    // With Damage at 0 the chip still works as a delay, and gets grainier as the delay gets longer.
    double grain[4]; int n = 0;
    for (double t : { 0.05, 0.3, 0.8, 2.0 })
    {
        auto p = plain(); p.path[0].delay = delayKnobFor (t); p.path[0].freq = freqKnobFor (500.0f);
        V in = sine (sr, t + 1.5, 500.0, 0.2f);
        const auto clean = once (p, sr, in);
        p.path[0].mode = ModeBroken;
        const auto chip = once (p, sr, in);
        const auto from = (std::size_t) ((t + 0.4) * sr);
        // whatever is not the tone itself
        const double tone = amplitudeAt (chip.l, from, chip.l.size(), 500.0, sr), all = rms (chip.l, from);
        const double best = 10.0 * std::log10 (std::max (1.0e-9, all * all / (0.5 * tone * tone) - 1.0));
        const double lvl = dB (rms (chip.l, from) / rms (clean.l, from));
        CHECK (std::fabs (lvl) < 2.5, "Broken, Damage 0, %.2f s: as loud as Normal (%.2f dB)", t, lvl);
        grain[n++] = best;
    }
    CHECK (grain[0] < -20.0 && grain[1] < -20.0 && grain[2] < -20.0 && grain[3] > -20.0 && grain[3] > std::max (std::max (grain[0], grain[1]), grain[2]) + 4.0,
           "the chip is clean enough up to 0.8 s and clearly rough at 2 s: %.1f, %.1f, %.1f, %.1f dB at 50 ms, 0.3, 0.8, 2 s", grain[0], grain[1], grain[2], grain[3]);
    std::printf ("chip: grain at 50 ms, 0.3 s, 0.8 s, 2 s: %.1f, %.1f, %.1f, %.1f dB below the sound\n", grain[0], grain[1], grain[2], grain[3]);

    // The delay time of the chip is right.
    {
        auto p = plain(); p.path[0].mode = ModeBroken; p.path[0].delay = delayKnobFor (0.4); p.path[0].feedback = 0.7f; p.path[0].freq = freqKnobFor (2000.0f);
        V in (48000, 0.0f); for (int i = 0; i < 480; ++i) in[(std::size_t) i] = 0.3f * (float) std::sin (2.0 * kPi * 2000.0 * i / sr);
        const auto o = once (p, sr, in);
        const double got = measureDelay (o.l, sr, 0.4);
        CHECK (std::fabs (got - 0.4) < 0.0005, "Broken: 400 ms is 400 ms (%.2f)", got * 1000.0);
    }

    // Nothing in: next to nothing out, even broken.
    for (float dmg : { 0.0f, 0.35f, 1.0f })
    {
        auto p = plain(); p.damage = dmg; for (auto& x : p.path) { x.on = true; x.mode = ModeBroken; x.delay = delayKnobFor (0.9); }
        const auto o = once (p, sr, V (48000 * 6, 0.0f));
        CHECK (dB (rms (o.l, 96000)) < (dmg < 0.1f ? -55.0 : (dmg < 0.5f ? -50.0 : -36.0)), "Broken with silence in, Damage %.0f%%: %.1f dB", dmg * 100.0f, dB (rms (o.l, 96000)));
    }

    // Damage: more and more goes wrong, and it always recovers.
    double wrong[5]; std::uint64_t events[5]; double longest = 0.0; int k = 0;
    for (float dmg : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        auto p = plain(); p.path[0].delay = delayKnobFor (0.6); p.path[0].freq = freqKnobFor (500.0f); p.damage = dmg;
        const V in = sine (sr, 60.0, 500.0, 0.2f);
        const auto clean = once (p, sr, in);
        p.path[0].mode = ModeBroken;
        Engine e; e.setParams (p); e.prepare (sr);
        const auto o = run (e, in, in);
        events[k] = e.troubles (0);
        // how often a 20 ms window is far from the steady tone
        int odd = 0, all = 0; double quiet = 0.0;
        for (std::size_t i = 48000; i + 960 < o.l.size(); i += 960)
        {
            const double a = amplitudeAt (o.l, i, i + 960, 500.0, sr), whole = rms (o.l, i, i + 960) * 1.41421356, ref = amplitudeAt (clean.l, i, i + 960, 500.0, sr);
            ++all; if (std::fabs (dB (a / ref)) > 1.5 || whole > 1.25 * a) ++odd;
            if (whole < 0.1 * ref) { quiet += 0.02; longest = std::max (longest, quiet); } else quiet = 0.0;
        }
        wrong[k++] = 100.0 * odd / all;
    }
    CHECK (events[0] == 0, "Damage 0: nothing goes wrong");
    CHECK (wrong[0] < 2.0 && wrong[1] > wrong[0] + 1.0 && wrong[2] > wrong[1] && wrong[3] > wrong[2] && wrong[4] > wrong[3] && wrong[4] > 35.0,
           "Damage 0, 25, 50, 75, 100%%: %.0f, %.0f, %.0f, %.0f, %.0f%% of the time disturbed", wrong[0], wrong[1], wrong[2], wrong[3], wrong[4]);
    CHECK (events[1] > 5 && events[4] > events[2] && events[2] > events[1], "breakdowns in a minute: %d, %d, %d, %d", (int) events[1], (int) events[2], (int) events[3], (int) events[4]);
    CHECK (longest < 1.6, "it always recovers: the longest silence at any Damage is %.2f s", longest);
    std::printf ("damage 0, 25, 50, 75, 100%%: %.0f, %.0f, %.0f, %.0f, %.0f%% of the time disturbed; %d, %d, %d, %d breakdowns a minute; longest silence %.2f s\n",
                 wrong[0], wrong[1], wrong[2], wrong[3], wrong[4], (int) events[1], (int) events[2], (int) events[3], (int) events[4], longest);

    // Switching Normal and Broken while the sound runs: a crossfade, no silence in between.
    {
        auto p = plain(); p.path[0].delay = delayKnobFor (1.0); p.path[0].freq = freqKnobFor (150.0f);
        Engine e; e.setParams (p); e.prepare (sr);
        const V in = sine (sr, 5.0, 150.0, 0.2f);
        const auto o = run (e, in, in, 480, [&] (long i) { p.path[0].mode = (i / 24000) % 2 ? ModeBroken : ModeNormal; e.setParams (p); });
        double least = 1.0e9;
        for (std::size_t i = 96000; i + 2400 < o.l.size(); i += 1200) least = std::min (least, rms (o.l, i, i + 2400));
        CHECK (dB (least / rms (o.l, 96000)) > -4.0, "switching Normal / Broken leaves no gap (%.1f dB at the lowest)", dB (least / rms (o.l, 96000)));
    }
}

// ------------------------------------------------------------------------------------------ 6. routing

static void testRouting()
{
    const double sr = 48000.0;
    // Mix 0: the dry sound, untouched and lined up, at every Quality and rate
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int q = 0; q < 3; ++q)
        {
            Params p; p.mix = 0.0f; p.quality = q;
            Engine e; e.setParams (p); e.prepare (rate);
            const V l = sine (rate, 0.3, 440.0, 0.5f), r = sine (rate, 0.3, 300.0, 0.4f);
            const auto o = run (e, l, r);
            const auto late = (std::size_t) e.latencySamples();
            double worst = 0.0;
            for (std::size_t i = 4000; i < l.size(); ++i) worst = std::max (worst, (double) std::max (std::fabs (o.l[i] - l[i - late]), std::fabs (o.r[i] - r[i - late])));
            CHECK (worst < 0.0005, "Mix 0 is the dry sound at %.0f Hz, Quality %d, %d samples late (off by %.6f)", rate, q, (int) late, worst);
        }
    // Feed: Sum gives every path both sides; Split gives left, both, right
    for (int feed : { FeedSum, FeedSplit })
    {
        double got[3][2];
        for (int path = 0; path < 3; ++path)
            for (int side = 0; side < 2; ++side)
            {
                auto p = plain(); p.feed = feed;
                for (int k = 0; k < 3; ++k) p.path[k].on = k == path;
                Engine e; e.setParams (p); e.prepare (sr);
                const V t = sine (sr, 1.0, (double) freqHz (0.5f), 0.1f), z (t.size(), 0.0f);
                const auto o = run (e, side == 0 ? t : z, side == 0 ? z : t);
                got[path][side] = rms (o.l, 24000) / (0.1 / 1.41421356 * kPeakGain);
            }
        auto near = [] (double a, double b) { return std::fabs (a - b) < 0.03; };
        if (feed == FeedSum) CHECK (near (got[0][0], 0.5) && near (got[0][1], 0.5) && near (got[2][0], 0.5) && near (got[1][1], 0.5), "Sum: every path gets left + right");
        else CHECK (near (got[0][0], 1.0) && near (got[0][1], 0.0) && near (got[1][0], 0.5) && near (got[1][1], 0.5) && near (got[2][0], 0.0) && near (got[2][1], 1.0), "Split: left, both, right");
    }
    // Pan, Level, on / off
    {
        auto p = plain(); p.path[0].pan = -1.0f;
        const V t = sine (sr, 1.0, (double) freqHz (0.5f), 0.1f);
        auto o = once (p, sr, t);
        CHECK (rms (o.r, 24000) < 1.0e-4 && rms (o.l, 24000) > 0.1, "Pan left is left only");
        p.path[0].pan = 0.0f; const double mid = rms (once (p, sr, t).l, 24000);
        p.path[0].level = levelKnobFor (-6.0f); CHECK (std::fabs (dB (rms (once (p, sr, t).l, 24000) / mid) + 6.0) < 0.1, "Level -6 dB");
        p.path[0].on = false; CHECK (rms (once (p, sr, t).l, 0) < 1.0e-6, "a path that is off is silent");
    }
}

// ------------------------------------------------------------------------------------------ 7. movement

static void testMovement()
{
    const double sr = 48000.0;
    // LFO shapes, rate, spread
    for (int s = 0; s < kNumShapes; ++s)
    {
        double lo = 9.0, hi = -9.0;
        for (int i = 0; i < 40000; ++i) { const double v = Engine::lfoValue (s, i * 0.005, 0); lo = std::min (lo, v); hi = std::max (hi, v); }
        CHECK (lo >= -1.0 && hi <= 1.0 && lo < -0.9 && hi > 0.9, "LFO shape %d covers -1 to 1 (%.2f to %.2f)", s, lo, hi);
    }
    {
        // the filters of the three paths follow LFO 1, a third of a turn apart
        Params p = plain(); p.quality = 0;
        for (auto& x : p.path) { x.on = true; x.freqSource = MoveLfo1; x.freqMove = 0.5f; }
        p.lfoRate[0] = lfoKnobFor (1.0f); p.lfoSpread[0] = 1.0f; p.lfoShape[0] = ShapeSine; p.lfoSync[0] = false;
        Engine e; e.setParams (p); e.prepare (sr);
        V z (64, 0.0f), a (64), b (64); std::vector<double> f[3];
        for (int i = 0; i < 1500; ++i) { e.process (z.data(), z.data(), a.data(), b.data(), 64); for (int k = 0; k < 3; ++k) f[k].push_back (std::log2 (e.freqNow (k))); }
        double at[3] = {}, lo = 99.0, hi = 0.0;
        for (int k = 0; k < 3; ++k)
        {
            double re = 0.0, im = 0.0;
            for (std::size_t i = 0; i < f[k].size(); ++i) { const double w = 2.0 * kPi * (double) i * 64.0 / sr; re += f[k][i] * std::sin (w); im += f[k][i] * std::cos (w); }
            at[k] = std::atan2 (im, re) * 180.0 / kPi;
            for (double x : f[k]) { lo = std::min (lo, x); hi = std::max (hi, x); }
        }
        auto apart = [] (double x) { while (x < 0.0) x += 360.0; while (x >= 360.0) x -= 360.0; return x; };
        CHECK (std::fabs (apart (at[0] - at[1]) - 120.0) < 3.0 && std::fabs (apart (at[1] - at[2]) - 120.0) < 3.0, "Spread 120 degrees: the paths are %.0f and %.0f apart", apart (at[0] - at[1]), apart (at[1] - at[2]));
        CHECK (std::fabs ((hi - lo) - 4.0) < 0.3, "Move 50%% swings Freq by 2 octaves each way (%.2f in all)", hi - lo);
    }
    {
        // a synced LFO follows the song: the same bar always gives the same value, also from a different start
        auto valueAt = [&] (double startPpq, double wantPpq)
        {
            Params p = plain(); p.lfoShape[0] = ShapeRandomSmooth; p.lfoSync[0] = true; p.lfoRate[0] = divisionKnob (3);
            Engine e; e.setParams (p); e.prepare (sr);
            V z (256, 0.0f), a (256), b (256); double ppq = startPpq;
            while (ppq < wantPpq) { e.setTransport (120.0, true, ppq); e.process (z.data(), z.data(), a.data(), b.data(), 256); ppq += 256.0 / sr * 2.0; }
            return (double) e.lfoNow (0);
        };
        const double a = valueAt (0.0, 33.0), b = valueAt (28.0, 33.0);
        CHECK (std::fabs (a - b) < 0.03, "a synced random LFO gives the same at the same place in the song (%.3f, %.3f)", a, b);
    }
    {
        // Follower: loud opens the filter; Lag: quick up, slow down
        Params p = plain(); p.path[0].freqSource = MoveFollow; p.path[0].freqMove = 0.5f; p.path[0].freq = freqKnobFor (200.0f); p.followSpeed = 0.0f; p.lag = 0.5f; p.quality = 0;
        Engine e; e.setParams (p); e.prepare (sr);
        V in (96000, 0.0f); for (int i = 24000; i < 60000; ++i) in[(std::size_t) i] = 0.9f * (float) std::sin (2.0 * kPi * 300.0 * i / sr);
        std::vector<double> f; V a (48), b (48);
        for (std::size_t i = 0; i + 48 <= in.size(); i += 48) { e.process (in.data() + i, in.data() + i, a.data(), b.data(), 48); f.push_back (std::log2 (e.freqNow (0))); }
        const double low = f[480], high = f[1240];
        int up = 0, down = 0;
        for (int i = 500; i < 1250 && f[(std::size_t) i] < low + 0.63 * (high - low); ++i) ++up;
        for (int i = 1250; i < 1999 && f[(std::size_t) i] > high - 0.63 * (high - low); ++i) ++down;
        CHECK (high - low > 1.5, "Follower: a loud sound opens the filter by %.1f octaves", high - low);
        CHECK (up < 60 && down > 90 && down < 170, "Lag at 12:00: up in %d ms, down in %d ms", up, down);
        std::printf ("lag at 12:00: %d ms up, %d ms down\n", up, down);
    }
}

// ------------------------------------------------------------------------------------------ 8. smoothness, automation, rates

static void testSmooth()
{
    const double sr = 48000.0;
    // Every switch and knob thrown while a low tone plays, Normal: no clicks. (Delay time is tested above.)
    auto base = [] { auto p = plain(); p.mix = 0.5f; p.lag = 0.3f; p.sharpness = 0.2f; for (auto& x : p.path) { x.on = true; x.freq = freqKnobFor (110.0f); x.feedback = 0.4f; x.level = levelKnobFor (-9.0f); } return p; };
    const V in = sine (sr, 6.0, 110.0, 0.15f);
    struct Move { const char* name; std::function<void (Params&, bool)> fn; };
    const std::vector<Move> moves = {
        { "path on / off", [] (Params& p, bool b) { p.path[1].on = b; } },
        { "Freq", [] (Params& p, bool b) { p.path[0].freq = freqKnobFor (b ? 80.0f : 160.0f); } },
        { "Freq source", [] (Params& p, bool b) { p.path[0].freqMove = 0.2f; p.path[0].freqSource = b ? MoveLfo1 : MoveOff; } },
        { "F/back", [] (Params& p, bool b) { p.path[0].feedback = b ? 0.9f : 0.0f; } },
        { "F/back into", [] (Params& p, bool b) { p.feedbackInto = b ? IntoFilter : IntoDelay; } },
        { "Level", [] (Params& p, bool b) { p.path[0].level = b ? 0.0f : 0.6f; } },
        { "Pan", [] (Params& p, bool b) { p.path[0].pan = b ? -1.0f : 1.0f; } },
        { "Feed", [] (Params& p, bool b) { p.feed = b ? FeedSplit : FeedSum; } },
        { "Sharpness", [] (Params& p, bool b) { p.sharpness = b ? 0.1f : 0.6f; } },
        { "Mix", [] (Params& p, bool b) { p.mix = b ? 0.0f : 1.0f; } },
        { "Out", [] (Params& p, bool b) { p.out = b ? 0.2f : kLevelUnity; } },
        { "Quality", [] (Params& p, bool b) { p.quality = b ? 0 : 2; } },
    };
    for (const auto& m : moves)
    {
        auto p = base();
        Engine e; e.setParams (p); e.prepare (sr);
        const auto o = run (e, in, in, 256, [&] (long i) { m.fn (p, (i / 12032) % 2 != 0); e.setParams (p); });
        const double c = highest (o.l, sr, 6000.0, 12000);
        CHECK (c < 0.0015, "%s thrown back and forth: no clicks (%.5f)", m.name, c);
    }
    // The same sound whatever the block size
    {
        Params p; const V n = noise (sr, 3.0, 0.3f, 9);
        const auto a = once (p, sr, n, 512), b = once (p, sr, n, 37), c = once (p, sr, n, 1);
        double worst = 0.0;
        for (std::size_t i = 0; i < n.size(); ++i) worst = std::max (worst, (double) std::max (std::fabs (a.l[i] - b.l[i]), std::fabs (a.r[i] - c.r[i])));
        CHECK (worst < 1.0e-6, "the same sound at block sizes 512, 37 and 1 (off by %.7f)", worst);
    }
    // Everything automated at random, every rate
    for (double rate : { 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        std::mt19937 g ((unsigned) rate); std::uniform_real_distribution<float> u (0.0f, 1.0f);
        Params p; Engine e; e.setParams (p); e.prepare (rate);
        const auto o = run (e, noise (rate, 12.0, 0.9f, 4), noise (rate, 12.0, 0.9f, 5), 200, [&] (long)
        {
            auto pick = [&] (int n) { return std::min (n - 1, (int) (u (g) * (float) n)); };
            auto& x = p.path[pick (3)];
            switch (pick (22))
            {
                case 0: x.on = u (g) > 0.3f; break;       case 1: x.freq = u (g); break;            case 2: x.freqSource = pick (4); break;
                case 3: x.freqMove = 2.0f * u (g) - 1.0f; break; case 4: x.delay = u (g); break;    case 5: x.delaySource = pick (4); break;
                case 6: x.delayMove = 2.0f * u (g) - 1.0f; break; case 7: x.sync = u (g) > 0.5f; break; case 8: x.mode = pick (2); break;
                case 9: x.feedback = u (g); break;        case 10: x.level = u (g); break;          case 11: x.pan = 2.0f * u (g) - 1.0f; break;
                case 12: p.feed = pick (2); break;        case 13: p.sharpness = u (g); break;      case 14: p.lag = u (g); break;
                case 15: p.damage = u (g); break;         case 16: p.feedbackInto = pick (2); break; case 17: p.lfoRate[pick (2)] = u (g); break;
                case 18: p.lfoShape[pick (2)] = pick (kNumShapes); break; case 19: p.mix = u (g); break;
                case 20: if (u (g) < 0.1f) p.quality = pick (3); break;
                default: p.lfoSpread[pick (2)] = u (g); e.setTransport (40.0 + 200.0 * u (g), u (g) > 0.3f, 500.0 * u (g)); break;
            }
            e.setParams (p);
        });
        const double m = peakOf (o);
        CHECK (m < 1.0 && rms (o.l) > 0.001, "random automation of everything at %.0f Hz: alive and below full scale (%.3f)", rate, m);
    }
    // Bad numbers in the song position, an empty block, a mono track
    {
        Params p; Engine e; e.setParams (p); e.prepare (sr);
        V a (512, 0.1f), l (512), r (512);
        e.setTransport (0.0, true, -4.0); e.process (a.data(), nullptr, l.data(), r.data(), 512);
        e.setTransport (120.0, true, -1.0e9); e.process (nullptr, nullptr, l.data(), r.data(), 512); e.process (a.data(), a.data(), l.data(), r.data(), 0);
        CHECK (std::isfinite (l[511]) && std::isfinite (r[511]), "odd input from the host is harmless");
    }
    // Everything put away: silence in ends in silence
    {
        Params p; for (auto& x : p.path) x.feedback = 0.4f;
        V n (48000 * 25, 0.0f); const V b = noise (sr, 1.0, 0.5f, 6); std::copy (b.begin(), b.end(), n.begin());
        const auto o = once (p, sr, n);
        CHECK (dB (rms (o.l, 48000 * 24)) < -55.0, "20 s after the sound stops it is quiet (%.1f dB)", dB (rms (o.l, 48000 * 24)));
    }
}

// ------------------------------------------------------------------------------------------ 9. first load, presets

static void testFirstLoad()
{
    const double sr = 48000.0;
    V in = material (1, sr, 6.0); std::fill (in.begin() + 48000 * 4, in.end(), 0.0f);
    const auto o = once (Params(), sr, in);
    const double dry = rms (in, 48000, 48000 * 4), tail = rms (o.l, (std::size_t) (48000 * 4.1), (std::size_t) (48000 * 4.6));
    double side = 0.0; for (std::size_t i = 48000; i < 48000 * 4; ++i) side += std::fabs (o.l[i] - o.r[i]);
    CHECK (dB (tail / dry) > -22.0, "first load on drums: after they stop, the echoes are clearly there (%.1f dB against the drums)", dB (tail / dry));
    CHECK (side / (48000.0 * 3) > 0.003, "first load on a mono sound: a stereo result");
    double change = 0.0; { double e = 0.0; const auto lat = (std::size_t) 60; for (std::size_t i = 48000; i < 48000 * 4; ++i) { const double d = o.l[i] - in[i - lat]; e += d * d; } change = std::sqrt (e / (48000.0 * 3)); }
    CHECK (dB (change / dry) > -12.0, "first load: obviously different from the dry sound (%.1f dB)", dB (change / dry));
    std::printf ("first load: echoes %.1f dB against the drums half a second after they stop\n", dB (tail / dry));
}

static double presetLevel (const Params& p)
{
    double sum = 0.0;
    for (int m = 0; m < 3; ++m)
    {
        const V in = material (m, 48000.0, 16.0);
        const auto o = once (p, 48000.0, in);
        const double a = rms (o.l, 48000 * 4), b = rms (o.r, 48000 * 4);
        sum += dB (std::sqrt (0.5 * (a * a + b * b)) / rms (in, 48000 * 4));
    }
    return sum / 3.0;
}

static void testPresets (bool match)
{
    Params keep; keep.quality = 2;
    for (int i = 0; i < presets::kNumPresets; ++i)
    {
        auto p = presets::presetParams (i, keep);
        CHECK (p.quality == 2, "%s keeps Quality", presets::kInfo[i].name);
        p.quality = 0;
        if (match)
        {
            float out = 0.0f;
            for (int k = 0; k < 4; ++k) { p.out = levelKnobFor (out); out -= (float) presetLevel (p); }
            std::printf ("%-20s %.1f\n", presets::kInfo[i].name, out);
            continue;
        }
        const double l = presetLevel (p);
        if (i > 0) CHECK (std::fabs (l) < 1.0, "%s: level matched (%.2f dB)", presets::kInfo[i].name, l);
        else       CHECK (l > 0.0 && l < 4.0, "Init: %.2f dB", l);
        const auto o = once (p, 48000.0, noise (48000.0, 6.0, 0.9f, 8));
        CHECK (peakOf (o) < 1.0, "%s with loud noise: %.3f", presets::kInfo[i].name, peakOf (o));
    }
}

// ------------------------------------------------------------------------------------------ 10. CPU, memory

static void testCpu()
{
    Params p;
    for (auto& x : p.path) { x.mode = ModeBroken; x.feedback = 0.9f; x.freqSource = MoveLfo1; x.freqMove = 1.0f; x.delaySource = MoveLfo2; x.delayMove = 1.0f; }
    p.damage = 1.0f; p.lfoShape[0] = p.lfoShape[1] = ShapeRandomSmooth; p.lfoSync[1] = false; p.lfoRate[1] = 0.8f;
    double pct[3], high = 0.0;
    auto measure = [&] (double sr, int q)
    {
        p.quality = q;
        Engine e; e.setParams (p); e.prepare (sr);
        const V in = noise (sr, 1.0, 0.5f, 2); V l (512), r (512);
        for (int s = 0; s < 2; ++s) for (std::size_t i = 0; i + 512 <= in.size(); i += 512) e.process (in.data() + i, in.data() + i, l.data(), r.data(), 512);
        double best = 1.0e9;
        for (int t = 0; t < 5; ++t)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (std::size_t i = 0; i + 512 <= in.size(); i += 512) e.process (in.data() + i, in.data() + i, l.data(), r.data(), 512);
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
        }
        return 100.0 * best;
    };
    for (int q = 0; q < 3; ++q) pct[q] = measure (48000.0, q);
    high = measure (192000.0, 1);
    for (auto& x : p.path) x.mode = ModeNormal;
    const double normal = measure (48000.0, 1);
    std::printf ("CPU: worst case (three broken paths, everything moving), %% of one core at 48 kHz: 2x %.2f, 4x %.2f, 8x %.2f (limits 8, 12, 24); Normal at 4x %.2f; 192 kHz at 4x %.2f\n",
                 pct[0], pct[1], pct[2], normal, high);
    CHECK (pct[0] < 8.0 && pct[1] < 12.0 && pct[2] < 24.0, "CPU limits (2x under 8%%, 4x under 12%%, 8x under 24%%): %.2f, %.2f, %.2f", pct[0], pct[1], pct[2]);
    Engine e; e.prepare (48000.0);
    std::printf ("memory: %.0f MB at 48 kHz\n", (double) e.memoryBytes() / 1048576.0);
    CHECK (e.memoryBytes() < 40u << 20, "memory");
}

int main (int argc, char** argv)
{
    if (argc > 1 && std::string (argv[1]) == "--match") { testPresets (true); return 0; }
    testCurves();
    testFilter();
    testDelay();
    testFeedback();
    testChip();
    testRouting();
    testMovement();
    testSmooth();
    testFirstLoad();
    testPresets (false);
    testCpu();
    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
