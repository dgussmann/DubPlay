// Dubplay - the synthesised voices: kick, rumble, sub, chord, hats, hiss
#pragma once
#include "../Dsp/Dsp.h"
#include <array>

namespace dp {

struct Kick
{
    float sr = 48000, t = 0, phase = 0;
    bool active = false;
    float tune = 50, sweep = 26, decay = 0.42f, knock = 0.3f, driveDb = 3;
    float ampMul = 0.999f, amp = 0, pitchEnv = 0, pitchMul = 0.999f, clickEnv = 0, clickMul = 0.99f;
    Rng rng { 0x51a3u };
    OnePoleHP clickHp; Biquad clickBp; TanhAdaa sat;

    void prepare (float s) { sr = s; clickHp.setHz (900, sr); clickBp.set (Biquad::BP, 3200, 0.8f, 0, sr); }
    void set (float tuneHz, float sweepSt, float decMs, float knock01, float drive)
    {
        tune = tuneHz; sweep = sweepSt; decay = decMs * 0.001f; knock = knock01; driveDb = drive;
        ampMul = t60Coef (decay, sr);
        pitchMul = tcCoef (0.028f + 0.04f * (decay / 1.5f), sr);
        clickMul = tcCoef (0.0025f, sr);
    }
    void trigger() { active = true; t = 0; phase = 0.25f; amp = 1; pitchEnv = 1; clickEnv = 1; }
    float process()
    {
        if (! active) return 0.0f;
        const float f = tune * std::pow (2.0f, sweep * pitchEnv / 12.0f);
        phase += f / sr; if (phase >= 1.0f) phase -= 1.0f;
        float body = std::sin (kTwoPi * phase);
        // attack ramp of ~0.3 ms keeps the start click-free when knock is 0
        const float atk = t < 0.0003f ? t / 0.0003f : 1.0f;
        float click = clickBp.process (clickHp.process (rng.bi())) * clickEnv * knock * 2.5f;
        float y = (body * amp * atk) + click;
        const float g = dbToGain (driveDb);
        y = sat.process (y * g) / std::tanh (std::max (1.0f, g));
        amp *= ampMul; pitchEnv *= pitchMul; clickEnv *= clickMul; t += 1.0f / sr;
        if (amp < 1.0e-4f && t > 0.02f) active = false;
        return y;
    }
};

// kick tail through a dark little reverb: the dub-techno "rumble". Mono.
struct Rumble
{
    float sr = 48000;
    Allpass ap[3]; DelayLine c1, c2; int l1 = 1, l2 = 1; float fb1 = 0.5f, fb2 = 0.5f;
    Biquad lp1, lp2; OnePoleHP hp; OnePoleLP damp1, damp2;

    void prepare (float s)
    {
        sr = s;
        const float ms[3] = { 4.7f, 9.1f, 13.3f };
        for (int i = 0; i < 3; ++i) ap[i].init ((int) (ms[i] * 0.001f * sr), 0.62f);
        l1 = (int) (0.0373f * sr); l2 = (int) (0.0519f * sr);
        c1.init (l1 + 4); c2.init (l2 + 4);
        hp.setHz (28, sr);
    }
    void set (float lengthMs, float toneHz)
    {
        const float t60 = std::max (0.06f, lengthMs * 0.001f);
        fb1 = std::pow (0.001f, ((float) l1 / sr) / t60);
        fb2 = std::pow (0.001f, ((float) l2 / sr) / t60);
        lp1.set (Biquad::LP, toneHz, 0.707f, 0, sr); lp2.set (Biquad::LP, toneHz, 0.707f, 0, sr);
        damp1.setHz (toneHz * 1.5f, sr); damp2.setHz (toneHz * 1.5f, sr);
    }
    float process (float kickIn)
    {
        float x = kickIn;
        for (auto& a : ap) x = a.process (x);
        const float y1 = c1.tap (l1 - 1), y2 = c2.tap (l2 - 1);
        c1.push (x + fb1 * damp1.process (y1));
        c2.push (x + fb2 * damp2.process (y2));
        return hp.process (lp2.process (lp1.process ((y1 + y2) * 0.7f)));
    }
};

struct Sub
{
    float sr = 48000, phase = 0, amp = 0, target = 0, atk = 0.99f, rel = 0.999f;
    float freq = 43.65f; int gate = 0;
    TanhAdaa sat;
    void prepare (float s) { sr = s; atk = tcCoef (0.003f, sr); rel = tcCoef (0.06f, sr); }
    void setNote (int midi) { freq = mtof ((float) midi); }
    void trigger (int gateSamples) { gate = gateSamples; target = 1.0f; }
    float process (float drive01)
    {
        if (gate > 0) { if (--gate == 0) target = 0.0f; }
        amp = target + (target > amp ? atk : rel) * (amp - target);
        if (amp < 1.0e-5f && target == 0.0f) { amp = 0; return 0.0f; }
        phase += freq / sr; if (phase >= 1.0f) phase -= 1.0f;
        float y = std::sin (kTwoPi * phase) * amp;
        if (drive01 > 0.0f) { const float g = 1.0f + drive01 * 2.0f; y = sat.process (y * g) / std::tanh (g); }
        return y;
    }
};

// chord stab: up to 6 notes x 2 detuned saws, resonant low-pass with LFO and a little envelope
struct Chord
{
    float sr = 48000;
    std::array<BlepSaw, 12> osc;
    std::array<float, 6> notes { 53, 56, 60, 63, 0, 0 };
    int count = 4;
    float amp = 0, atkPhase = 1, decMul = 0.999f, env = 0, norm = 1.0f;
    Svf fl, fr; int coefCount = 0;
    float detune = 12;

