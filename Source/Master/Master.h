// Dubplay - master chain: bus filters, glue, tilt, saturate, width, tape (with stop), lookahead limiter, meters
#pragma once
#include "../Dsp/Dsp.h"
#include <array>
#include <vector>

namespace dp {

struct Glue
{
    float sr = 48000, rms = 0, rmsCoef = 0.999f, grDb = 0, atk = 0.99f, rel = 0.999f;
    float thr = -14, ratio = 2, makeup = 2;
    void prepare (float s) { sr = s; rmsCoef = tcCoef (0.010f, sr); }
    void set (float thrDb, float r, float atkMs, float relMs, float makeupDb)
    {
        thr = thrDb; ratio = std::max (1.0f, r); makeup = makeupDb;
        atk = tcCoef (atkMs * 0.001f, sr); rel = tcCoef (relMs * 0.001f, sr);
    }
    void process (float& l, float& r)
    {
        const float m = std::max (l * l, r * r);
        rms = m + rmsCoef * (rms - m);
        const float lvl = 10.0f * std::log10 (rms + 1.0e-12f);
        const float knee = 6.0f, over = lvl - thr;
        float target = 0;
        if (over > knee * 0.5f) target = over * (1.0f - 1.0f / ratio);
        else if (over > -knee * 0.5f) { const float o = over + knee * 0.5f; target = (1.0f - 1.0f / ratio) * o * o / (2.0f * knee); }
        grDb = target + (target > grDb ? atk : rel) * (grDb - target);
        const float g = dbToGain (makeup - grDb);
        l *= g; r *= g;
    }
};

struct Tilt
{
    Biquad lsL, lsR, hsL, hsR; float last = 999;
    void set (float db, float sr)
    {
        if (db == last) return;
        last = db;
        lsL.set (Biquad::LowShelf, 800, 0.5f, -db * 0.5f, sr); lsR = lsL;
        hsL.set (Biquad::HighShelf, 800, 0.5f, db * 0.5f, sr); hsR = hsL;
        lsR.z1 = lsR.z2 = hsR.z1 = hsR.z2 = 0;
    }
    void process (float& l, float& r) { l = hsL.process (lsL.process (l)); r = hsR.process (lsR.process (r)); }
};

struct Saturate
{
    TanhAdaa l, r;
    void process (float amt, float& L, float& R)
    {
        if (amt <= 0.0f) return;
        const float g = 1.0f + amt * 4.0f, norm = 1.0f / std::tanh (g);
        L = (1.0f - amt) * L + amt * l.process (L * g) * norm;
        R = (1.0f - amt) * R + amt * r.process (R * g) * norm;
    }
};

struct Width
{
    OnePoleHP sideHp;
    void prepare (float sr) { sideHp.setHz (120, sr); }
    void process (float w, float& l, float& r)
    {
        const float m = 0.5f * (l + r);
        float s = sideHp.process (0.5f * (l - r)) * w;   // the low end stays mono
        l = m + s; r = m - s;
    }
};

// Tape: drive into a soft asymmetric curve, head bump + HF roll-off per speed, wow/flutter, grain, varispeed STOP
struct Tape
{
    float sr = 48000;
    TanhAdaa satL, satR; Biquad bumpL, bumpR, hfL, hfR, hf2L, hf2R;
    DelayLine wl, wr; float wowPh = 0, flPh = 0; Rng rng { 0x7a9eu }; OnePoleLP flNoise;
    std::vector<float> sbL, sbR; int smask = 0; long long wc = 0; double readPos = 0;
    float speed = 1; bool stopped = false;
    int curSpeed = -1;

