// Fingerprints of the engine's sound, to prove that 0.2.0 sounds exactly like 0.1.0 while Low, Glide and Drift are off.
//
// Each case plays a fixed little performance (notes, chords, releases, voice stealing, bend, mod wheel, control moves)
// and hashes every output sample, bit for bit. The expected values were made by running this file against the 0.1.0
// engine (commit 90da03e) on the same kind of machine GitHub uses (Ubuntu 24.04, GCC 13).

#pragma once
#include "troika/Engine.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace fingerprint
{
    using namespace troika;

    inline void mix (uint64_t& h, const float* x, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            uint32_t b;
            std::memcpy (&b, x + i, 4);
            for (int k = 0; k < 4; ++k) { h ^= (b >> (8 * k)) & 0xffu; h *= 1099511628211ull; }
        }
    }

    // The patches. Every one leaves Low, Glide and Drift at their defaults (off).
    inline Params patch (int which)
    {
        Params p;   // 0: the first-load sound
        switch (which)
        {
            case 1:   // busy: FM and sync routes, PWM from Osc 1, through-zero
                p.osc[0].fmFrom = 1; p.osc[0].fm = 0.4f; p.osc[0].wave = WaveUp; p.osc[0].shape = 0.3f;
                p.osc[1].syncFrom = 1; p.osc[1].coarse = 7.3f; p.osc[1].shape = 0.6f;
                p.osc[2].wave = WaveDown; p.pwmFrom = PwmOsc1; p.pwmAmount = 0.7f; p.pwm = 0.3f;
                p.osc[2].fmFrom = 2; p.osc[2].fm = 0.2f;
                p.fmType = FmThroughZero;
                break;
            case 2:   // Mono, sync loop, envelope PWM, keys off on Osc 3
                p.voices = 0; p.osc[0].syncFrom = 2; p.osc[2].syncFrom = 1; p.osc[2].keys = false;
                p.osc[2].wave = WaveDown; p.pwmFrom = PwmEnvelope; p.pwmAmount = -0.8f;
                p.envAttack = 0.05f; p.envRelease = 0.3f; p.velocity = 1.0f;
                break;
            case 3:   // Drone, Pitch Snap Steps with a scale, mod wheel PWM, 8x
                p.ampMode = AmpDrone; p.snap = 2; p.scale = 5; p.key = 3;
                p.osc[1].coarse = 5.4f; p.osc[2].coarse = -9.7f; p.osc[2].wave = WaveDown;
                p.pwmFrom = PwmModWheel; p.pwmAmount = 1.0f; p.quality = 2;
                break;
            case 4:   // 2 voices (stealing), 2x, Osc 2 FM from Osc 1 linear
                p.voices = 1; p.quality = 0; p.osc[1].fmFrom = 1; p.osc[1].fm = 0.8f; p.osc[1].wave = WaveUp;
                p.envAttack = 0.0f; p.envRelease = 0.2f;
                break;
            default: break;
        }
        return p;
    }

    inline uint64_t run (int which)
    {
        constexpr double sr = 48000.0;
        constexpr int block = 128;
        Engine e;
        Params p = patch (which);
        e.setParams (p);
        e.prepare (sr, block);
        e.setScopeActive (true);
        uint64_t h = 1469598103934665603ull;
        std::vector<float> buf (block);
        float* ch[1] = { buf.data() };
        // the performance: 120 blocks (0.32 s)
        for (int b = 0; b < 120; ++b)
        {
            switch (b)
            {
                case 2:  e.noteOn (48, 0.8f); break;
                case 10: e.noteOn (55, 0.6f); e.noteOn (60, 1.0f); break;
                case 25: e.noteOff (55); e.pitchBend (0.7f); e.modWheel (0.4f); break;
                case 30: e.noteOn (64, 0.5f); e.noteOn (67, 0.9f); break;
                case 40: p.osc[0].coarse += 3.2f; p.osc[1].shape = 0.9f; p.volume = 0.5f; break;
                case 55: e.noteOff (48); e.noteOff (60); e.pitchBend (-1.3f); break;
                case 60: e.noteOn (72, 0.7f); break;
                case 75: p.osc[2].wave = 1 - p.osc[2].wave; p.pwm = 0.8f; break;
                case 90: e.noteOff (64); e.noteOff (67); e.noteOff (72); break;
                default: break;
            }
            e.setParams (p);
            e.process (ch, 1, block);
            mix (h, buf.data(), block);
        }
        float sc[512];
        for (int s = 0; s < 3; ++s) { e.scopeCopy (s, sc, 512); mix (h, sc, 512); }
        return h;
    }

    constexpr int kNumCases = 5;
    // Made with the 0.1.0 engine (see the top of this file).
    constexpr uint64_t kExpected[kNumCases] = {
        0x0a6c3d2a8122e7aeull, 0xad7343822ac9407aull, 0xf76b1d67f72d7586ull, 0x2eba681701d2965cull, 0x23d88d1333276b4cull };
}
