// Troika engine: up to eight voices of three oscillators. Plain C++17, no plugin code.
//
// The plugin wrapper hands it the settings (Params), the notes, pitch bend and mod wheel, and asks for audio.
// Everything runs at 2x, 4x (default) or 8x the project's sample rate (Params::quality). All voices are added together
// at that rate and brought back down once, with one steep filter (the mixer, the amp and the sum are all linear, so
// this is the same as filtering each voice, at a fraction of the cost).
//
// One voice, per oversampled sample:
//   1. For each oscillator (in an order that lets a Sync route use its source's cycle start of the same sample):
//      its FM input (the source oscillator's wave), its frequency, its sync, then the core (Core.h).
//   2. The wave: two waveforms crossfaded by the Shape fader; the Wave toggle picks the pair (cross-faded over a few
//      milliseconds when it is switched). Osc 3 down is the pulse with PWM.
//   3. The mixer: each wave times its Level, times the voice's amp (envelope and velocity).
// A voice whose envelope has finished costs nothing (it is not run).
//
// From 0.2.0: Low range (an oscillator 7 octaves down, as COMPLICATOR's LFO mode, taken out of the mix so it only
// modulates), Glide (each voice slides from the note it last played) and Drift (slow random pitch wander for each
// oscillator of each voice). With all three off the engine computes exactly what 0.1.0 computed.

#pragma once
#include "Core.h"
#include "Decimator.h"
#include "Params.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <cmath>

namespace troika
{
    class Engine
    {
    public:
        static constexpr int kMaxFactor = 8;
        static constexpr int kScopeSize = 4096;     // samples kept for each scope (at the project's sample rate)
        static constexpr int kNumScopes = 4;        // Osc 1, Osc 2, Osc 3, the mix
        static constexpr int kSlowScopeSize = 1024; // the slow scopes (for Low range): this many points ...
        static constexpr double kSlowScopeSeconds = 2.0;   // ... covering about this long
        static constexpr float kLowDivide = 128.0f; // Low range: 7 octaves down

        Engine();

        void prepare (double sampleRate, int maxBlockSize);
        void reset();

        // Audio thread only (the wrapper calls these from its processBlock, in time order).
        void setParams (const Params& p) { params = p; }
        void noteOn (int note, float velocity);
        void noteOff (int note);
        void allNotesOff();
        void pitchBend (float semitones) { bendTarget = semitones; }   // already scaled: -2..+2
        void modWheel (float v) { wheel = v; }                         // 0..1

        // The same signal goes to every output channel.
        void process (float* const* out, int numChannels, int numSamples);

        // For the panel: the tuning offset of each oscillator really played (after Pitch Snap / Scale), in semitones,
        // for the voice shown on the scopes.
        float playedCoarse (int osc) const { return shownCoarse[(size_t) clampOsc (osc)].load (std::memory_order_relaxed); }
        // The frequency of each oscillator of that voice in Hz (before FM), for the panel's Low range readout.
        float playedHz (int osc) const { return shownHz[(size_t) clampOsc (osc)].load (std::memory_order_relaxed); }
        int oversamplingFactor() const { return factor; }
        double latencySamples() const { return decim[decimIdx].latency(); }
        static int factorFor (int quality) { return quality == 0 ? 2 : (quality == 2 ? 8 : 4); }
        // How many voices the current settings allow (Mono and Drone: 1).
        int voiceLimit() const;
        // How many voices are running now (sounding, releasing, or kept running for the scopes).
        int runningVoices() const { return running; }

        // Scopes. While the panel is open (setScopeActive (true)) the engine records each oscillator's wave of the
        // newest voice (which = 0..2; that voice keeps running, silently, when no note is held, so the panel always
        // shows the waves) and the mix (which = 3). scopeCopy runs on the panel's thread: it copies the newest 'n'
        // samples (n <= kScopeSize), oldest first.
        void setScopeActive (bool on) { scopeActive.store (on, std::memory_order_relaxed); }
        void scopeCopy (int which, float* dst, int n) const;
        // The slow scopes: each oscillator's wave (osc = 0..2) recorded once every few samples, so the newest
        // kSlowScopeSize points cover about kSlowScopeSeconds (a Low range oscillator would look flat otherwise).
        void scopeCopySlow (int osc, float* dst, int n) const;

        // For the self-test only: compute every waveform even when nobody listens (to prove skipping changes nothing).
        void setTrim (bool on) { trim = on; }

