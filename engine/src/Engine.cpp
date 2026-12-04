#include "troika/Engine.h"
#include "troika/Pitch.h"

#include <algorithm>
#include <cmath>

namespace troika
{
namespace
{
    // FM depth at full: +-5 times the frequency for a full-size input (as COMPLICATOR's Lin / through-zero FM).
    constexpr float kFmRange = 5.0f;
    // Each wave into the mixer is scaled by this, so three waves at full Level still leave headroom.
    constexpr float kMixScale = 0.25f;
    // The note of an oscillator that does not follow the keys (MIDI 48, about 130.8 Hz), as in COMPLICATOR.
    constexpr int kFreeNote = 48;
    // A full-size PWM CV moves the PWM knob by +-0.5 (as COMPLICATOR's PWM CV inputs).
    constexpr float kPwmCvRange = 0.5f;

    inline float noteToHz (float note) { return 440.0f * std::exp2 ((note - 69.0f) * (1.0f / 12.0f)); }
    inline float envTime (float knob) { return 0.001f * std::pow (10000.0f, std::clamp (knob, 0.0f, 1.0f)); }   // 1 ms .. 10 s
    inline float smoothCoef (double seconds, double rate) { return (float) (1.0 - std::exp (-1.0 / (seconds * rate))); }

    // COMPLICATOR's FM maths (Lin and through-zero). depth = amount squared (fine control near zero).
    inline float fmFrequency (float f, float amount, int type, float input)
    {
        const float depth = amount * amount * kFmRange;
        if (depth <= 0.0f) return f;
        const float g = f * (1.0f + depth * input);
        return type == FmThroughZero ? g : std::max (0.0f, g);
    }

    // The PWM knob (plus CV) to the duty cycle: the knob alone stays inside 5..95 %, CV can push it all the way.
    inline float dutyOf (float k) { return std::clamp (0.5f + (k - 0.5f) * 0.9f, 0.0f, 1.0f); }

    // Glide knob to time: 0 = off, then 2 ms .. 2 s (exponential, so the short times get most of the knob).
    inline float glideSeconds (float knob) { return 0.002f * std::pow (1000.0f, std::clamp (knob, 0.0f, 1.0f)); }
    // Drift knob to the wander in semitones: at full the wander reaches about +-25 cents; squared for fine control near zero.
    inline float driftSemis (float knob) { const float k = std::clamp (knob, 0.0f, 1.0f); return 0.4f * k * k; }

    // A small, fast random number generator (xorshift32); the same seed always gives the same numbers.
    inline float rand01 (uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) * (1.0f / 16777216.0f); }
}

float Engine::Envelope::next (float attackStep, float decayCoef, float sustain, float releaseCoef)
{
    switch (stage)
    {
        case Attack:
            level += attackStep;
            if (level >= 1.0f) { level = 1.0f; stage = Decay; }
            break;
        case Decay:
        case Sustain:
            level = sustain + (level - sustain) * decayCoef;
            if (stage == Decay && std::fabs (level - sustain) < 1.0e-4f) stage = Sustain;
            break;
        case Release:
            level *= releaseCoef;
            if (level < 1.0e-5f) { level = 0.0f; stage = Idle; }
            break;
        case Idle:
        default:
            level = 0.0f;
            break;
    }
    return level;
}

Engine::Engine()
{
    for (auto& buf : scopeBuf)
        for (auto& v : buf)
            v.store (0.0f, std::memory_order_relaxed);
    for (auto& buf : slowBuf)
        for (auto& v : buf)
            v.store (0.0f, std::memory_order_relaxed);
    for (auto& s : shownCoarse) s.store (0.0f, std::memory_order_relaxed);
    for (auto& s : shownHz) s.store (0.0f, std::memory_order_relaxed);
}

int Engine::voiceLimit() const
{
    if (params.ampMode == AmpDrone) return 1;
    return std::clamp (params.voices + 1, 1, kMaxVoices);
}

