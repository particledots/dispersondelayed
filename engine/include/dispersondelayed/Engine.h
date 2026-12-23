// Disperson Delayed engine: three band-pass filters side by side, each into its own delay. Plain C++17, no plugin code.
// Inspired by the Nonlinearcircuits Dispersion Delay (not a copy, not affiliated).
//
//   track ─► Feed ─┬─► filter 1 ─►(+)─► limiter ─► delay 1 ─┬─► Level ─► Pan ─┐
//                  │              ▲──────── F/back ◄────────┘                 │
//                  ├─► path 2 (the same)                                      ├─► Mix ─► Out ─► limiter ─► out
//                  └─► path 3 (the same)                                      │
//   track ────────────────────────────── dry ─────────────────────────────────┘
//
// From the module's schematic: the filter (Q 5 and the same peak gain at every frequency), feedback joining after the
// filter, the dry sound not in the module's mix, each path its own feedback. "Feedback into Filter" is an addition.
//
// Freq, Delay and everything that moves them (two LFOs, the input follower) pass a slow-light follower (Lag), as the module
// moves them with lamps and light sensors. Everything runs at 2x, 4x (default) or 8x the project's sample rate (Quality;
// halved at 88.2 / 96 kHz, quartered at 176.4 / 192 kHz) and comes back down through a steep filter.

#pragma once

#include "Params.h"
#include "Parts.h"
#include "Resampling.h"

#include <atomic>

namespace dd
{
    class Engine
    {
    public:
        static constexpr int kMaxFactor = 8, kNumQualities = 3, kMemoryBars = 80;
        static int factorFor (int quality, double sampleRate)
        {
            const int base = quality <= 0 ? 2 : (quality >= 2 ? 8 : 4);
            const int div = sampleRate >= 176000.0 ? 4 : (sampleRate >= 88000.0 ? 2 : 1);
            return base / div < 1 ? 1 : base / div;
        }

        Engine();
        void prepare (double sampleRate);
        void reset();

        // Audio thread only.
        void setParams (const Params& p) { params = p; }
        void setTransport (double bpm, bool playing, double ppq);         // ppq < 0: not known
        // inR may be nullptr (a mono track). Never writes to the inputs.
        void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples);

        int latencySamples() const { return latencyAll; }                 // the same at every Quality
        std::size_t memoryBytes() const;

        // For the panel (any thread).
        float freqNow (int p) const     { return shownHz[p].load (std::memory_order_relaxed); }
        float delayNow (int p) const    { return shownDelay[p].load (std::memory_order_relaxed); }     // seconds
        float pathPeak (int p) const    { return shownPeak[p].load (std::memory_order_relaxed); }
        bool pathInTrouble (int p) const { return shownTrouble[p].load (std::memory_order_relaxed); }
        float inPeak (int s) const      { return shownIn[s].load (std::memory_order_relaxed); }
        float outPeak (int s) const     { return shownOut[s].load (std::memory_order_relaxed); }
        float lfoNow (int k) const      { return shownLfo[k].load (std::memory_order_relaxed); }        // path 1's, -1 .. 1
        float followNow() const         { return shownFollow.load (std::memory_order_relaxed); }        // 0 .. 1
        // What is in the delay right now: bar 0 went in last, bar kMemoryBars - 1 is about to come out.
        float memoryBar (int p, int bar) const;
        // For tests.
        std::uint64_t troubles (int p) const { return paths[p].chip.troubles(); }

        static float lfoValue (int shape, double phase, int lfo);          // -1 .. 1; phase counts whole cycles

    private:
        struct Ramp                                                       // a straight move to a target: no switch clicks
        {
            float v = 0.0f;
            void to (float target, float step) { v = v < target ? std::min (target, v + step) : std::max (target, v - step); }
        };
        struct Path
        {
            BandPass filter;
            SlowLight light[2];                                           // [0] Freq (log2 Hz), [1] Delay (-log2 seconds)
            ClockTime clock;
            CleanDelay clean;
            Chip chip;
            Ramp on, broken, intoFilter;
            float feedback = 0.0f, gainL = 0.0f, gainR = 0.0f, chipOut = 0.0f;
            float setLogF = -100.0f, setQ = -1.0f;
            float freqMove = 0.0f, delayMove = 0.0f;
            int source[2] = {}, sourceWas[2] = {};
            float sourceMix[2] = { 1.0f, 1.0f };
            double delay = 0.3;
            bool asleep = false;
        };

        void setQuality (int q);
        void clearPath (int p);
        float sourceValue (int source, int path) const;
        float moveOf (Path& P, int which, int wanted, int path);
        void aim (int p, float& logF, float& logD) const;                 // where Freq and Delay are heading
        void move (const float* baseF, const float* baseD, const double* lfoInc);

        Params params;
        double sr = 48000.0, overRate = 192000.0;
        int fac = 4, latencyAll = 0;
        Path paths[kNumPaths];

        double lfoPhase[2] = {};                                          // whole cycles since the start (or the song's start)
        float lfoOut[2][kNumPaths] = {};
        double bpm = 120.0, ppqNow = -1.0;
        bool playing = false, transportNew = false;
        float follow = 0.0f, followOut = 0.0f;

        float split = 0.0f, mixDry = 1.0f, mixWet = 1.0f, outGain = 1.0f, sharp = 5.0f, damage = 0.0f;
        float knob = 0.01f, step20 = 0.001f;
        // The movers, the slow lights and what follows from them are worked out about 12,000 times a second.
        int every = 4, untilMove = 0;
        float knobSlow = 0.04f, step20Slow = 0.004f, sharpLog = 2.32f;

        Upsampler up[kNumQualities][2];
        Decimator dec[kNumQualities][2];
        int qActive = 1, qPhase = 0;
        float qGain = 1.0f, qStep = 0.01f;
        int extraDelay[kNumQualities] = {};
        static constexpr int kLate = 64;
        float late[2][kLate] = {};
        int latePos = 0;

        std::atomic<float> shownHz[kNumPaths], shownDelay[kNumPaths], shownPeak[kNumPaths], shownIn[2], shownOut[2], shownLfo[2], shownFollow;
        std::atomic<bool> shownTrouble[kNumPaths];
        static constexpr int kBarRing = 256;
        std::atomic<float> bars[kNumPaths][kBarRing];
        std::atomic<std::int64_t> barHead[kNumPaths];
        double barPhase[kNumPaths] = {};
        float barPeak[kNumPaths] = {};
    };
} // namespace dd
