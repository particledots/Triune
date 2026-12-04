// Troika engine: every setting the engine reads. Plain values, no plugin code.
//
// The list matches the plugin's full control list, which is fixed from the first build (0.1.0) so that saved projects
// never change. Low, Glide and Drift were stored from 0.1.0 and work from 0.2.0 on (with them off, 0.2.0 sounds
// exactly like 0.1.0).

#pragma once

namespace troika
{
    constexpr int kNumOsc = 3;
    constexpr int kMaxVoices = 8;

    // Wave toggle. Up / Down as on the module:
    //   Osc 1: Up = sine to triangle,  Down = ramp to square
    //   Osc 2: Up = sine to square,    Down = triangle to ramp
    //   Osc 3: Up = sine to ramp,      Down = pulse with PWM (the crossfader does nothing)
    enum Wave { WaveUp = 0, WaveDown = 1 };

    // Sources of the PWM CV route into Osc 3.
    enum PwmSource { PwmOff = 0, PwmOsc1 = 1, PwmOsc2 = 2, PwmEnvelope = 3, PwmModWheel = 4 };

    enum FmType { FmLinear = 0, FmThroughZero = 1 };
    enum AmpMode { AmpEnv = 0, AmpDrone = 1 };

    struct OscParams
    {
        float coarse = 0.0f;   // semitones, -48..+48 (Pitch Snap / Scale applied by the engine)
        float fine = 0.0f;     // semitones, -1..+1
        float fm = 0.0f;       // 0..1, FM depth
        bool keys = true;      // follows the notes played (off: MIDI note 48 + Coarse)
        bool low = false;      // Low range: 7 octaves down (LFO speeds); the oscillator then only modulates (not in the mix)
        int wave = WaveDown;   // WaveUp / WaveDown
        float shape = 0.0f;    // 0..1, the crossfader
        int fmFrom = 0;        // 0 = off, 1 / 2 = the other oscillators in order (Osc 1: 2, 3; Osc 2: 1, 3; Osc 3: 1, 2)
        int syncFrom = 0;      // as fmFrom
        float level = 0.7f;    // 0..1, mixer level
    };

    struct Params
    {
        OscParams osc[kNumOsc];
        float pwm = 0.5f;          // Osc 3 PWM knob, 0..1 (duty 5..95 %)
        int pwmFrom = PwmOff;      // PwmSource
        float pwmAmount = 0.0f;    // -1..+1

        int fmType = FmLinear;
        int voices = 3;            // menu index: 0 = Mono, 1..7 = 2..8 voices
        float glide = 0.0f;        // 0 = off, up to about 2 s: each voice slides from the note it last played
        float drift = 0.0f;        // 0 = off, up to about +-25 cents of slow random pitch wander per oscillator and voice
        int snap = 0;              // 0 Off, 1 Semitones, 2 Steps
        int scale = 0;             // 0 Off, 1..28
        int key = 0;               // 0 = C .. 11 = B

        float envAttack = 0.15f, envDecay = 0.55f, envSustain = 0.7f, envRelease = 0.5f;   // 0..1 each
        int ampMode = AmpEnv;
        float velocity = 0.5f;     // 0..1: how much the velocity changes the loudness
        float volume = 0.6f;       // 0..1
        int quality = 1;           // 0 = 2x, 1 = 4x, 2 = 8x oversampling

        Params()
        {
            // The first-load sound: three ramps (the manual's detuned voice). Osc 2 a little sharp, Osc 3 an octave down.
            osc[0].wave = WaveDown; osc[0].shape = 0.0f;
            osc[1].wave = WaveDown; osc[1].shape = 1.0f; osc[1].fine = 0.06f;
            osc[2].wave = WaveUp;   osc[2].shape = 1.0f; osc[2].coarse = -12.0f;
        }
    };

    // The oscillator a route menu entry (1 or 2) of oscillator 'self' points to (0..2), or -1 for Off.
    inline int routeSource (int self, int entry)
    {
        if (entry <= 0 || entry > 2) return -1;
        int src = entry - 1;               // entries list the other two in order
        if (src >= self) ++src;
        return src;
    }
} // namespace troika