void Engine::prepare (double sampleRate, int /*maxBlockSize*/)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    for (int k = 0; k < 3; ++k) decim[k].prepare (sr, 1 << (k + 1));    // 2x, 4x, 8x
    factor = factorFor (params.quality);
    decimIdx = factor == 2 ? 0 : (factor == 4 ? 1 : 2);
    osRate = sr * factor;
    qGain = 1.0f;
    qStep = (float) (1.0 / (0.004 * sr));            // 4 ms fade when the quality changes
    stealStep = (float) (1.0 / (0.003 * sr));        // 3 ms fade of a stolen voice

    const float knob = smoothCoef (0.015, sr);
    for (int o = 0; o < kNumOsc; ++o)
    {
        const OscParams& p = params.osc[o];
        sCoarse[o].coef = knob; sCoarse[o].v = p.coarse;
        sFine[o].coef = knob;   sFine[o].v = p.fine;
        sFm[o].coef = knob;     sFm[o].v = p.fm;
        sShape[o].coef = knob;  sShape[o].v = p.shape;
        sLevel[o].coef = knob;  sLevel[o].v = p.level;
        sWave[o].coef = smoothCoef (0.004, sr); sWave[o].v = p.wave == WaveDown ? 1.0f : 0.0f;
        sLow[o].coef = smoothCoef (0.004, sr);  sLow[o].v = p.low ? 1.0f : 0.0f;
    }
    driftCoef = smoothCoef (0.35, sr);           // Drift: each new random target is reached gently (two of these in a row)
    slowEvery = std::max (1, (int) std::lround (kSlowScopeSeconds * sr / kSlowScopeSize));
    sPwm.coef = knob;    sPwm.v = params.pwm;
    sPwmAmt.coef = knob; sPwmAmt.v = params.pwmAmount;
    sVolume.coef = knob; sVolume.v = params.volume;
    sBend.coef = smoothCoef (0.005, sr);
    sWheel.coef = smoothCoef (0.01, sr); sWheel.v = wheel;
    dcCoef = (float) (1.0 - 2.0 * 3.14159265358979 * 5.0 / sr);   // removes DC (below about 5 Hz)
    lastLimit = voiceLimit();
    reset();
}

void Engine::setFactor (int f)
{
    factor = f;
    decimIdx = f == 2 ? 0 : (f == 4 ? 1 : 2);
    osRate = sr * factor;
    decim[decimIdx].reset();
    silentFor = 0;
}

void Engine::reset()
{
    for (auto& v : voices)
    {
        for (auto& c : v.core) c.reset();
        for (int o = 0; o < kNumOsc; ++o) { v.prev[o] = 0.0f; v.prevWrap[o] = -1.0f; v.q[o] = QCache(); }
        v.env = Envelope();
        v.gate = false; v.stealing = false; v.fade = 1.0f; v.pendingNote = -1;
        v.played = false; v.pitch = (float) v.note;
        for (int o = 0; o < kNumOsc; ++o) { v.dTarget[o] = v.d1[o] = v.d2[o] = 0.0f; v.dCount[o] = 0; }
    }
    for (int v = 0; v < kMaxVoices; ++v) voices[v].rng = 0x9E3779B9u * (uint32_t) (v + 1);   // Drift: each voice its own wander
    for (auto& d : decim) d.reset();
    dcX = dcY = 0.0f;
    silentFor = 0;
    stackSize = 0;
}

float Engine::quantizedCoarse (QCache& q, float coarse, int baseNote) const
{
    if (params.snap == pitch::SnapOff && params.scale == 0)
        return std::clamp (coarse, -pitch::kCoarseRange, pitch::kCoarseRange);
    if (std::fabs (q.coarse - coarse) > 1.0e-4f || q.base != baseNote || q.snap != params.snap
        || q.scale != params.scale || q.key != params.key)
    {
        q.coarse = coarse; q.base = baseNote; q.snap = params.snap; q.scale = params.scale; q.key = params.key;
        q.result = pitch::quantize (coarse, params.snap, params.scale, params.key, baseNote);
    }
    return q.result;
}

