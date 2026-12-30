// Dubplay - starting grooves, dice and the BACK history (message thread only)
#pragma once
#include "Params.h"
#include "Pattern.h"
#include <deque>
#include <initializer_list>

namespace dp {

struct Snapshot
{
    std::array<float, kNumParams> params {};
    PatternData pattern;
};

// INIT 2: the groove Dubplay loads with
inline Snapshot groove2()
{
    Snapshot s; s.params = defaultParams();
    auto& d = s.pattern;
    d.steps[LKick]   = stepsFromString ("x...x...x...x...");
    d.steps[LSub]    = stepsFromString ("..x...x...x...x.");
    d.steps[LChord]  = stepsFromString ("...x..x....x..x.");
    d.steps[LOpen]   = stepsFromString ("..x...x...x...x.");
    d.steps[LClosed] = stepsFromString ("x.xxx.xxx.xxx.xx");
    d.pitch = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    d.cells = { cellDeg (0), cellDeg (0), cellDeg (5), cellDeg (5), cellDeg (3), cellDeg (3), cellDeg (6), cellDeg (4) };
    return s;
}

// INIT: the original, simpler groove - one chord, dotted-eighth echo, darker filter
inline Snapshot groove1()
{
    Snapshot s = groove2();
    auto& d = s.pattern;
    d.steps[LSub]    = stepsFromString ("..x...x...x...x.");
    d.steps[LChord]  = stepsFromString ("..x.....x.x.....");
    d.steps[LOpen]   = stepsFromString ("..x...x...x...x.");
    d.steps[LClosed] = stepsFromString ("x.x.x.x.x.x.x.x.");
    d.cells = {};
    s.params[kCutoff] = 650; s.params[kRes] = 0.45f; s.params[kEvolve] = 0; s.params[kFeedback] = 0.62f;
    s.params[kRumbleOn] = 0; s.params[kHissMotion] = 0;
    return s;
}

class Dice
{
public:
    explicit Dice (uint32_t seed) : r (seed) {}

    // lane dice: musical densities per lane
    void rollLane (Snapshot& s, int lane)
    {
        auto& d = s.pattern;
        uint16_t v = 0;
        auto set = [&] (int i) { v = (uint16_t) (v | (1u << i)); };
        switch (lane)
        {
            case LKick:
                for (int i = 0; i < 16; i += 4) set (i);
                if (r.chance (0.25f)) set (r.chance (0.5f) ? 14 : 15);
                if (r.chance (0.15f)) set (r.range (0, 7) * 2 + 1);
                break;
            case LSub:
                for (int i = 0; i < 16; ++i) if ((i % 4 == 2 && r.chance (0.85f)) || (i % 2 == 1 && r.chance (0.12f))) set (i);
                break;
            case LChord:
            {
                const int hits = r.range (2, 5);
                for (int h = 0; h < hits; ++h) { int i = r.range (0, 15); if (i % 4 == 0 && r.chance (0.7f)) i = (i + 3) % 16; set (i); }
                break;
            }
            case LPitch:
                for (int i = 0; i < 16; ++i)
                {
                    int x = 0;
                    if (r.chance (0.35f)) { static const int opts[6] = { -2, -1, 1, 2, 3, -3 }; x = opts[r.range (0, 5)]; }
                    if (r.chance (0.06f)) x = r.chance (0.5f) ? 7 : -7;
                    d.pitch[(size_t) i] = (int8_t) x;
                }
                return;
            case LOpen:
                for (int i = 2; i < 16; i += 4) if (r.chance (0.9f)) set (i);
                if (r.chance (0.2f)) set (r.range (0, 15));
                break;
            case LClosed:
            {
                const float dens = 0.45f + 0.45f * r.uni();
                for (int i = 0; i < 16; ++i) if ((i % 2 == 0 && r.chance (0.9f)) || r.chance (dens * 0.6f)) set (i);
                break;
            }
            default: break;
        }
        d.steps[(size_t) lane] = v;
    }

