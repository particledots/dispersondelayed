// Disperson Delayed engine: the factory presets (Logic's preset menu and the panel's). Header only, plain C++17.
//
// A preset starts from the first-load settings and changes what it needs. It never changes Quality (nor Zoom).
//
// Level matching: each preset's Out is set so that it comes out as loud as the test material goes in, within 1 dB,
// averaged over pink noise, a drum loop and a bass line (each at -18 dB RMS). The engine test measures this on every
// build ("--match" prints the Out that would match). Init keeps the first-load Out (0 dB).

#pragma once
#include "Params.h"

namespace dd
{
namespace presets
{
    struct Info
    {
        const char* name;          // Logic's preset menu, and the panel's list
        const char* shortName;     // the panel's menu pill
        const char* line;          // the panel's line about it
    };

    inline constexpr int kNumPresets = 13;
    inline constexpr Info kInfo[kNumPresets] = {
        { "Init",               "INIT",         "first-load settings" },
        { "The Module",         "THE MODULE",   "all broken, no dry sound" },
        { "Three Clean Echoes", "CLEAN ECHOES", "normal, on the beat" },
        { "Slow Light",         "SLOW LIGHT",   "filters drifting apart" },
        { "Dub Filter",         "DUB FILTER",   "repeats narrow down" },
        { "Follow the Hits",    "FOLLOW HITS",  "loud opens the filters" },
        { "Triplet Ladder",     "TRIP LADDER",  "1/8 T, 1/4 T, 1/2 T" },
        { "Endless Choir",      "ENDLESS",      "sharp, nearly endless" },
        { "Tape Seasick",       "SEASICK",      "delay times sway" },
        { "Bad Radio",          "BAD RADIO",    "narrow and grainy" },
        { "Stutter Box",        "STUTTER BOX",  "slips and repeats" },
        { "Zipper Rain",        "ZIPPER RAIN",  "random delay jumps" },
        { "Total Breakdown",    "BREAKDOWN",    "Damage at full" },
    };

    // Each preset's Out (dB), from level matching.
    inline constexpr float kOutDb[kNumPresets] = { 0.0f, 1.1f, -1.1f, -2.1f, -1.4f, -1.6f, -1.5f, -3.0f, -1.4f, 4.1f, -2.9f, -6.1f, -4.3f };

