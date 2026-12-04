#include "PluginEditor.h"

using namespace TrStyle;
using Kind = TrSegments::Kind;

namespace
{
    // Section geometry (panel units), shared by the controls and the artwork. Same numbers as the approved draft.
    constexpr float kOX[3] = { 14.5f, 233.5f, 452.5f };
    constexpr float kOW = 213.0f, kOY = 90.5f, kOH = 236.0f;
    constexpr float kTR[3] = { 121.0f, 340.0f, 559.0f };       // each oscillator's output line ("trunk")
    constexpr float kTuneCy = kOY + 46.0f;
    constexpr float kCoarseX = 36.0f, kFineX = 86.0f, kFmX = 128.0f, kOptX = 148.0f;   // from the frame's left edge
    constexpr float kWaveTitleY = kOY + 108.0f, kListY = kOY + 114.0f;
    constexpr float kFaderY = kOY + 156.0f, kFaderX = 14.0f, kFaderW12 = 184.0f, kFaderW3 = 124.0f, kThumb = 6.0f;
    constexpr float kEndLabelY = kOY + 184.0f;
    constexpr float kPwmX = 176.0f, kPwmCy = kOY + 154.0f;
    constexpr float kScopeX = 12.0f, kScopeY = kOY + 192.0f, kScopeH = 32.0f, kScopeWidth = 189.0f;

    constexpr float kRY = kOY + kOH + 6.0f, kRH = 170.0f;
    constexpr float kRowY[7] = { kRY + 30, kRY + 47, kRY + 64, kRY + 90, kRY + 107, kRY + 124, kRY + 150 };
    constexpr float kRowStart = 106.0f, kRowEnd = kTR[2] + 14.0f, kPwmRowEnd = 603.0f;
    constexpr float kEnvLampX = 398.0f, kWheelLampX = 444.0f, kAmountX = 616.0f;

    constexpr float kMY = kRY + kRH + 6.0f, kMH = 92.0f;
    constexpr float kLvCy = kMY + 40.0f, kBus = kMY + 76.0f;
    constexpr float kMixScopeX = 170.0f, kMixScopeY = kMY + 16.0f, kMixScopeW = 120.0f, kMixScopeH = 38.0f;
    constexpr float kVolumeX = 630.0f, kAmpX = 598.0f;

    constexpr float kBY = kMY + kMH + 6.0f, kBH = 110.0f;
    constexpr float kAX = 376.5f;
    constexpr float kGlideX = 303.0f, kDriftX = 345.0f;

    const char* const kWaveLists[3][2] = { { "SINE \xc2\xb7 TRI", "RAMP \xc2\xb7 SQUARE" },
                                           { "SINE \xc2\xb7 SQUARE", "TRI \xc2\xb7 RAMP" },
                                           { "SINE \xc2\xb7 RAMP", "PULSE \xc2\xb7 PWM" } };
    const char* const kEnds[3][2][2] = { { { "SINE", "TRI" }, { "RAMP", "SQUARE" } },
                                         { { "SINE", "SQUARE" }, { "TRI", "RAMP" } },
                                         { { "SINE", "RAMP" }, { "SINE", "RAMP" } } };

    float faderWidth (int o) { return o == 2 ? kFaderW3 : kFaderW12; }

    juce::String semisText (float v)
    {
        const bool whole = std::fabs (v - std::round (v)) < 0.005f;
        const juce::String num = whole ? juce::String (juce::roundToInt (v)) : juce::String (v, 2);
        return (v > 0.0049f ? "+" : "") + num + " st";
    }

    // Low range: the oscillator's speed (0.064 .. 16 Hz at Coarse -48 .. +48 with Keys off).
    juce::String hzText (float hz)
    {
        const int decimals = hz < 0.1f ? 3 : (hz < 10.0f ? 2 : 1);
        return juce::String (hz, decimals) + " Hz";
    }

