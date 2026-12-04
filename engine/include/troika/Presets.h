// Troika engine: the factory presets (the Preset menu). Plain C++, no plugin code. Header only.
//
// Entry 0 is Init (every control at its default). Entries 1..3 remake the three patch examples of the troika manual
// with what Triune has: there is no filter or VCA, so the envelope plays the part of the VCA, and the "sequencer or
// keyboard" is the keys. The rest are my own designs. Entries are only ever added at the END of the list: the Preset
// menu's choice is saved with a project, so the order of existing entries must never change.
//
// A preset sets every control that makes the sound (each one it does not mention goes back to its default). It never
// changes Pitch Snap, Scale, Key or Quality: those are the player's own set-up and stay as they are. Every preset sets
// all three Levels itself; an oscillator in Low range (a modulator only) has its Level at 0, so switching Low off does
// not suddenly add a loud wave.
//
// Level matched: each preset's Volume is chosen so one note (C4, velocity 100) plays about as loud as Init (the engine
// test checks it at several notes, sample rates and qualities).

#pragma once
#include "Params.h"

namespace troika
{
namespace presets
{
    constexpr int kNumPresets = 14;      // Init + 3 from the manual + 10 of my own
    constexpr int kNumManual = 3;        // entries 1..3

    inline const char* name (int i)
    {
        static const char* const names[kNumPresets] = {
            "Init",
            "Detuned East Coast", "Triple FM", "Polyphonic East Coast",
            "Sync Sweep Lead", "Slow PWM Pad", "FM Bell", "Hollow Organ", "Vibrato Flute",
            "Glide Bass", "PWM Brass", "Through-Zero Metal", "Drifting Drone", "Dub Siren" };
        return (i >= 0 && i < kNumPresets) ? names[i] : "";
    }

    // Where it comes from, for the README.
    inline const char* source (int i)
    {
        static const char* const src[kNumPresets] = {
            "Every control at its default (the first-load sound)",
            "Manual: Detuned East Coast Synth Voice", "Manual: Triple FM Synth Voice", "Manual: Polyphonic East Coast Synth Voice",
            "Own design", "Own design", "Own design", "Own design", "Own design",
            "Own design", "Own design", "Own design", "Own design", "Own design" };
        return (i >= 0 && i < kNumPresets) ? src[i] : "";
    }

    // Init: exactly the defaults (Params() is the first-load sound, the same values as the plugin's control defaults).
    inline Params init() { return Params(); }

    inline void sine (OscParams& o)   { o.wave = WaveUp; o.shape = 0.0f; }   // every oscillator's Up pair starts at sine
    inline void ramp1 (OscParams& o)  { o.wave = WaveDown; o.shape = 0.0f; } // Osc 1: Ramp-Square at Ramp
    inline void ramp2 (OscParams& o)  { o.wave = WaveDown; o.shape = 1.0f; } // Osc 2: Tri-Ramp at Ramp
    inline void ramp3 (OscParams& o)  { o.wave = WaveUp; o.shape = 1.0f; }   // Osc 3: Sine-Ramp at Ramp

    // Route menu entries (each oscillator's FM / Sync menu lists Off and the other two in order).
    inline int from (int self, int src) { return src < self ? src + 1 : src; }

