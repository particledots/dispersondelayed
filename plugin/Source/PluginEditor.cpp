#include "PluginEditor.h"

using namespace DdStyle;
using namespace DdParams;
using Kind = DdSegments::Kind;

namespace
{
    const juce::Font& capsFont()  { static const juce::Font f = font (11.0f, false, 2.0f); return f; }
    const juce::Font& labelFont() { static const juce::Font f = font (9.5f, false, 1.3f); return f; }
    const juce::Font& rowFont()   { static const juce::Font f = font (9.5f, true, 1.4f); return f; }

    // ---- layout (panel units, from the approved draft)
    constexpr float kRowX = 128.0f, kRowW = 740.0f, kRowH = 148.0f;
    constexpr float kRowY[dd::kNumPaths] = { 60.0f, 220.0f, 380.0f };
    constexpr float kLane = 34.0f, kLoop = 64.0f, kKnobY = 97.0f, kLabelY = 126.0f, kValueDY = 13.0f;
    constexpr float kFilterX = 36.0f, kFilterW = 194.0f, kMemX = 268.0f, kMemW = 240.0f, kBoxY = 14.0f, kBoxH = 40.0f;
    constexpr float kLightsX = 598.0f, kLightsW = 106.0f;
    constexpr float kInBus = 96.0f, kOutBus = 900.0f, kDry = 546.0f, kInNodeX = 38.0f, kInNodeY = 504.0f, kDryTap = 66.0f;
    constexpr float kBottomY = 564.5f, kBottomH = 113.0f, kBottomKnob = 611.0f, kBottomLabel = 640.0f;
    constexpr float kLfoX[2] = { 394.0f, 560.0f }, kLfoLamp = 45.0f, kFollowX = 738.0f, kFollowLampX = 809.0f, kMoveTitleY = 586.0f, kMoveLampY = 582.6f;
    constexpr float kPresetX = 917.0f, kOutX = 944.0f;

    void line (juce::Graphics& g, std::initializer_list<juce::Point<float>> pts, float w = 0.9f, float alpha = 1.0f)
    {
        juce::Path p;
        bool first = true;
        for (auto q : pts) { if (first) p.startNewSubPath (q); else p.lineTo (q); first = false; }
        g.setColour (gold().withMultipliedAlpha (alpha));
        g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    }
    void node (juce::Graphics& g, float x, float y, float r = 2.4f)
    {
        g.setColour (panel());
        g.fillEllipse (x - r, y - r, 2.0f * r, 2.0f * r);
        g.setColour (gold());
        g.drawEllipse (x - r, y - r, 2.0f * r, 2.0f * r, 0.9f);
    }
    void box (juce::Graphics& g, float x, float y, float w, float h)
    {
        g.setColour (panel());
        g.fillRoundedRectangle (x, y, w, h, 5.0f);
        g.setColour (gold());
        g.drawRoundedRectangle (x, y, w, h, 5.0f, 0.8f);
    }
    float filterX (float rx, float hz)
    {
        return rx + kFilterX + 4.0f + (kFilterW - 8.0f) * std::log (juce::jlimit (30.0f, 16000.0f, hz) / 30.0f) / std::log (16000.0f / 30.0f);
    }
    // Level lights: 3 dB each, the top one lights at -3 dB.
    int lit (float level, int n)
    {
        const float db = 20.0f * std::log10 (std::max (1.0e-6f, level));
        return juce::jlimit (0, n, (int) std::floor (db / 3.0f) + n + 1);
    }
    void light (juce::Graphics& g, float x, float y, float w, float h, bool on)
    {
        g.setColour (on ? text().withAlpha (0.75f) : faint().withAlpha (0.5f));
        g.fillRoundedRectangle (x, y, w, h, 1.0f);
    }
}

// ================================================================================================ the controls

