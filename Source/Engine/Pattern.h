// Dubplay - the step pattern (not automatable): shared lock-free between the UI and the audio thread
#pragma once
#include "Params.h"
#include <atomic>
#include <array>
#include <cstdint>

namespace dp {

// plain copy of a pattern, for grooves, dice and the BACK history
struct PatternData
{
    std::array<uint16_t, kNumLanes> steps {};   // bit i = step i on (the PITCH lane ignores this)
    std::array<int8_t, 16> pitch {};            // PITCH lane: -7..+7 scale degrees
    std::array<int8_t, 8> cells {};             // chord path: scale degree 0..6 per cell
};

struct PatternState
{
    std::array<std::atomic<uint16_t>, kNumLanes> steps;
    std::array<std::atomic<int8_t>, 16> pitch;
    std::array<std::atomic<int8_t>, 8> cells;

    PatternState() { for (auto& s : steps) s = 0; for (auto& p : pitch) p = 0; for (auto& c : cells) c = 0; }

    bool step (int lane, int i) const { return (steps[(size_t) lane].load (std::memory_order_relaxed) >> i) & 1u; }
    void setStep (int lane, int i, bool on)
    {
        uint16_t v = steps[(size_t) lane].load();
        v = on ? (uint16_t) (v | (1u << i)) : (uint16_t) (v & ~(1u << i));
        steps[(size_t) lane].store (v);
    }
    void load (const PatternData& d)
    {
        for (int l = 0; l < kNumLanes; ++l) steps[(size_t) l].store (d.steps[(size_t) l]);
        for (int i = 0; i < 16; ++i) pitch[(size_t) i].store (d.pitch[(size_t) i]);
        for (int i = 0; i < 8; ++i) cells[(size_t) i].store (d.cells[(size_t) i]);
    }
    PatternData save() const
    {
        PatternData d;
        for (int l = 0; l < kNumLanes; ++l) d.steps[(size_t) l] = steps[(size_t) l].load();
        for (int i = 0; i < 16; ++i) d.pitch[(size_t) i] = pitch[(size_t) i].load();
        for (int i = 0; i < 8; ++i) d.cells[(size_t) i] = cells[(size_t) i].load();
        return d;
    }
};

inline uint16_t stepsFromString (const char* s)   // "x...x...x...x..." -> bits
{
    uint16_t v = 0;
    for (int i = 0; i < 16 && s[i]; ++i) if (s[i] == 'x' || s[i] == 'X') v = (uint16_t) (v | (1u << i));
    return v;
}

// position of a lane for absolute sixteenth k (deterministic, so jumping around the song stays in phase)
inline int lanePosition (long long k, int len, int dir)
{
    len = len < 1 ? 1 : (len > 16 ? 16 : len);
    const long long m = ((k % len) + len) % len;
    switch (dir)
    {
        case 1: return (int) (len - 1 - m);                                   // REV
        case 2:                                                                 // PING
        {
            if (len == 1) return 0;
            const long long period = 2LL * len - 2;
            const long long q = ((k % period) + period) % period;
            return (int) (q < len ? q : period - q);
        }
        default: return (int) m;                                               // FWD
    }
}

// natural minor (aeolian) - the home scale of dub techno
inline int scaleSemis (int degree)
{
    static const int s[7] = { 0, 2, 3, 5, 7, 8, 10 };
    const int oct = (degree >= 0) ? degree / 7 : -((-degree + 6) / 7);
    const int d = degree - oct * 7;
    return s[d] + 12 * oct;
}

// four chord notes (MIDI) for a scale degree; mode 0 = diatonic sevenths, 1 = parallel minor-7 shapes
inline std::array<int, 4> chordNotes (int root, int degree, int mode)
{
    std::array<int, 4> n {};
    const int base = 48 + root;
    if (mode == 1)
    {
        static const int shape[4] = { 0, 3, 7, 10 };
        for (int j = 0; j < 4; ++j) n[(size_t) j] = base + scaleSemis (degree) + shape[j];
    }
    else
        for (int j = 0; j < 4; ++j) n[(size_t) j] = base + scaleSemis (degree + 2 * j);
    // keep the chord root between G2 and F#4
    while (n[0] > 66) for (auto& x : n) x -= 12;
    while (n[0] < 43) for (auto& x : n) x += 12;
    return n;
}

} // namespace dp
