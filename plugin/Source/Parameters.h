// Every control of Triune, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists are fixed from the first build (0.1.0) and must never
// change. Saved projects and automation refer to them. Low, Glide and Drift were stored from 0.1.0 (dimmed then) and
// work from 0.2.0, so nothing had to be added in between.
// If something must be added one day, add it at the END with ParameterID version 2.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace TrParams
{
    // Per oscillator: the ids are "o1Coarse", "o2Coarse", "o3Coarse" and so on.
    enum OscControl { Coarse, Fine, Fm, Keys, Low, Wave, Shape, FmFrom, SyncFrom, Level, kNumOscControls };
    const char* oscId (int osc, OscControl c);        // osc 0..2

    // Osc 3 only
    inline constexpr const char* o3Pwm       = "o3Pwm";
    inline constexpr const char* o3PwmFrom   = "o3PwmFrom";
    inline constexpr const char* o3PwmAmount = "o3PwmAmount";

    // Global
    inline constexpr const char* fmType     = "fmType";
    inline constexpr const char* voices     = "voices";
    inline constexpr const char* glide      = "glide";       // from 0.2.0 (stored since 0.1.0)
    inline constexpr const char* drift      = "drift";       // from 0.2.0 (stored since 0.1.0)
    inline constexpr const char* pitchSnap  = "pitchSnap";
    inline constexpr const char* pitchScale = "pitchScale";
    inline constexpr const char* pitchKey   = "pitchKey";
    inline constexpr const char* envAttack  = "envAttack";
    inline constexpr const char* envDecay   = "envDecay";
    inline constexpr const char* envSustain = "envSustain";
    inline constexpr const char* envRelease = "envRelease";
    inline constexpr const char* ampMode    = "ampMode";
    inline constexpr const char* velocity   = "velocity";
    inline constexpr const char* volume     = "volume";
    inline constexpr const char* quality    = "quality";

    // The Wave toggle's two pairs, per oscillator (the menu as Logic shows it, and the panel's lamp labels).
    juce::StringArray waveChoices (int osc);
    juce::StringArray routeChoices (int osc);          // "Off" and the other two oscillators

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
}