const std::vector<DispersonDelayedPanel::KnobInfo>& DispersonDelayedPanel::knobInfo()
{
    static const std::vector<KnobInfo> k = []
    {
        std::vector<KnobInfo> v;
        for (int p = 0; p < dd::kNumPaths; ++p)
        {
            const float x = kRowX, y = kRowY[p] + kKnobY, l = kRowY[p] + kLabelY;
            const auto& id = path[p];
            v.push_back ({ id[Freq],      x + 66.0f,  y,        23.0f, "FREQ",   false, l, 60.0f, p });
            v.push_back ({ id[FreqMove],  x + 126.0f, y + 4.0f, 15.0f, "MOVE",   true,  l, 52.0f, p });
            v.push_back ({ id[Delay],     x + 298.0f, y,        23.0f, "DELAY",  false, l, 60.0f, p });
            v.push_back ({ id[DelayMove], x + 358.0f, y + 4.0f, 15.0f, "MOVE",   true,  l, 52.0f, p });
            v.push_back ({ id[Feedback],  x + 560.0f, y,        23.0f, "F/BACK", false, l, 60.0f, p });
            v.push_back ({ id[Level],     x + 626.0f, y,        21.0f, "LEVEL",  false, l, 58.0f, p });
            v.push_back ({ id[Pan],       x + 688.0f, y,        21.0f, "PAN",    true,  l, 58.0f, p });
        }
        v.push_back ({ sharpness, 60.0f,  kBottomKnob, 23.0f, "SHARPNESS", false, kBottomLabel, 62.0f, -1 });
        v.push_back ({ lag,       128.0f, kBottomKnob, 23.0f, "LAG",       false, kBottomLabel, 60.0f, -1 });
        v.push_back ({ damage,    192.0f, kBottomKnob, 23.0f, "DAMAGE",    false, kBottomLabel, 60.0f, -1 });
        for (int i = 0; i < 2; ++i)
        {
            v.push_back ({ lfoRate[i],   kLfoX[i] + 16.0f,  kBottomKnob + 2.0f, 16.0f, "RATE",   false, kBottomLabel, 48.0f, -1 });
            v.push_back ({ lfoSpread[i], kLfoX[i] + 134.0f, kBottomKnob + 2.0f, 16.0f, "SPREAD", false, kBottomLabel, 44.0f, -1 });
        }
        v.push_back ({ followGain,  756.0f, kBottomKnob + 2.0f, 16.0f, "GAIN",  false, kBottomLabel, 48.0f, -1 });
        v.push_back ({ followSpeed, 808.0f, kBottomKnob + 2.0f, 16.0f, "SPEED", false, kBottomLabel, 48.0f, -1 });
        v.push_back ({ out, kOutX, 330.0f, 22.0f, "OUT", false, 358.1f, 60.0f, -1 });
        v.push_back ({ mix, kOutX, 440.0f, 22.0f, "MIX", false, 468.1f, 60.0f, -1 });
        return v;
    }();
    return k;
}

