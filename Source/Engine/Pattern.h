// Dubplay - the step pattern (not automatable): shared lock-free between the UI and the audio thread
#pragma once
#include "Params.h"
#include <atomic>
#include <array>
#include <cstdint>
#include <string>
#include <algorithm>

namespace dp {

// one chord-path cell
enum ChordType : int { CAuto, CMin, CMin7, CMin9, CMin11, CMaj, CMaj7, CMaj9, CDom7, CSus2, CSus4, CDim, CMin7b5, CCustom, kNumChordTypes };
inline const char* chordTypeLabel (int t)
{
    static const char* n[kNumChordTypes] = { "Auto", "min", "m7", "m9", "m11", "maj", "maj7", "maj9", "7", "sus2", "sus4", "dim", "m7b5", "Custom" };
    return n[t < 0 || t >= kNumChordTypes ? 0 : t];
}

struct CellSpec
{
    int degree = 0;        // 0..6 scale degree of the key (natural minor)
    int type = CAuto;      // ChordType; Auto follows Chord Mode (diatonic sevenths / parallel minor)
    int inversion = 0;     // 0..3: lowest notes move up an octave
    int octave = 0;        // -1, 0, +1
    int barsCode = 0;      // PROG length: 0..3 = 1, 2, 4, 8 bars
    int customOffset = 0;  // Custom: lowest note, in semitones from the key's C3-octave root (-24..+24)
    uint32_t customMask = 0;  // Custom: bit i = a note i semitones above the lowest note (0..31)

    int bars() const { return 1 << (barsCode & 3); }
    bool operator== (const CellSpec& o) const
    {
        return degree == o.degree && type == o.type && inversion == o.inversion && octave == o.octave
            && barsCode == o.barsCode && customOffset == o.customOffset && customMask == o.customMask;
    }
    uint64_t pack() const
    {
        return (uint64_t) (degree & 7) | ((uint64_t) (type & 15) << 3) | ((uint64_t) (inversion & 3) << 7)
             | ((uint64_t) ((octave + 1) & 3) << 9) | ((uint64_t) (barsCode & 3) << 11)
             | ((uint64_t) ((customOffset + 32) & 63) << 13) | ((uint64_t) customMask << 19);
    }
    static CellSpec unpack (uint64_t v)
    {
        CellSpec c;
        c.degree = (int) (v & 7); if (c.degree > 6) c.degree = 6;
        c.type = (int) ((v >> 3) & 15); if (c.type >= kNumChordTypes) c.type = CAuto;
        c.inversion = (int) ((v >> 7) & 3);
        c.octave = (int) ((v >> 9) & 3) - 1; if (c.octave > 1) c.octave = 1;
        c.barsCode = (int) ((v >> 11) & 3);
        c.customOffset = (int) ((v >> 13) & 63) - 32;
        c.customMask = (uint32_t) (v >> 19);
        return c;
    }
};

inline CellSpec cellDeg (int d) { CellSpec c; c.degree = d; return c; }

// plain copy of a pattern, for grooves, dice and the BACK history
struct PatternData
{
    std::array<uint16_t, kNumLanes> steps {};   // bit i = step i on (the PITCH lane ignores this)
    std::array<int8_t, 16> pitch {};            // PITCH lane: -7..+7 scale degrees
    std::array<CellSpec, 8> cells {};           // chord path
};

struct PatternState
{
    std::array<std::atomic<uint16_t>, kNumLanes> steps;
    std::array<std::atomic<int8_t>, 16> pitch;
    std::array<std::atomic<uint64_t>, 8> cells;

