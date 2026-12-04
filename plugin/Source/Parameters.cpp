#include "Parameters.h"
#include <troika/Params.h>
#include <troika/Scales.h>

namespace TrParams
{

const char* oscId (int osc, OscControl c)
{
    static const char* const ids[3][kNumOscControls] = {
        { "o1Coarse", "o1Fine", "o1Fm", "o1Keys", "o1Low", "o1Wave", "o1Shape", "o1FmFrom", "o1SyncFrom", "o1Level" },
        { "o2Coarse", "o2Fine", "o2Fm", "o2Keys", "o2Low", "o2Wave", "o2Shape", "o2FmFrom", "o2SyncFrom", "o2Level" },
        { "o3Coarse", "o3Fine", "o3Fm", "o3Keys", "o3Low", "o3Wave", "o3Shape", "o3FmFrom", "o3SyncFrom", "o3Level" } };
    return ids[juce::jlimit (0, 2, osc)][c];
}

juce::StringArray waveChoices (int osc)
{
    if (osc == 0) return { "Sine-Tri", "Ramp-Square" };
    if (osc == 1) return { "Sine-Square", "Tri-Ramp" };
    return { "Sine-Ramp", "Pulse-PWM" };
}

juce::StringArray routeChoices (int osc)
{
    if (osc == 0) return { "Off", "Osc 2", "Osc 3" };
    if (osc == 1) return { "Off", "Osc 1", "Osc 3" };
    return { "Off", "Osc 1", "Osc 2" };
}

namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    juce::String percent (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
    juce::String bipolar (float v, int) { const int p = juce::roundToInt (v * 100.0f); return (p > 0 ? "+" : "") + juce::String (p) + "%"; }

    void addFloat (Layout& l, const char* id, const juce::String& name, float lo, float hi, float def,
                   std::function<juce::String (float, int)> text)
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.0f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (text))));
    }
    void addChoice (Layout& l, const char* id, const juce::String& name, const juce::StringArray& items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    }
    void addBool (Layout& l, const char* id, const juce::String& name, bool def)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }

    juce::String semis (float v, int) { return (v > 0.0049f ? "+" : "") + juce::String (v, 2) + " st"; }
    juce::String duty (float v, int) { return juce::String (juce::roundToInt ((0.5f + (v - 0.5f) * 0.9f) * 100.0f)) + "%"; }
    juce::String seconds (float knob, int)
    {
        const float s = 0.001f * std::pow (10000.0f, knob);           // same mapping as the engine: 1 ms .. 10 s
        return s < 1.0f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms" : juce::String (s, 2) + " s";
    }
    juce::String decibels (float v, int)
    {
        const float g = v * v * 2.0f;                                 // same mapping as the engine
        return g <= 0.00001f ? juce::String ("-inf dB") : juce::String (juce::Decibels::gainToDecibels (g), 1) + " dB";
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    Layout l;
    const troika::Params d;                 // the engine's defaults are the first-load sound

    for (int o = 0; o < 3; ++o)
    {
        const juce::String n = "Osc " + juce::String (o + 1) + " ";
        const auto& op = d.osc[o];
        addFloat  (l, oscId (o, Coarse),   n + "Coarse", -48.0f, 48.0f, op.coarse, semis);
        addFloat  (l, oscId (o, Fine),     n + "Fine", -1.0f, 1.0f, op.fine, semis);
        addFloat  (l, oscId (o, Fm),       n + "FM depth", 0.0f, 1.0f, op.fm, percent);
        addBool   (l, oscId (o, Keys),     n + "Keys", op.keys);
        addBool   (l, oscId (o, Low),      n + "Low range", op.low);
        addChoice (l, oscId (o, Wave),     n + "Wave", waveChoices (o), op.wave);
        addFloat  (l, oscId (o, Shape),    n + "Shape", 0.0f, 1.0f, op.shape, percent);
        addChoice (l, oscId (o, FmFrom),   n + "FM from", routeChoices (o), op.fmFrom);
        addChoice (l, oscId (o, SyncFrom), n + "Sync from", routeChoices (o), op.syncFrom);
        addFloat  (l, oscId (o, Level),    n + "Level", 0.0f, 1.0f, op.level, percent);
    }
    addFloat  (l, o3Pwm, "Osc 3 PWM", 0.0f, 1.0f, d.pwm, duty);
    addChoice (l, o3PwmFrom, "Osc 3 PWM from", { "Off", "Osc 1", "Osc 2", "Envelope", "Mod wheel" }, d.pwmFrom);
    addFloat  (l, o3PwmAmount, "Osc 3 PWM amount", -1.0f, 1.0f, d.pwmAmount, bipolar);

    addChoice (l, fmType, "FM type", { "Linear", "Through-zero" }, d.fmType);
    addChoice (l, voices, "Voices", { "Mono", "2", "3", "4", "5", "6", "7", "8" }, d.voices);
    addFloat  (l, glide, "Glide", 0.0f, 1.0f, d.glide, percent);
    addFloat  (l, drift, "Drift", 0.0f, 1.0f, d.drift, percent);
    addChoice (l, pitchSnap, "Pitch Snap", { "Off", "Semitones", "Steps" }, d.snap);
    juce::StringArray scaleNames { "Off" };
    for (int i = 0; i < troika::scales::kNumScales; ++i)
        scaleNames.add (troika::scales::kScales[i].name);
    addChoice (l, pitchScale, "Pitch Scale", scaleNames, d.scale);
    addChoice (l, pitchKey, "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, d.key);

    addFloat  (l, envAttack,  "Attack",  0.0f, 1.0f, d.envAttack, seconds);
    addFloat  (l, envDecay,   "Decay",   0.0f, 1.0f, d.envDecay, seconds);
    addFloat  (l, envSustain, "Sustain", 0.0f, 1.0f, d.envSustain, percent);
    addFloat  (l, envRelease, "Release", 0.0f, 1.0f, d.envRelease, seconds);
    addChoice (l, ampMode, "Amp", { "Env", "Drone" }, d.ampMode);
    addFloat  (l, velocity, "Velocity", 0.0f, 1.0f, d.velocity, percent);
    addFloat  (l, volume, "Volume", 0.0f, 1.0f, d.volume, decibels);
    addChoice (l, quality, "Quality", { "2x", "4x", "8x" }, d.quality);

    return l;
}

} // namespace TrParams