DispersonDelayedPanel::DispersonDelayedPanel (DispersonDelayedAudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    shown = proc.readParams();

    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // Header: Quality and Zoom
    menuFor (quality, "QUALITY", { "2x", "4x", "8x" }, { 782, 15, 100, 20 });
    {
        juce::StringArray zooms;
        for (float z : DispersonDelayedAudioProcessor::kZooms) zooms.add (juce::String (juce::roundToInt (z * 100.0f)) + "%");
        menus.push_back (std::make_unique<DdMenu> ("ZOOM", zooms));
        zoomMenu = menus.back().get();
        for (int i = 0; i < zooms.size(); ++i) zoomMenu->addItem ("Zoom " + zooms[i], i + 1);
        zoomMenu->setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
        zoomMenu->setBounds (888, 15, 98, 20);
        zoomMenu->setComponentID ("zoom");
        zoomMenu->onChange = [this]
        {
            const int z = zoomMenu->getSelectedId() - 1;
            if (z >= 0 && onZoomChosen) onZoomChosen (z);
        };
        addAndMakeVisible (*zoomMenu);
    }

    for (const auto& k : knobInfo())
    {
        knobs.push_back (std::make_unique<DdKnob> (proc.getValueTreeState(), k.id));
        auto& s = *knobs.back();
        const int d = juce::roundToInt (k.r * 2.0f);
        s.setBounds (juce::roundToInt (k.x - k.r), juce::roundToInt (k.y - k.r), d, d);
        s.setComponentID (k.id);
        addAndMakeVisible (s);
    }

    menuFor (feed, "", { "SUM", "SPLIT" }, { 20, 317, 64, 18 });
    const juce::StringArray sources { "OFF", "LFO 1", "LFO 2", "FOLLOW" };
    for (int i = 0; i < dd::kNumPaths; ++i)
    {
        const int x = (int) kRowX, y = (int) kRowY[i];
        const auto& id = path[i];
        segs (id[On], { "" }, { x + 18 + juce::roundToInt (textWidth ("PATH 1", 11.0f, false, 2.0f)) + 7, y - 8, 16, 16 }, Kind::Option);
        menuFor (id[FreqSource], "", sources, { x + 152, y + 88, 76, 18 });
        menuFor (id[DelaySource], "", sources, { x + 384, y + 76, 76, 18 });
        segs (id[Sync], { "SYNC" }, { x + 466, y + 76, 58, 18 }, Kind::Option);
        segs (id[Mode], { "NORMAL", "BROKEN" }, { x + 384, y + 104, 144, 19 }, Kind::Pill);
    }

    segs (feedbackInto, { "DELAY", "FILTER" }, { 224, 602, 134, 19 }, Kind::Pill);
    const juce::StringArray shapes { "SINE", "TRIANGLE", "SAW UP", "SAW DN", "SQUARE", "RND STEP", "RND SMTH" };
    for (int i = 0; i < 2; ++i)
    {
        menuFor (lfoShape[i], "", shapes, { (int) kLfoX[i] + 40, 593, 72, 17 }, true);
        segs (lfoSync[i], { "SYNC" }, { (int) kLfoX[i] + 40, 613, 58, 18 }, Kind::Option);
    }

    // Presets: Logic's preset menu has the same list
    {
        juce::StringArray shortNames;
        for (const auto& info : dd::presets::kInfo) shortNames.add (info.shortName);
        menus.push_back (std::make_unique<DdMenu> ("", shortNames));
        presetMenu = menus.back().get();
        for (int i = 0; i < dd::presets::kNumPresets; ++i) presetMenu->addItem (dd::presets::kInfo[i].name, i + 1);
        presetMenu->setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
        presetMenu->setBounds (858, 590, 118, 20);
        presetMenu->setComponentID ("preset");
        presetMenu->onChange = [this]
        {
            const int i = presetMenu->getSelectedId() - 1;
            if (i < 0) return;
            proc.setCurrentProgram (i);
            proc.updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withProgramChanged (true));
        };
        addAndMakeVisible (*presetMenu);
    }

    timerCallback();
    startTimerHz (30);
}

DispersonDelayedPanel::~DispersonDelayedPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void DispersonDelayedPanel::segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, Kind kind)
{
    auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (prm != nullptr);
    segments.push_back (std::make_unique<DdSegments> (*prm, std::move (labels), kind, 9.5f));
    auto& s = *segments.back();
    s.setBounds (r);
    s.setComponentID (id);
    addAndMakeVisible (s);
}

DdMenu& DispersonDelayedPanel::menuFor (const char* id, const juce::String& prefix, juce::StringArray shortNames, juce::Rectangle<int> r,
                                        bool compact)
{
    menus.push_back (std::make_unique<DdMenu> (prefix, std::move (shortNames), compact));
    auto& m = *menus.back();
    m.bind (proc.getValueTreeState(), id);
    m.setBounds (r);
    addAndMakeVisible (m);
    return m;
}

std::vector<DdMenu*> DispersonDelayedPanel::getMenus()
{
    std::vector<DdMenu*> v;
    for (auto& m : menus) v.push_back (m.get());
    return v;
}

