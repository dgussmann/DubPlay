// Dubplay self-test: g++ -std=c++17 -O2 -ISource Tests/SelfTest.cpp -o /tmp/dptest && /tmp/dptest
#include "Engine/Engine.h"
#include "Engine/Groove.h"
#include <cstdio>
#include <vector>
#include <memory>
#include <ctime>

using namespace dp;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf ("FAIL %s:%d  ", __FILE__, __LINE__); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

struct Rig
{
    std::unique_ptr<Engine> e = std::make_unique<Engine>();
    PatternState pat; std::array<float, kNumParams> p; double sr; int block;
    std::vector<float> L, R;
    Rig (double s = 48000, int b = 512) : sr (s), block (b)
    {
        Snapshot g = groove2(); p = g.params; pat.load (g.pattern);
        e->pattern = &pat; e->prepare (sr, block);
    }
    // render `samples` from ppq0 at bpm; optional loop (looping host wraps ppq at block starts)
    void render (double ppq0, double bpm, long long samples, bool playing = true, double ls = 0, double le = 0, std::vector<Engine::FireRec>* log = nullptr,
                 std::vector<long long>* blockStarts = nullptr)
    {
        std::vector<float> l ((size_t) block), r ((size_t) block);
        double ppq = ppq0; long long done = 0;
        const double ppqPerSample = bpm / 60.0 / sr;
        while (done < samples)
        {
            const int n = (int) std::min<long long> (block, samples - done);
            TransportInfo t; t.playing = playing; t.ppq = ppq; t.bpm = bpm;
            if (le > ls) { t.looping = true; t.loopStart = ls; t.loopEnd = le; }
            size_t before = log ? log->size() : 0;
            e->fireLog = log;
            e->process (p.data(), t, l.data(), r.data(), n);
            if (log) for (size_t i = before; i < log->size(); ++i) (*log)[i].offset += (int) 0, blockStarts->push_back (done);
            for (int i = 0; i < n; ++i) { L.push_back (l[(size_t) i]); R.push_back (r[(size_t) i]); }
            ppq += n * ppqPerSample;
            if (le > ls && ppq >= le) ppq = ls + (ppq - le);
            done += n;
        }
    }
};

static float peak (const std::vector<float>& v, size_t a = 0, size_t b = SIZE_MAX)
{
    float m = 0; b = std::min (b, v.size());
    for (size_t i = a; i < b; ++i) m = std::max (m, std::fabs (v[i]));
    return m;
}
static float rms (const std::vector<float>& v, size_t a, size_t b)
{
    double s = 0; b = std::min (b, v.size()); if (b <= a) return 0;
    for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
    return (float) std::sqrt (s / (double) (b - a));
}

