#include "PluginProcessor.h"
#include "PluginEditor.h"

TroikaAudioProcessor::TroikaAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", TrParams::createLayout())
{
    using namespace TrParams;
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    for (int o = 0; o < 3; ++o)
        for (int c = 0; c < kNumOscControls; ++c)
            osc[o][c] = p (oscId (o, (OscControl) c));
    pwm = p (o3Pwm); pwmFrom = p (o3PwmFrom); pwmAmount = p (o3PwmAmount);
    fmType = p (TrParams::fmType); voices = p (TrParams::voices); glide = p (TrParams::glide); drift = p (TrParams::drift);
    snap = p (pitchSnap); scale = p (pitchScale); key = p (pitchKey);
    envA = p (envAttack); envD = p (envDecay); envS = p (envSustain); envR = p (envRelease);
    ampMode = p (TrParams::ampMode); velocity = p (TrParams::velocity); volume = p (TrParams::volume);
    quality = p (TrParams::quality);
}

troika::Params TroikaAudioProcessor::readParams() const
{
    using namespace TrParams;
    auto f = [] (const std::atomic<float>* a) { return a->load (std::memory_order_relaxed); };
    auto i = [] (const std::atomic<float>* a) { return juce::roundToInt (a->load (std::memory_order_relaxed)); };

    troika::Params P;
    for (int o = 0; o < 3; ++o)
    {
        auto& op = P.osc[o];
        op.coarse = f (osc[o][Coarse]);  op.fine = f (osc[o][Fine]);   op.fm = f (osc[o][Fm]);
        op.keys = f (osc[o][Keys]) > 0.5f; op.low = f (osc[o][Low]) > 0.5f;
        op.wave = i (osc[o][Wave]);      op.shape = f (osc[o][Shape]);
        op.fmFrom = i (osc[o][FmFrom]);  op.syncFrom = i (osc[o][SyncFrom]); op.level = f (osc[o][Level]);
    }
    P.pwm = f (pwm); P.pwmFrom = i (pwmFrom); P.pwmAmount = f (pwmAmount);
    P.fmType = i (fmType); P.voices = i (voices); P.glide = f (glide); P.drift = f (drift);
    P.snap = i (snap); P.scale = i (scale); P.key = i (key);
    P.envAttack = f (envA); P.envDecay = f (envD); P.envSustain = f (envS); P.envRelease = f (envR);
    P.ampMode = i (ampMode); P.velocity = f (velocity); P.volume = f (volume); P.quality = i (quality);
    return P;
}

namespace
{
    // The four controls a preset leaves alone: the player's own pitch and quality set-up.
    bool isPlayersSetting (const juce::String& id)
    {
        return id == TrParams::pitchSnap || id == TrParams::pitchScale || id == TrParams::pitchKey || id == TrParams::quality;
    }
}

void TroikaAudioProcessor::applyParams (const troika::Params& P)
{
    using namespace TrParams;
    auto set = [this] (const char* id, float value)
    {
        jassert (! isPlayersSetting (id));
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    };
    auto flag = [] (bool b) { return b ? 1.0f : 0.0f; };
    for (int o = 0; o < 3; ++o)
    {
        const auto& op = P.osc[o];
        set (oscId (o, Coarse), op.coarse);         set (oscId (o, Fine), op.fine);
        set (oscId (o, Fm), op.fm);                 set (oscId (o, Keys), flag (op.keys));
        set (oscId (o, Low), flag (op.low));        set (oscId (o, Wave), (float) op.wave);
        set (oscId (o, Shape), op.shape);           set (oscId (o, FmFrom), (float) op.fmFrom);
        set (oscId (o, SyncFrom), (float) op.syncFrom); set (oscId (o, Level), op.level);
    }
    set (o3Pwm, P.pwm); set (o3PwmFrom, (float) P.pwmFrom); set (o3PwmAmount, P.pwmAmount);
    set (TrParams::fmType, (float) P.fmType); set (TrParams::voices, (float) P.voices);
    set (TrParams::glide, P.glide); set (TrParams::drift, P.drift);
    set (envAttack, P.envAttack); set (envDecay, P.envDecay); set (envSustain, P.envSustain); set (envRelease, P.envRelease);
    set (TrParams::ampMode, (float) P.ampMode); set (TrParams::velocity, P.velocity); set (TrParams::volume, P.volume);
}

void TroikaAudioProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, getNumPrograms() - 1, index);
    if (index == 0)
    {
        // "Init": every control back to its default, except the player's own pitch and quality set-up.
        for (auto* base : getParameters())
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base))
                if (! isPlayersSetting (p->paramID))
                    p->setValueNotifyingHost (p->getDefaultValue());
    }
    else
        applyParams (troika::presets::get (index));
    programIndex = index;
    presetShown = index;
}

void TroikaAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (juce::roundToInt (engine.latencySamples()));
}

bool TroikaAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void TroikaAudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())                          engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())                    engine.noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())                 engine.pitchBend ((float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f);
    else if (m.isControllerOfType (1))         engine.modWheel ((float) m.getControllerValue() / 127.0f);
    else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allNotesOff();
}

void TroikaAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    engine.setParams (readParams());

    auto out = getBusBuffer (buffer, false, 0);
    const int numCh = out.getNumChannels();
    const int n = buffer.getNumSamples();
    if (numCh == 0) { midi.clear(); return; }

    float* chans[2] = { out.getWritePointer (0), out.getWritePointer (numCh > 1 ? 1 : 0) };
    const int useCh = numCh > 1 ? 2 : 1;

    // Render up to each MIDI event, then apply it, so notes start exactly where they are in the bar.
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        if (at > pos)
        {
            float* seg[2] = { chans[0] + pos, chans[1] + pos };
            engine.process (seg, useCh, at - pos);
            pos = at;
        }
        handleMidi (meta.getMessage());
    }
    if (pos < n)
    {
        float* seg[2] = { chans[0] + pos, chans[1] + pos };
        engine.process (seg, useCh, n - pos);
    }
    for (int c = 2; c < numCh; ++c)
        out.clear (c, 0, n);
    midi.clear();
}

juce::AudioProcessorEditor* TroikaAudioProcessor::createEditor()
{
    return new TroikaAudioProcessorEditor (*this);
}

void TroikaAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    if (presetShown.load() >= 0)
        state.setProperty ("preset", presetShown.load(), nullptr);       // which Preset menu entry was chosen last
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void TroikaAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            // Projects saved before presets existed (0.1.0) have no "preset" entry: the menu then shows "Custom".
            const int shown = tree.hasProperty ("preset") ? juce::jlimit (0, getNumPrograms() - 1, (int) tree["preset"]) : -1;
            presetShown = shown;
            programIndex = juce::jmax (0, shown);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TroikaAudioProcessor();
}
