// The plugin wrapper. It talks to Logic, reads the control values and the MIDI notes and passes them to the engine.
// It contains no sound-making code.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <troika/Engine.h>
#include "Parameters.h"

class TroikaAudioProcessor : public juce::AudioProcessor
{
public:
    TroikaAudioProcessor();
    ~TroikaAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }   // the longest Release

    // Programs = the Preset menu. In 0.1.0 only "Init" (every control at its default, except Pitch Snap, Scale, Key and
    // Quality); the factory presets arrive in milestone 2.
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override { return "Init"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
    troika::Params readParams() const;                                   // what the engine is given
    const troika::Engine& getEngine() const { return engine; }
    void setScopeActive (bool on) { engine.setScopeActive (on); }     // the panel is open: record the scopes

    // The panel's zoom (saved with the project). Index into kZooms.
    static constexpr int kNumZooms = 5;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    static constexpr int kDefaultZoom = 1;
    int getZoom() const { return zoom.load(); }
    void setZoom (int z) { zoom = juce::jlimit (0, kNumZooms - 1, z); }

private:
    void handleMidi (const juce::MidiMessage&);

    juce::AudioProcessorValueTreeState apvts;
    troika::Engine engine;
    std::atomic<int> zoom { kDefaultZoom };

    // Fast access to the current control values (audio thread).
    std::atomic<float>* osc[3][TrParams::kNumOscControls] {};
    std::atomic<float> *pwm {}, *pwmFrom {}, *pwmAmount {}, *fmType {}, *voices {}, *glide {}, *drift {};
    std::atomic<float> *snap {}, *scale {}, *key {}, *envA {}, *envD {}, *envS {}, *envR {}, *ampMode {};
    std::atomic<float> *velocity {}, *volume {}, *quality {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TroikaAudioProcessor)
};
