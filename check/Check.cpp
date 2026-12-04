// TroikaCheck: runs the plugin layer without a host.
//
//   1. The list of controls is exactly the stored one (golden/layout-0.1.0.txt: ids, order, version, ranges, defaults,
//      menu lists). From 0.1.0 on nothing may be renamed, reordered, re-ranged or removed; new controls only at the end.
//   2. Saved projects: this version's state comes back exactly (with the zoom), and a project saved by every earlier
//      version (golden/state-<version>.xml, written once by that version) loads with every control as it was saved.
//   3. The programs (Preset menu): Init sets every control to its default, each factory preset sets exactly what the
//      engine's Presets.h says; none touches Pitch Snap, Scale, Key or Quality; the chosen preset is saved with the
//      project (a 0.1.0 project shows "Custom").
//   4. Quality 2x / 4x / 8x: every setting is audible at the same loudness; changing it while playing does not click.
//   5. The panel: opens at every zoom with the right window size; "TRIUNE" fits between its ornaments at every zoom
//      (measured in the drawn pixels); every text fits and none touches another; no controls overlap; every menu entry
//      and switch label fits; nothing is dimmed or switched off at first load except what does nothing yet; the Preset
//      menu, Low (dims the Level, shows the speed in Hz), the route lamps and the Zoom menu work; the panel stops
//      recording when it closes.
//   6. Drawing: the fixed artwork is a stored picture; the live update costs much less than drawing the whole panel.
//   7. Heavy random automation through the plugin stays finite and bounded.
//   8. CPU of the whole plugin layer (information).
//
// The build workflow runs it on every push and fails if any check fails. "--snapshot <folder>" writes panel pictures.

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include <troika/Presets.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <vector>

using namespace troika;

static int checks = 0, failures = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static constexpr int kShippedControls = 48;                   // 0.1.0 (0.2.0 added none)
static const char* const kVersions[] = { "0.1.0", "0.2.0" };  // every version whose saved state is stored in golden/
static constexpr int kGoldenPreset = 5;                       // the preset chosen in state-0.2.0.xml (then every control moved)

static std::vector<juce::RangedAudioParameter*> allParams (TroikaAudioProcessor& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base))
            v.push_back (p);
    return v;
}

static float realValue (juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); }
static void setReal (juce::RangedAudioParameter* p, float v) { p->setValueNotifyingHost (p->convertTo0to1 (v)); }
static juce::RangedAudioParameter* param (TroikaAudioProcessor& proc, const char* id)
{
    return dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
}

// ------------------------------------------------------------------------------------------------ 1. the control list

static juce::StringArray dumpLayout (TroikaAudioProcessor& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 4) << ".." << juce::String (r.end, 4) << " step " << juce::String (r.interval, 4)
             << " | default " << juce::String (p->convertFrom0to1 (p->getDefaultValue()), 4);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

static void testControlList (TroikaAudioProcessor& proc, const juce::File& goldenDir)
{
    const auto now = dumpLayout (proc);
    juce::StringArray old;
    old.addLines (goldenDir.getChildFile ("layout-0.1.0.txt").loadFileAsString());
    old.removeEmptyStrings();
    CHECK (old.size() == kShippedControls, "reference list has %d controls", old.size());
    CHECK (now.size() >= old.size(), "control count %d is smaller than the shipped %d", now.size(), old.size());
    int same = 0;
    for (int i = 0; i < old.size() && i < now.size(); ++i)
    {
        if (old[i] == now[i]) ++same;
        else std::printf ("control %d differs:\n   shipped: %s\n   now:     %s\n", i, old[i].toRawUTF8(), now[i].toRawUTF8());
    }
    CHECK (same == old.size(), "%d of %d controls identical to 0.1.0 (ids, order, version, range, default, menus)", same, old.size());
    for (int i = old.size(); i < now.size(); ++i)
        CHECK (now[i].contains (" v2 "), "control added after 0.1.0 must be version 2: %s", now[i].toRawUTF8());
    // ids: no hyphens, spaces or accents
    for (auto* p : allParams (proc))
        CHECK (p->paramID.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"), "id %s", p->paramID.toRawUTF8());
    std::printf ("control list: %d controls, first %d identical to 0.1.0\n", now.size(), same);
}

// A saved state in the shape this version writes, a preset chosen and then every control at a random value (written
// once per version; an existing file is never replaced).
static void writeGoldenState (const juce::File& goldenDir)
{
    const auto f = goldenDir.getChildFile (juce::String ("state-") + JucePlugin_VersionString + ".xml");
    if (f.existsAsFile()) { std::printf ("%s exists: not replaced\n", f.getFullPathName().toRawUTF8()); return; }
    TroikaAudioProcessor proc;
    proc.setCurrentProgram (kGoldenPreset);
    std::mt19937 g (2026u);
    for (auto* p : allParams (proc))
        p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
    proc.setZoom (3);
    juce::MemoryBlock block;
    proc.getStateInformation (block);
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize()))
    {
        xml->writeTo (f);
        std::printf ("wrote %s\n", f.getFullPathName().toRawUTF8());
    }
}