    void rollLaneSettings (Snapshot& s)
    {
        for (int l = 0; l < kNumLanes; ++l)
        {
            if (l == LPitch) continue;
            s.params[(size_t) (kLenKick + l)] = (l == LKick) ? 16.0f : (r.chance (0.7f) ? 16.0f : (float) r.range (3, 15));
            s.params[(size_t) (kDirKick + l)] = (l == LKick || r.chance (0.75f)) ? 0.0f : (float) r.range (1, 2);
        }
    }

    enum Section { KickSub, ChordFilter, EchoRoom, HatsSec, HissRow, ChordPathSec };

    void rollSection (Snapshot& s, Section sec)
    {
        auto& p = s.params;
        switch (sec)
        {
            case KickSub:   // never Sub Note
                p[kKickTune] = uniform (44, 60); p[kSweep] = uniform (14, 36); p[kKickDec] = uniform (250, 800);
                p[kKnock] = uniform (0.1f, 0.6f); p[kDrive] = uniform (0, 9); p[kDuck] = uniform (0.4f, 0.9f); p[kDuckTime] = uniform (90, 260);
                break;
            case ChordFilter:   // never Root
                p[kDetune] = uniform (4, 25); p[kStabDec] = uniform (120, 700); p[kCutoff] = logUniform (350, 3500);
                p[kRes] = uniform (0.1f, 0.65f); p[kLfoRate] = logUniform (0.05f, 1.5f); p[kLfoDepth] = uniform (0.1f, 0.6f);
                p[kLfoShape] = (float) r.range (0, 3);
                break;
            case EchoRoom:
                { static const int good[5] = { 2, 4, 5, 6, 7 }; p[kEchoTime] = (float) good[r.range (0, 4)]; }
                p[kFeedback] = uniform (0.35f, 0.75f); p[kEchoLC] = logUniform (120, 500); p[kEchoHC] = logUniform (1800, 6000);
                p[kRoomDec] = uniform (1.5f, 6); p[kRoomLP] = logUniform (2500, 9000); p[kPreDelay] = uniform (0, 60); p[kRoomLC] = logUniform (120, 400);
                break;
            case HatsSec:
                p[kOpenDec] = uniform (90, 350); p[kClosedDec] = uniform (15, 70); p[kOpenLvl] = uniform (-12, -3); p[kClosedLvl] = uniform (-10, -2);
                p[kSwing] = uniform (0, 0.3f); p[kHatDuck] = uniform (0, 0.6f); p[kHDuckTime] = uniform (60, 220);
                break;
            case HissRow:
                p[kHissLvl] = uniform (-56, -40); p[kHissColour] = (float) r.range (0, 2); p[kHissMotion] = (float) r.range (0, 3);
                break;
            case ChordPathSec:
                for (auto& c : s.pattern.cells) { static const int degs[6] = { 0, 0, 2, 3, 5, 6 }; c.degree = degs[r.range (0, 5)]; }
                s.pattern.cells[0].degree = 0;
                break;
        }
    }

    // ROLL: every lane but PITCH, every sound section but the chords (mix, master, tape and the key stay)
    void rollAll (Snapshot& s)
    {
        // the chords and the PITCH lane stay: they only change when you change them (or use their own dice)
        for (int l = 0; l < kNumLanes; ++l) if (l != LPitch) rollLane (s, l);
        rollLaneSettings (s);
        for (int sec = KickSub; sec < ChordPathSec; ++sec) rollSection (s, (Section) sec);
    }

private:
    Rng r;
    float uniform (float a, float b) { return a + (b - a) * r.uni(); }
    float logUniform (float a, float b) { return a * std::pow (b / a, r.uni()); }
};

class History
{
public:
    void push (const Snapshot& s) { q.push_back (s); while (q.size() > 32) q.pop_front(); }
    bool canPop() const { return ! q.empty(); }
    Snapshot pop() { Snapshot s = q.back(); q.pop_back(); return s; }
    size_t size() const { return q.size(); }
private:
    std::deque<Snapshot> q;
};

} // namespace dp