// ------------------------------------------------------------------------------------------------ notes

void Engine::assignNote (Voice& V, int note)
{
    V.note = note;
    if (! V.played) V.pitch = (float) note;     // nothing to glide from yet
    V.played = true;
}

void Engine::startVoice (int v, int note, float vel)
{
    Voice& V = voices[v];
    V.age = ++ageCounter;
    scopeVoice = v;
    // A voice that is still sounding with another note fades out first (no click), then starts the new note.
    if (V.env.level > 1.0e-3f && V.note != note)
    {
        V.stealing = true;
        V.pendingNote = note;
        V.pendingVel = vel;
        V.gate = true;
        return;
    }
    V.stealing = false;
    V.pendingNote = -1;
    V.fade = 1.0f;
    assignNote (V, note);
    V.vel = vel;
    V.gate = true;
    V.env.gateOn();
}

void Engine::noteOn (int note, float vel)
{
    note = std::clamp (note, 0, 127);
    vel = std::clamp (vel, 0.0f, 1.0f);
    const int limit = voiceLimit();

    if (limit == 1)
    {
        // Mono (and Drone): one voice, last note wins; a new note restarts the envelope from where it is (no click).
        int w = 0;
        for (int i = 0; i < stackSize; ++i)
            if (noteStack[i] != note) noteStack[w++] = noteStack[i];
        stackSize = w;
        if (stackSize < 128) noteStack[stackSize++] = note;
        Voice& V = voices[0];
        assignNote (V, note);
        V.vel = vel;
        V.gate = true;
        V.stealing = false;
        V.fade = 1.0f;
        V.env.gateOn();
        V.age = ++ageCounter;
        scopeVoice = 0;
        return;
    }

    // Poly. 1. The same note still sounding (held or releasing): play it again on that voice.
    for (int v = 0; v < limit; ++v)
    {
        Voice& V = voices[v];
        const int n = V.stealing ? V.pendingNote : V.note;
        if (n == note && (V.gate || V.env.stage != Envelope::Idle))
        {
            if (V.stealing) { V.pendingVel = vel; V.gate = true; V.age = ++ageCounter; scopeVoice = v; }
            else startVoice (v, note, vel);
            return;
        }
    }
    // 2. A silent voice (the one silent longest); 3. the oldest released voice; 4. the oldest held voice.
    int best = -1;
    for (int pass = 0; pass < 3 && best < 0; ++pass)
    {
        unsigned bestAge = ~0u;
        for (int v = 0; v < limit; ++v)
        {
            const Voice& V = voices[v];
            const bool ok = pass == 0 ? (V.env.stage == Envelope::Idle && ! V.stealing)
                          : pass == 1 ? ! V.gate
                          : true;
            if (ok && V.age < bestAge) { bestAge = V.age; best = v; }
        }
    }
    startVoice (std::max (0, best), note, vel);
}

void Engine::noteOff (int note)
{
    if (voiceLimit() == 1)
    {
        int w = 0;
        bool found = false;
        for (int i = 0; i < stackSize; ++i)
        {
            if (noteStack[i] == note) { found = true; continue; }
            noteStack[w++] = noteStack[i];
        }
        stackSize = w;
        if (! found) return;
        Voice& V = voices[0];
        if (stackSize > 0) assignNote (V, noteStack[stackSize - 1]);   // back to the previous held note (no new attack)
        else { V.gate = false; V.env.gateOff(); }
        return;
    }
    for (auto& V : voices)
    {
        if (V.stealing && V.pendingNote == note && V.gate)
        {
            // released before it started: let the old note finish fading and do not start this one
            V.pendingNote = -1;
            V.gate = false;
        }
        else if (! V.stealing && V.gate && V.note == note)
        {
            V.gate = false;
            V.env.gateOff();
        }
    }
}