// ------------------------------------------------------------------------------------------------ 2. saved projects

static void compareAll (TroikaAudioProcessor& a, TroikaAudioProcessor& b, const char* what)
{
    auto pa = allParams (a), pb = allParams (b);
    CHECK (pa.size() == pb.size(), "%s: control count", what);
    int different = 0;
    for (size_t i = 0; i < pa.size() && i < pb.size(); ++i)
        if (std::fabs (realValue (pa[i]) - realValue (pb[i])) > 1.0e-4f)
        {
            ++different;
            std::printf ("  %s: %s is %g, expected %g\n", what, pa[i]->paramID.toRawUTF8(), realValue (pb[i]), realValue (pa[i]));
        }
    CHECK (different == 0, "%s: %d controls changed", what, different);
}

static void testSavedProjects (const juce::File& goldenDir)
{
    // This version: every control random, a zoom chosen
    {
        TroikaAudioProcessor a;
        std::mt19937 g (31u);
        for (auto* p : allParams (a)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        a.setZoom (4);
        juce::MemoryBlock block;
        a.getStateInformation (block);
        TroikaAudioProcessor b;
        b.setStateInformation (block.getData(), (int) block.getSize());
        compareAll (a, b, "project saved by this version");
        CHECK (b.getZoom() == 4, "zoom saved with the project (%d)", b.getZoom());
    }
    // Every earlier version: its stored state file, loaded control by control
    for (const char* version : kVersions)
    {
        const auto f = goldenDir.getChildFile (juce::String ("state-") + version + ".xml");
        auto xml = juce::XmlDocument::parse (f);
        CHECK (xml != nullptr, "stored state of %s exists (%s)", version, f.getFullPathName().toRawUTF8());
        if (xml == nullptr) continue;
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (*xml, block);
        TroikaAudioProcessor loaded;
        loaded.setStateInformation (block.getData(), (int) block.getSize());
        int checked = 0, wrong = 0;
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
        {
            auto* p = param (loaded, e->getStringAttribute ("id").toRawUTF8());
            if (p == nullptr) { ++wrong; std::printf ("  %s: control %s is gone\n", version, e->getStringAttribute ("id").toRawUTF8()); continue; }
            ++checked;
            const float want = (float) e->getDoubleAttribute ("value");
            if (std::fabs (realValue (p) - want) > 1.0e-4f) { ++wrong; std::printf ("  %s: %s is %g, saved %g\n", version, p->paramID.toRawUTF8(), realValue (p), want); }
        }
        CHECK (checked >= kShippedControls && wrong == 0, "project saved by %s: %d controls restored, %d wrong", version, checked, wrong);
        CHECK (loaded.getZoom() == (xml->hasAttribute ("zoom") ? xml->getIntAttribute ("zoom") : TroikaAudioProcessor::kDefaultZoom), "%s: zoom", version);
        // the Preset menu: 0.1.0 had no presets ("Custom"); 0.2.0 saved the preset chosen
        const int wantPreset = juce::String (version) == "0.1.0" ? -1 : kGoldenPreset;
        CHECK (loaded.shownPreset() == wantPreset, "%s: the Preset menu shows %d (%d)", version, wantPreset, loaded.shownPreset());
        if (wantPreset < 0)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (loaded.createEditor());
            auto* e = dynamic_cast<TroikaAudioProcessorEditor*> (ed.get());
            CHECK (e != nullptr && e->getPanel().getPresetMenu().getText() == "Custom", "%s: the Preset menu reads Custom", version);
        }
        std::printf ("saved project of %s: %d controls restored exactly\n", version, checked);
    }
    // A fresh instance plays at 4x and opens at 100 %
    TroikaAudioProcessor fresh;
    CHECK (fresh.readParams().quality == 1 && Engine::factorFor (fresh.readParams().quality) == 4, "default Quality is 4x");
    CHECK (fresh.getZoom() == TroikaAudioProcessor::kDefaultZoom && TroikaAudioProcessor::kZooms[fresh.getZoom()] == 1.0f, "default zoom 100%%");
}

// ------------------------------------------------------------------------------------------------ 3. Init

