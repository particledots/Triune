// The panel's own controls: knobs, the crossfaders, switches (pill rows, lamp lists, option lamps), route lamps, menus,
// and the look. Copied from COMPLICATOR 0.3.1 (names changed); the route lamp and the crossfader are new.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Style.h"

class TrLookAndFeel : public juce::LookAndFeel_V4
{
public:
    TrLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 6; }       // the crossfader's cap travels 6 units in from each end
    juce::Font getComboBoxFont (juce::ComboBox&) override { return TrStyle::menuFont(); }
    juce::Font getPopupMenuFont() override { return TrStyle::font (13.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return TrStyle::font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return TrStyle::menuFont(); }

    // The room a closed menu has for its text (panel units): its width less the arrow.
    static float menuTextRoom (const juce::ComboBox& box) { return (float) box.getWidth() - 16.0f; }
};

// A knob bound to one parameter: a black skirt with a cream cap and a dark pointer line, inside its gold range arc.
// The bounds are the arc's square plus 2 units, so the whole ring can be grabbed.
class TrKnob : public juce::Slider
{
public:
    TrKnob (juce::AudioProcessorValueTreeState&, const char* paramId);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A switch bound to one parameter, drawn in one of three ways:
//   Pill:   a row of choices in a gold pill; the chosen one is lit by a blue lamp. Segments are as wide as their labels need.
//   List:   choices stacked with a lamp each.
//   Option: one on/off lamp with its label.
class TrSegments : public juce::Component
{
public:
    enum class Kind { Pill, List, Option };
    TrSegments (juce::RangedAudioParameter&, juce::StringArray labels, Kind kind);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    const juce::StringArray& getLabels() const { return labels; }
    // True when every label fits its segment / row (for the check program).
    bool labelsFit() const;
    // The width a pill needs at least for its labels; the width an Option needs.
    static float pillMinWidth (const juce::StringArray&);
    static float optionWidth (const juce::String& label);

private:
    std::vector<float> pillEdges() const;      // x of every segment border, 0 .. width
    juce::RangedAudioParameter& param;
    juce::StringArray labels;
    Kind kind;
    int selected = 0;
    juce::ParameterAttachment attachment;
};

// One lamp of a route row, bound to a choice parameter: lit when the parameter is at 'value'. Clicking it chooses that
// value; clicking it while lit turns the route off (value 0). It may carry a label to the right of the lamp.
// Several lamps share one parameter (one per source oscillator on the row).
class TrRouteLamp : public juce::Component
{
public:
    TrRouteLamp (juce::RangedAudioParameter&, int value, juce::String label = {});
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { click(); }
    void click();                                  // what a mouse click does (also used by the check program)
    bool isLit() const { return selected == value; }
    static constexpr float kLampX = 7.0f;          // the lamp's centre, from the component's left edge
    static float widthFor (const juce::String& label);
private:
    juce::RangedAudioParameter& param;
    int value;
    juce::String label;
    int selected = 0;
    juce::ParameterAttachment attachment;
};

// A drop-down menu bound to a choice parameter.
class TrMenu : public juce::ComboBox
{
public:
    TrMenu (juce::AudioProcessorValueTreeState&, const char* paramId, const juce::String& name);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};