    void prepare (float s) { sr = s; Rng r (0xc0ffeeu); for (auto& o : osc) o.phase = r.uni(); retune(); }
    void setNotes (const int* n, int c)
    {
        count = std::max (1, std::min (6, c));
        for (int i = 0; i < count; ++i) notes[(size_t) i] = (float) n[i];
        norm = std::sqrt (4.0f / (float) count);
        retune();
    }
    void setDetune (float cents) { if (cents != detune) { detune = cents; retune(); } }
    void retune()
    {
        const float d = std::pow (2.0f, detune / 1200.0f);
        for (int i = 0; i < count; ++i)
        {
            const float f = mtof (notes[(size_t) i]);
            osc[(size_t) (2 * i)].setHz (f * d, sr);
            osc[(size_t) (2 * i + 1)].setHz (f / d, sr);
        }
    }
    void setDecay (float ms) { decMul = t60Coef (ms * 0.001f, sr); }
    void trigger() { atkPhase = 0; env = 1.0f; }
    // cutoffHz already includes the LFO
    void process (float cutoffHz, float res, float& outL, float& outR)
    {
        if (atkPhase < 1.0f) { atkPhase += 1.0f / (0.002f * sr); amp = std::min (1.0f, atkPhase); }
        else amp *= decMul;
        env *= decMul;
        if (amp < 1.0e-5f) { outL = outR = 0; fl.lp (0); fr.lp (0); return; }
        float l = 0, r = 0;
        for (int i = 0; i < count; ++i) { l += osc[(size_t) (2 * i)].process(); r += osc[(size_t) (2 * i + 1)].process(); }
        if (--coefCount <= 0)
        {
            coefCount = 16;
            const float hz = clampf (cutoffHz * std::pow (2.0f, 1.2f * env), 30.0f, 18000.0f);
            fl.set (hz, res, sr); fr.set (hz, res, sr);
        }
        outL = fl.lp (l * 0.4f * norm) * amp;
        outR = fr.lp (r * 0.4f * norm) * amp;
    }
};

struct Hats
{
    float sr = 48000;
    float openAmp = 0, openMul = 0.999f, closedAmp = 0, closedMul = 0.99f, chokeMul = 0.99f;
    bool choking = false;
    Rng rng { 0x4a75u };
    Biquad openHp, openBp, closedHp, closedBp;
    void prepare (float s)
    {
        sr = s;
        openHp.set (Biquad::HP, 6500, 0.707f, 0, sr); openBp.set (Biquad::BP, 9500, 0.9f, 0, sr);
        closedHp.set (Biquad::HP, 8000, 0.707f, 0, sr); closedBp.set (Biquad::BP, 11000, 1.1f, 0, sr);
        chokeMul = tcCoef (0.004f, sr);
    }
    void set (float openMs, float closedMs) { openMul = t60Coef (openMs * 0.001f, sr); closedMul = t60Coef (closedMs * 0.001f, sr); }
    void open()   { openAmp = 1; choking = false; }
    void closed() { closedAmp = 1; if (openAmp > 0) choking = true; }
    void process (float openGain, float closedGain, float& o, float& c)
    {
        const float n = rng.bi();
        o = (openAmp > 1.0e-5f) ? openBp.process (openHp.process (n)) * 1.6f * openAmp * openGain : 0.0f;
        c = (closedAmp > 1.0e-5f) ? closedBp.process (closedHp.process (n)) * 1.8f * closedAmp * closedGain : 0.0f;
        openAmp *= choking ? chokeMul : openMul;
        closedAmp *= closedMul;
    }
};

struct Hiss
{
    float sr = 48000;
    Rng rl { 0x1111u }, rr { 0x2222u }, rc { 0x3333u };
    Pink pl, pr; OnePoleHP hpL, hpR; OnePoleLP lpL, lpR; OnePoleLP brownL, brownR;
    float crackle = 0; Biquad crackBp;
    void prepare (float s) { sr = s; crackBp.set (Biquad::BP, 2500, 0.7f, 0, sr); brownL.setHz (250, sr); brownR.setHz (250, sr); setColour (1); }
    void setColour (int c)
    {
        if (c == 0) { hpL.setHz (4000, sr); hpR.setHz (4000, sr); lpL.setHz (16000, sr); lpR.setHz (16000, sr); }
        else if (c == 1) { hpL.setHz (400, sr); hpR.setHz (400, sr); lpL.setHz (9000, sr); lpR.setHz (9000, sr); }
        else { hpL.setHz (60, sr); hpR.setHz (60, sr); lpL.setHz (1500, sr); lpR.setHz (1500, sr); }
    }
    // motionGain is computed by the engine (breath / pump); crackle adds random clicks
    void process (int colour, bool crackleOn, float gain, float& l, float& r)
    {
        float a = rl.bi(), b = rr.bi();
        if (colour == 1) { a = pl.process (a) * 2.0f; b = pr.process (b) * 2.0f; }
        else if (colour == 2) { a = brownL.process (pl.process (a)) * 6.0f; b = brownR.process (pr.process (b)) * 6.0f; }
        l = lpL.process (hpL.process (a));
        r = lpR.process (hpR.process (b));
        if (crackleOn)
        {
            if (rc.uni() < 30.0f / sr) crackle = rc.bi() * (0.5f + rc.uni() * 3.0f);
            const float c = crackBp.process (crackle); crackle *= 0.6f;
            l += c; r += c * 0.8f;
        }
        l *= gain; r *= gain;
    }
};

} // namespace dp