void DispersonDelayedPanel::setLive (const char* id, bool live)
{
    for (auto* c : getChildren())
        if (c->getComponentID() == id) { if (c->isEnabled() != live) c->setEnabled (live); return; }     // drawn dimmed by itself
}

bool DispersonDelayedPanel::isLive (const char* id) const
{
    for (auto* c : getChildren())
        if (c->getComponentID() == id) return c->isEnabled();
    return true;
}

const std::vector<juce::Rectangle<int>>& DispersonDelayedPanel::liveAreas()
{
    static const std::vector<juce::Rectangle<int>> areas = []
    {
        std::vector<juce::Rectangle<int>> a;
        for (float y : kRowY)
        {
            const int x = (int) kRowX, t = (int) y;
            a.push_back ({ x + (int) kFilterX, t + (int) kBoxY, (int) kFilterW, (int) kBoxH });   // the filter's curve
            a.push_back ({ x + (int) kMemX, t + (int) kBoxY, (int) kMemW, (int) kBoxH });         // the sound in the delay
            a.push_back ({ x + (int) kLightsX, t + 24, (int) kLightsW, 20 });                     // the path's level
        }
        a.push_back ({ 28, 414, 20, 80 });                         // the input lights
        a.push_back ({ 928, 108, 32, 132 });                       // the output lights
        for (float x : kLfoX) a.push_back ({ (int) (x + kLfoLamp) - 7, 575, 15, 15 });
        a.push_back ({ (int) kFollowLampX - 7, 575, 15, 15 });
        return a;
    }();
    return areas;
}

juce::Rectangle<int> DispersonDelayedPanel::valueArea (const KnobInfo& k)
{
    return juce::Rectangle<float> (k.x - 0.5f * k.room, k.labelY + kValueDY - 9.5f, k.room, 12.5f).getSmallestIntegerContainer();
}