void Engine::allNotesOff()
{
    stackSize = 0;
    for (auto& V : voices)
    {
        V.gate = false;
        V.pendingNote = -1;
        V.env.gateOff();
    }
}

// The order the oscillators run in: if osc A is synced to osc B, B runs first, so A restarts in the same sample as B's
// new cycle (exact timing). If the Sync routes go round in a circle, one of them uses the previous sample.
void Engine::chooseOrder()
{
    static const int perms[6][3] = { { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } };
    for (const auto& pm : perms)
    {
        int pos[kNumOsc];
        for (int i = 0; i < kNumOsc; ++i) pos[pm[i]] = i;
        bool ok = true;
        for (int o = 0; o < kNumOsc && ok; ++o)
        {
            const int s = routeSource (o, params.osc[o].syncFrom);
            if (s >= 0 && pos[s] > pos[o]) ok = false;
        }
        if (ok) { for (int i = 0; i < kNumOsc; ++i) order[i] = pm[i]; return; }
    }
    order[0] = 0; order[1] = 1; order[2] = 2;
}

// ------------------------------------------------------------------------------------------------ audio

void Engine::scopeCopy (int which, float* dst, int n) const
{
    n = std::clamp (n, 0, kScopeSize);
    const int w = scopeWrite.load (std::memory_order_acquire);
    const auto& buf = scopeBuf[std::clamp (which, 0, kNumScopes - 1)];
    for (int i = 0; i < n; ++i)
        dst[i] = buf[(size_t) ((w - n + i) & (kScopeSize - 1))].load (std::memory_order_relaxed);
}

void Engine::scopeCopySlow (int osc, float* dst, int n) const
{
    n = std::clamp (n, 0, kSlowScopeSize);
    const int w = slowWrite.load (std::memory_order_acquire);
    const auto& buf = slowBuf[clampOsc (osc)];
    for (int i = 0; i < n; ++i)
        dst[i] = buf[(size_t) ((w - n + i) & (kSlowScopeSize - 1))].load (std::memory_order_relaxed);
}

