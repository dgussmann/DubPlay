// Dubplay - tempo echo with filtered, saturated feedback and wobble; 8-line FDN room
#pragma once
#include "../Dsp/Dsp.h"
#include <array>

namespace dp {

// echo time choices in beats (quarter notes): 1/16T 1/16 1/8T 1/16D 1/8 1/4T 1/8D 1/4 1/2T 1/4D 1/2
inline float echoBeats (int choice)
{
    static const float b[11] = { 1.0f / 6, 0.25f, 1.0f / 3, 0.375f, 0.5f, 2.0f / 3, 0.75f, 1.0f, 4.0f / 3, 1.5f, 2.0f };
    return b[choice < 0 ? 0 : (choice > 10 ? 10 : choice)];
}

struct Echo
{
    float sr = 48000;
    DelayLine dl, dr;
    Smooth time;
    OnePoleHP hpL, hpR; OnePoleLP lpL, lpR, lp2L, lp2R; TanhAdaa satL, satR;
    float wobPhase = 0;

    void prepare (float s)
    {
        sr = s;
        dl.init ((int) (4.5f * sr)); dr.init ((int) (4.5f * sr));
        time.init (0.3f * sr, 0.08f, sr);
    }
    void clear() { dl.clear(); dr.clear(); }
    void set (float lcHz, float hcHz)
    {
        hpL.setHz (lcHz, sr); hpR.setHz (lcHz, sr);
        lpL.setHz (hcHz, sr); lpR.setHz (hcHz, sr); lp2L.setHz (hcHz * 1.4f, sr); lp2R.setHz (hcHz * 1.4f, sr);
    }
    // timeSamples: target delay; feedback 0..0.95; drive 0..1; wobble 0..1 at wobHz
    void process (float inL, float inR, float timeSamples, float feedback, float drive, float wobble, float wobHz,
                  float& outL, float& outR)
    {
        time.target = clampf (timeSamples, 16.0f, 4.4f * sr);
        const float t = time.next();
        wobPhase += wobHz / sr; if (wobPhase >= 1.0f) wobPhase -= 1.0f;
        const float wob = 1.0f + wobble * 0.012f * std::sin (kTwoPi * wobPhase);
        const float yl = dl.read (t * wob);
        const float yr = dr.read (t * 1.013f * wob);
        const float g = 1.0f + drive * 3.0f, norm = 1.0f / std::tanh (g);
        float fl = satL.process (lp2L.process (lpL.process (hpL.process (yl))) * g) * norm;
        float fr = satR.process (lp2R.process (lpR.process (hpR.process (yr))) * g) * norm;
        // 30% cross-feed gives the echoes a slow left-right drift
        dl.push (inL + feedback * (0.7f * fl + 0.3f * fr));
        dr.push (inR + feedback * (0.7f * fr + 0.3f * fl));
        outL = yl; outR = yr;
    }
};

struct Room
{
    static constexpr int N = 8;
    float sr = 48000;
    std::array<DelayLine, N> line; std::array<int, N> len {}; std::array<float, N> gain {};
    std::array<OnePoleLP, N> damp;
    DelayLine pre; Allpass ap1, ap2, ap3, ap4;
    Biquad lcL, lcR;
    int preSamples = 0;

    void prepare (float s)
    {
        sr = s;
        const float ms[N] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 59.9f, 67.7f, 73.1f };
        for (int i = 0; i < N; ++i) { len[(size_t) i] = (int) (ms[i] * 0.001f * sr); line[(size_t) i].init (len[(size_t) i] + 4); }
        pre.init ((int) (0.25f * sr));
        ap1.init ((int) (0.0047f * sr), 0.7f); ap2.init ((int) (0.0071f * sr), 0.7f);
        ap3.init ((int) (0.0113f * sr), 0.6f); ap4.init ((int) (0.0163f * sr), 0.6f);
    }
    void clear() { for (auto& l : line) l.clear(); pre.clear(); }
    void set (float decaySec, float lpHz, float preMs, float lcHz)
    {
        for (int i = 0; i < N; ++i)
        {
            gain[(size_t) i] = std::pow (0.001f, ((float) len[(size_t) i] / sr) / std::max (0.1f, decaySec));
            damp[(size_t) i].setHz (lpHz, sr);
        }
        preSamples = (int) (preMs * 0.001f * sr);
        lcL.set (Biquad::HP, lcHz, 0.707f, 0, sr); lcR.set (Biquad::HP, lcHz, 0.707f, 0, sr);
    }
    void process (float inL, float inR, float& outL, float& outR)
    {
        pre.push ((inL + inR) * 0.5f);
        float x = preSamples > 0 ? pre.tap (preSamples - 1) : (inL + inR) * 0.5f;
        x = ap2.process (ap1.process (x));
        const float xs = ap4.process (ap3.process (x));
        std::array<float, N> y;
        for (int i = 0; i < N; ++i) y[(size_t) i] = damp[(size_t) i].process (line[(size_t) i].tap (len[(size_t) i] - 1)) * gain[(size_t) i];
        // 8x8 Hadamard mix (fast Walsh-Hadamard), normalised
        for (int h = 1; h < N; h <<= 1)
            for (int i = 0; i < N; i += h << 1)
                for (int j = i; j < i + h; ++j) { const float a = y[(size_t) j], b = y[(size_t) (j + h)]; y[(size_t) j] = a + b; y[(size_t) (j + h)] = a - b; }
        const float norm = 0.35355339f;
        float l = 0, r = 0;
        for (int i = 0; i < N; ++i)
        {
            const float v = y[(size_t) i] * norm;
            line[(size_t) i].push (v + ((i & 1) ? xs : x));
            if (i & 1) r += v; else l += v;
        }
        outL = lcL.process (l * 0.5f);
        outR = lcR.process (r * 0.5f);
    }
};

} // namespace dp
