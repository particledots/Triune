// The Triune panel in the "gold sections" look. Laid out at 680 x 728 units like the approved draft (2026-12-03) and
// scaled to the window by the Zoom menu (75% to 200%, saved with the project).
//
// Drawing is split in two so the panel stays light to draw:
//   - the fixed artwork (frames, titles, labels, knob arcs, the route rows, flow lines) is a child component drawn once
//     into a stored picture (again only when the window opens or the zoom changes);
//   - 30 times a second only the live areas are redrawn: the four scopes, the three Coarse values (in Low range: the
//     speed in Hz) and the crossfader end labels (when the Wave toggle changes). Nothing is drawn while the window is
//     closed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"
#include <array>

class TroikaPanel : public juce::Component, private juce::Timer
{
public:
    explicit TroikaPanel (TroikaAudioProcessor&);
    ~TroikaPanel() override;

    void paintOverChildren (juce::Graphics&) override;
    void attachPopups (juce::Component* parent);
    void tickNow() { timerCallback(); }     // for the check program: what the timer does 30 times a second

    std::function<void (int)> onZoomChosen;
    juce::ComboBox& getZoomMenu() { return zoomMenu; }

    // For the check program: the fixed artwork layer, and the areas redrawn 30 times a second (panel units).
    juce::Component& getBackdrop() { return backdrop; }
    static juce::Array<juce::Rectangle<int>> liveAreas();
    // For the check program: the box of every text the fixed artwork draws (panel units).
    static std::vector<juce::Rectangle<float>> fixedTextBoxes();
    // For the check program: a control by its parameter id, and the Preset menu.
    juce::Component* findControl (const juce::String& paramId) const;
    juce::ComboBox& getPresetMenu() { return presetMenu; }
    bool showsHz (int osc) const { return shownLow[osc]; }

private:
    struct Backdrop : public juce::Component
    {
        void paint (juce::Graphics& g) override { TroikaPanel::paintArt (g); }
    };

    static void paintArt (juce::Graphics&);
    void timerCallback() override;
    TrKnob& knob (const char* id, float cx, float cy, float ring);
    TrSegments& segs (const char* id, juce::StringArray labels, juce::Rectangle<float> r, TrSegments::Kind kind);
    TrMenu& menu (const char* id, const juce::String& name, juce::Rectangle<float> r);
    TrRouteLamp& lamp (const char* id, int value, float cx, float cy, const juce::String& label = {});
    void updateScope (int which, bool slow);
    void updateDimming();
    void updatePresetMenu();

    TroikaAudioProcessor& proc;
    TrLookAndFeel lnf;
    Backdrop backdrop;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::pair<juce::String, juce::Component*>> byId;
    juce::Slider shape[3];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> shapeAtt[3];
    juce::ComboBox presetMenu, zoomMenu;
    TrMenu* qualityMenu = nullptr;
    float shownCoarse[3] = { 1.0e9f, 1.0e9f, 1.0e9f };
    int shownWave[3] = { -1, -1, -1 };
    bool shownLow[3] = { false, false, false };
    int shownPresetId = -2;
    static constexpr int kScopeW = 181;                           // osc scope columns (panel units)
    static constexpr int kMixW = 112;                             // mix scope columns
    std::array<std::array<float, kScopeW + 1>, 3> scopeLine {};   // the three waves, -1..+1
    std::array<float, kMixW + 1> mixLine {};
    float mixGain = 1.0f;
};

class TroikaAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit TroikaAudioProcessorEditor (TroikaAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    TroikaPanel& getPanel() { return panel; }

private:
    void applyZoom (int zoomIndex);
    TroikaAudioProcessor& proc;
    TroikaPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TroikaAudioProcessorEditor)
};