    // The frame of a section with its title set into the top line.
    void frame (juce::Graphics& g, float x, float y, float w, float h, const juce::String& title)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (x, y, w, h, 10.0f, 0.9f);
        const float tw = widthOf (title, capsFont());
        const float tx = x + 18.0f;
        g.setColour (panel());
        g.fillRect (tx - 6.0f, y - 5.0f, tw + 12.0f, 10.0f);
        textIn (g, title, capsFont(), tx, y + 4.0f, goldText(), juce::Justification::centredLeft);
    }

    void node (juce::Graphics& g, float x, float y)
    {
        g.setColour (panel());
        g.fillEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f);
        g.setColour (gold());
        g.drawEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f, 0.9f);
    }

    void stroke (juce::Graphics& g, float x1, float y1, float x2, float y2)
    {
        g.setColour (gold());
        if (x1 == x2) g.fillRect (x1 - 0.45f, juce::jmin (y1, y2), 0.9f, std::fabs (y2 - y1));
        else          g.fillRect (juce::jmin (x1, x2), y1 - 0.45f, std::fabs (x2 - x1), 0.9f);
    }

    // A horizontal gold line that hops (a small arch) over the vertical line at x = hop.
    void rowLine (juce::Graphics& g, float y, float x1, float x2, float hop)
    {
        constexpr float r = 4.0f;
        juce::Path p;
        p.startNewSubPath (x1, y);
        if (hop > x1 && hop < x2)
        {
            p.lineTo (hop - r, y);
            p.addCentredArc (hop, y, r, r, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi);
        }
        p.lineTo (x2, y);
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (0.9f));
    }

    void label (juce::Graphics& g, const char* s, float x, float y, juce::Justification j = juce::Justification::centred,
                juce::Colour c = text())
    {
        textIn (g, s, labelFont(), x, y, c, j);
    }

    void rowTitle (juce::Graphics& g, const char* s, float x, float y, juce::Justification j = juce::Justification::centredLeft)
    {
        textIn (g, s, rowFont(), x, y, goldText(), j);
    }

    void scopeBox (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xFF0F0F11));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (gold().withAlpha (0.45f));
        g.drawRoundedRectangle (r.reduced (0.4f), 4.0f, 0.8f);
        g.setColour (text().withAlpha (0.10f));
        g.fillRect (r.getX() + 4.0f, r.getCentreY() - 0.3f, r.getWidth() - 8.0f, 0.6f);
    }

    juce::Rectangle<float> oscScope (int o) { return { kOX[o] + kScopeX, kScopeY, kScopeWidth, kScopeH }; }
    juce::Rectangle<float> mixScope() { return { kMixScopeX, kMixScopeY, kMixScopeW, kMixScopeH }; }
    juce::Rectangle<float> coarseValue (int o) { return { kOX[o] + kCoarseX - 32.0f, kTuneCy + 37.0f, 64.0f, 13.0f }; }
    juce::Rectangle<float> endLabels (int o) { return { kOX[o] + kFaderX, kEndLabelY - 10.0f, faderWidth (o), 13.0f }; }
}

// ================================================================================================ panel