    inline Params presetParams (int index, const Params& keep)
    {
        Params p;
        auto& a = p.path[0]; auto& b = p.path[1]; auto& c = p.path[2];
        auto all = [&p] (auto fn) { for (auto& x : p.path) fn (x); };
        auto freqs = [&] (float f1, float f2, float f3) { a.freq = freqKnobFor (f1); b.freq = freqKnobFor (f2); c.freq = freqKnobFor (f3); };
        auto times = [&] (double t1, double t2, double t3)
        {
            all ([] (PathParams& x) { x.sync = false; });
            a.delay = delayKnobFor (t1); b.delay = delayKnobFor (t2); c.delay = delayKnobFor (t3);
        };
        auto notes = [&] (int n1, int n2, int n3)
        {
            all ([] (PathParams& x) { x.sync = true; });
            a.delay = noteKnob (n1); b.delay = noteKnob (n2); c.delay = noteKnob (n3);
        };
        auto freqMove = [&] (int source, float m1, float m2, float m3)
        {
            all ([source] (PathParams& x) { x.freqSource = source; });
            a.freqMove = m1; b.freqMove = m2; c.freqMove = m3;
        };
        auto delayMove = [&] (int source, float m1, float m2, float m3)
        {
            all ([source] (PathParams& x) { x.delaySource = source; });
            a.delayMove = m1; b.delayMove = m2; c.delayMove = m3;
        };
        auto mode = [&] (int m) { all ([m] (PathParams& x) { x.mode = m; }); };
        auto back = [&] (float f1, float f2, float f3) { a.feedback = f1; b.feedback = f2; c.feedback = f3; };
        auto lfo = [&p] (int k, float hz, int shape, float spread) { p.lfoRate[k] = lfoKnobFor (hz); p.lfoSync[k] = false; p.lfoShape[k] = shape; p.lfoSpread[k] = spread; };
        auto lfoNote = [&p] (int k, int division, int shape, float spread) { p.lfoRate[k] = divisionKnob (division); p.lfoSync[k] = true; p.lfoShape[k] = shape; p.lfoSpread[k] = spread; };
        const bool other = index > 0;
        if (other) all ([] (PathParams& x) { x.level = kLevelUnity; });

        switch (index)
        {
            case 1:     // The Module: every path broken, only the paths heard, one movement on all three filters
                mode (ModeBroken); p.mix = 1.0f; p.damage = 0.5f;
                freqs (220.0f, 900.0f, 3000.0f); times (0.18, 0.42, 0.85); back (0.55f, 0.55f, 0.55f);
                lfo (0, 0.15f, ShapeTriangle, 0.0f); freqMove (MoveLfo1, 0.35f, 0.35f, 0.35f);
                delayMove (MoveOff, 0.0f, 0.0f, 0.0f);
                a.pan = -0.4f; b.pan = 0.0f; c.pan = 0.4f;
                break;
            case 2:     // Three Clean Echoes
                mode (ModeNormal); p.sharpness = 0.2f; p.lag = 0.3f;
                freqs (300.0f, 1000.0f, 3500.0f); notes (5, 7, 8); back (0.40f, 0.45f, 0.40f);
                freqMove (MoveOff, 0.0f, 0.0f, 0.0f); delayMove (MoveOff, 0.0f, 0.0f, 0.0f);
                break;
            case 3:     // Slow Light
                mode (ModeNormal); p.lag = 0.75f; p.sharpness = 0.55f;
                freqs (400.0f, 800.0f, 1600.0f); times (0.25, 0.40, 0.65); back (0.65f, 0.65f, 0.65f);
                lfo (0, 0.06f, ShapeSine, 1.0f); freqMove (MoveLfo1, 0.55f, 0.55f, 0.55f);
                delayMove (MoveOff, 0.0f, 0.0f, 0.0f);
                break;
            case 4:     // Dub Filter
                mode (ModeNormal); p.feedbackInto = IntoFilter; p.sharpness = 0.25f;
                freqs (350.0f, 700.0f, 1800.0f); notes (7, 8, 5); back (0.82f, 0.75f, 0.70f);
                lfoNote (0, 1, ShapeSine, 1.0f); freqMove (MoveLfo1, 0.20f, 0.25f, 0.30f);
                delayMove (MoveOff, 0.0f, 0.0f, 0.0f);
                break;
            case 5:     // Follow the Hits
                mode (ModeNormal); c.mode = ModeBroken; p.lag = 0.35f; p.damage = 0.2f; p.followGain = 0.6f; p.followSpeed = 0.40f;
                freqs (90.0f, 180.0f, 400.0f); notes (2, 5, 8); back (0.45f, 0.50f, 0.50f);
                freqMove (MoveFollow, 0.85f, 0.85f, 0.85f); delayMove (MoveOff, 0.0f, 0.0f, 0.0f);
                break;
            case 6:     // Triplet Ladder
                mode (ModeNormal);
                freqs (250.0f, 750.0f, 2250.0f); notes (3, 6, 9); back (0.55f, 0.50f, 0.40f);
                lfoNote (0, 2, ShapeTriangle, 0.5f); freqMove (MoveLfo1, 0.20f, 0.20f, 0.20f); delayMove (MoveOff, 0.0f, 0.0f, 0.0f);
                break;
            case 7:     // Endless Choir
                mode (ModeNormal); p.sharpness = 0.85f; p.lag = 0.8f; p.mix = 0.6f;
                freqs (330.0f, 660.0f, 1320.0f); times (0.31, 0.47, 0.73); back (0.93f, 0.93f, 0.93f);
                lfo (0, 0.04f, ShapeRandomSmooth, 1.0f); freqMove (MoveLfo1, 0.25f, 0.25f, 0.25f);
                lfo (1, 0.20f, ShapeSine, 1.0f); delayMove (MoveLfo2, 0.01f, 0.01f, 0.01f);
                break;
            case 8:     // Tape Seasick
                mode (ModeNormal); p.lag = 0.6f; p.sharpness = 0.3f;
                freqs (300.0f, 900.0f, 2500.0f); times (0.16, 0.24, 0.36); back (0.55f, 0.55f, 0.55f);
                freqMove (MoveOff, 0.0f, 0.0f, 0.0f); lfo (1, 0.7f, ShapeRandomSmooth, 0.7f); delayMove (MoveLfo2, 0.25f, 0.25f, 0.25f);
                break;
            case 9:     // Bad Radio
                mode (ModeBroken); p.damage = 0.25f; p.sharpness = 0.65f; p.mix = 0.8f;
                freqs (600.0f, 1200.0f, 2400.0f); times (0.9, 1.3, 1.9); back (0.35f, 0.35f, 0.35f);
                lfo (0, 0.10f, ShapeRandomSmooth, 1.0f); freqMove (MoveLfo1, 0.30f, 0.30f, 0.30f); delayMove (MoveOff, 0.0f, 0.0f, 0.0f);
                break;
            case 10:    // Stutter Box
                mode (ModeBroken); p.damage = 0.70f; p.sharpness = 0.30f; p.lag = 0.2f;
                freqs (250.0f, 1000.0f, 4000.0f); notes (2, 5, 8); back (0.50f, 0.50f, 0.50f);
                freqMove (MoveOff, 0.0f, 0.0f, 0.0f); delayMove (MoveOff, 0.0f, 0.0f, 0.0f);
                break;
            case 11:    // Zipper Rain
                mode (ModeBroken); p.damage = 0.45f; p.lag = 0.15f;
                freqs (700.0f, 1800.0f, 5000.0f); notes (2, 3, 5); back (0.60f, 0.60f, 0.60f);
                lfoNote (1, 13, ShapeRandomSteps, 1.0f); delayMove (MoveLfo2, 0.80f, 0.80f, 0.80f);
                lfoNote (0, 10, ShapeRandomSteps, 1.0f); freqMove (MoveLfo1, 0.30f, 0.30f, 0.30f);
                break;
            case 12:    // Total Breakdown
                mode (ModeBroken); p.damage = 1.0f; p.mix = 0.8f;
                freqs (200.0f, 900.0f, 3200.0f); times (0.5, 0.9, 1.6); back (0.75f, 0.75f, 0.75f);
                lfo (0, 0.3f, ShapeRandomSmooth, 1.0f); freqMove (MoveLfo1, 0.60f, 0.60f, 0.60f);
                lfo (1, 0.8f, ShapeRandomSteps, 1.0f); delayMove (MoveLfo2, 0.45f, 0.45f, 0.45f);
                break;
            default: break;
        }
        p.out = levelKnobFor (kOutDb[std::clamp (index, 0, kNumPresets - 1)]);
        p.quality = keep.quality;
        return p;
    }
} // namespace presets
} // namespace dd