void DispersonDelayedPanel::timerCallback()
{
    shown = proc.readParams();

    // Controls that do nothing at the moment are dimmed.
    bool anyOn = false, anyBroken = false;
    for (auto& u : used) u = false;
    for (int i = 0; i < dd::kNumPaths; ++i)
    {
        const auto& s = shown.path[i];
        const auto& id = path[i];
        for (int c = Freq; c < kPerPath; ++c) setLive (id[c], s.on);
        setLive (id[FreqMove], s.on && s.freqSource != dd::MoveOff);
        setLive (id[DelayMove], s.on && s.delaySource != dd::MoveOff);
        if (! s.on) continue;
        anyOn = true;
        anyBroken = anyBroken || s.mode == dd::ModeBroken;
        used[s.freqSource] = used[s.delaySource] = true;
    }
    for (const char* id : { feed, sharpness, lag, feedbackInto }) setLive (id, anyOn);
    setLive (damage, anyBroken);
    for (int k = 0; k < 2; ++k)
        for (const char* id : { lfoRate[k], lfoShape[k], lfoSync[k], lfoSpread[k] }) setLive (id, used[dd::MoveLfo1 + k]);
    for (const char* id : { followGain, followSpeed }) setLive (id, used[dd::MoveFollow]);

    // The fixed artwork is drawn again only when something in it changes: what is dimmed, or where a line runs.
    unsigned state = (shown.feed == dd::FeedSplit ? 1u : 0u) | (shown.feedbackInto == dd::IntoFilter ? 2u : 0u);
    unsigned bit = 4u;
    for (const auto& k : knobs) { if (k->isEnabled()) state ^= bit * 2654435761u; bit = bit * 31u + 7u; }
    if (state != artworkState) { artworkState = state; backdrop.repaint(); }

    // the preset chosen (also from Logic's own preset menu)
    if (presetMenu != nullptr && presetMenu->getSelectedId() != proc.getCurrentProgram() + 1)
        presetMenu->setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    for (const auto& r : liveAreas()) repaint (r);
    // The values and the preset's line are drawn again only when they change.
    const auto& info = knobInfo();
    values.resize (info.size());
    for (size_t i = 0; i < info.size(); ++i)
    {
        const auto t = valueText (info[i]);
        const bool liveNow = knobs[i]->isEnabled();
        if (t != values[i].text || liveNow != values[i].live) { values[i] = { t, liveNow }; repaint (valueArea (info[i])); }
    }
    if (presetShown != proc.getCurrentProgram()) { presetShown = proc.getCurrentProgram(); repaint (presetLineArea()); }
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void DispersonDelayedPanel::paintBackdrop (juce::Graphics& g)
{
    g.setColour (panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);

    // Header
    textIn (g, "DISPERSON DELAYED", titleFont(), 504.0f, titleBaseline, goldText(), juce::Justification::centred);
    g.setColour (gold());
    g.fillRect (260.0f, 24.6f, ornamentLeftEnd - 260.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 740.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (258.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (738.2f, 23.2f, 3.6f, 3.6f);
    textAt (g, "PARTICLEDOTS", 22.0f, 29.0f, muted(), 11.0f, juce::Justification::centredLeft, false, 2.5f);

    // ---- the flow lines (true connections only)
    line (g, { { kInNodeX, kInNodeY }, { kInBus, kInNodeY }, { kInBus, kRowY[0] + kLane }, { kRowX + kFilterX, kRowY[0] + kLane } });
    for (int i = 1; i < dd::kNumPaths; ++i) line (g, { { kInBus, kRowY[i] + kLane }, { kRowX + kFilterX, kRowY[i] + kLane } });
    line (g, { { kDryTap, kInNodeY }, { kDryTap, kDry }, { kOutBus, kDry }, { kOutBus, 446.0f }, { kOutX - 22.0f, 446.0f } });        // the dry sound
    for (float y : kRowY) line (g, { { kRowX + kLightsX + kLightsW, y + kLane }, { kOutBus, y + kLane } });
    line (g, { { kOutBus, kRowY[0] + kLane }, { kOutBus, 434.0f }, { kOutX - 22.0f, 434.0f } });                                    // the three paths
    line (g, { { kOutX + 22.0f, 440.0f }, { kOutX + 30.0f, 440.0f }, { kOutX + 30.0f, 330.0f }, { kOutX + 22.0f, 330.0f } });     // Mix, Out
    line (g, { { kOutX, 308.0f }, { kOutX, 240.0f } });
    node (g, kDryTap, kInNodeY);
    for (int i = 1; i < dd::kNumPaths; ++i) { node (g, kInBus, kRowY[i] + kLane); node (g, kOutBus, kRowY[i] + kLane); }
    node (g, kInNodeX, kInNodeY, 3.4f);

    // ---- the sections' frames, each with its title set into the top line
    struct Frame { float x, y, w, h; juce::String title; float gap; };
    const Frame frames[] = {
        { 14.5f, 60.5f, 98.0f, 467.0f, "INPUT", 0.0f },
        { kRowX + 0.5f, kRowY[0] + 0.5f, kRowW, kRowH, "PATH 1", 24.0f },
        { kRowX + 0.5f, kRowY[1] + 0.5f, kRowW, kRowH, "PATH 2", 24.0f },
        { kRowX + 0.5f, kRowY[2] + 0.5f, kRowW, kRowH, "PATH 3", 24.0f },
        { 884.5f, 60.5f, 101.0f, 467.0f, "OUTPUT", 0.0f },
        { 14.5f, kBottomY, 352.0f, kBottomH, "CHARACTER", 0.0f },
        { 378.5f, kBottomY, 458.0f, kBottomH, "MOVEMENT", 0.0f },
        { 848.5f, kBottomY, 137.0f, kBottomH, "PRESETS", 0.0f } };
    for (const auto& f : frames)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (f.x, f.y, f.w, f.h, 10.0f, 0.9f);
        const float tw = widthOf (f.title, capsFont()) + f.gap;
        g.setColour (panel());
        g.fillRect (f.x + 12.0f, f.y - 5.0f, tw + 12.0f, 10.0f);
        textIn (g, f.title, capsFont(), f.x + 18.0f, f.y + 4.0f, goldText(), juce::Justification::centredLeft);
    }

    // ---- the paths: the way through, the feedback loop, the three boxes
    for (float y : kRowY)
    {
        const float x = kRowX, L = y + kLane;
        line (g, { { x + kFilterX + kFilterW, L }, { x + kMemX, L } });
        line (g, { { x + kMemX + kMemW, L }, { x + kLightsX, L } });
        const float back = shown.feedbackInto == dd::IntoFilter ? x + 18.0f : x + 249.0f;
        line (g, { { x + 572.0f, L }, { x + 572.0f, y + kKnobY - 19.6f } });
        line (g, { { x + 548.0f, y + kKnobY - 19.6f }, { x + 548.0f, y + kLoop }, { back, y + kLoop }, { back, L } });
        node (g, x + 572.0f, L);
        node (g, back, L);
        box (g, x + kFilterX, y + kBoxY, kFilterW, kBoxH);
        box (g, x + kMemX, y + kBoxY, kMemW, kBoxH);
        box (g, x + kLightsX, y + 24.0f, kLightsW, 20.0f);
    }

    // ---- Knob arcs (7:30 round to 4:30) with a dot at each end (and the centre for the two-sided ones), and their labels
    for (const auto& k : knobInfo())
    {
        const float a = isLive (k.id) ? 1.0f : dimAlpha;
        juce::Path arc;
        arc.addCentredArc (k.x, k.y, k.r, k.r, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (gold().withMultipliedAlpha (a));
        g.strokePath (arc, juce::PathStrokeType (0.9f));
        const float d = k.r * 0.70710678f;
        g.fillEllipse (k.x - d - 1.5f, k.y + d - 1.5f, 3.0f, 3.0f);
        g.fillEllipse (k.x + d - 1.5f, k.y + d - 1.5f, 3.0f, 3.0f);
        if (k.bipolar) g.fillEllipse (k.x - 1.5f, k.y - k.r - 1.5f, 3.0f, 3.0f);
        textIn (g, k.label, labelFont(), k.x + 0.6f, k.labelY, text().withMultipliedAlpha (a), juce::Justification::centred);
    }

    // ---- Input: what each path is given
    const bool split = shown.feed == dd::FeedSplit;
    const char* given[2][dd::kNumPaths] = { { "L+R", "L+R", "L+R" }, { "L", "L+R", "R" } };
    for (int i = 0; i < dd::kNumPaths; ++i)
        textAt (g, given[split ? 1 : 0][i], 88.0f, kRowY[i] + kLane + 3.0f, muted(), 9.0f, juce::Justification::centredRight, false, 0.4f);
    textIn (g, "FEED", labelFont(), 52.0f, 310.0f, text(), juce::Justification::centred);
    textIn (g, "IN", labelFont(), kInNodeX, 520.0f, text(), juce::Justification::centred);
    textAt (g, "DRY", 500.0f, kDry - 5.0f, muted(), 9.0f, juce::Justification::centred, false, 1.2f);

    // ---- Output
    textAt (g, "LIMITER", kOutX, 84.5f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
    textAt (g, "ALWAYS ON", kOutX, 97.5f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
    box (g, 927.0f, 108.0f, 34.0f, 132.0f);

    // ---- Character, Movement, Presets
    textIn (g, "F/BACK INTO", labelFont(), 291.0f, 594.0f, text(), juce::Justification::centred);
    textAt (g, shown.feedbackInto == dd::IntoFilter ? "EACH REPEAT IS NARROWER" : "EACH REPEAT KEEPS ITS TONE", 291.0f, 639.0f, muted(), 8.5f,
            juce::Justification::centred, false, 0.3f);
    for (int i = 0; i < 2; ++i)
        textIn (g, "LFO " + juce::String (i + 1), rowFont(), kLfoX[i], kMoveTitleY, goldText(), juce::Justification::centredLeft);
    textIn (g, "FOLLOWER", rowFont(), kFollowX, kMoveTitleY, goldText(), juce::Justification::centredLeft);
    line (g, { { 724.5f, 580.0f }, { 724.5f, 666.0f } }, 0.6f, 0.7f);
    textAt (g, "KEEPS QUALITY", kPresetX, 656.0f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
}

// ------------------------------------------------------------------------------------------------ live drawing

juce::String DispersonDelayedPanel::valueText (const KnobInfo& k) const
{
    if (k.path >= 0)
    {
        const auto& s = shown.path[k.path];
        const auto& id = path[k.path];
        if (k.id == id[Freq]) return freqText (s.freq);
        if (k.id == id[FreqMove]) return moveText (s.freqMove);
        if (k.id == id[Delay]) return delayText (s.delay, s.sync, proc.getTempo());
        if (k.id == id[DelayMove]) return moveText (s.delayMove);
        if (k.id == id[Feedback]) return feedbackText (s.feedback);
        if (k.id == id[Level]) return levelText (s.level);
        return panText (s.pan);
    }
    if (k.id == sharpness) return sharpnessText (shown.sharpness);
    if (k.id == lag) return msText (dd::lagMs (shown.lag));
    if (k.id == damage) return percentText (shown.damage);
    for (int i = 0; i < 2; ++i)
    {
        if (k.id == lfoRate[i]) return rateText (shown.lfoRate[i], shown.lfoSync[i]);
        if (k.id == lfoSpread[i]) return spreadText (shown.lfoSpread[i]);
    }
    if (k.id == followGain) return followGainText (shown.followGain);
    if (k.id == followSpeed) return msText (dd::followMs (shown.followSpeed));
    if (k.id == mix) return percentText (shown.mix);
    return levelText (shown.out);
}

void DispersonDelayedPanel::paintOverChildren (juce::Graphics& g)
{
    const auto& eng = proc.getEngine();

    // (each part is skipped when it is not being redrawn)
    const auto& info = knobInfo();
    for (size_t i = 0; i < info.size() && i < values.size(); ++i)
        if (g.clipRegionIntersects (valueArea (info[i])))
            textAt (g, values[i].text, info[i].x, info[i].labelY + kValueDY, muted().withMultipliedAlpha (values[i].live ? 1.0f : dimAlpha), 9.5f);

    for (int i = 0; i < dd::kNumPaths; ++i)
    {
        const auto& s = shown.path[i];
        const float x = kRowX, y = kRowY[i], a = s.on ? 1.0f : dimAlpha;

        // The filter as it is now, the Freq knob's mark, and the frequency
        {
            const float hz = eng.freqNow (i), q = dd::sharpnessQ (shown.sharpness), bottom = y + kBoxY + kBoxH - 3.0f;
            juce::Path p;
            const int n = 96;
            const float x0 = x + kFilterX + 4.0f, w = kFilterW - 8.0f;
            for (int k = 0; k <= n; ++k)
            {
                const float f = 30.0f * std::pow (16000.0f / 30.0f, (float) k / (float) n) / hz, d = q * (f - 1.0f / f);
                const float db = std::max (-24.0f, -10.0f * std::log10 (1.0f + d * d));
                const juce::Point<float> pt (x0 + w * (float) k / (float) n, bottom - (db + 24.0f) / 24.0f * (kBoxH - 9.0f));
                if (k == 0) p.startNewSubPath (pt); else p.lineTo (pt);
            }
            g.setColour (text().withAlpha (0.85f * a));
            g.strokePath (p, juce::PathStrokeType (1.1f));
            p.lineTo (x0 + w, bottom); p.lineTo (x0, bottom); p.closeSubPath();
            g.setColour (text().withAlpha (0.10f * a));
            g.fillPath (p);
            g.setColour (gold().withMultipliedAlpha (a));
            g.fillRect (filterX (x, dd::freqHz (s.freq)) - 0.5f, y + kBoxY + kBoxH - 7.5f, 1.0f, 7.0f);
            char buf[32];
            dd::formatHz (hz, buf, (int) sizeof (buf));
            const bool left = filterX (x, hz) > x + kFilterX + kFilterW * 0.6f;                      // clear of the peak
            textAt (g, buf, left ? x + kFilterX + 7.0f : x + kFilterX + kFilterW - 7.0f, y + kBoxY + 12.0f, muted().withMultipliedAlpha (a), 9.0f,
                    left ? juce::Justification::centredLeft : juce::Justification::centredRight);
        }
        // What is in the delay: the newest sound on the left, about to come out on the right (Broken: coarse steps)
        {
            const float x0 = x + kMemX + 6.0f, w = kMemW - 12.0f, mid = y + kBoxY + 24.0f;
            const int n = dd::Engine::kMemoryBars;
            juce::RectangleList<float> bars;
            if (s.on)
                for (int k = 0; k < n; ++k)
                {
                    float h = 11.0f * std::sqrt (std::min (1.0f, eng.memoryBar (i, k)));
                    if (s.mode == dd::ModeBroken) h = 2.75f * std::round (h / 2.75f);
                    if (h < 0.3f) continue;
                    const float cx = x0 + w * ((float) k + 0.5f) / (float) n;
                    bars.addWithoutMerging ({ cx - 0.7f, mid - h, 1.4f, 2.0f * h });
                }
            g.setColour (text().withAlpha (0.55f));
            g.fillRectList (bars);
            g.setColour (text().withAlpha (0.35f * a));
            g.fillRect (x0, mid - 0.25f, w, 0.5f);
            char buf[32];
            dd::formatSeconds (eng.delayNow (i), buf, (int) sizeof (buf));
            textAt (g, buf, x + kMemX + kMemW - 7.0f, y + kBoxY + 11.0f, muted().withMultipliedAlpha (a), 9.0f, juce::Justification::centredRight);
        }
        const int on = lit (eng.pathPeak (i), 10);
        for (int k = 0; k < 10; ++k) light (g, x + kLightsX + 5.5f + 9.6f * (float) k, y + 31.5f, 8.0f, 5.0f, s.on && k < on);
    }

    for (int c = 0; c < 2; ++c)
    {
        const int in = lit (eng.inPeak (c), 10), o = lit (eng.outPeak (c), 15);
        for (int k = 0; k < 10; ++k) light (g, 30.0f + 10.0f * (float) c, 488.0f - 8.0f * (float) k, 6.0f, 5.5f, k < in);
        for (int k = 0; k < 15; ++k) light (g, 935.0f + 12.0f * (float) c, 229.0f - 8.0f * (float) k, 6.0f, 5.5f, k < o);
    }

    // Movement: an LFO's lamp lights in its upper half (so it blinks at its rate), the follower's while the input is loud
    for (int k = 0; k < 2; ++k) drawLamp (g, kLfoX[k] + kLfoLamp, kMoveLampY, used[dd::MoveLfo1 + k] && eng.lfoNow (k) > 0.0f, 2.6f);
    drawLamp (g, kFollowLampX, kMoveLampY, used[dd::MoveFollow] && eng.followNow() > 0.5f, 2.6f);

    if (g.clipRegionIntersects (presetLineArea()))
        textAt (g, dd::presets::kInfo[juce::jlimit (0, dd::presets::kNumPresets - 1, proc.getCurrentProgram())].line, kPresetX, 632.0f, text(), 9.5f);
}

// ================================================================================================ editor

DispersonDelayedAudioProcessorEditor::DispersonDelayedAudioProcessorEditor (DispersonDelayedAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void DispersonDelayedAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = DispersonDelayedAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void DispersonDelayedAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (window());
}

void DispersonDelayedAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) panelW;
    panel.setTransform (juce::AffineTransform::scale (s));
}