static void testInit()
{
    TroikaAudioProcessor proc;
    // the control defaults are the engine's first-load settings
    {
        const Params want, got = proc.readParams();
        auto near = [] (float x, float y) { return std::fabs (x - y) < 1.0e-5f; };   // (stored as 0..1, so a rounding apart)
        bool same = true;
        for (int o = 0; o < 3; ++o)
        {
            const auto &a = want.osc[o], &b = got.osc[o];
            same = same && near (a.coarse, b.coarse) && near (a.fine, b.fine) && near (a.fm, b.fm) && a.keys == b.keys && a.low == b.low
                && a.wave == b.wave && near (a.shape, b.shape) && a.fmFrom == b.fmFrom && a.syncFrom == b.syncFrom && near (a.level, b.level);
        }
        same = same && near (want.pwm, got.pwm) && want.pwmFrom == got.pwmFrom && near (want.pwmAmount, got.pwmAmount) && want.fmType == got.fmType
            && want.voices == got.voices && want.snap == got.snap && want.scale == got.scale && want.key == got.key
            && near (want.envAttack, got.envAttack) && near (want.envDecay, got.envDecay) && near (want.envSustain, got.envSustain)
            && near (want.envRelease, got.envRelease) && want.ampMode == got.ampMode && near (want.velocity, got.velocity)
            && near (want.volume, got.volume) && want.quality == got.quality;
        if (! same)
            for (int o = 0; o < 3; ++o)
                std::printf ("  osc %d: coarse %g/%g fine %g/%g level %g/%g shape %g/%g wave %d/%d\n", o + 1, want.osc[o].coarse, got.osc[o].coarse,
                             want.osc[o].fine, got.osc[o].fine, want.osc[o].level, got.osc[o].level, want.osc[o].shape, got.osc[o].shape, want.osc[o].wave, got.osc[o].wave);
        CHECK (same, "the control defaults are the engine's first-load settings");
    }
    setReal (param (proc, "pitchSnap"), 2.0f);
    setReal (param (proc, "pitchScale"), 5.0f);
    setReal (param (proc, "pitchKey"), 7.0f);
    setReal (param (proc, "quality"), 2.0f);
    std::mt19937 g (100u);
    for (auto* p : allParams (proc))
    {
        const juce::String id = p->paramID;
        if (id == "pitchSnap" || id == "pitchScale" || id == "pitchKey" || id == "quality") continue;
        p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
    }
    proc.setCurrentProgram (0);
    int notDefault = 0;
    for (auto* p : allParams (proc))
    {
        const juce::String id = p->paramID;
        if (id == "pitchSnap" || id == "pitchScale" || id == "pitchKey" || id == "quality") continue;
        if (std::fabs (p->getValue() - p->getDefaultValue()) > 1.0e-6f) ++notDefault;
    }
    const auto P = proc.readParams();
    CHECK (notDefault == 0, "Init: %d controls not at their default", notDefault);
    CHECK (P.snap == 2 && P.scale == 5 && P.key == 7 && P.quality == 2, "Init leaves Snap / Scale / Key / Quality alone");
}

// ------------------------------------------------------------------------------------------------ audio helpers

struct Runner
{
    TroikaAudioProcessor proc;
    double rate;
    int block;
    juce::AudioBuffer<float> buffer { 2, 1 };
    juce::MidiBuffer midi;
    std::vector<float> out;

    explicit Runner (double sr = 48000.0, int blockSize = 256) : rate (sr), block (blockSize)
    {
        proc.setRateAndBufferSizeDetails (sr, blockSize);
        proc.prepareToPlay (sr, blockSize);
        buffer.setSize (2, blockSize);
    }
    void noteOn (int note, int sample = 0, int vel = 100) { midi.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) vel), sample); }
    void noteOff (int note, int sample = 0) { midi.addEvent (juce::MidiMessage::noteOff (1, note), sample); }
    void run (int blocks)
    {
        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            proc.processBlock (buffer, midi);
            midi.clear();
            const float* l = buffer.getReadPointer (0);
            out.insert (out.end(), l, l + block);
        }
    }
};

static double rmsOf (const std::vector<float>& v, size_t from, size_t to)
{
    double a = 0.0;
    for (size_t i = from; i < to && i < v.size(); ++i) a += (double) v[i] * v[i];
    return std::sqrt (a / (double) std::max<size_t> (1, to - from));
}
static double maxStepOf (const std::vector<float>& v, size_t from, size_t to)
{
    double m = 0.0;
    for (size_t i = from + 1; i < to && i < v.size(); ++i) m = std::max (m, (double) std::fabs (v[i] - v[i - 1]));
    return m;
}
static bool finiteAndBounded (const std::vector<float>& v, double limit, double& maxAbs)
{
    maxAbs = 0.0;
    for (float x : v) { if (! std::isfinite (x)) return false; maxAbs = std::max (maxAbs, (double) std::fabs (x)); }
    return maxAbs < limit;
}