int main()
{
    // 1. lane positions
    CHECK (lanePosition (0, 16, 0) == 0 && lanePosition (17, 16, 0) == 1, "fwd");
    CHECK (lanePosition (0, 16, 1) == 15 && lanePosition (1, 16, 1) == 14, "rev");
    { int seq[8]; for (int k = 0; k < 8; ++k) seq[k] = lanePosition (k, 4, 2);
      CHECK (seq[0]==0 && seq[1]==1 && seq[2]==2 && seq[3]==3 && seq[4]==2 && seq[5]==1 && seq[6]==0 && seq[7]==1, "ping"); }
    CHECK (lanePosition (-1, 16, 0) == 15, "negative k");
    CHECK (lanePosition (5, 3, 0) == 2, "len 3");

    // 2. sample-accurate steps at several tempos and block sizes
    for (double bpm : { 120.0, 140.0, 174.0 })
        for (int blk : { 64, 512, 997 })
        {
            Rig rig (48000, blk);
            std::vector<Engine::FireRec> log; std::vector<long long> starts;
            const double spp = 48000.0 * 60.0 / bpm;
            rig.render (0.0, bpm, (long long) (spp * 16), true, 0, 0, &log, &starts);   // 4 bars
            int kicks = 0, bad = 0;
            for (size_t i = 0; i < log.size(); ++i)
            {
                if (log[i].lane != LKick) continue;
                ++kicks;
                const long long abs = starts[i] + log[i].offset;
                const long long expect = std::llround (log[i].k / 4.0 * spp);
                if (std::llabs (abs - expect) > 1) ++bad;
            }
            CHECK (kicks == 16, "bpm %.0f blk %d: %d kicks (want 16)", bpm, blk, kicks);
            if (kicks != 16) for (size_t i = 0; i < log.size(); ++i) if (log[i].lane == LKick) std::printf ("  k=%lld at %lld\n", log[i].k, starts[i] + log[i].offset);
            CHECK (bad == 0, "bpm %.0f blk %d: %d kicks off the grid", bpm, blk, bad);
        }

    // 3. loop: 1-bar loop, 3 bars of playback -> 12 kicks, steps always 0,4,8,12
    {
        Rig rig;
        std::vector<Engine::FireRec> log; std::vector<long long> starts;
        rig.render (0.0, 140.0, (long long) (48000.0 * 60 / 140 * 12), true, 0.0, 4.0, &log, &starts);
        int kicks = 0, offgrid = 0;
        for (auto& f : log) if (f.lane == LKick) { ++kicks; if (floorMod (f.k, 4) != 0) ++offgrid; }
        CHECK (kicks == 12, "loop kicks %d (want 12)", kicks);
        CHECK (offgrid == 0, "loop off grid %d", offgrid);
    }

    // 4. stopped transport triggers nothing
    {
        Rig rig; std::vector<Engine::FireRec> log; std::vector<long long> st;
        rig.render (0.0, 120.0, 48000, false, 0, 0, &log, &st);
        CHECK (log.empty(), "stopped fired %zu events", log.size());
    }

    // 5. swing: odd closed-hat steps late by swing * a sixteenth
    {
        Rig rig; rig.p[kSwing] = 0.5f;
        std::vector<Engine::FireRec> log; std::vector<long long> st;
        const double spp = 48000.0 * 60 / 120;
        rig.render (0.0, 120.0, (long long) (spp * 4), true, 0, 0, &log, &st);
        int lateOk = 0, odd = 0;
        for (size_t i = 0; i < log.size(); ++i)
            if (log[i].lane == LClosed && (log[i].k & 1))
            {
                ++odd;
                const long long abs = st[i] + log[i].offset;
                const long long expect = std::llround (log[i].k / 4.0 * spp + 0.5 * spp * 0.25);
                if (std::llabs (abs - expect) <= 2) ++lateOk;
            }
        CHECK (odd > 0 && lateOk == odd, "swing: %d of %d odd hats late", lateOk, odd);
    }

    // 6. chord path: evolve every 4 bars walks the cells; keep freezes; home restarts
    {
        Rig rig; rig.p[kEvolve] = 3; rig.p[kDrift] = 0;
        rig.pat.steps[LChord] = stepsFromString ("x...............");
        const double spb = 48000.0 * 60 / 120 * 4;
        std::vector<int> cells;
        for (int bar = 0; bar < 12; ++bar) { rig.render (bar * 4.0, 120.0, (long long) spb); cells.push_back (rig.e->currentCell); }
        CHECK (cells[0] == 0 && cells[3] == 0 && cells[4] == 1 && cells[8] == 2, "evolve cells %d %d %d %d", cells[0], cells[3], cells[4], cells[8]);
        rig.p[kKeep] = 1; rig.render (48.0, 120.0, (long long) spb); rig.render (64.0, 120.0, (long long) spb);
        CHECK (rig.e->currentCell == 2, "keep -> %d", rig.e->currentCell);
        rig.p[kKeep] = 0; rig.p[kHome] = 1; rig.render (80.0, 120.0, (long long) spb);
        CHECK (rig.e->currentCell == 0, "home -> %d", rig.e->currentCell);
    }

    // 6b. pressing play mid-song starts at cell 1; a loop keeps counting bars instead of jumping back
    {
        Rig rig; rig.p[kEvolve] = 3; rig.p[kDrift] = 0;     // 4 bars per chord
        rig.pat.steps[LChord] = stepsFromString ("x...............");
        const double spb = 48000.0 * 60 / 120 * 4;
        rig.render (83 * 4.0, 120.0, (long long) spb);
        CHECK (rig.e->currentCell == 0, "play at bar 84 -> cell %d (want 1st)", rig.e->currentCell + 1);
        rig.render (84 * 4.0, 120.0, (long long) (spb * 3));
        rig.render (87 * 4.0, 120.0, (long long) spb);
        CHECK (rig.e->currentCell == 1, "after 4 bars -> cell %d (want 2nd)", rig.e->currentCell + 1);
        // 2-bar loop (bars 21-22) for 12 bars: cells go 1,1,1,1,2,2,2,2,3,3,3,3
        Rig lp; lp.p[kEvolve] = 3; lp.p[kDrift] = 0; lp.pat.steps[LChord] = stepsFromString ("x...............");
        lp.render (80.0, 120.0, (long long) (spb * 11.9), true, 80.0, 88.0);
        CHECK (lp.e->currentCell == 2, "looped 12 bars -> cell %d (want 3rd)", lp.e->currentCell + 1);
        // stop and play again: back to cell 1
        lp.render (0.0, 120.0, 4800, false);
        lp.render (80.0, 120.0, (long long) spb, true);
        CHECK (lp.e->currentCell == 0, "replay -> cell %d (want 1st)", lp.e->currentCell + 1);
    }

    // 7. drift is deterministic
    {
        auto run = [] { Rig rig; rig.p[kEvolve] = 3; rig.p[kDrift] = 0.8f; std::vector<int> c;
            const double spb = 48000.0 * 60 / 120 * 4;
            for (int bar = 0; bar < 64; bar += 4) { rig.render (bar * 4.0, 120.0, (long long) spb); c.push_back (rig.e->currentCell); } return c; };
        CHECK (run() == run(), "drift not deterministic");
    }

    // 8. chord notes
    {
        auto n = chordNotes (5, 0, 0);   // F minor 7: F Ab C Eb
        CHECK (n[0] % 12 == 5 && n[1] % 12 == 8 && n[2] % 12 == 0 && n[3] % 12 == 3, "Fm7 %d %d %d %d", n[0], n[1], n[2], n[3]);
        auto m = chordNotes (5, 3, 1);   // parallel minor on degree 3 (Bb): Bb Db F Ab
        CHECK (m[0] % 12 == 10 && m[1] % 12 == 1 && m[2] % 12 == 5 && m[3] % 12 == 8, "Bbm7");
        CHECK (scaleSemis (-1) == -2 && scaleSemis (7) == 12, "scale wrap");
    }

    // 9. sound: playing makes sound, all finite, limiter holds the ceiling, determinism
    std::vector<float> first;
    for (int pass = 0; pass < 2; ++pass)
    {
        Rig rig; rig.p[kRumbleOn] = 1; rig.p[kMasterLvl] = 6; rig.p[kDrive] = 18; rig.p[kTapeDrive] = 18;
        rig.render (0.0, 140.0, 48000 * 8);
        bool finite = true; for (float x : rig.L) if (! std::isfinite (x)) finite = false;
        CHECK (finite, "non-finite output");
        const float ceil = dbToGain (rig.p[kCeiling]);
        CHECK (peak (rig.L) <= ceil + 1e-6f && peak (rig.R) <= ceil + 1e-6f, "limiter over ceiling: %f", peak (rig.L));
        CHECK (rms (rig.L, 48000, 48000 * 8) > 0.05f, "too quiet: %f", rms (rig.L, 48000, 48000 * 8));
        if (pass == 0) first = rig.L; else CHECK (first == rig.L, "render not deterministic");
    }

    // 10. each voice alone sounds, then decays to silence after stop (hiss muted)
    for (int lane : { (int) LKick, (int) LSub, (int) LChord, (int) LOpen, (int) LClosed })
    {
        Rig rig; rig.p[kMuteHiss] = 1; rig.p[kTapeOn] = 0; rig.p[kGrain] = 0;
        for (int l = 0; l < kNumLanes; ++l) if (l != lane) rig.pat.steps[(size_t) l] = 0;
        rig.render (0.0, 120.0, 48000 * 2);
        const float on = rms (rig.L, 0, 48000 * 2);
        CHECK (on > 1e-3f, "lane %d silent (%g)", lane, on);
        rig.p[kFeedback] = 0; rig.p[kRoomDec] = 0.2f;
        rig.render (8.0, 120.0, 48000 * 6, false);
        const size_t n = rig.L.size();
        CHECK (peak (rig.L, n - 4800, n) < 1e-3f, "lane %d doesn't decay (%g)", lane, peak (rig.L, n - 4800, n));
    }

    // 11. tape stop: slows, goes quiet, comes back on the next bar
    {
        Rig rig; rig.p[kMuteHiss] = 1; rig.p[kStopTime] = 0; // 1/4 bar
        const double spq = 48000.0 * 60 / 120;
        rig.render (0.0, 120.0, (long long) (spq * 4));        // bar 1
        rig.p[kTapeStop] = 1;
        rig.render (4.0, 120.0, (long long) (spq * 4));        // bar 2: stop at its start, 1 beat slow-down, silent until bar 3
        rig.p[kTapeStop] = 0;
        rig.render (8.0, 120.0, (long long) (spq * 4));        // bar 3: back
        const size_t b2 = (size_t) (spq * 4), b3 = (size_t) (spq * 8);
        const float quiet = rms (rig.L, b2 + (size_t) (spq * 1.5), b2 + (size_t) (spq * 3.8));
        const float back = rms (rig.L, b3 + 100, b3 + (size_t) (spq * 3));
        CHECK (quiet < 1e-3f && back > 0.03f, "tape stop quiet %g back %g", quiet, back);
    }

    // 12. dice never touches Root, Sub Note, mix or master; history restores
    {
        Snapshot s = groove2(); s.params[kRoot] = 7; s.params[kSubNote] = 31;
        Dice d (1234);
        History h; h.push (s);
        Snapshot t = s;
        for (int i = 0; i < 50; ++i) d.rollAll (t);
        CHECK (t.params[kRoot] == 7 && t.params[kSubNote] == 31, "dice changed key");
        CHECK (t.params[kMasterLvl] == s.params[kMasterLvl] && t.params[kGlueThr] == s.params[kGlueThr], "dice changed master");
        bool inRange = true;
        for (int i = 0; i < kNumParams; ++i) { const auto& def = paramDefs()[(size_t) i]; if (t.params[(size_t) i] < def.min - 1e-4f || t.params[(size_t) i] > def.max + 1e-4f) { inRange = false; std::printf ("  out of range: %s %f\n", def.id, t.params[(size_t) i]); } }
        CHECK (inRange, "dice out of range");
        CHECK ((t.pattern.steps[LKick] & 0x1111) == 0x1111, "kick lost four-on-the-floor");
        { Snapshot u = s; u.pattern.pitch[3] = 2; Snapshot v = u; Dice (77).rollAll (v);
          CHECK (v.pattern.cells == u.pattern.cells && v.pattern.pitch == u.pattern.pitch && v.params[kLenPitch] == u.params[kLenPitch], "ROLL changed chords or PITCH"); }
        Snapshot back = h.pop();
        CHECK (back.params[kRoot] == 7 && back.pattern.steps[LKick] == s.pattern.steps[LKick], "history");
        for (int i = 0; i < 40; ++i) h.push (s);
        CHECK (h.size() == 32, "history depth %zu", h.size());
    }

    // 13. params table sanity
    for (int i = 0; i < kNumParams; ++i)
    {
        const auto& d = paramDefs()[(size_t) i];
        CHECK (d.def >= d.min && d.def <= d.max, "default out of range: %s", d.id);
        if (d.centre != 0) CHECK (d.centre > d.min && d.centre < d.max, "centre: %s", d.id);
    }

    // 15. hiss and tape grain fade out when the transport stops
    {
        Rig rig; for (auto& st : rig.pat.steps) st = 0;
        rig.p[kHissLvl] = -30; rig.p[kGrain] = 1; rig.p[kRoomDec] = 0.3f; rig.p[kFeedback] = 0;
        rig.render (0.0, 120.0, 48000);
        const float playing = rms (rig.L, 24000, 48000);
        rig.render (2.0, 120.0, 48000 * 2, false);
        const size_t n = rig.L.size();
        CHECK (playing > 1e-3f, "hiss silent while playing (%g)", playing);
        CHECK (peak (rig.L, n - 24000, n) < 1e-5f, "hiss still there when stopped (%g)", peak (rig.L, n - 24000, n));
        rig.render (2.0, 120.0, 48000, true);
        CHECK (rms (rig.L, rig.L.size() - 12000, rig.L.size()) > 1e-3f, "hiss doesn't come back on play");
    }

    // 16. chord cells: types, inversions, octaves, custom notes, names, packing
    {
        CellSpec c; c.degree = 0; c.type = CMin9;
        auto n = chordFromSpec (5, c, 0, 0);
        CHECK (n.count == 5 && n.n[0] % 12 == 5 && (n.n[1] - n.n[0]) == 3 && (n.n[4] - n.n[0]) == 14, "Fm9 %d notes", n.count);
        CHECK (chordName (n) == "Fm9", "name '%s'", chordName (n).c_str());
        c.type = CMaj7; c.degree = 2;   // Ab maj7 in F minor
        n = chordFromSpec (5, c, 0, 0);
        CHECK (chordName (n) == "G#maj7", "name '%s'", chordName (n).c_str());
        c.inversion = 1; auto inv = chordFromSpec (5, c, 0, 0);
        CHECK (inv.n[0] == n.n[1] && inv.n[3] == n.n[0] + 12, "inversion");
        c.inversion = 0; c.octave = 1; auto up = chordFromSpec (5, c, 0, 0);
        CHECK (up.n[0] == n.n[0] + 12, "octave");
        CellSpec cu; cu.type = CCustom; cu.customOffset = -3; cu.customMask = (1u << 0) | (1u << 7) | (1u << 10) | (1u << 15);
        auto cn = chordFromSpec (5, cu, 0, 0);
        CHECK (cn.count == 4 && cn.n[0] == 48 + 5 - 3 && cn.n[3] == 48 + 5 - 3 + 15, "custom");
        auto t = chordFromSpec (7, cu, 0, 0);   // key moved up 2: the custom chord follows
        CHECK (t.n[0] == cn.n[0] + 2, "custom follows the key");
        CellSpec z; z.degree = 6; z.type = CDom7; z.inversion = 2; z.octave = -1; z.barsCode = 3; z.customOffset = -20; z.customMask = 0x80000001u;
        CHECK (CellSpec::unpack (z.pack()) == z, "pack/unpack");
        auto a = chordFromSpec (5, cellDeg (0), 0, 0);
        CHECK (chordName (a) == "Fm7", "auto name '%s'", chordName (a).c_str());
    }

    // 17. PROG: cells 1..Prog Length, each for its own bars
    {
        Rig rig; rig.p[kEvolve] = 7; rig.p[kProgLen] = 3;
        CellSpec c0 = cellDeg (0), c1 = cellDeg (5), c2 = cellDeg (3);
        c0.barsCode = 0; c1.barsCode = 1; c2.barsCode = 2;   // 1, 2, 4 bars
        rig.pat.setCell (0, c0); rig.pat.setCell (1, c1); rig.pat.setCell (2, c2);
        rig.pat.steps[LChord] = stepsFromString ("x...............");
        const double spb = 48000.0 * 60 / 120 * 4;
        std::vector<int> cells;
        for (int bar = 0; bar < 9; ++bar) { rig.render (bar * 4.0, 120.0, (long long) spb); cells.push_back (rig.e->currentCell); }
        const int want[9] = { 0, 1, 1, 2, 2, 2, 2, 0, 1 };
        bool ok = true; for (int i = 0; i < 9; ++i) ok = ok && cells[(size_t) i] == want[i];
        CHECK (ok, "prog cells %d %d %d %d %d %d %d %d %d", cells[0], cells[1], cells[2], cells[3], cells[4], cells[5], cells[6], cells[7], cells[8]);
    }

    // 18. MIDI: HOLD stabs the held notes on the chord lane; PLAY stabs on each chord played (transport stopped too);
    //     releasing a chord hands it to step record; audition plays a cell
    {
        auto renderMidi = [] (Rig& rig, std::vector<MidiEv> ev, bool playing, double ppq, int samples)
        {
            std::vector<float> l ((size_t) samples), r ((size_t) samples);
            TransportInfo t; t.playing = playing; t.ppq = ppq; t.bpm = 120;
            rig.e->process (rig.p.data(), t, l.data(), r.data(), samples, ev.data(), (int) ev.size());
            rig.L.insert (rig.L.end(), l.begin(), l.end());
        };
        Rig rig; rig.p[kChordInput] = 1; rig.p[kMuteHiss] = 1;
        for (int l = 0; l < kNumLanes; ++l) if (l != LChord) rig.pat.steps[(size_t) l] = 0;
        renderMidi (rig, { { 0, 0x90, 60, 100 }, { 1, 0x90, 63, 100 }, { 2, 0x90, 67, 100 } }, true, 0.0, 256);
        rig.render (256.0 / 24000.0, 120.0, 48000);
        CHECK (rig.e->meters.soundingCount == 3 && rig.e->meters.sounding[0] == 60 && rig.e->meters.sounding[2] == 67, "MIDI HOLD sounding %d", rig.e->meters.soundingCount.load());

        Rig pl; pl.p[kChordInput] = 2; pl.p[kMuteHiss] = 1;
        renderMidi (pl, { { 0, 0x90, 53, 100 }, { 3, 0x90, 56, 100 }, { 5, 0x90, 60, 100 } }, false, 0.0, 4800);
        CHECK (pl.e->meters.soundingCount == 3 && pl.e->meters.sounding[0] == 53, "MIDI PLAY sounding %d", pl.e->meters.soundingCount.load());
        CHECK (rms (pl.L, 600, 4800) > 1e-3f, "MIDI PLAY silent");
        const int before = pl.e->meters.capCount;
        renderMidi (pl, { { 0, 0x80, 53, 0 }, { 1, 0x90, 56, 0 }, { 2, 0x80, 60, 0 } }, false, 0.0, 256);
        CHECK (pl.e->meters.capCount == before + 1 && pl.e->meters.capLo.load() == ((1ull << 53) | (1ull << 56) | (1ull << 60)), "capture");
        // PLAY mode: the chord lane doesn't stab by itself
        Rig q; q.p[kChordInput] = 2; q.p[kMuteHiss] = 1; q.p[kGrain] = 0;
        for (int l = 0; l < kNumLanes; ++l) if (l != LChord) q.pat.steps[(size_t) l] = 0;
        q.render (0.0, 120.0, 48000 * 2);
        CHECK (rms (q.L, 0, 48000 * 2) < 1e-4f, "PLAY mode lane still stabs");

        Rig au; au.p[kMuteHiss] = 1; au.e->audition = 2;
        au.render (0.0, 120.0, 9600, false);
        CHECK (rms (au.L, 200, 9600) > 1e-3f && au.e->meters.sounding[0] % 12 == (5 + 8) % 12, "audition");
    }

    // 14. CPU: 10 s of audio
    {
        Rig rig; rig.p[kRumbleOn] = 1;
        auto t0 = std::clock();
        rig.render (0.0, 140.0, 48000 * 10);
        const double sec = double (std::clock() - t0) / CLOCKS_PER_SEC;
        std::printf ("CPU: 10 s of audio in %.3f s (%.1f%% of one core)\n", sec, sec * 10.0);
    }

    if (fails == 0) std::printf ("ALL TESTS PASSED\n"); else std::printf ("%d FAILURES\n", fails);
    return fails == 0 ? 0 : 1;
}
