// Dubplay - small DSP building blocks (no JUCE dependency, so the self-test builds anywhere)
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>

namespace dp {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float dbToGain (float db) { return db <= -99.0f ? 0.0f : std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g)  { return g <= 1.0e-6f ? -120.0f : 20.0f * std::log10 (g); }
inline float mtof (float note)   { return 440.0f * std::pow (2.0f, (note - 69.0f) / 12.0f); }
inline float clampf (float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline long long floorDiv (long long a, long long b) { long long q = a / b; if ((a % b != 0) && ((a < 0) != (b < 0))) --q; return q; }
inline long long floorMod (long long a, long long b) { long long m = a % b; return m < 0 ? m + b : m; }
// time constant -> one-pole coefficient (reaches ~63% in t seconds)
inline float tcCoef (float seconds, float sr) { return seconds <= 0.0f ? 0.0f : std::exp (-1.0f / (seconds * sr)); }
// decay time to -60 dB -> per-sample multiplier
inline float t60Coef (float seconds, float sr) { return seconds <= 0.0f ? 0.0f : std::pow (0.001f, 1.0f / (seconds * sr)); }

inline uint32_t hash32 (uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x;
}

struct Rng
{
    uint32_t s = 0x9e3779b9U;
    explicit Rng (uint32_t seed = 0x9e3779b9U) : s (seed ? seed : 1U) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (next() >> 8) * (1.0f / 16777216.0f); }      // 0..1
    float bi()  { return uni() * 2.0f - 1.0f; }                         // -1..1
    int range (int lo, int hi) { return lo + (int) (next() % (uint32_t) (hi - lo + 1)); }
    bool chance (float p) { return uni() < p; }
};

// Paul Kellett's economy pink noise
struct Pink
{
    float b0 = 0, b1 = 0, b2 = 0;
    float process (float white)
    {
        b0 = 0.99765f * b0 + white * 0.0990460f;
        b1 = 0.96300f * b1 + white * 0.2965164f;
        b2 = 0.57000f * b2 + white * 1.0526913f;
        return (b0 + b1 + b2 + white * 0.1848f) * 0.25f;
    }
};

struct OnePoleLP
{
    float a = 0, z = 0;
    void setHz (float hz, float sr) { a = std::exp (-kTwoPi * clampf (hz, 1.0f, sr * 0.49f) / sr); }
    float process (float x) { z = x + a * (z - x); return z; }
    void reset() { z = 0; }
};

struct OnePoleHP
{
    OnePoleLP lp;
    void setHz (float hz, float sr) { lp.setHz (hz, sr); }
    float process (float x) { return x - lp.process (x); }
    void reset() { lp.reset(); }
};

// RBJ biquad, transposed direct form II
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    enum Type { LP, HP, BP, LowShelf, HighShelf, Peak };

    void set (Type t, float hz, float q, float gainDb, float sr)
    {
        hz = clampf (hz, 5.0f, sr * 0.49f);
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float w = kTwoPi * hz / sr, cw = std::cos (w), sw = std::sin (w);
        const float alpha = sw / (2.0f * q);
        float B0, B1, B2, A0, A1, A2;
        switch (t)
        {
            case LP: B0 = (1 - cw) * 0.5f; B1 = 1 - cw; B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case HP: B0 = (1 + cw) * 0.5f; B1 = -(1 + cw); B2 = B0; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case BP: B0 = alpha; B1 = 0; B2 = -alpha; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case Peak: B0 = 1 + alpha * A; B1 = -2 * cw; B2 = 1 - alpha * A; A0 = 1 + alpha / A; A1 = -2 * cw; A2 = 1 - alpha / A; break;
            case LowShelf:
            {
                const float s = 2 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) - (A - 1) * cw + s); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - s);
                A0 = (A + 1) + (A - 1) * cw + s; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - s; break;
            }
            default: // HighShelf
            {
                const float s = 2 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) + (A - 1) * cw + s); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - s);
                A0 = (A + 1) - (A - 1) * cw + s; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - s; break;
            }
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }
};

// Topology-preserving state-variable filter (Zavalishin), low-pass output with resonance
struct Svf
{
    float g = 0, k = 1.4f, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    void set (float hz, float res01, float sr)
    {
        g = std::tan (kPi * clampf (hz, 20.0f, sr * 0.45f) / sr);
        k = 2.0f - 1.96f * clampf (res01, 0.0f, 1.0f);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    float lp (float x)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        return v2;
    }
    void reset() { ic1 = ic2 = 0; }
};

// tanh with first-order antiderivative anti-aliasing (no oversampling needed for gentle drive)
struct TanhAdaa
{
    float x1 = 0;
    static float lncosh (float x) { const float a = std::fabs (x); return a + std::log1p (std::exp (-2.0f * a)) - 0.693147f; }
    float process (float x)
    {
        const float d = x - x1;
        float y;
        if (std::fabs (d) < 1.0e-4f) y = std::tanh (0.5f * (x + x1));
        else y = (lncosh (x) - lncosh (x1)) / d;
        x1 = x;
        return y;
    }
    void reset() { x1 = 0; }
};

// band-limited sawtooth (polyBLEP)
struct BlepSaw
{
    float phase = 0, inc = 0;
    void setHz (float hz, float sr) { inc = hz / sr; }
    static float blep (float t, float dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }
    float process()
    {
        float y = 2.0f * phase - 1.0f - blep (phase, inc);
        phase += inc; if (phase >= 1.0f) phase -= 1.0f;
        return y;
    }
};

// Circular delay line with fractional (cubic) read
struct DelayLine
{
    std::vector<float> buf; int w = 0, mask = 0;
    void init (int maxSamples)
    {
        int n = 1; while (n < maxSamples + 4) n <<= 1;
        buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
    }
    void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    float tap (int d) const { return buf[(size_t) ((w - 1 - d) & mask)]; }
    float read (float d) const   // d in samples, >= 1
    {
        d = clampf (d, 1.0f, (float) (mask - 4));
        const int i = (int) d; const float f = d - (float) i;
        const float ym1 = tap (i - 1), y0 = tap (i), y1 = tap (i + 1), y2 = tap (i + 2);
        const float c1 = 0.5f * (y1 - ym1), c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2, c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
        return ((c3 * f + c2) * f + c1) * f + y0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
};

struct Allpass
{
    DelayLine d; int len = 1; float g = 0.6f;
    void init (int samples, float gain) { d.init (samples + 2); len = std::max (1, samples); g = gain; }
    float process (float x)
    {
        const float del = d.tap (len - 1);
        const float v = x + g * del;
        d.push (v);
        return del - g * v;
    }
};

// smoothed parameter
struct Smooth
{
    float v = 0, target = 0, a = 0.999f;
    void init (float x, float seconds, float sr) { v = target = x; a = tcCoef (seconds, sr); }
    float next() { v = target + a * (v - target); return v; }
};

// kick-triggered ducking envelope: jumps to 1 on a hit (with a 1 ms ramp) and decays over `time`
struct Ducker
{
    float env = 0, ramp = 0, decay = 0.999f, rampCoef = 0.98f;
    void set (float timeSec, float sr) { decay = tcCoef (std::max (0.005f, timeSec) / 3.0f, sr); rampCoef = tcCoef (0.0008f, sr); }
    void hit() { ramp = 1.0f; }
    float process()
    {
        if (ramp > 0.0f) { env = 1.0f + rampCoef * (env - 1.0f); if (env > 0.98f) ramp = 0.0f; }
        else env *= decay;
        return env;
    }
};

} // namespace dp