    void prepare (float s)
    {
        sr = s;
        wl.init ((int) (0.05f * sr)); wr.init ((int) (0.05f * sr));
        int n = 1; while (n < (int) (10.0f * sr)) n <<= 1;
        sbL.assign ((size_t) n, 0); sbR.assign ((size_t) n, 0); smask = n - 1; wc = 0; readPos = 0;
        flNoise.setHz (12, sr);
    }
    void setSpeed (int sp)
    {
        if (sp == curSpeed) return;
        curSpeed = sp;
        const float bumpHz[3] = { 45, 62, 90 }, hfHz[3] = { 6500, 11000, 16500 };
        bumpL.set (Biquad::Peak, bumpHz[sp], 1.2f, 2.0f, sr); bumpR = bumpL;
        hfL.set (Biquad::LP, hfHz[sp], 0.6f, 0, sr); hfR = hfL; hf2L.set (Biquad::LP, hfHz[sp] * 1.3f, 0.6f, 0, sr); hf2R = hf2L;
    }
    // driveDb 0..18; kickEnv 0..1 used to lean the drive off the kick
    void process (float& l, float& r, float driveDb, float kickLean, float kickEnv, float outDb,
                  float wow, float flutter, float grain)
    {
        const float d = driveDb * (1.0f - 0.7f * kickLean * kickEnv);
        const float g = dbToGain (d), comp = dbToGain (-d * 0.75f);   // roughly level-matched: more drive = more density, not much more level
        float a = satL.process (l * g + 0.08f) - std::tanh (0.08f), b = satR.process (r * g + 0.08f) - std::tanh (0.08f);
        a *= comp; b *= comp;
        a = hf2L.process (hfL.process (bumpL.process (a))); b = hf2R.process (hfR.process (bumpR.process (b)));
        if (grain > 0.0f)
        {
            const float n = rng.bi() * grain * 0.004f;
            a += n * (1.0f + std::fabs (a) * 4.0f); b += rng.bi() * grain * 0.004f * (1.0f + std::fabs (b) * 4.0f);
        }
        // wow (0.55 Hz) and flutter (6.5 Hz + noise) modulate a short delay
        wowPh += 0.55f / sr; if (wowPh >= 1) wowPh -= 1;
        flPh += 6.5f / sr; if (flPh >= 1) flPh -= 1;
        const float fn = flNoise.process (rng.bi());
        const float mod = wow * 0.0018f * sr * std::sin (kTwoPi * wowPh)
                        + flutter * 0.00012f * sr * (std::sin (kTwoPi * flPh) + 3.0f * fn);
        const float base = 0.006f * sr;
        wl.push (a); wr.push (b);
        l = wl.read (base + mod); r = wr.read (base + mod);
        const float og = dbToGain (outDb); l *= og; r *= og;
    }
    // varispeed buffer for STOP: speed 1 = straight through; below 1 the read head falls behind
    void varispeed (float& l, float& r)
    {
        sbL[(size_t) (wc & smask)] = l; sbR[(size_t) (wc & smask)] = r;
        if (! stopped) { readPos = (double) wc; ++wc; return; }
        readPos = std::min (readPos + (double) speed, (double) wc);
        const long long i = (long long) std::floor (readPos); const float f = (float) (readPos - (double) i);
        const long long j = std::min (i + 1, wc);
        const float g = std::sqrt (clampf (speed, 0.0f, 1.0f));          // tape fades out as it slows
        l = (sbL[(size_t) (i & smask)] + f * (sbL[(size_t) (j & smask)] - sbL[(size_t) (i & smask)])) * g;
        r = (sbR[(size_t) (i & smask)] + f * (sbR[(size_t) (j & smask)] - sbR[(size_t) (i & smask)])) * g;
        ++wc;
    }
};

struct Limiter
{
    float sr = 48000; int look = 72;
    DelayLine dl, dr; std::vector<float> gq; int gi = 0;
    float gain = 1, relCoef = 0.999f, grDb = 0;
    float hl[3] {}, hr[3] {};
    void prepare (float s)
    {
        sr = s; look = std::max (8, (int) (0.0015f * sr));
        dl.init (look + 8); dr.init (look + 8); gq.assign ((size_t) look, 1.0f); gi = 0;
        relCoef = tcCoef (0.060f, sr);
    }
    void process (float ceilingDb, float& l, float& r)
    {
        const float ceil = dbToGain (ceilingDb);
        // inter-sample peak guard: cubic midpoint between the previous two samples of each channel
        const float mL = (-hl[0] + 9.0f * hl[1] + 9.0f * hl[2] - l) * 0.0625f;
        const float mR = (-hr[0] + 9.0f * hr[1] + 9.0f * hr[2] - r) * 0.0625f;
        hl[0] = hl[1]; hl[1] = hl[2]; hl[2] = l; hr[0] = hr[1]; hr[1] = hr[2]; hr[2] = r;
        const float pk = std::max ({ std::fabs (l), std::fabs (r), std::fabs (mL), std::fabs (mR) });
        const float need = pk > ceil ? ceil / pk : 1.0f;
        gq[(size_t) gi] = need; gi = (gi + 1) % look;
        float mn = 1.0f; for (float v : gq) mn = std::min (mn, v);
        // attack reaches the minimum within the lookahead, release is smooth
        if (mn < gain) gain = mn + (gain - mn) * std::exp (-6.0f / (float) look);
        else gain = mn + relCoef * (gain - mn);
        dl.push (l); dr.push (r);
        l = dl.tap (look - 1) * gain; r = dr.tap (look - 1) * gain;
        // hard safety at the ceiling
        l = clampf (l, -ceil, ceil); r = clampf (r, -ceil, ceil);
        grDb = -gainToDb (gain);
    }
};

// short-term loudness (3 s, BS.1770 K-weighting)
struct LufsS
{
    Biquad shL, shR, hpL, hpR; double acc = 0; int count = 0, blockLen = 4800;
    std::array<double, 30> blocks {}; int bi = 0, filled = 0; float value = -70;
    void prepare (float sr)
    {
        shL.set (Biquad::HighShelf, 1681.97f, 0.7072f, 4.0f, sr); shR = shL;
        hpL.set (Biquad::HP, 38.14f, 0.5003f, 0, sr); hpR = hpL;
        blockLen = (int) (0.1f * sr);
    }
    void process (float l, float r)
    {
        const float a = hpL.process (shL.process (l)), b = hpR.process (shR.process (r));
        acc += (double) a * a + (double) b * b;
        if (++count >= blockLen)
        {
            blocks[(size_t) bi] = acc / count; bi = (bi + 1) % 30; filled = std::min (30, filled + 1);
            acc = 0; count = 0;
            double s = 0; for (int i = 0; i < filled; ++i) s += blocks[(size_t) i];
            const double ms = s / std::max (1, filled);
            value = ms > 1.0e-10 ? (float) (-0.691 + 10.0 * std::log10 (ms)) : -70.0f;
        }
    }
};

} // namespace dp
