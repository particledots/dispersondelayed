#include "Parameters.h"

namespace DdParams
{
namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    using TextFn = std::function<juce::String (float)>;

    void addFloat (Layout& l, const char* id, const juce::String& name, float lo, float hi, float def, TextFn text)
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.0f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([text] (float v, int) { return text (v); })));
    }
    void addChoice (Layout& l, const char* id, const juce::String& name, const juce::StringArray& items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    }
    void addBool (Layout& l, const char* id, const juce::String& name, bool def)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
    bool isOn (const std::atomic<float>* a) { return a != nullptr && a->load (std::memory_order_relaxed) > 0.5f; }
}

juce::String freqText (float v)
{
    char buf[32];
    dd::formatHz (dd::freqHz (v), buf, (int) sizeof (buf));
    return buf;
}
juce::String delayText (float v, bool sync, double bpm)
{
    if (sync) return dd::kNoteNames[dd::noteIndexUsed (v, bpm)];
    char buf[32];
    dd::formatSeconds (dd::delaySeconds (v), buf, (int) sizeof (buf));
    return buf;
}
juce::String moveText (float v)
{
    const int p = juce::roundToInt (v * 100.0f);
    return (p > 0 ? "+" : "") + juce::String (p) + "%";
}
juce::String percentText (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
juce::String feedbackText (float v) { return v >= dd::kEndlessFrom ? juce::String ("endless") : percentText (v); }
juce::String levelText (float v)
{
    const float db = dd::levelDb (v);
    if (db <= -99.5f) return "-inf dB";
    if (std::fabs (db) < 0.05f) return "0.0 dB";
    return (db > 0.0f ? "+" : "") + (std::fabs (db) < 9.95f ? juce::String (db, 1) : juce::String (juce::roundToInt (db))) + " dB";
}
juce::String panText (float v)
{
    const int p = juce::roundToInt (std::fabs (v) * 100.0f);
    return p == 0 ? juce::String ("C") : juce::String (p) + (v < 0.0f ? " L" : " R");
}
juce::String sharpnessText (float v)
{
    const float q = dd::sharpnessQ (v);
    // (juce::String takes "0 decimals" to mean "as many as there are", so whole numbers go through roundToInt)
    return "Q " + (q < 9.95f ? juce::String (q, 1) : juce::String (juce::roundToInt (q)));
}
juce::String msText (float ms)
{
    if (ms >= 999.5f) return juce::String (ms / 1000.0f, 2) + " s";
    return (ms < 9.95f ? juce::String (ms, 1) : juce::String (juce::roundToInt (ms))) + " ms";
}
juce::String rateText (float v, bool sync)
{
    if (sync) return dd::kDivisionNames[dd::divisionIndex (v)];
    const float hz = dd::lfoHz (v);
    return juce::String (hz, hz < 0.995f ? 2 : 1) + " Hz";
}
juce::String spreadText (float v) { return juce::String (juce::roundToInt (dd::spreadDegrees (v))) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0")); }
juce::String followGainText (float v)
{
    const int db = juce::roundToInt (dd::followGainDb (v));
    return (db > 0 ? "+" : "") + juce::String (db) + " dB";
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout (std::shared_ptr<ReadoutContext> ctx)
{
    Layout l;
    const dd::Params d;
    const juce::StringArray sources { "Off", "LFO 1", "LFO 2", "Follower" };
    const juce::StringArray shapes { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random steps", "Random smooth" };

    for (int p = 0; p < dd::kNumPaths; ++p)
    {
        const auto& s = d.path[p];
        const auto& id = path[p];
        const juce::String n = "Path " + juce::String (p + 1) + " ";
        addBool (l, id[On], n + "On", s.on);
        addFloat (l, id[Freq], n + "Freq", 0.0f, 1.0f, s.freq, freqText);
        addChoice (l, id[FreqSource], n + "Freq source", sources, s.freqSource);
        addFloat (l, id[FreqMove], n + "Freq move", -1.0f, 1.0f, s.freqMove, moveText);
        addFloat (l, id[Delay], n + "Delay", 0.0f, 1.0f, s.delay, [ctx, p] (float v) { return delayText (v, isOn (ctx->pathSync[p]), ctx->bpm.load()); });
        addChoice (l, id[DelaySource], n + "Delay source", sources, s.delaySource);
        addFloat (l, id[DelayMove], n + "Delay move", -1.0f, 1.0f, s.delayMove, moveText);
        addBool (l, id[Sync], n + "Sync", s.sync);
        addChoice (l, id[Mode], n + "Mode", { "Normal", "Broken" }, s.mode);
        addFloat (l, id[Feedback], n + "Feedback", 0.0f, 1.0f, s.feedback, feedbackText);
        addFloat (l, id[Level], n + "Level", 0.0f, 1.0f, s.level, levelText);
        addFloat (l, id[Pan], n + "Pan", -1.0f, 1.0f, s.pan, panText);
    }
    addChoice (l, feed, "Feed", { "Sum", "Split" }, d.feed);
    addFloat (l, sharpness, "Sharpness", 0.0f, 1.0f, d.sharpness, sharpnessText);
    addFloat (l, lag, "Lag", 0.0f, 1.0f, d.lag, [] (float v) { return msText (dd::lagMs (v)); });
    addFloat (l, damage, "Damage", 0.0f, 1.0f, d.damage, percentText);
    addChoice (l, feedbackInto, "Feedback into", { "Delay", "Filter" }, d.feedbackInto);
    for (int k = 0; k < 2; ++k)
    {
        const juce::String n = "LFO " + juce::String (k + 1) + " ";
        addFloat (l, lfoRate[k], n + "Rate", 0.0f, 1.0f, d.lfoRate[k], [ctx, k] (float v) { return rateText (v, isOn (ctx->lfoSync[k])); });
        addChoice (l, lfoShape[k], n + "Shape", shapes, d.lfoShape[k]);
        addBool (l, lfoSync[k], n + "Sync", d.lfoSync[k]);
        addFloat (l, lfoSpread[k], n + "Spread", 0.0f, 1.0f, d.lfoSpread[k], spreadText);
    }
    addFloat (l, followGain, "Follower Gain", 0.0f, 1.0f, d.followGain, followGainText);
    addFloat (l, followSpeed, "Follower Speed", 0.0f, 1.0f, d.followSpeed, [] (float v) { return msText (dd::followMs (v)); });
    addFloat (l, mix, "Mix", 0.0f, 1.0f, d.mix, percentText);
    addFloat (l, out, "Out", 0.0f, 1.0f, d.out, levelText);
    addChoice (l, quality, "Quality", { "2x", "4x", "8x" }, d.quality);
    return l;
}
}
