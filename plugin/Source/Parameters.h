// Every control of Disperson Delayed, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never change.
// Saved projects and automation refer to them. If something must be added one day, add it at the END with ParameterID
// version 2.
//
// Not controls: Zoom (saved with the project), the Preset menu (Logic's own preset list).

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <dispersondelayed/Params.h>
#include <atomic>
#include <memory>

namespace DdParams
{
    // Each path has these twelve, in this order.
    enum PathControl { On = 0, Freq, FreqSource, FreqMove, Delay, DelaySource, DelayMove, Sync, Mode, Feedback, Level, Pan, kPerPath };
    inline constexpr const char* path[dd::kNumPaths][kPerPath] = {
        { "p1On", "p1Freq", "p1FreqSource", "p1FreqMove", "p1Delay", "p1DelaySource", "p1DelayMove", "p1Sync", "p1Mode", "p1Feedback", "p1Level", "p1Pan" },
        { "p2On", "p2Freq", "p2FreqSource", "p2FreqMove", "p2Delay", "p2DelaySource", "p2DelayMove", "p2Sync", "p2Mode", "p2Feedback", "p2Level", "p2Pan" },
        { "p3On", "p3Freq", "p3FreqSource", "p3FreqMove", "p3Delay", "p3DelaySource", "p3DelayMove", "p3Sync", "p3Mode", "p3Feedback", "p3Level", "p3Pan" },
    };
    inline constexpr const char* feed         = "feed";           // Sum / Split
    inline constexpr const char* sharpness    = "sharpness";
    inline constexpr const char* lag          = "lag";
    inline constexpr const char* damage       = "damage";
    inline constexpr const char* feedbackInto = "feedbackInto";   // Delay / Filter
    inline constexpr const char* lfoRate[2]   = { "lfo1Rate", "lfo2Rate" };
    inline constexpr const char* lfoShape[2]  = { "lfo1Shape", "lfo2Shape" };
    inline constexpr const char* lfoSync[2]   = { "lfo1Sync", "lfo2Sync" };
    inline constexpr const char* lfoSpread[2] = { "lfo1Spread", "lfo2Spread" };
    inline constexpr const char* followGain   = "followGain";
    inline constexpr const char* followSpeed  = "followSpeed";
    inline constexpr const char* mix          = "mix";
    inline constexpr const char* out          = "out";
    inline constexpr const char* quality      = "quality";        // 2x / 4x / 8x

    inline constexpr int kNumControls = 54;

    // What the read-outs need to know besides the value itself: whether Sync is on, and Logic's tempo.
    struct ReadoutContext
    {
        std::atomic<float>* pathSync[dd::kNumPaths] = {};
        std::atomic<float>* lfoSync[2] = {};
        std::atomic<double> bpm { 120.0 };
    };

    // The texts Logic shows (and the panel), for the knobs.
    juce::String freqText (float v);
    juce::String delayText (float v, bool sync, double bpm);
    juce::String moveText (float v);
    juce::String percentText (float v);
    juce::String feedbackText (float v);
    juce::String levelText (float v);
    juce::String panText (float v);
    juce::String sharpnessText (float v);
    juce::String msText (float ms);
    juce::String rateText (float v, bool sync);
    juce::String spreadText (float v);
    juce::String followGainText (float v);

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout (std::shared_ptr<ReadoutContext>);
}
