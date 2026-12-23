// Disperson Delayed engine: every setting the engine reads, and the curves that turn knob positions into sound settings.
// Plain C++17, no plugin code. The panel's and Logic's read-outs use the same functions, so the number shown is the
// number heard.
//
// The list matches the plugin's control list, which is fixed from the first build (0.1.0): 54 controls.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace dd
{
    inline constexpr int kNumPaths = 3;

    // ------------------------------------------------------------------------------------------ menus (order fixed forever)

    enum Feed { FeedSum = 0, FeedSplit = 1 };                       // what each path is given: left + right, or L / both / R
    enum Mode { ModeNormal = 0, ModeBroken = 1 };
    enum FeedbackInto { IntoDelay = 0, IntoFilter = 1 };            // IntoDelay is the module's way
    enum MoveSource { MoveOff = 0, MoveLfo1, MoveLfo2, MoveFollow, kNumMoveSources };
    enum LfoShape { ShapeSine = 0, ShapeTriangle, ShapeSawUp, ShapeSawDown, ShapeSquare, ShapeRandomSteps, ShapeRandomSmooth, kNumShapes };

    // ------------------------------------------------------------------------------------------ curves

    inline float unit (float v) { return std::clamp (v, 0.0f, 1.0f); }

    // Freq (0..1): 30 Hz .. 16 kHz, exponential. The module's schematic gives about 32 Hz to 16 kHz with the light sensors
    // its build guide suggests (500k dark, 1k lit).
    inline constexpr float kFreqMinHz = 30.0f, kFreqMaxHz = 16000.0f;
    inline float freqHz (float v) { return kFreqMinHz * std::pow (kFreqMaxHz / kFreqMinHz, unit (v)); }
    inline float freqKnobFor (float hz) { return std::log (std::clamp (hz, kFreqMinHz, kFreqMaxHz) / kFreqMinHz) / std::log (kFreqMaxHz / kFreqMinHz); }

    // Sharpness (0..1): Q 1.25 .. 20, with the module's own Q (5, from its schematic) at 12:00.
    inline constexpr float kModuleQ = 5.0f;
    inline float sharpnessQ (float v) { return 1.25f * std::pow (16.0f, unit (v)); }

    // The filter's gain at its peak. The module's is the same at every frequency (1.5 before the delay chip); here it also
    // follows Sharpness, so a narrower band is not a quieter one (noise through it keeps its level).
    inline constexpr float kPeakGain = 2.0f;
    inline float peakGain (float q) { return kPeakGain * std::sqrt (q / kModuleQ); }

    // Delay (0..1): 30 ms .. 2 s, exponential; with Sync on, one of these note lengths (in beats, a bar is 4 beats).
    inline constexpr double kDelayMin = 0.030, kDelayMax = 2.0;
    inline double delaySeconds (float v) { return kDelayMin * std::pow (kDelayMax / kDelayMin, (double) unit (v)); }
    inline float delayKnobFor (double s) { return (float) (std::log (std::clamp (s, kDelayMin, kDelayMax) / kDelayMin) / std::log (kDelayMax / kDelayMin)); }
    inline constexpr int kNumNotes = 14;
    inline constexpr double kNoteBeats[kNumNotes] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0, 0.75, 1.0, 4.0 / 3.0, 1.5, 2.0, 3.0, 4.0 };
    inline constexpr const char* kNoteNames[kNumNotes] = { "1/32", "1/16 T", "1/16", "1/8 T", "1/16 D", "1/8", "1/4 T", "1/8 D", "1/4", "1/2 T", "1/4 D", "1/2", "1/2 D", "1 bar" };
    inline int noteIndex (float v) { return std::clamp ((int) (unit (v) * (float) kNumNotes), 0, kNumNotes - 1); }
    inline float noteKnob (int i) { return ((float) i + 0.5f) / (float) kNumNotes; }
    // The note really used: the one chosen, or the longest that fits in 2 s (or the shortest of at least 30 ms).
    inline int noteIndexUsed (float v, double bpm)
    {
        int i = noteIndex (v);
        const double beat = 60.0 / std::clamp (bpm, 20.0, 999.0);
        while (i > 0 && kNoteBeats[i] * beat > kDelayMax + 1.0e-9) --i;
        while (i < kNumNotes - 1 && kNoteBeats[i] * beat < kDelayMin - 1.0e-9) ++i;
        return i;
    }
    inline double delaySecondsUsed (float v, bool sync, double bpm)
    {
        if (! sync) return delaySeconds (v);
        return std::clamp (kNoteBeats[noteIndexUsed (v, bpm)] * 60.0 / std::clamp (bpm, 20.0, 999.0), kDelayMin, kDelayMax);
    }

    // Move (-1..+1) at full: Freq +-4 octaves, Delay +-2 octaves (always kept between 10 ms and 3 s).
    inline constexpr float kFreqMoveOct = 4.0f, kDelayMoveOct = 2.0f;
    inline constexpr double kDelayFloor = 0.010, kDelayCeil = 3.0;

    // F/back (0..1): how much of each repeat comes back. The top 1.5% is endless.
    inline constexpr float kEndlessFrom = 0.985f;
    inline float feedbackGain (float v) { v = unit (v); return v >= kEndlessFrom ? 1.0f : v; }

    // Level and Out (0..1): silent at 0, 0 dB at 0.72, +12 dB at full.
    inline constexpr float kLevelUnity = 0.72f;
    inline float levelGain (float v)
    {
        v = unit (v);
        if (v <= kLevelUnity) { const float r = v / kLevelUnity; return r * r * r; }
        return std::pow (10.0f, 12.0f * (v - kLevelUnity) / (1.0f - kLevelUnity) / 20.0f);
    }
    inline float levelDb (float v) { const float g = levelGain (v); return g <= 1.0e-6f ? -120.0f : 20.0f * std::log10 (g); }
    inline float levelKnobFor (float dB)
    {
        if (dB <= 0.0f) return kLevelUnity * std::pow (10.0f, dB / 60.0f);
        return kLevelUnity + (1.0f - kLevelUnity) * std::min (dB, 12.0f) / 12.0f;
    }

    // Mix (0..1): both at full in the middle; only the dry sound at 0, only the three paths at 1.
    inline float dryGain (float m) { return std::min (1.0f, 2.0f * (1.0f - unit (m))); }
    inline float wetGain (float m) { return std::min (1.0f, 2.0f * unit (m)); }

    // Lag (0..1): how slowly the filters and delay times settle when they fall (10 ms .. 1.5 s). They rise four times as
    // fast, like a light sensor: quick when the light comes on, slow when it goes off.
    inline float lagMs (float v) { return 10.0f * std::pow (150.0f, unit (v)); }

    inline float lfoHz (float v) { return 0.01f * std::pow (2000.0f, unit (v)); }                 // 0.01 .. 20 Hz
    inline float lfoKnobFor (float hz) { return std::log (std::clamp (hz, 0.01f, 20.0f) / 0.01f) / std::log (2000.0f); }
    inline constexpr int kNumDivisions = 16;                                                     // LFO Sync: one cycle, slowest first
    inline constexpr double kDivisionBeats[kNumDivisions] = { 32.0, 16.0, 8.0, 4.0, 2.0, 1.5, 4.0 / 3.0, 1.0, 0.75, 2.0 / 3.0,
                                                              0.5, 0.375, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    inline constexpr const char* kDivisionNames[kNumDivisions] = { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4 D", "1/2 T", "1/4",
                                                                   "1/8 D", "1/4 T", "1/8", "1/16 D", "1/8 T", "1/16", "1/16 T", "1/32" };
    inline int divisionIndex (float v) { return std::clamp ((int) (unit (v) * (float) kNumDivisions), 0, kNumDivisions - 1); }
    inline float divisionKnob (int i) { return ((float) i + 0.5f) / (float) kNumDivisions; }
    inline float spreadDegrees (float v) { return 120.0f * unit (v); }                            // between one path and the next

    inline float followGainDb (float v) { return -12.0f + 36.0f * unit (v); }
    inline float followMs (float v) { return 5.0f * std::pow (400.0f, unit (v)); }                // 5 ms .. 2 s

    inline void formatHz (float hz, char* buf, int size)
    {
        if (hz >= 999.5f) std::snprintf (buf, (size_t) size, "%.2f kHz", hz / 1000.0f);
        else if (hz >= 99.95f) std::snprintf (buf, (size_t) size, "%.0f Hz", hz);
        else std::snprintf (buf, (size_t) size, "%.1f Hz", hz);
    }
    inline void formatSeconds (double s, char* buf, int size)
    {
        if (s >= 0.9995) std::snprintf (buf, (size_t) size, "%.2f s", s);
        else if (s >= 0.0995) std::snprintf (buf, (size_t) size, "%.0f ms", s * 1000.0);
        else std::snprintf (buf, (size_t) size, "%.1f ms", s * 1000.0);
    }

    // ------------------------------------------------------------------------------------------ settings

    struct PathParams
    {
        bool on = true;
        float freq = 0.5f;
        int freqSource = MoveOff;
        float freqMove = 0.0f;
        float delay = 0.5f;
        int delaySource = MoveOff;
        float delayMove = 0.0f;
        bool sync = false;
        int mode = ModeNormal;
        float feedback = 0.5f;
        float level = kLevelUnity;
        float pan = 0.0f;                  // -1 left .. +1 right
    };

    struct Params
    {
        PathParams path[kNumPaths];
        int feed = FeedSum;
        float sharpness = 0.5f;            // Q 5
        float lag = 0.4959f;                  // about 120 ms
        float damage = 0.35f;
        int feedbackInto = IntoDelay;
        float lfoRate[2] = { 0.3269f, 0.28125f };    // 0.12 Hz; 1/2 with Sync
        int lfoShape[2] = { ShapeSine, ShapeRandomSmooth };
        bool lfoSync[2] = { false, true };
        float lfoSpread[2] = { 1.0f, 0.5f };
        float followGain = 0.5f, followSpeed = 0.4824f;
        float mix = 0.5f;
        float out = kLevelUnity;
        int quality = 1;                   // 2x / 4x / 8x

        Params()
        {
            // The first-load sound: three echoes at different pitches, times and places; path 3 broken.
            path[0].freq = 0.356f;  path[0].freqSource = MoveLfo1;   path[0].freqMove = 0.4f;
            path[0].delay = 0.5357f; path[0].sync = true;                                       // 1/8 D
            path[0].feedback = 0.52f; path[0].pan = -0.6f;
            path[1].freq = 0.5503f;  path[1].freqSource = MoveLfo1;   path[1].freqMove = 0.4f;
            path[1].delay = 0.4633f; path[1].delaySource = MoveLfo2; path[1].delayMove = 0.12f;  // 210 ms
            path[1].feedback = 0.60f;
            path[2].freq = 0.7534f;  path[2].freqSource = MoveFollow; path[2].freqMove = 0.44f;
            path[2].delay = 0.7287f; path[2].delaySource = MoveLfo2; path[2].delayMove = 0.36f;  // 640 ms
            path[2].mode = ModeBroken; path[2].feedback = 0.45f; path[2].level = 0.667f; path[2].pan = 0.6f;
        }
    };
} // namespace dd
