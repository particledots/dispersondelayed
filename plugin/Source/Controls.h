// The panel's own controls: knobs, switches (pill rows, option lamps, a lamp alone), menus, and the look of menus and
// pop-ups. From Anamnesis 0.3.1 through MODUQUAD, renamed. Added: a smaller pill and option size (the path rows are dense)
// and the lamp alone (each path's on / off beside its title).

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include "Style.h"

class DdLookAndFeel : public juce::LookAndFeel_V4
{
public:
    DdLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return DdStyle::font (11.0f, false, 1.0f); }
    juce::Font getPopupMenuFont() override { return DdStyle::font (13.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return DdStyle::font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return DdStyle::font (11.0f, false, 1.0f); }
};

// A knob bound to one parameter: a black skirt with a cream cap and a dark pointer line. Its gold range arc is part of
// the panel's fixed artwork. The bounds are the arc's square (2 x its radius), so the whole ring can be grabbed.
// A control that does nothing at the moment is disabled and drawn dimmed (inside its own bounds, which keeps the panel
// light to draw; a component-wide alpha would make JUCE paint it through a full-size layer).
class DdKnob : public juce::Slider
{
public:
    DdKnob (juce::AudioProcessorValueTreeState&, const char* paramId);
    void paint (juce::Graphics& g) override
    {
        if (isEnabled()) { juce::Slider::paint (g); return; }
        g.beginTransparencyLayer (DdStyle::dimAlpha);
        juce::Slider::paint (g);
        g.endTransparencyLayer();
    }
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A switch bound to one parameter, drawn in one of two ways:
//   Pill:   a row of choices in a gold pill (Normal / Broken); the chosen one is lit by a blue lamp.
//   Option: one on/off lamp with its label (Sync); without a label, a lamp alone (path on / off).
class DdSegments : public juce::Component
{
public:
    enum class Kind { Pill, Option };
    DdSegments (juce::RangedAudioParameter&, juce::StringArray labels, Kind kind, float textSize);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int selectedIndex() const { return selected; }
    const juce::StringArray& getLabels() const { return labels; }
    bool isToggle() const { return kind == Kind::Option; }
    void press();                                     // what a click on an Option does

private:
    void paintSwitch (juce::Graphics&);
    juce::RangedAudioParameter& param;
    juce::StringArray labels;
    Kind kind;
    float textSize = 11.0f;
    int selected = 0;
    juce::ParameterAttachment attachment;
};

// A small menu in a gold pill: an optional prefix ("ZOOM") and the chosen entry's short name, with a chevron. Its pop-up
// lists the full names. Bound to a parameter, or free (Zoom, Preset).
class DdMenu : public juce::ComboBox
{
public:
    DdMenu (juce::String prefix, juce::StringArray shortNames, bool compact = false);
    void paint (juce::Graphics& g) override
    {
        if (isEnabled()) { juce::ComboBox::paint (g); return; }
        g.beginTransparencyLayer (DdStyle::dimAlpha);
        juce::ComboBox::paint (g);
        g.endTransparencyLayer();
    }
    void bind (juce::AudioProcessorValueTreeState&, const char* paramId);
    juce::String shownText() const;                   // what the pill shows now
    juce::String shownTextFor (int index) const;      // .. for an entry (the check measures them all)
    int numEntries() const { return shortNames.size(); }
    float textRoom() const { return (float) getWidth() - (compact ? 19.0f : 25.0f); }   // the room for the text inside
    juce::Font menuFont() const { return compact ? DdStyle::font (8.5f, false, 0.4f) : DdStyle::font (10.0f, false, 0.5f); }
    bool isCompact() const { return compact; }

private:
    juce::String prefix;
    bool compact = false;
    juce::StringArray shortNames;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};