TroikaPanel::TroikaPanel (TroikaAudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    auto& st = proc.getValueTreeState();
    using namespace TrParams;

    // The fixed artwork, drawn once into a stored picture
    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // Header: Zoom
    for (int i = 0; i < TroikaAudioProcessor::kNumZooms; ++i)
        zoomMenu.addItem ("ZOOM " + juce::String (juce::roundToInt (TroikaAudioProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
    zoomMenu.setBounds (564, 14, 96, 22);
    zoomMenu.setName ("Zoom");
    zoomMenu.onChange = [this]
    {
        const int z = zoomMenu.getSelectedId() - 1;
        if (z >= 0 && onZoomChosen) onZoomChosen (z);
    };
    addAndMakeVisible (zoomMenu);

    // Preset row: the Preset menu (Init + the factory presets) and the Quality menu
    presetMenu.setName ("Preset");
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetMenu.addItem (proc.getProgramName (i), i + 1);
    presetMenu.setBounds (30, 58, 420, 22);
    addAndMakeVisible (presetMenu);
    presetMenu.onChange = [this]
    {
        const int id = presetMenu.getSelectedId();
        if (id > 0) proc.setCurrentProgram (id - 1);
    };
    updatePresetMenu();
    auto& q = menu (quality, "Quality", { 552, 58, 100, 22 });
    qualityMenu = &q;
    q.changeItemText (3, "8x heavy");                                 // the list's third entry (8x) is the CPU-hungry one

    // The three oscillators
    for (int o = 0; o < 3; ++o)
    {
        const float fx = kOX[o];
        knob (oscId (o, Coarse), fx + kCoarseX, kTuneCy, 21);
        knob (oscId (o, Fine), fx + kFineX, kTuneCy, 14);
        knob (oscId (o, Fm), fx + kFmX, kTuneCy, 14);
        segs (oscId (o, Keys), { "KEYS" }, { fx + kOptX, kTuneCy - 18, TrSegments::optionWidth ("KEYS"), 18 }, Kind::Option);
        segs (oscId (o, Low), { "LOW" }, { fx + kOptX, kTuneCy, TrSegments::optionWidth ("LOW"), 18 }, Kind::Option);
        segs (oscId (o, Wave), { juce::String::fromUTF8 (kWaveLists[o][0]), juce::String::fromUTF8 (kWaveLists[o][1]) },
              { fx + 12, kListY, 140, 30 }, Kind::List);

        auto& f = shape[o];
        f.setSliderStyle (juce::Slider::LinearHorizontal);
        f.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        f.setBounds (juce::roundToInt (fx + kFaderX), juce::roundToInt (kFaderY), juce::roundToInt (faderWidth (o)), 20);
        f.setName (oscId (o, Shape));
        addAndMakeVisible (f);
        shapeAtt[o] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (st, oscId (o, Shape), f);
        if (auto* prm = st.getParameter (oscId (o, Shape)))
            f.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
        f.setVelocityModeParameters (0.6, 1, 0.0, true, juce::ModifierKeys::shiftModifier);   // hold Shift for fine moves
        byId.push_back ({ oscId (o, Shape), &f });
    }
    knob (o3Pwm, kOX[2] + kPwmX, kPwmCy, 14);

    // Routes: one lamp where each row crosses another oscillator's line
    for (int dest = 0; dest < 3; ++dest)
        for (int entry = 1; entry <= 2; ++entry)
        {
            const int src = troika::routeSource (dest, entry);
            lamp (oscId (dest, FmFrom), entry, kTR[src], kRowY[dest]);
            lamp (oscId (dest, SyncFrom), entry, kTR[src], kRowY[3 + dest]);
        }
    lamp (o3PwmFrom, troika::PwmOsc1, kTR[0], kRowY[6]);
    lamp (o3PwmFrom, troika::PwmOsc2, kTR[1], kRowY[6]);
    lamp (o3PwmFrom, troika::PwmEnvelope, kEnvLampX, kRowY[6], "ENV");
    lamp (o3PwmFrom, troika::PwmModWheel, kWheelLampX, kRowY[6], "WHEEL");
    knob (o3PwmAmount, kAmountX, kRowY[6], 11);
    segs (TrParams::fmType, { "LIN", "TZ" }, { 590, kRY + 41, 60, 30 }, Kind::List);

    // Mixer
    for (int o = 0; o < 3; ++o)
        knob (oscId (o, Level), kTR[o], kLvCy, 16);
    knob (TrParams::volume, kVolumeX, kLvCy + 4, 17);

    // Pitch and voices
    menu (TrParams::voices, "Voices", { 30, kBY + 31, 92, 20 });
    segs (pitchSnap, { "OFF", "SEMI", "STEPS" }, { 136, kBY + 31, 216, 20 }, Kind::Pill);
    menu (pitchScale, "Scale", { 30, kBY + 75, 175, 20 });
    menu (pitchKey, "Key", { 217, kBY + 75, 60, 20 });
    knob (TrParams::glide, kGlideX, kBY + 80, 12);
    knob (TrParams::drift, kDriftX, kBY + 80, 12);

    // Envelope and amp
    const char* env[4] = { envAttack, envDecay, envSustain, envRelease };
    for (int k = 0; k < 4; ++k)
        knob (env[k], kAX + 28 + 36.0f * (float) k, kBY + 40, 12);
    knob (TrParams::velocity, kAX + 186, kBY + 40, 12);
    segs (TrParams::ampMode, { "ENV", "DRONE" }, { kAX + 14, kBY + 78, 128, 20 }, Kind::Pill);

    updateDimming();
    proc.setScopeActive (true);          // the engine records the scopes while the panel is open
    timerCallback();
    startTimerHz (30);
}

TroikaPanel::~TroikaPanel()
{
    proc.setScopeActive (false);
    stopTimer();
    setLookAndFeel (nullptr);
}

// The Preset menu shows the entry chosen last ("Custom" for a project saved before presets existed).
void TroikaPanel::updatePresetMenu()
{
    const int shown = proc.shownPreset();
    if (shown >= 0)
        presetMenu.setSelectedId (shown + 1, juce::dontSendNotification);
    else
    {
        presetMenu.setSelectedId (0, juce::dontSendNotification);
        presetMenu.setText ("Custom", juce::dontSendNotification);
    }
    shownPresetId = shown;
}

juce::Component* TroikaPanel::findControl (const juce::String& id) const
{
    for (const auto& [name, c] : byId)
        if (name == id) return c;
    return nullptr;
}

TrKnob& TroikaPanel::knob (const char* id, float cx, float cy, float ring)
{
    auto k = std::make_unique<TrKnob> (proc.getValueTreeState(), id);
    // the bounds hold the gold range arc too (it is drawn by the knob, so it dims with it)
    k->setBounds (juce::Rectangle<float> (cx - ring - 2.0f, cy - ring - 2.0f, 2.0f * ring + 4.0f, 2.0f * ring + 4.0f).toNearestInt());
    k->setName (id);
    addAndMakeVisible (*k);
    auto& r = *k;
    byId.push_back ({ id, k.get() });
    owned.push_back (std::move (k));
    return r;
}

TrSegments& TroikaPanel::segs (const char* id, juce::StringArray labels, juce::Rectangle<float> r, Kind kind)
{
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (p != nullptr);
    auto s = std::make_unique<TrSegments> (*p, std::move (labels), kind);
    s->setBounds (r.toNearestInt());
    s->setName (id);
    addAndMakeVisible (*s);
    auto& ref = *s;
    byId.push_back ({ id, s.get() });
    owned.push_back (std::move (s));
    return ref;
}

TrMenu& TroikaPanel::menu (const char* id, const juce::String& name, juce::Rectangle<float> r)
{
    auto m = std::make_unique<TrMenu> (proc.getValueTreeState(), id, name);
    m->setBounds (r.toNearestInt());
    addAndMakeVisible (*m);
    auto& ref = *m;
    byId.push_back ({ id, m.get() });
    owned.push_back (std::move (m));
    return ref;
}

TrRouteLamp& TroikaPanel::lamp (const char* id, int value, float cx, float cy, const juce::String& text)
{
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (p != nullptr);
    auto l = std::make_unique<TrRouteLamp> (*p, value, text);
    l->setBounds (juce::Rectangle<float> (cx - TrRouteLamp::kLampX, cy - 7.0f, TrRouteLamp::widthFor (text), 14.0f).toNearestInt());
    l->setName (juce::String (id) + ":" + juce::String (value));
    addAndMakeVisible (*l);
    auto& ref = *l;
    byId.push_back ({ juce::String (id) + ":" + juce::String (value), l.get() });
    owned.push_back (std::move (l));
    return ref;
}

void TroikaPanel::attachPopups (juce::Component* parent)
{
    for (auto& c : owned)
        if (auto* k = dynamic_cast<TrKnob*> (c.get()))
            k->setPopupDisplayEnabled (true, true, parent);
    for (auto& f : shape)
        f.setPopupDisplayEnabled (true, true, parent);
}

// A control that does nothing at the moment is dimmed (it still works, so it can be set up in advance).
void TroikaPanel::updateDimming()
{
    const auto P = proc.readParams();
    auto dim = [this] (const juce::String& id, bool off)
    {
        if (auto* c = findControl (id)) setDim (*c, off);
    };
    using namespace TrParams;
    for (int o = 0; o < 3; ++o)
    {
        dim (oscId (o, Fm), P.osc[o].fmFrom == 0);                     // FM depth with no FM route
        dim (oscId (o, Level), P.osc[o].low);                          // Low range: the oscillator only modulates
    }
    const bool pulse = P.osc[2].wave == troika::WaveDown;
    dim (oscId (2, Shape), pulse);                                     // Osc 3 pulse: the crossfader does nothing
    dim (o3Pwm, ! pulse);                                              // ... and PWM only works on the pulse
    for (int v = 1; v <= 4; ++v) dim (juce::String (o3PwmFrom) + ":" + juce::String (v), ! pulse);
    dim (o3PwmAmount, ! pulse || P.pwmFrom == 0);
    const bool drone = P.ampMode == troika::AmpDrone;                  // Drone: no envelope, no velocity, one voice
    for (const char* id : { envAttack, envDecay, envSustain, envRelease, TrParams::velocity, TrParams::voices })
        dim (id, drone);
}

// Reads the newest part of one wave's recording and turns it into points: a steady picture of one or two cycles
// (starting at a rising crossing of the average), or, for signals too slow for that, the newest 1024 samples.
// (COMPLICATOR's scope.)
void TroikaPanel::updateScope (int which, bool slow)
{
    if (slow)
    {
        // Low range: the slow recording (about the last 2 seconds), shown whole, newest on the right
        constexpr int S = troika::Engine::kSlowScopeSize;
        float sl[S];
        proc.getEngine().scopeCopySlow (which, sl, S);
        auto* line = scopeLine[(size_t) which].data();
        for (int i = 0; i <= kScopeW; ++i)
        {
            const double pos = (double) (S - 1) * (double) i / (double) kScopeW;
            const int k = juce::jlimit (0, S - 2, (int) pos);
            const float fr = (float) (pos - (double) k);
            line[i] = sl[k] + (sl[k + 1] - sl[k]) * fr;
        }
        return;
    }
    constexpr int N = 2048;
    float raw[N];
    proc.getEngine().scopeCopy (which, raw, N);

    double mean = 0.0, peakV = 0.0;
    for (float v : raw) { mean += (double) v; peakV = std::max (peakV, (double) std::fabs (v)); }
    mean /= (double) N;

    double first = -1.0, last = -1.0;
    int count = 0;
    const double hyst = which == 3 ? 0.02 * std::max (peakV, 1.0e-4) : 0.02;
    bool below = raw[0] < mean - hyst;
    for (int i = 1; i < N; ++i)
    {
        if (raw[i] < mean - hyst) below = true;
        else if (below && raw[i] >= mean)
        {
            const double pos = (double) (i - 1) + (mean - raw[i - 1]) / std::max (1.0e-9, (double) raw[i] - raw[i - 1]);
            if (first < 0.0) first = pos;
            last = pos;
            ++count;
            below = false;
        }
    }
    double start = (double) (N - 1024), window = 1024.0;
    if (count >= 2)
    {
        const double period = (last - first) / (double) (count - 1);
        const int cycles = std::min (2, (int) std::floor (((double) N - 2.0 - first) / period));
        if (period >= 4.0 && cycles >= 1) { start = first; window = period * (double) cycles; }
    }

    auto fill = [&] (float* line, int w, float gain)
    {
        for (int i = 0; i <= w; ++i)
        {
            const double pos = start + window * (double) i / (double) w;
            const int k = juce::jlimit (0, N - 2, (int) pos);
            const float fr = (float) (pos - (double) k);
            line[i] = (raw[k] + (raw[k + 1] - raw[k]) * fr) * gain;
        }
    };
    if (which < 3)
        fill (scopeLine[(size_t) which].data(), kScopeW, 1.0f);
    else
    {
        // the mix is scaled to fit (it can be quiet or loud); the scale follows slowly
        const float want = peakV > 1.0e-4 ? (float) (0.95 / peakV) : mixGain;
        mixGain += 0.3f * (juce::jlimit (0.5f, 200.0f, want) - mixGain);
        fill (mixLine.data(), kMixW, mixGain);
    }
}

// The areas redrawn 30 times a second (panel units): the four scopes, the three Coarse values, the fader end labels.
juce::Array<juce::Rectangle<int>> TroikaPanel::liveAreas()
{
    juce::Array<juce::Rectangle<int>> a;
    for (int o = 0; o < 3; ++o) a.add (oscScope (o).expanded (1.0f).getSmallestIntegerContainer());     // 0..2
    a.add (mixScope().expanded (1.0f).getSmallestIntegerContainer());                                   // 3
    for (int o = 0; o < 3; ++o) a.add (coarseValue (o).getSmallestIntegerContainer());                 // 4..6
    for (int o = 0; o < 3; ++o) a.add (endLabels (o).getSmallestIntegerContainer());                   // 7..9
    return a;
}

void TroikaPanel::timerCallback()
{
    {
        const auto t = qualityMenu->getItemText (qualityMenu->getSelectedItemIndex());     // "8x heavy" also on the closed menu
        if (t.isNotEmpty() && qualityMenu->getText() != t) qualityMenu->setText (t, juce::dontSendNotification);
    }
    if (proc.shownPreset() != shownPresetId) updatePresetMenu();
    updateDimming();
    const auto areas = liveAreas();
    const auto P = proc.readParams();
    for (int o = 0; o < 3; ++o)
    {
        // the value under Coarse: the offset played, or in Low range the speed in Hz
        const float c = P.osc[o].low ? proc.getEngine().playedHz (o) : proc.getEngine().playedCoarse (o);
        const float tol = P.osc[o].low ? 0.0005f + 0.002f * std::fabs (c) : 0.004f;
        if (P.osc[o].low != shownLow[o] || std::fabs (c - shownCoarse[o]) > tol)
        {
            shownCoarse[o] = c; shownLow[o] = P.osc[o].low;
            repaint (areas[4 + o]);
        }
        if (P.osc[o].wave != shownWave[o]) { shownWave[o] = P.osc[o].wave; repaint (areas[7 + o]); }
    }
    for (int w = 0; w < 4; ++w)
    {
        updateScope (w, w < 3 && P.osc[w].low);
        repaint (areas[w]);
    }
}

// ------------------------------------------------------------------------------------------------ fixed artwork

std::vector<juce::Rectangle<float>> TroikaPanel::fixedTextBoxes()
{
    std::vector<juce::Rectangle<float>> boxes;
    textLog() = &boxes;
    juce::Image img (juce::Image::ARGB, panelW, panelH, true);
    juce::Graphics g (img);
    paintArt (g);
    textLog() = nullptr;
    return boxes;
}

void TroikaPanel::paintArt (juce::Graphics& g)
{
    using J = juce::Justification;
    g.setColour (panel());
    g.fillRoundedRectangle (0.0f, 0.0f, (float) panelW, (float) panelH, 12.0f);

    // Header
    textIn (g, "TRIUNE", titleFont(), 340.0f, titleBaseline, goldText(), J::centred);
    g.setColour (gold());
    g.fillRect (132.0f, 24.6f, ornamentLeftEnd - 132.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 548.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (130.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (546.2f, 23.2f, 3.6f, 3.6f);
    textIn (g, "PARTICLEDOTS", font (11.0f, false, 2.5f), 22.0f, 29.0f, muted(), J::centredLeft);

    // Preset row
    frame (g, 14.5f, 48.5f, 651.0f, 36.0f, juce::String::fromUTF8 ("PRESET  \xc2\xb7  QUALITY"));
    rowTitle (g, "QUALITY", 542.0f, 73.5f, J::centredRight);

    // The trunks: each oscillator's output runs down through the routes into its Level
    for (int o = 0; o < 3; ++o)
        stroke (g, kTR[o], kScopeY + kScopeH, kTR[o], kLvCy - 18.0f);

    // Oscillators
    for (int o = 0; o < 3; ++o)
    {
        const float fx = kOX[o];
        frame (g, fx, kOY, kOW, kOH, "OSC " + juce::String (o + 1));
        label (g, "COARSE", fx + kCoarseX, kTuneCy + 35.0f);
        label (g, "FINE", fx + kFineX, kTuneCy + 35.0f);
        label (g, "FM", fx + kFmX, kTuneCy + 35.0f);
        rowTitle (g, "WAVE", fx + 14.0f, kWaveTitleY);
        if (o == 2)
            label (g, "PWM", fx + kPwmX, kEndLabelY);
        scopeBox (g, oscScope (o));
        node (g, kTR[o], kScopeY + kScopeH);
    }

    // Routes: a row per destination; it hops over its own oscillator's line; lamps sit where it crosses the others
    frame (g, 14.5f, kRY, 651.0f, kRH, "ROUTES");
    for (int s = 0; s < 3; ++s)
        textIn (g, "FROM " + juce::String (s + 1), font (9.0f, false, 0.8f), kTR[s] + 7.0f, kRY + 16.0f, muted(), J::centredLeft);
    const char* groups[3] = { "FM", "SYNC", "PWM" };
    for (int r = 0; r < 7; ++r)
    {
        const int dest = r < 6 ? r % 3 : 2;
        if (r == 0 || r == 3 || r == 6) rowTitle (g, groups[r / 3], 26.0f, kRowY[r] + 4.0f);
        label (g, ("OSC " + juce::String (dest + 1)).toRawUTF8(), 98.0f, kRowY[r] + 3.5f, J::centredRight);
        rowLine (g, kRowY[r], kRowStart, r == 6 ? kPwmRowEnd : kRowEnd, kTR[dest]);
    }
    rowTitle (g, "FM TYPE", 594.0f, kRY + 34.0f);
    label (g, "AMOUNT", kAmountX, kRowY[6] - 19.0f);

    // Mixer: the levels run into the mix line, then the amp, then Volume
    frame (g, 14.5f, kMY, 651.0f, kMH, "MIXER");
    for (int o = 0; o < 3; ++o)
    {
        label (g, ("LEVEL " + juce::String (o + 1)).toRawUTF8(), kTR[o], kLvCy + 30.0f);
        stroke (g, kTR[o], kLvCy + 33.0f, kTR[o], kBus);
    }
    scopeBox (g, mixScope());
    textIn (g, "MIX", font (9.0f, false, 1.4f), kMixScopeX + 8.0f, kMY + 66.0f, muted(), J::centredLeft);
    stroke (g, kTR[0], kBus, kVolumeX, kBus);
    stroke (g, kMixScopeX + kMixScopeW * 0.5f, kMixScopeY + kMixScopeH, kMixScopeX + kMixScopeW * 0.5f, kBus);
    for (int o = 0; o < 3; ++o) node (g, kTR[o], kBus);
    node (g, kMixScopeX + kMixScopeW * 0.5f, kBus);
    rowTitle (g, "VOLUME", kVolumeX, kMY + 20.0f, J::centred);
    stroke (g, kVolumeX, kLvCy + 4.0f + 19.0f, kVolumeX, kBus);
    node (g, kVolumeX, kBus);
    textIn (g, "AMP", font (10.0f, false, 1.4f), kAmpX - 6.0f, kBus + 13.0f, goldText(), J::centredRight);

    // Pitch and voices
    frame (g, 14.5f, kBY, 356.0f, kBH, "PITCH AND VOICES");
    rowTitle (g, "VOICES", 30.0f, kBY + 24.0f);
    rowTitle (g, "PITCH SNAP", 136.0f, kBY + 24.0f);
    rowTitle (g, "SCALE", 30.0f, kBY + 68.0f);
    rowTitle (g, "KEY", 217.0f, kBY + 68.0f);
    label (g, "GLIDE", kGlideX, kBY + 104.0f);
    label (g, "DRIFT", kDriftX, kBY + 104.0f);

    // Envelope and amp: the envelope works the amp on the mix line
    frame (g, kAX, kBY, 289.0f, kBH, juce::String::fromUTF8 ("ENVELOPE  \xc2\xb7  AMP"));
    const char* env[4] = { "A", "D", "S", "R" };
    for (int k = 0; k < 4; ++k) label (g, env[k], kAX + 28.0f + 36.0f * (float) k, kBY + 65.0f);
    label (g, "VELOCITY", kAX + 186.0f, kBY + 65.0f);
    stroke (g, kAX + 142.0f, kBY + 88.0f, kAmpX, kBY + 88.0f);
    stroke (g, kAmpX, kBus, kAmpX, kBY + 88.0f);
    node (g, kAX + 142.0f, kBY + 88.0f);
    node (g, kAmpX, kBus);
}

// ------------------------------------------------------------------------------------------------ live drawing

void TroikaPanel::paintOverChildren (juce::Graphics& g)
{
    auto trace = [&g] (juce::Rectangle<float> sc, const float* pts, int w, float alpha)
    {
        juce::Path path;
        for (int i = 0; i <= w; ++i)
        {
            const float v = juce::jlimit (-1.15f, 1.15f, pts[i]);
            const juce::Point<float> pt (sc.getX() + 4.0f + (float) i, sc.getCentreY() - v * sc.getHeight() * 0.38f);
            if (i == 0) path.startNewSubPath (pt); else path.lineTo (pt);
        }
        g.setColour (text().withAlpha (0.85f * alpha));
        g.strokePath (path, juce::PathStrokeType (1.3f));
    };
    for (int o = 0; o < 3; ++o)
    {
        trace (oscScope (o), scopeLine[(size_t) o].data(), kScopeW, 1.0f);
        // the Coarse value (the offset really played, after Pitch Snap / Scale), or in Low range the speed in Hz
        const float cv = shownCoarse[o] > 1.0e8f ? 0.0f : shownCoarse[o];
        textIn (g, shownLow[o] ? hzText (cv) : semisText (cv), font (10.0f, false, 0.2f),
                kOX[o] + kCoarseX, kTuneCy + 47.0f, muted(), juce::Justification::centred);
        // the crossfader's two ends: the pair the Wave toggle has chosen (dimmed with the fader on Osc 3's pulse)
        const int w = juce::jlimit (0, 1, shownWave[o] < 0 ? 0 : shownWave[o]);
        const auto r = endLabels (o);
        const juce::Colour c = muted().withAlpha (o == 2 && w == 1 ? dimAlpha : 1.0f);
        textIn (g, kEnds[o][w][0], font (9.5f, false, 0.8f), r.getX() + kThumb, kEndLabelY, c, juce::Justification::centredLeft);
        textIn (g, kEnds[o][w][1], font (9.5f, false, 0.8f), r.getRight() - kThumb, kEndLabelY, c, juce::Justification::centredRight);
    }
    trace (mixScope(), mixLine.data(), kMixW, 1.0f);
}

// ================================================================================================ editor

TroikaAudioProcessorEditor::TroikaAudioProcessorEditor (TroikaAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.attachPopups (this);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void TroikaAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = TroikaAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void TroikaAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (window());
}

void TroikaAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) panelW;
    panel.setTransform (juce::AffineTransform::scale (s));
}