    PatternState() { for (auto& s : steps) s = 0; for (auto& p : pitch) p = 0; for (auto& c : cells) c = CellSpec().pack(); }
    CellSpec cell (int i) const { return CellSpec::unpack (cells[(size_t) (i & 7)].load (std::memory_order_relaxed)); }
    void setCell (int i, const CellSpec& c) { cells[(size_t) (i & 7)].store (c.pack()); }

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
        for (int i = 0; i < 8; ++i) cells[(size_t) i].store (d.cells[(size_t) i].pack());
    }
    PatternData save() const
    {
        PatternData d;
        for (int l = 0; l < kNumLanes; ++l) d.steps[(size_t) l] = steps[(size_t) l].load();
        for (int i = 0; i < 16; ++i) d.pitch[(size_t) i] = pitch[(size_t) i].load();
        for (int i = 0; i < 8; ++i) d.cells[(size_t) i] = CellSpec::unpack (cells[(size_t) i].load());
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

// chord notes for a cell. pitchShift = PITCH lane offset in scale degrees. Up to 6 notes, low to high.
struct ChordNotes { std::array<int, 6> n {}; int count = 0; };

inline ChordNotes chordFromSpec (int root, const CellSpec& c, int autoMode, int pitchShift)
{
    ChordNotes out;
    auto add = [&] (int x) { if (out.count < 6) out.n[(size_t) out.count++] = x; };
    const int deg = c.degree + pitchShift;
    if (c.type == CCustom && c.customMask != 0)
    {
        const int base = 48 + root + c.customOffset + (scaleSemis (deg) - scaleSemis (c.degree));
        for (int i = 0; i < 32; ++i) if ((c.customMask >> i) & 1u) add (base + i);
    }
    else if (c.type == CAuto || c.type == CCustom)
    {
        const auto a = chordNotes (root, deg, autoMode);
        for (int x : a) add (x);
    }
    else
    {
        static const int iv[kNumChordTypes][7] = {
            { 0 }, { 0, 3, 7, -1 }, { 0, 3, 7, 10, -1 }, { 0, 3, 7, 10, 14, -1 }, { 0, 3, 7, 10, 14, 17, -1 },
            { 0, 4, 7, -1 }, { 0, 4, 7, 11, -1 }, { 0, 4, 7, 11, 14, -1 }, { 0, 4, 7, 10, -1 },
            { 0, 2, 7, -1 }, { 0, 5, 7, -1 }, { 0, 3, 6, -1 }, { 0, 3, 6, 10, -1 }, { 0 } };
        int r = 48 + root + scaleSemis (deg);
        while (r > 66) r -= 12;
        while (r < 43) r += 12;
        for (int j = 0; j < 7 && iv[c.type][j] >= 0; ++j) add (r + iv[c.type][j]);
    }
    if (out.count == 0) return out;
    // inversion: move the lowest notes up an octave, then re-sort
    for (int k = 0; k < c.inversion && k < out.count - 1; ++k)
    {
        int lo = 0; for (int j = 1; j < out.count; ++j) if (out.n[(size_t) j] < out.n[(size_t) lo]) lo = j;
        out.n[(size_t) lo] += 12;
    }
    for (int a = 1; a < out.count; ++a)   // insertion sort (6 notes at most)
        for (int b = a; b > 0 && out.n[(size_t) (b - 1)] > out.n[(size_t) b]; --b) std::swap (out.n[(size_t) (b - 1)], out.n[(size_t) b]);
    for (int j = 0; j < out.count; ++j) out.n[(size_t) j] = std::max (24, std::min (96, out.n[(size_t) j] + 12 * c.octave));
    return out;
}

inline const char* noteNameOf (int midi)
{
    static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return n[((midi % 12) + 12) % 12];
}

// best-effort chord name ("Fm7", "Ab maj7", or the note names)
inline std::string chordName (const ChordNotes& c)
{
    if (c.count == 0) return "-";
    uint16_t pcs = 0; for (int i = 0; i < c.count; ++i) pcs = (uint16_t) (pcs | (1u << (((c.n[(size_t) i] % 12) + 12) % 12)));
    struct T { int iv[6]; const char* name; };
    static const T t[] = {
        { { 0, 3, 7, 10, -1 }, "m7" }, { { 0, 2, 3, 7, 10, -1 }, "m9" }, { { 0, 2, 3, 5, 7, 10 }, "m11" }, { { 0, 3, 5, 7, 10, -1 }, "m11" },
        { { 0, 4, 7, 11, -1 }, "maj7" }, { { 0, 2, 4, 7, 11, -1 }, "maj9" }, { { 0, 4, 7, 10, -1 }, "7" }, { { 0, 3, 6, 10, -1 }, "m7b5" },
        { { 0, 3, 7, -1 }, "m" }, { { 0, 4, 7, -1 }, "" }, { { 0, 2, 7, -1 }, "sus2" }, { { 0, 5, 7, -1 }, "sus4" }, { { 0, 3, 6, -1 }, "dim" },
        { { 0, 3, 10, -1 }, "m7" }, { { 0, 4, 11, -1 }, "maj7" } };
    const int lowPc = ((c.n[0] % 12) + 12) % 12;
    for (int pass = 0; pass < 2; ++pass)
        for (int r = 0; r < 12; ++r)
        {
            const int root = pass == 0 ? lowPc : r;
            if (! ((pcs >> root) & 1)) continue;
            const uint16_t rel = (uint16_t) (((pcs >> root) | (pcs << (12 - root))) & 0xfff);
            for (const auto& x : t)
            {
                uint16_t m = 0; for (int k = 0; k < 6 && x.iv[k] >= 0; ++k) m = (uint16_t) (m | (1u << x.iv[k]));
                if (rel == m) return std::string (noteNameOf (root)) + x.name;
            }
            if (pass == 0) break;
        }
    std::string s;
    for (int i = 0; i < c.count; ++i) { if (i) s += " "; s += noteNameOf (c.n[(size_t) i]); }
    return s;
}

} // namespace dp