// Each factory preset sets exactly the engine's preset values (as stored by the controls) and leaves the player's
// Pitch Snap, Scale, Key and Quality alone; the chosen one is remembered with the project.
static void testPresets()
{
    TroikaAudioProcessor fresh;
    CHECK (fresh.getNumPrograms() == presets::kNumPresets && fresh.getCurrentProgram() == 0 && fresh.shownPreset() == 0,
           "%d programs, a new instance on Init", fresh.getNumPrograms());
    int wrongNames = 0, wrongPresets = 0;
    for (int i = 0; i < presets::kNumPresets; ++i)
    {
        if (fresh.getProgramName (i) != presets::name (i)) ++wrongNames;
        TroikaAudioProcessor proc;
        std::mt19937 g (500u + (unsigned) i);
        for (auto* p : allParams (proc)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        const Params before = proc.readParams();
        proc.setCurrentProgram (i);
        const Params got = proc.readParams(), want = presets::get (i);
        auto near = [] (float x, float y) { return std::fabs (x - y) < 1.0e-4f; };
        bool same = true;
        for (int o = 0; o < 3; ++o)
        {
            const auto &a = want.osc[o], &b = got.osc[o];
            same = same && near (a.coarse, b.coarse) && near (a.fine, b.fine) && near (a.fm, b.fm) && a.keys == b.keys && a.low == b.low
                && a.wave == b.wave && near (a.shape, b.shape) && a.fmFrom == b.fmFrom && a.syncFrom == b.syncFrom && near (a.level, b.level);
        }
        same = same && near (want.pwm, got.pwm) && want.pwmFrom == got.pwmFrom && near (want.pwmAmount, got.pwmAmount) && want.fmType == got.fmType
            && want.voices == got.voices && near (want.glide, got.glide) && near (want.drift, got.drift)
            && near (want.envAttack, got.envAttack) && near (want.envDecay, got.envDecay) && near (want.envSustain, got.envSustain)
            && near (want.envRelease, got.envRelease) && want.ampMode == got.ampMode && near (want.velocity, got.velocity) && near (want.volume, got.volume);
        const bool kept = got.snap == before.snap && got.scale == before.scale && got.key == before.key && got.quality == before.quality;
        if (! same || ! kept || proc.getCurrentProgram() != i || proc.shownPreset() != i)
            if (++wrongPresets < 5) std::printf ("  preset %d (%s): values %s, Snap/Scale/Key/Quality %s\n", i, presets::name (i),
                                                 same ? "right" : "WRONG", kept ? "kept" : "CHANGED");
    }
    CHECK (wrongNames == 0, "%d program names differ from the presets", wrongNames);
    CHECK (wrongPresets == 0, "%d presets set the wrong values or touch Snap / Scale / Key / Quality", wrongPresets);

    // remembered with the project, also after editing a control
    TroikaAudioProcessor a;
    a.setCurrentProgram (4);
    setReal (param (a, "o1Coarse"), 5.0f);
    juce::MemoryBlock block;
    a.getStateInformation (block);
    TroikaAudioProcessor b;
    b.setStateInformation (block.getData(), (int) block.getSize());
    CHECK (b.shownPreset() == 4 && b.getCurrentProgram() == 4, "the chosen preset is saved with the project (%d)", b.shownPreset());
    CHECK (std::fabs (realValue (param (b, "o1Coarse")) - 5.0f) < 1.0e-3f, "an edit after choosing a preset is kept");
    // through the plugin: Slow PWM Pad puts Osc 1 in Low range (Keys off, Coarse -12: MIDI note 36 / 128, 0.51 Hz)
    {
        Runner r;
        r.proc.setCurrentProgram (5);
        r.noteOn (60);
        r.run (100);
        const double want = 440.0 * std::pow (2.0, (36.0 - 69.0) / 12.0) / 128.0, got = r.proc.getEngine().playedHz (0);
        CHECK (std::fabs (got / want - 1.0) < 1.0e-3, "Slow PWM Pad through the plugin: Osc 1 at %.3f Hz (expected %.3f)", got, want);
    }
    std::printf ("presets: %d programs (Init + %d), each sets its values, none touches Snap / Scale / Key / Quality, saved with the project\n",
                 presets::kNumPresets, presets::kNumPresets - 1);
}

// ------------------------------------------------------------------------------------------------ 4. quality

static void setBusy (TroikaAudioProcessor& proc)
{
    setReal (param (proc, "o1FmFrom"), 1.0f); setReal (param (proc, "o1Fm"), 0.3f);
    setReal (param (proc, "o3SyncFrom"), 1.0f);
    setReal (param (proc, "o3Wave"), 1.0f);
    setReal (param (proc, "o3PwmFrom"), 1.0f); setReal (param (proc, "o3PwmAmount"), 0.4f);
    setReal (param (proc, "ampMode"), 1.0f);          // Drone: steady
}

static void testQuality()
{
    double level[3] = {};
    for (int q = 0; q < 3; ++q)
    {
        Runner r;
        setBusy (r.proc);
        setReal (param (r.proc, "quality"), (float) q);
        r.noteOn (48);
        r.run (120);
        level[q] = rmsOf (r.out, 20000, r.out.size());
        double mx;
        CHECK (finiteAndBounded (r.out, 4.0, mx), "quality %d: finite and bounded (max %g)", q, mx);
        CHECK (level[q] > 0.01, "quality %d: sound (%g)", q, level[q]);
    }
    for (int q : { 0, 2 })
    {
        const double dB = 20.0 * std::log10 (level[q] / level[1]);
        CHECK (std::fabs (dB) < 1.5, "quality %d is %+.2f dB from 4x", q, dB);
        std::printf ("quality %s level vs 4x: %+.2f dB\n", q == 0 ? "2x" : "8x", dB);
    }
    // Changing the quality while a note sounds: no click, the sound comes back at the same level
    Runner ref;
    setBusy (ref.proc);
    ref.noteOn (45);
    ref.run (300);
    Runner r;
    setBusy (r.proc);
    r.noteOn (45);
    r.run (20);
    for (int q : { 1, 0, 2, 1, 2, 0, 1, 0, 2, 2, 0, 1 })
    {
        setReal (param (r.proc, "quality"), (float) q);
        r.run (24);
    }
    double mx;
    CHECK (finiteAndBounded (r.out, 4.0, mx), "quality changes: finite and bounded (%g)", mx);
    const double stepRef = maxStepOf (ref.out, 2000, ref.out.size()), stepSw = maxStepOf (r.out, 2000, r.out.size());
    CHECK (stepSw < 1.5 * stepRef + 0.01, "quality changes: biggest step %.4f vs %.4f steady", stepSw, stepRef);
    const double endLevel = rmsOf (r.out, r.out.size() - 8000, r.out.size()), refLevel = rmsOf (ref.out, ref.out.size() - 8000, ref.out.size());
    CHECK (std::fabs (20.0 * std::log10 (endLevel / refLevel)) < 2.0, "level after quality changes %.1f dB off", 20.0 * std::log10 (endLevel / refLevel));
    std::printf ("quality changes while playing: biggest step %.4f (steady %.4f)\n", stepSw, stepRef);

    // The first load makes a clear sound with one note
    Runner first;
    first.noteOn (60);
    first.run (100);
    const double lv = rmsOf (first.out, 4000, first.out.size());
    std::printf ("first load, one note C4 at velocity 100: %.1f dB RMS\n", 20.0 * std::log10 (lv));
    CHECK (lv > 0.03, "first load makes a clear sound (rms %.4f)", lv);
}

// ------------------------------------------------------------------------------------------------ 5. panel

static void collect (juce::Component& c, std::vector<juce::Component*>& out)
{
    out.push_back (&c);
    for (auto* child : c.getChildren()) collect (*child, out);
}

static void testPanel()
{
    using namespace TrStyle;
    const float w = titleWidth();
    CHECK (w > 60.0f && w <= titleRight - titleLeft, "title width %.1f fits the title area (%.0f)", w, titleRight - titleLeft);
    std::printf ("title \"TRIUNE\": %.1f of %.0f panel units\n", w, titleRight - titleLeft);

    // Every zoom: window size, and the title in the drawn pixels
    for (int z = 0; z < TroikaAudioProcessor::kNumZooms; ++z)
    {
        TroikaAudioProcessor proc;
        proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        const float s = TroikaAudioProcessor::kZooms[z];
        CHECK (ed->getWidth() == juce::roundToInt (panelW * s) && ed->getHeight() == juce::roundToInt (panelH * s),
               "zoom %.0f%%: window %d x %d", s * 100.0f, ed->getWidth(), ed->getHeight());
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        CHECK (img.isValid() && img.getWidth() == ed->getWidth(), "zoom %.0f%%: the panel draws", s * 100.0f);
        int spill = 0, inside = 0;
        for (int y = (int) (10 * s); y < (int) (40 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++inside;
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 1.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title drawn inside its ornaments (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
    }

    // Every text of the fixed artwork stays on the panel and none touches another
    {
        const auto boxes = TroikaPanel::fixedTextBoxes();
        int outside = 0, touching = 0;
        for (size_t i = 0; i < boxes.size(); ++i)
        {
            if (boxes[i].getX() < 4.0f || boxes[i].getRight() > (float) panelW - 4.0f || boxes[i].getY() < 0.0f || boxes[i].getBottom() > (float) panelH) ++outside;
            for (size_t j = i + 1; j < boxes.size(); ++j)
                if (boxes[i].reduced (0.3f).intersects (boxes[j].reduced (0.3f)))
                    if (++touching < 6) std::printf ("  texts touch: (%.0f,%.0f,%.0f,%.0f) and (%.0f,%.0f,%.0f,%.0f)\n",
                        boxes[i].getX(), boxes[i].getY(), boxes[i].getWidth(), boxes[i].getHeight(),
                        boxes[j].getX(), boxes[j].getY(), boxes[j].getWidth(), boxes[j].getHeight());
        }
        CHECK (outside == 0 && touching == 0, "%d fixed texts: %d off the panel, %d pairs touching", (int) boxes.size(), outside, touching);
        std::printf ("panel texts: %d, none off the panel, none touching\n", (int) boxes.size());
    }

    TroikaAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
    auto* ed = dynamic_cast<TroikaAudioProcessorEditor*> (edBase.get());
    if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
    auto& panel = ed->getPanel();
    CHECK (panel.getBackdrop().getCachedComponentImage() != nullptr, "the panel's fixed artwork is stored as a picture");

    // Controls: inside the panel, not overlapping, labels and menu entries fit
    std::vector<juce::Component*> all;
    collect (panel, all);
    int menus = 0, tooWide = 0, switches = 0, notFit = 0, outside = 0, overlapping = 0;
    std::vector<juce::Component*> controls;
    for (auto* c : all)
    {
        if (c == &panel || c == &panel.getBackdrop()) continue;
        if (c->getParentComponent() != &panel) continue;
        controls.push_back (c);
        if (c->getX() < 0 || c->getY() < 0 || c->getRight() > panelW || c->getBottom() > panelH) ++outside;
        if (auto* cb = dynamic_cast<juce::ComboBox*> (c))
        {
            ++menus;
            const float room = TrLookAndFeel::menuTextRoom (*cb);
            for (int i = 0; i < cb->getNumItems(); ++i)
            {
                const float t = widthOf (cb->getItemText (i), menuFont());
                if (t > room && ++tooWide < 4) std::printf ("  menu text too wide: %s (%.1f of %.1f)\n", cb->getItemText (i).toRawUTF8(), t, room);
            }
        }
        if (auto* sg = dynamic_cast<TrSegments*> (c))
        {
            ++switches;
            if (! sg->labelsFit() && ++notFit < 4) std::printf ("  switch labels do not fit: %s\n", sg->getLabels().joinIntoString (",").toRawUTF8());
        }
    }
    for (size_t i = 0; i < controls.size(); ++i)
        for (size_t j = i + 1; j < controls.size(); ++j)
            if (controls[i]->getBounds().intersects (controls[j]->getBounds()))
                if (++overlapping < 6) std::printf ("  controls overlap: %s (%d,%d,%d,%d) and %s (%d,%d,%d,%d)\n",
                    controls[i]->getName().toRawUTF8(), controls[i]->getX(), controls[i]->getY(), controls[i]->getWidth(), controls[i]->getHeight(),
                    controls[j]->getName().toRawUTF8(), controls[j]->getX(), controls[j]->getY(), controls[j]->getWidth(), controls[j]->getHeight());
    CHECK (outside == 0, "%d controls outside the panel", outside);
    CHECK (overlapping == 0, "%d pairs of controls overlap", overlapping);
    CHECK (tooWide == 0, "%d menu entries too wide (of %d menus)", tooWide, menus);
    CHECK (notFit == 0, "%d switches whose labels do not fit (of %d)", notFit, switches);
    std::printf ("panel controls: %d, none overlapping, %d menus and %d switches whose texts all fit\n", (int) controls.size(), menus, switches);

    // Every control of the list is on the panel
    int missing = 0;
    for (auto* p : allParams (proc))
    {
        const juce::String id = p->paramID;
        bool found = panel.findControl (id) != nullptr;
        for (int v = 1; v <= 4 && ! found; ++v) found = panel.findControl (id + ":" + juce::String (v)) != nullptr;
        if (! found && ++missing < 5) std::printf ("  not on the panel: %s\n", id.toRawUTF8());
    }
    CHECK (missing == 0, "%d controls not on the panel", missing);

    // The milestone-2 controls work now: enabled and fully lit (no "M2" left)
    {
        int lit = 0;
        for (const char* id : { "o1Low", "o2Low", "o3Low", "glide", "drift" })
            if (auto* c = panel.findControl (id)) if (c->isEnabled() && dimOf (*c) > 0.99f) ++lit;
        auto& pm = panel.getPresetMenu();
        CHECK (lit == 5 && pm.isEnabled() && dimOf (pm) > 0.99f, "Low, Glide, Drift and the Preset menu are enabled and lit (%d of 5)", lit);
        CHECK (pm.getNumItems() == presets::kNumPresets && pm.getText() == "Init", "Preset menu: %d entries, shows %s", pm.getNumItems(), pm.getText().toRawUTF8());
    }
    // At first load, dimmed because they do nothing yet: the FM depths (no FM route), Osc 3's PWM controls (Osc 3 is on
    // Sine-Ramp). Everything else is fully lit and working.
    const juce::StringArray dimNow { "o1Fm", "o2Fm", "o3Fm", "o3Pwm", "o3PwmAmount", "o3PwmFrom:1", "o3PwmFrom:2", "o3PwmFrom:3", "o3PwmFrom:4" };
    int wrongDim = 0;
    for (auto* c : controls)
    {
        const bool shouldDim = dimNow.contains (c->getName());
        const bool dimmed = dimOf (*c) < 0.99f;
        if (! c->isEnabled() || shouldDim != dimmed)
            if (++wrongDim < 6) std::printf ("  %s: enabled %d, dim %.2f\n", c->getName().toRawUTF8(), (int) c->isEnabled(), dimOf (*c));
    }
    CHECK (wrongDim == 0, "%d controls dimmed or lit wrongly at first load", wrongDim);
    // Switching Osc 3 to the pulse wakes its PWM and dims its crossfader; an FM route wakes the FM depth
    setReal (param (proc, "o3Wave"), 1.0f);
    setReal (param (proc, "o2FmFrom"), 2.0f);
    panel.tickNow();
    CHECK (dimOf (*panel.findControl ("o3Pwm")) > 0.99f && dimOf (*panel.findControl ("o3Shape")) < 0.99f, "Osc 3 pulse: PWM lit, crossfader dimmed");
    CHECK (dimOf (*panel.findControl ("o2Fm")) > 0.99f, "an FM route lights its FM depth");
    setReal (param (proc, "ampMode"), 1.0f);
    panel.tickNow();
    CHECK (dimOf (*panel.findControl ("envAttack")) < 0.99f && dimOf (*panel.findControl ("voices")) < 0.99f, "Drone dims the envelope and Voices");
    setReal (param (proc, "ampMode"), 0.0f);
    // Low range: the oscillator's Level dims and the value under Coarse shows its speed in Hz
    CHECK (! panel.showsHz (1), "Osc 2 shows semitones");
    setReal (param (proc, "o2Low"), 1.0f);
    panel.tickNow();
    CHECK (dimOf (*panel.findControl ("o2Level")) < 0.99f && dimOf (*panel.findControl ("o1Level")) > 0.99f && panel.showsHz (1),
           "Osc 2 in Low range: its Level dimmed, its speed shown in Hz");
    setReal (param (proc, "o2Low"), 0.0f);
    panel.tickNow();
    CHECK (dimOf (*panel.findControl ("o2Level")) > 0.99f && ! panel.showsHz (1), "Low off again: Level lit, semitones shown");
    // Choosing a preset from the menu applies it
    {
        auto& pm = panel.getPresetMenu();
        pm.setSelectedId (7, juce::sendNotificationSync);           // entry 6: FM Bell
        CHECK (proc.getCurrentProgram() == 6 && juce::roundToInt (realValue (param (proc, "o1FmFrom"))) == 1, "choosing FM Bell in the Preset menu applies it");
        proc.setCurrentProgram (12);                                 // chosen by Logic: the menu follows
        panel.tickNow();
        CHECK (pm.getText() == presets::name (12), "the Preset menu follows a preset chosen in Logic (%s)", pm.getText().toRawUTF8());
        proc.setCurrentProgram (0);
        setReal (param (proc, "o3Wave"), 1.0f);
        setReal (param (proc, "o2FmFrom"), 2.0f);
        panel.tickNow();
    }

    // Route lamps: a click chooses the source, a second click turns the route off
    if (auto* l = dynamic_cast<TrRouteLamp*> (panel.findControl ("o1SyncFrom:2")))
    {
        l->click();
        CHECK (juce::roundToInt (realValue (param (proc, "o1SyncFrom"))) == 2, "clicking the lamp chooses Osc 3 as Osc 1's sync source");
        l->click();
        CHECK (juce::roundToInt (realValue (param (proc, "o1SyncFrom"))) == 0, "clicking it again turns the route off");
    }
    else CHECK (false, "route lamp o1SyncFrom:2 exists");

    // Quality menu
    juce::ComboBox* quality = nullptr;
    for (auto* c : controls) if (auto* cb = dynamic_cast<juce::ComboBox*> (c)) if (cb->getName() == "Quality") quality = cb;
    CHECK (quality != nullptr && quality->getNumItems() == 3 && quality->getItemText (2) == "8x heavy" && quality->getSelectedId() == 2,
           "Quality menu: 2x, 4x, 8x heavy, on 4x");

    // Zoom menu
    auto& zoom = panel.getZoomMenu();
    CHECK (zoom.getNumItems() == 5 && zoom.getItemText (1) == "ZOOM 100%", "Zoom menu: %d entries", zoom.getNumItems());
    zoom.setSelectedId (4, juce::sendNotificationSync);
    CHECK (proc.getZoom() == 3 && ed->getWidth() == juce::roundToInt (panelW * 1.5f), "choosing Zoom 150%% resizes the window (%d)", ed->getWidth());

    // The panel records the scopes only while it is open: with no note, one voice runs for the scopes; closed, none
    {
        Runner r;
        std::unique_ptr<juce::AudioProcessorEditor> open (r.proc.createEditor());
        r.run (10);
        CHECK (r.proc.getEngine().runningVoices() == 1, "panel open, no note: one voice runs for the scopes (%d)", r.proc.getEngine().runningVoices());
        open.reset();
        r.run (10);
        CHECK (r.proc.getEngine().runningVoices() == 0, "panel closed, no note: nothing runs (%d)", r.proc.getEngine().runningVoices());
    }
}

// ------------------------------------------------------------------------------------------------ 6. drawing cost

static void testDrawingCost()
{
    using namespace TrStyle;
    for (const int z : { 1, 4 })
    {
        TroikaAudioProcessor proc;
        proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
        auto* ed = dynamic_cast<TroikaAudioProcessorEditor*> (edBase.get());
        if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
        const float s = TroikaAudioProcessor::kZooms[z];
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::RectangleList<int> live;
        for (const auto& a : TroikaPanel::liveAreas())
            live.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (live);
                ed->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = ed->getPanel().getBackdrop();
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        std::printf ("drawing at zoom %.0f%%: live update %.2f ms, whole panel every time %.2f ms\n", s * 100.0f, tick, whole);
        CHECK (tick < 0.6 * whole, "zoom %.0f%%: the live update (%.2f ms) is much lighter than drawing the whole panel (%.2f ms)", s * 100.0f, tick, whole);
        CHECK (tick < 6.0, "zoom %.0f%%: the live update takes %.2f ms (limit 6 ms; 30 updates a second)", s * 100.0f, tick);
    }
}

// ------------------------------------------------------------------------------------------------ 7. automation

static void testAutomation()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        Runner r (rate, 512);
        std::mt19937 g (77u + (unsigned) rate);
        auto ps = allParams (r.proc);
        for (int b = 0; b < 400; ++b)
        {
            for (auto* p : ps)
                if (std::uniform_int_distribution<int> (0, 5) (g) == 0)
                    p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
            if (b % 37 == 0) r.proc.setCurrentProgram ((b / 37) % presets::kNumPresets);
            if (b % 7 == 0) r.noteOn (36 + std::uniform_int_distribution<int> (0, 48) (g), 100);
            if (b % 11 == 0) r.noteOff (36 + std::uniform_int_distribution<int> (0, 48) (g), 200);
            r.run (1);
        }
        double mx;
        CHECK (finiteAndBounded (r.out, 20.0, mx), "automation at %.0f Hz: finite, max %g", rate, mx);
        std::printf ("heavy automation through the plugin, every control, %.0f Hz: max output %.2f\n", rate, mx);
    }
}

// ------------------------------------------------------------------------------------------------ 8. CPU

static void testCpu()
{
    for (int q = 0; q < 3; ++q)
    {
        Runner r (48000.0, 512);
        setReal (param (r.proc, "quality"), (float) q);
        for (int k = 0; k < 4; ++k) r.noteOn (48 + 4 * k);
        r.run (4);
        const auto t0 = std::chrono::steady_clock::now();
        const int blocks = (int) (6.0 * 48000.0 / 512.0);
        for (int b = 0; b < blocks; ++b) { r.buffer.clear(); r.proc.processBlock (r.buffer, r.midi); }
        const double c = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 6.0 * 100.0;
        std::printf ("plugin cpu (%% of one core, 48 kHz, 512 block), first-load sound, 4 notes, %dx: %.2f\n", Engine::factorFor (q), c);
        if (q == 1) CHECK (c < 8.0, "4 notes at 4x cost %.2f%%", c);
    }
}

// ------------------------------------------------------------------------------------------------ pictures

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (Runner& r, const char* name, int zoom, std::vector<int> notes, int blocks = 60)
    {
        r.proc.setZoom (zoom);
        std::unique_ptr<juce::AudioProcessorEditor> editor (r.proc.createEditor());
        for (int n : notes) r.noteOn (n);
        r.run (blocks);
        if (auto* e = dynamic_cast<TroikaAudioProcessorEditor*> (editor.get())) e->getPanel().tickNow();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (dir.getChildFile (name));
        out.setPosition (0);
        out.truncate();
        png.writeImageToStream (image, out);
    };
    { Runner r; shoot (r, "panel-first-load-100.png", 1, {}); }
    { Runner r; shoot (r, "panel-chord-100.png", 1, { 48, 55, 64 }); }
    { Runner r;
      setReal (param (r.proc, "o1FmFrom"), 1.0f); setReal (param (r.proc, "o1Fm"), 0.35f);
      setReal (param (r.proc, "o2FmFrom"), 2.0f); setReal (param (r.proc, "o2Fm"), 0.25f);
      for (const char* id : { "o1Wave", "o2Wave", "o3Wave" }) setReal (param (r.proc, id), 0.0f);
      for (const char* id : { "o1Shape", "o2Shape", "o3Shape" }) setReal (param (r.proc, id), 0.0f);
      shoot (r, "panel-triple-fm-125.png", 2, { 57 }); }
    { Runner r;
      setReal (param (r.proc, "o2SyncFrom"), 1.0f); setReal (param (r.proc, "o2Coarse"), 7.0f);
      setReal (param (r.proc, "o3Wave"), 1.0f); setReal (param (r.proc, "o3PwmFrom"), 3.0f); setReal (param (r.proc, "o3PwmAmount"), 0.6f);
      setReal (param (r.proc, "pitchSnap"), 1.0f); setReal (param (r.proc, "pitchScale"), 13.0f);
      shoot (r, "panel-sync-pwm-75.png", 0, { 45 }); }
    { Runner r; setReal (param (r.proc, "ampMode"), 1.0f); setReal (param (r.proc, "quality"), 2.0f); shoot (r, "panel-drone-8x-200.png", 4, {}); }
    // 0.2.0: presets with Low range (slow scope and Hz readout), Glide and Drift
    { Runner r; r.proc.setCurrentProgram (5); shoot (r, "panel-preset-slow-pwm-pad-100.png", 1, { 48, 55, 60 }, 450); }
    { Runner r; r.proc.setCurrentProgram (4); shoot (r, "panel-preset-sync-sweep-lead-100.png", 1, { 60 }, 450); }
    { Runner r; r.proc.setCurrentProgram (13); shoot (r, "panel-preset-dub-siren-150.png", 3, { 57 }, 450); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    juce::File goldenDir (TROIKA_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        const juce::String a (argv[i]);
        if (a == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File (argv[i + 1])); return 0; }
        if (a == "--write-golden")
        {
            writeGoldenState (goldenDir);           // this version's saved state (the 0.1.0 control list is never rewritten)
            return 0;
        }
    }

    {
        TroikaAudioProcessor proc;
        testControlList (proc, goldenDir);
    }
    testSavedProjects (goldenDir);
    testInit();
    testPresets();
    testQuality();
    testPanel();
    testDrawingCost();
    testAutomation();
    testCpu();

    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