void Engine::process (float* const* out, int numChannels, int numSamples)
{
    const Params& P = params;
    const float attackStep = 1.0f / (envTime (P.envAttack) * (float) sr);
    const float decayCoef = std::exp (-4.0f / (envTime (P.envDecay) * (float) sr));
    const float releaseCoef = std::exp (-4.0f / (envTime (P.envRelease) * (float) sr));
    const float sustain = std::clamp (P.envSustain, 0.0f, 1.0f);
    const bool drone = P.ampMode == AmpDrone;
    const float velAmt = std::clamp (P.velocity, 0.0f, 1.0f);
    const int wantedFactor = factorFor (P.quality);
    const bool scope = scopeActive.load (std::memory_order_relaxed);
    const int fmType = P.fmType == FmThroughZero ? FmThroughZero : FmLinear;

    // A change of voice count (or Mono / Drone): voices beyond the new limit are released and fade out.
    const int limit = voiceLimit();
    if (limit != lastLimit)
    {
        for (int v = limit; v < kMaxVoices; ++v) { voices[v].gate = false; voices[v].pendingNote = -1; voices[v].env.gateOff(); }
        if (limit == 1)
        {
            stackSize = 0;
            if (voices[0].gate && ! voices[0].stealing) noteStack[stackSize++] = voices[0].note;
            if (voices[0].stealing) { voices[0].stealing = false; voices[0].fade = 1.0f; voices[0].pendingNote = -1; }
        }
        if (scopeVoice >= limit) scopeVoice = 0;
        lastLimit = limit;
    }
    chooseOrder();

    int src[kNumOsc], fmSrc[kNumOsc], pos[kNumOsc];
    for (int o = 0; o < kNumOsc; ++o)
    {
        src[o] = routeSource (o, P.osc[o].syncFrom);
        fmSrc[o] = routeSource (o, P.osc[o].fmFrom);
        pos[order[o]] = o;
    }
    const int pwmFrom = std::clamp (P.pwmFrom, 0, 4);
    const bool glideOn = P.glide > 0.0f;
    const float glideCoef = glideOn ? smoothCoef (glideSeconds (P.glide) / 3.0, sr) : 1.0f;   // about there after the glide time
    const float driftAmt = driftSemis (P.drift);

    float osr = (float) osRate;
    float os[kMaxFactor];
    float scopeOsc[kNumOsc] = {};

    for (int i = 0; i < numSamples; ++i)
    {
        // ---- a changed Quality: fade out, switch the oversampling while silent, fade in again
        if (wantedFactor != factor)
        {
            qGain -= qStep;
            if (qGain <= 0.0f) { qGain = 0.0f; setFactor (wantedFactor); osr = (float) osRate; }
        }
        else if (qGain < 1.0f)
            qGain = std::min (1.0f, qGain + qStep);

        // ---- controls, once per project-rate sample (every continuous control is smoothed; shared by all voices)
        const float bend = sBend.next (bendTarget);
        float coarse[kNumOsc], fine[kNumOsc], fm[kNumOsc], shape[kNumOsc], waveW[kNumOsc], level[kNumOsc], lowW[kNumOsc];
        bool lowDiv[kNumOsc];
        for (int o = 0; o < kNumOsc; ++o)
        {
            const OscParams& op = P.osc[o];
            coarse[o] = sCoarse[o].next (op.coarse);
            fine[o] = sFine[o].next (op.fine);
            fm[o] = sFm[o].next (op.fm);
            shape[o] = std::clamp (sShape[o].next (op.shape), 0.0f, 1.0f);
            waveW[o] = sWave[o].next (op.wave == WaveDown ? 1.0f : 0.0f);
            const float l = sLevel[o].next (op.level);
            level[o] = l * l * kMixScale;
            {
                // (snapped to the end once close: float rounding could otherwise leave it a hair short of 1 for good)
                const float t = op.low ? 1.0f : 0.0f;
                lowW[o] = sLow[o].next (t);
                if (std::fabs (t - lowW[o]) < 1.0e-4f) lowW[o] = sLow[o].v = t;
            }
            if (lowW[o] > 0.0f) level[o] *= 1.0f - lowW[o];          // Low range: out of the mix (faded, no click)
            // the frequency goes down only once the oscillator is fully out of the mix (and up again at once)
            lowDiv[o] = op.low && lowW[o] >= 1.0f;
        }
        // Which waveforms each oscillator needs (the others are not computed)
        int use[kNumOsc];
        {
            const float s0 = shape[0], s1 = shape[1], s2 = shape[2];
            int u0 = 0, u1 = 0, u2 = 0;
            if (waveW[0] < 1.0f) u0 |= (s0 < 1.0f ? UseSine : 0) | (s0 > 0.0f ? UseTri : 0);
            if (waveW[0] > 0.0f) u0 |= (s0 < 1.0f ? UseSaw : 0)  | (s0 > 0.0f ? UsePulse : 0);
            if (waveW[1] < 1.0f) u1 |= (s1 < 1.0f ? UseSine : 0) | (s1 > 0.0f ? UsePulse : 0);
            if (waveW[1] > 0.0f) u1 |= (s1 < 1.0f ? UseTri : 0)  | (s1 > 0.0f ? UseSaw : 0);
            if (waveW[2] < 1.0f) u2 |= (s2 < 1.0f ? UseSine : 0) | (s2 > 0.0f ? UseSaw : 0);
            if (waveW[2] > 0.0f) u2 |= UsePulse;
            use[0] = trim ? u0 : UseAll; use[1] = trim ? u1 : UseAll; use[2] = trim ? u2 : UseAll;
        }
        const float pwmKnob = sPwm.next (P.pwm);
        const float pwmAmt = sPwmAmt.next (P.pwmAmount);
        const float wheelV = sWheel.next (wheel);

        for (int j = 0; j < factor; ++j) os[j] = 0.0f;
        int nRunning = 0;

        for (int v = 0; v < kMaxVoices; ++v)
        {
            Voice& V = voices[v];
            const bool isScope = scope && v == scopeVoice;
            const bool droneVoice = drone && v == 0;
            if (V.env.stage == Envelope::Idle && ! V.stealing && ! droneVoice && ! isScope)
                continue;
            ++nRunning;

            // envelope, steal fade and velocity
            float e = V.env.next (attackStep, decayCoef, sustain, releaseCoef);
            if (V.stealing)
            {
                V.fade -= stealStep;
                if (V.fade <= 0.0f)
                {
                    V.fade = 1.0f;
                    V.stealing = false;
                    V.env = Envelope();
                    e = 0.0f;
                    if (V.pendingNote >= 0)
                    {
                        assignNote (V, V.pendingNote);
                        V.vel = V.pendingVel;
                        V.pendingNote = -1;
                        V.env.gateOn();
                    }
                }
            }
            const float velGain = 1.0f - velAmt * (1.0f - V.vel);
            const float amp = droneVoice ? 1.0f : e * velGain * (V.stealing ? V.fade : 1.0f);

            // Glide: the voice's pitch slides towards its note
            if (glideOn)
            {
                V.pitch += glideCoef * ((float) V.note - V.pitch);
                if (std::fabs ((float) V.note - V.pitch) < 1.0e-4f) V.pitch = (float) V.note;
            }
            else
                V.pitch = (float) V.note;
            const float glideOff = V.pitch - (float) V.note;

            // Drift: per oscillator, a new random target every 0.4 .. 1.2 s, smoothed twice (always running, so turning
            // Drift up starts in the middle of a wander; only added to the pitch when Drift is up)
            for (int o = 0; o < kNumOsc; ++o)
            {
                if (--V.dCount[o] <= 0)
                {
                    V.dTarget[o] = 2.0f * rand01 (V.rng) - 1.0f;
                    V.dCount[o] = (int) ((0.4f + 0.8f * rand01 (V.rng)) * (float) sr);
                }
                V.d1[o] += driftCoef * (V.dTarget[o] - V.d1[o]);
                V.d2[o] += driftCoef * (V.d1[o] - V.d2[o]);
            }

            // each oscillator's frequency
            float f[kNumOsc];
            for (int o = 0; o < kNumOsc; ++o)
            {
                const bool keys = P.osc[o].keys;
                const int base = keys ? V.note : kFreeNote;
                const float q = quantizedCoarse (V.q[o], coarse[o], base);
                V.shown[o] = q;
                float n = (float) base + q + fine[o] + (keys ? bend : 0.0f);
                if (keys && glideOff != 0.0f) n += glideOff;
                if (driftAmt > 0.0f) n += driftAmt * V.d2[o];
                f[o] = noteToHz (n);
                if (lowDiv[o]) f[o] *= 1.0f / kLowDivide;
                V.hz[o] = f[o];
            }

            for (int j = 0; j < factor; ++j)
            {
                float cur[kNumOsc] = { V.prev[0], V.prev[1], V.prev[2] };
                float wrap[kNumOsc] = { -1.0f, -1.0f, -1.0f };
                float sum = 0.0f;
                for (int k = 0; k < kNumOsc; ++k)
                {
                    const int o = order[k];
                    // FM: the source's wave (this sample's if it has already run, otherwise the previous sample's)
                    float fi = f[o];
                    if (fmSrc[o] >= 0) fi = fmFrequency (f[o], fm[o], fmType, cur[fmSrc[o]]);
                    const double inc = std::clamp ((double) (fi / osr), -0.25, 0.25);
                    // Sync: restart at the source's new cycle
                    float resetAt = -1.0f;
                    if (src[o] >= 0) resetAt = pos[src[o]] < k ? wrap[src[o]] : V.prevWrap[src[o]];
                    // Duty: square for Osc 1 and 2; the PWM knob plus its CV route for Osc 3
                    float duty = 0.5f;
                    if (o == 2)
                    {
                        float cv = 0.0f;
                        if (pwmFrom == PwmOsc1) cv = cur[0];
                        else if (pwmFrom == PwmOsc2) cv = cur[1];
                        else if (pwmFrom == PwmEnvelope) cv = e;
                        else if (pwmFrom == PwmModWheel) cv = wheelV;
                        duty = dutyOf (pwmKnob + kPwmCvRange * pwmAmt * cv);
                    }
                    CoreOut c;
                    wrap[o] = V.core[o].process (inc, duty, resetAt, c, use[o]);

                    // the crossfader between the pair the Wave toggle picks (exactly one waveform at either end)
                    const float s = shape[o];
                    auto xf = [s] (float a, float b) { return s <= 0.0f ? a : (s >= 1.0f ? b : a + s * (b - a)); };
                    float up, down;
                    if (o == 0)      { up = xf (c.sine, c.tri);   down = xf (c.saw, c.pulse); }
                    else if (o == 1) { up = xf (c.sine, c.pulse); down = xf (c.tri, c.saw); }
                    else             { up = xf (c.sine, c.saw);   down = c.pulse; }
                    const float ww = waveW[o];
                    const float w = ww <= 0.0f ? up : (ww >= 1.0f ? down : up + ww * (down - up));
                    cur[o] = w;
                    sum += level[o] * w;
                }
                for (int o = 0; o < kNumOsc; ++o) { V.prev[o] = cur[o]; V.prevWrap[o] = wrap[o]; }
                os[j] += amp * sum;
                if (j == 0 && isScope)
                    for (int o = 0; o < kNumOsc; ++o) scopeOsc[o] = cur[o];
            }
        }
        running = nRunning;

        // Nothing running for longer than the filter is long: its memory is all zeros, so its output is 0 (CPU).
        silentFor = nRunning > 0 ? 0 : silentFor + 1;
        float y = silentFor > decim[decimIdx].numTaps() / factor + 4 ? 0.0f : decim[decimIdx].process (os);
        if (! std::isfinite (y))                     // should never happen; if it does, start clean rather than howl
        {
            reset();
            y = 0.0f;
        }
        const float hp = y - dcX + dcCoef * dcY;     // DC filter (a narrow pulse carries DC)
        dcX = y; dcY = hp;

        const float vol = sVolume.next (P.volume);
        const float sample = hp * (vol * vol * 2.0f) * qGain;   // Volume: 0 = silent, 0.71 = 0 dB, 1 = +6 dB
        for (int c = 0; c < numChannels; ++c)
            out[c][i] = sample;

        if (scope)
        {
            const int w = scopeWrite.load (std::memory_order_relaxed);
            for (int o = 0; o < kNumOsc; ++o) scopeBuf[o][(size_t) w].store (scopeOsc[o], std::memory_order_relaxed);
            scopeBuf[3][(size_t) w].store (hp, std::memory_order_relaxed);
            scopeWrite.store ((w + 1) & (kScopeSize - 1), std::memory_order_release);
            if (++slowCount >= slowEvery)
            {
                slowCount = 0;
                const int sw = slowWrite.load (std::memory_order_relaxed);
                for (int o = 0; o < kNumOsc; ++o) slowBuf[o][(size_t) sw].store (scopeOsc[o], std::memory_order_relaxed);
                slowWrite.store ((sw + 1) & (kSlowScopeSize - 1), std::memory_order_release);
            }
        }
    }

    for (int o = 0; o < kNumOsc; ++o)
    {
        shownCoarse[o].store (voices[scopeVoice].shown[o], std::memory_order_relaxed);
        shownHz[o].store (voices[scopeVoice].hz[o], std::memory_order_relaxed);
    }
}

} // namespace troika