    private:
        struct Smooth
        {
            float v = 0.0f, coef = 0.0f;
            // (lands exactly on the target once it is close, so a fader at an end really is at that end)
            float next (float target) { v += coef * (target - v); if (std::fabs (target - v) < 1.0e-6f) v = target; return v; }
        };

        // ADSR, copied from COMPLICATOR (one per voice).
        struct Envelope
        {
            enum Stage { Idle, Attack, Decay, Sustain, Release };
            Stage stage = Idle;
            float level = 0.0f;
            void gateOn()  { stage = Attack; }
            void gateOff() { if (stage != Idle) stage = Release; }
            float next (float attackStep, float decayCoef, float sustain, float releaseCoef);
        };

        // Cache for the Snap / Scale search (it only reruns when its inputs change).
        struct QCache { float coarse = 1.0e9f; int base = -1, snap = -1, scale = -1, key = -1; float result = 0.0f; };

        struct Voice
        {
            Core core[kNumOsc];
            float prev[kNumOsc] = {};        // each wave as of the previous oversampled sample
            float prevWrap[kNumOsc] = { -1.0f, -1.0f, -1.0f };
            float shown[kNumOsc] = {};       // the offsets played (for the panel)
            QCache q[kNumOsc];
            Envelope env;
            int note = 48;
            float vel = 1.0f;
            bool gate = false;
            unsigned age = 0;                // when it was last started (higher = newer)
            // Stealing: the voice fades out over a few milliseconds, then starts the waiting note.
            bool stealing = false;
            float fade = 1.0f;
            int pendingNote = -1;
            float pendingVel = 1.0f;
            // Glide: the pitch the voice is at (in notes; slides towards 'note'), and whether it has played a note yet.
            float pitch = 48.0f;
            bool played = false;
            // Drift: per oscillator, a random target held for a while and smoothed twice.
            float dTarget[kNumOsc] = {}, d1[kNumOsc] = {}, d2[kNumOsc] = {};
            int dCount[kNumOsc] = {};
            uint32_t rng = 1;
            float hz[kNumOsc] = {};          // each oscillator's frequency (for the panel)
        };

        static int clampOsc (int o) { return o < 0 ? 0 : (o > 2 ? 2 : o); }
        float quantizedCoarse (QCache& q, float coarse, int baseNote) const;
        void startVoice (int v, int note, float vel);
        static void assignNote (Voice& V, int note);   // sets the note; a voice's first note starts without glide
        void setFactor (int f);
        void chooseOrder();

        Params params;
        double sr = 48000.0, osRate = 192000.0;
        int factor = 4, decimIdx = 1;
        float qGain = 1.0f, qStep = 0.01f;           // fade out / in around a change of quality
        float stealStep = 0.01f;                     // fade out of a stolen voice (about 3 ms)

        Voice voices[kMaxVoices];
        unsigned ageCounter = 0;
        int scopeVoice = 0;                          // the newest voice: shown on the scopes
        int running = 0;
        int lastLimit = 4;
        int noteStack[128] = {};                     // Mono / Drone: held notes, newest last
        int stackSize = 0;
        float wheel = 0.0f, bendTarget = 0.0f;

        int order[kNumOsc] = { 0, 1, 2 };            // the order the oscillators are run in (see chooseOrder)

        Decimator decim[3];                          // for 2x, 4x and 8x (all ready, so a change allocates nothing)
        float dcX = 0.0f, dcY = 0.0f, dcCoef = 0.9995f;
        int silentFor = 0;                           // project-rate samples with no voice running (the filter is then skipped)
        bool trim = true;

        Smooth sCoarse[kNumOsc], sFine[kNumOsc], sFm[kNumOsc], sShape[kNumOsc], sWave[kNumOsc], sLevel[kNumOsc];
        Smooth sPwm, sPwmAmt, sBend, sVolume, sWheel;
        Smooth sLow[kNumOsc];                        // 0..1: how far each oscillator is into Low range (mutes it from the mix)
        float driftCoef = 0.0f;
        int slowEvery = 94, slowCount = 0;

        std::atomic<float> shownCoarse[kNumOsc];
        std::atomic<float> shownHz[kNumOsc];
        std::array<std::atomic<float>, kSlowScopeSize> slowBuf[kNumOsc];
        std::atomic<int> slowWrite { 0 };
        std::atomic<bool> scopeActive { false };
        std::array<std::atomic<float>, kScopeSize> scopeBuf[kNumScopes];
        std::atomic<int> scopeWrite { 0 };
    };
} // namespace troika
