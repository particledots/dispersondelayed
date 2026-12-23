// The Disperson Delayed panel. Laid out at 1000 x 692 units like the approved draft 2 (2026-12-22, the gold "sections" look
// of Anamnesis 0.3.1) and scaled to the window by the Zoom menu (75% to 200%, proportions locked, saved with the project).
//
// Drawing is split in two so the panel stays light to draw (as in Anamnesis 0.3.1):
//   - the fixed artwork (frames, titles, labels, knob arcs, flow lines, boxes) is a child component drawn once into a stored
//     picture. It is drawn again only when the window opens, the zoom changes, or a switch changes what is dimmed or which
//     way a flow line runs;
//   - 30 times a second only the live areas are redrawn: the filters' curves, the sound inside the delays, the level
//     lights and the movement lamps. A knob's value is redrawn when it changes. Nothing is drawn while the window is closed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"

class DispersonDelayedPanel : public juce::Component, private juce::Timer
{
public:
    explicit DispersonDelayedPanel (DispersonDelayedAudioProcessor&);
    ~DispersonDelayedPanel() override;

    void paintOverChildren (juce::Graphics&) override;

    std::function<void (int)> onZoomChosen;
    DdMenu& getZoomMenu() { return *zoomMenu; }
    // For the check program: the fixed artwork layer, the areas redrawn 30 times a second (panel units), the menus,
    // the knobs and their value texts' room.
    juce::Component& getBackdrop() { return backdrop; }
    static const std::vector<juce::Rectangle<int>>& liveAreas();
    // .. and the places redrawn only when their text changes.
    std::vector<DdMenu*> getMenus();
    struct KnobInfo { const char* id; float x, y, r; const char* label; bool bipolar; float labelY, room; int path; };
    static const std::vector<KnobInfo>& knobInfo();
    static juce::Rectangle<int> valueArea (const KnobInfo&);
    static juce::Rectangle<int> presetLineArea() { return { 852, 622, 130, 14 }; }
    void refresh() { timerCallback(); }

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (DispersonDelayedPanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        DispersonDelayedPanel& owner;
    };

    void timerCallback() override;
    void segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, DdSegments::Kind kind);
    DdMenu& menuFor (const char* id, const juce::String& prefix, juce::StringArray shortNames, juce::Rectangle<int> r, bool compact = false);
    void paintBackdrop (juce::Graphics&);
    void setLive (const char* id, bool live);
    bool isLive (const char* id) const;
    juce::String valueText (const KnobInfo&) const;

    DispersonDelayedAudioProcessor& proc;
    DdLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::vector<std::unique_ptr<DdKnob>> knobs;
    std::vector<std::unique_ptr<DdSegments>> segments;
    std::vector<std::unique_ptr<DdMenu>> menus;
    DdMenu* zoomMenu = nullptr;
    DdMenu* presetMenu = nullptr;

    // the live state shown (updated 30 times a second)
    dd::Params shown;
    bool used[dd::kNumMoveSources] = {};
    unsigned artworkState = ~0u;
    struct Value { juce::String text; bool live = true; };
    std::vector<Value> values;                       // the knobs' values as drawn
    int presetShown = -1;
};

class DispersonDelayedAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit DispersonDelayedAudioProcessorEditor (DispersonDelayedAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    DispersonDelayedPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);

private:
    DispersonDelayedAudioProcessor& proc;
    DispersonDelayedPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DispersonDelayedAudioProcessorEditor)
};