    inline Params get (int i)
    {
        Params p = init();
        OscParams& o1 = p.osc[0];
        OscParams& o2 = p.osc[1];
        OscParams& o3 = p.osc[2];
        // every preset starts from the same blank page: Init without its detune and octave
        o2.fine = 0.0f; o3.coarse = 0.0f;

        switch (i)
        {
            case 1:   // Detuned East Coast: three ramps at the same pitch, two of them slightly detuned (chorus);
                      // a little Drift; the envelope is the VCA.
                ramp1 (o1); ramp2 (o2); ramp3 (o3);
                o2.fine = 0.07f; o3.fine = -0.09f;
                o1.level = o2.level = o3.level = 0.70f;
                p.drift = 0.25f;
                p.envAttack = 0.12f; p.envDecay = 0.50f; p.envSustain = 0.60f; p.envRelease = 0.45f;
                p.volume = 0.6917f;
                break;

            case 2:   // Triple FM: Osc 2's sine frequency-modulates Osc 1's sine (the carrier, the only one heard);
                      // Osc 3's sine frequency-modulates Osc 2. Osc 2 at unison, Osc 3 an octave up (so Osc 2's wave
                      // carries no DC, which would put Osc 1 out of tune: linear FM shifts the pitch by the input's DC).
                sine (o1); sine (o2); sine (o3);
                o1.fmFrom = from (0, 1); o1.fm = 0.35f;
                o2.fmFrom = from (1, 2); o2.fm = 0.30f;
                o3.coarse = 12.0f;
                o1.level = 0.80f; o2.level = 0.0f; o3.level = 0.0f;
                p.envAttack = 0.10f; p.envDecay = 0.60f; p.envSustain = 0.50f; p.envRelease = 0.50f;
                p.volume = 0.8086f;
                break;

            case 3:   // Polyphonic East Coast: the module plays three notes from three keyboards, one per oscillator; Triune
                      // instead plays all three, in unison on three different waves, on each of 6 voices.
                o1.wave = WaveDown; o1.shape = 1.0f;                   // square
                o2.wave = WaveUp;   o2.shape = 0.3f;                   // sine, a little square
                o3.wave = WaveDown; p.pwm = 0.30f;                     // narrow pulse
                o2.fine = 0.06f; o3.fine = -0.05f;
                o1.level = o2.level = o3.level = 0.60f;
                p.voices = 5;                                          // 6 voices
                p.drift = 0.15f;
                p.envAttack = 0.10f; p.envDecay = 0.50f; p.envSustain = 0.70f; p.envRelease = 0.50f;
                p.volume = 0.6109f;
                break;

            case 4:   // Sync Sweep Lead: Osc 2's ramp hard-synced to Osc 1; Osc 3 in Low range (about 0.7 Hz) sweeps Osc 2's
                      // frequency, so the synced tone sweeps by itself. Mono with glide.
                ramp1 (o1); ramp2 (o2); sine (o3);
                o2.syncFrom = from (1, 0); o2.coarse = 10.0f;
                o2.fmFrom = from (1, 2); o2.fm = 0.38f;
                o3.low = true; o3.keys = false; o3.coarse = -6.0f;
                o1.level = 0.30f; o2.level = 0.80f; o3.level = 0.0f;
                p.voices = 0; p.glide = 0.35f;
                p.envAttack = 0.05f; p.envDecay = 0.50f; p.envSustain = 0.80f; p.envRelease = 0.40f;
                p.volume = 0.7151f;
                break;

            case 5:   // Slow PWM Pad: Osc 3's pulse, its width swept by Osc 1 in Low range (a 0.5 Hz sine); Osc 2's ramp an
                      // octave down underneath; slow attack and release, Drift.
                sine (o1); ramp2 (o2);
                o3.wave = WaveDown; p.pwm = 0.50f;
                o1.low = true; o1.keys = false; o1.coarse = -12.0f;
                p.pwmFrom = PwmOsc1; p.pwmAmount = 0.60f;
                o2.coarse = -12.0f; o2.fine = 0.05f;
                o1.level = 0.0f; o2.level = 0.45f; o3.level = 0.80f;
                p.voices = 5; p.drift = 0.30f;
                p.envAttack = 0.55f; p.envDecay = 0.60f; p.envSustain = 0.85f; p.envRelease = 0.65f;
                p.volume = 0.5291f;
                break;

            case 6:   // FM Bell: Osc 1's sine modulated by Osc 2's sine at 3.5 times its frequency (inharmonic, bell-like),
                      // a quiet sine two octaves up from Osc 3; struck (no sustain), long decay.
                sine (o1); sine (o2); sine (o3);
                o1.fmFrom = from (0, 1); o1.fm = 0.45f;
                o2.coarse = 21.69f;                                    // 3.5 x
                o3.coarse = 24.0f;
                o1.level = 0.80f; o2.level = 0.0f; o3.level = 0.25f;
                p.voices = 7; p.velocity = 0.70f;
                p.envAttack = 0.0f; p.envDecay = 0.75f; p.envSustain = 0.0f; p.envRelease = 0.70f;
                p.volume = 0.8421f;
                break;

            case 7:   // Hollow Organ: a square, a sine an octave up and a sine an octave and a fifth up (drawbar-like);
                      // full sustain, no velocity.
                o1.wave = WaveDown; o1.shape = 1.0f;                   // square
                sine (o2); sine (o3);
                o2.coarse = 12.0f; o3.coarse = 19.0f;
                o1.level = 0.60f; o2.level = 0.50f; o3.level = 0.35f;
                p.voices = 7; p.velocity = 0.0f;
                p.envAttack = 0.08f; p.envDecay = 0.30f; p.envSustain = 1.00f; p.envRelease = 0.30f;
                p.volume = 0.5603f;
                break;

            case 8:   // Vibrato Flute: Osc 1 between sine and triangle, a gentle vibrato from Osc 3 in Low range (about
                      // 5 Hz); a quiet triangle an octave up; Mono with a little glide.
                o1.wave = WaveUp; o1.shape = 0.35f;
                o2.wave = WaveDown; o2.shape = 0.0f;                   // triangle
                sine (o3);
                o1.fmFrom = from (0, 2); o1.fm = 0.06f;
                o3.low = true; o3.keys = false; o3.coarse = 28.0f;
                o2.coarse = 12.0f;
                o1.level = 0.80f; o2.level = 0.20f; o3.level = 0.0f;
                p.voices = 0; p.glide = 0.25f;
                p.envAttack = 0.35f; p.envDecay = 0.50f; p.envSustain = 0.90f; p.envRelease = 0.40f;
                p.volume = 0.7063f;
                break;

            case 9:   // Glide Bass: a ramp an octave down, a square two octaves down, a sine an octave down; Mono, glide.
                ramp1 (o1); sine (o3);
                o2.wave = WaveUp; o2.shape = 1.0f;                     // square
                o1.coarse = -12.0f; o2.coarse = -24.0f; o3.coarse = -12.0f;
                o1.level = 0.75f; o2.level = 0.60f; o3.level = 0.50f;
                p.voices = 0; p.glide = 0.65f; p.velocity = 0.60f;   // 0.65 (Bryn, after testing: 0.45 hid semitone slides)
                p.envAttack = 0.0f; p.envDecay = 0.45f; p.envSustain = 0.60f; p.envRelease = 0.25f;
                p.volume = 0.7675f;
                break;

            case 10:  // PWM Brass: Osc 3's pulse, the envelope moving its width; two ramps, one slightly sharp; velocity.
                ramp1 (o1); ramp2 (o2);
                o3.wave = WaveDown; p.pwm = 0.75f;
                p.pwmFrom = PwmEnvelope; p.pwmAmount = -0.70f;
                o2.fine = 0.08f;
                o1.level = 0.60f; o2.level = 0.50f; o3.level = 0.70f;
                p.voices = 5; p.velocity = 0.80f;
                p.envAttack = 0.35f; p.envDecay = 0.55f; p.envSustain = 0.75f; p.envRelease = 0.40f;
                p.volume = 0.7745f;
                break;

            case 11:  // Through-Zero Metal: Osc 1 (mostly sine) frequency-modulated through zero by Osc 2's sine at a
                      // tritone (an inharmonic ratio); a quiet narrow pulse an octave down.
                o1.wave = WaveUp; o1.shape = 0.20f;
                sine (o2);
                o3.wave = WaveDown; p.pwm = 0.30f;
                p.fmType = FmThroughZero;
                o1.fmFrom = from (0, 1); o1.fm = 0.55f;
                o2.coarse = 6.0f; o3.coarse = -12.0f;
                o1.level = 0.80f; o2.level = 0.0f; o3.level = 0.30f;
                p.envAttack = 0.05f; p.envDecay = 0.55f; p.envSustain = 0.50f; p.envRelease = 0.50f;
                p.volume = 0.8662f;
                break;

            case 12:  // Drifting Drone: always sounding at the last note. A ramp an octave down and Osc 3's pulse a fifth
                      // above it, its width swept very slowly by Osc 2 in Low range (about 0.3 Hz); strong Drift.
                ramp1 (o1); sine (o2);
                o3.wave = WaveDown; p.pwm = 0.50f;
                o1.coarse = -12.0f; o3.coarse = -5.0f;
                o2.low = true; o2.keys = false; o2.coarse = -20.0f;
                p.pwmFrom = PwmOsc2; p.pwmAmount = 0.70f;
                o1.level = 0.65f; o2.level = 0.0f; o3.level = 0.60f;
                p.ampMode = AmpDrone; p.drift = 0.60f;
                p.volume = 0.5723f;
                break;

            case 13:  // Dub Siren: Osc 1 (between sine and triangle) frequency-modulated by Osc 2's ramp in Low range
                      // (about 2 Hz): the pitch rises and drops back twice a second. Mono.
                o1.wave = WaveUp; o1.shape = 0.50f;
                ramp2 (o2);
                o1.fmFrom = from (0, 1); o1.fm = 0.40f;
                o2.low = true; o2.keys = false; o2.coarse = 12.0f;
                o1.level = 0.80f; o2.level = 0.0f; o3.level = 0.0f;
                p.voices = 0;
                p.envAttack = 0.05f; p.envDecay = 0.50f; p.envSustain = 1.00f; p.envRelease = 0.60f;
                p.volume = 0.7043f;
                break;

            case 0:
            default:
                return init();
        }
        return p;
    }
} // namespace presets
} // namespace troika
