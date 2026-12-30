// Dubplay - the engine: host transport -> sixteenth steps -> voices -> echo/room -> mix -> master chain
#pragma once
#include "Params.h"
#include "Pattern.h"
#include "../Voices/Voices.h"
#include "../Fx/Fx.h"
#include "../Master/Master.h"
#include <atomic>
#include <vector>

namespace dp {

struct TransportInfo
{
    bool playing = false;
    double ppq = 0;           // quarter notes at the first sample of the block
    double bpm = 120;
    bool looping = false;
    double loopStart = 0, loopEnd = 0;
};

struct MidiEv { int offset; uint8_t status, data1, data2; };

struct Meters
{
    // chord input: last chord played on MIDI (bit per note), bumped counter for the UI's step record
    std::atomic<uint64_t> capLo { 0 }, capHi { 0 }; std::atomic<int> capCount { 0 };
    std::atomic<uint64_t> heldLo { 0 }, heldHi { 0 };
    std::atomic<int> sounding[6] {}; std::atomic<int> soundingCount { 0 };
    std::atomic<float> glueGr { 0 }, limGr { 0 }, peakL { -120 }, peakR { -120 }, lufsS { -70 };
    std::atomic<int> step { -1 }, cell { 0 };
    std::array<std::atomic<int>, kNumLanes> lanePos;
    std::array<std::atomic<float>, 4> bands;   // SUB LOW MID HIGH (dB), split 100 / 800 / 5000 Hz
    Meters() { for (auto& l : lanePos) l = -1; for (auto& b : bands) b = -120; }
};

class Engine
{
public:
    PatternState* pattern = nullptr;
    Meters meters;
    std::atomic<int> audition { -1 };   // UI: play this cell now

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        sr = (float) sampleRate;
        kick.prepare (sr); rumble.prepare (sr); sub.prepare (sr); chord.prepare (sr); hats.prepare (sr); hiss.prepare (sr);
        echo.prepare (sr); room.prepare (sr);
        glue.prepare (sr); width.prepare (sr); tape.prepare (sr); limiter.prepare (sr); lufs.prepare (sr);
        busHpL.set (Biquad::HP, 25, 0.707f, 0, sr); busHpR = busHpL;
        busLpL.set (Biquad::LP, 17000, 0.707f, 0, sr); busLpR = busLpL;
        kickDuck.set (0.16f, sr); hatDuck.set (0.12f, sr); rumbleDuck.set (0.2f, sr); pumpDuck.set (0.2f, sr); leanEnv.set (0.12f, sr);
        for (int i = 0; i < 3; ++i) { xoL[i].set (Biquad::LP, i == 0 ? 100.0f : (i == 1 ? 800.0f : 5000.0f), 0.707f, 0, sr); }
        bandCoef = tcCoef (0.3f, sr);
        pendingCount = 0; lastEndPpq = -1e9;
        for (auto& p : lvl) p.init (0, 0.02f, sr);
        playGate.init (0, 0.05f, sr);
        held.fill (false); heldCount = 0; phraseLo = phraseHi = 0; playPending = 0;
    }

    // p = plain parameter values (dB, Hz, index...) as listed in Params.h
    void process (const float* p, const TransportInfo& tr, float* outL, float* outR, int n, const MidiEv* midi = nullptr, int numMidi = 0)
    {
        updateBlockParams (p, tr);
        scheduleSteps (p, tr, n);
        playGate.target = tr.playing ? 1.0f : 0.0f;
        const int aud = audition.exchange (-1);
        if (aud >= 0 && aud < 8 && pattern) { const auto c = chordFromSpec ((int) p[kRoot], pattern->cell (aud), (int) p[kChordMode], 0); triggerChord (c); }
        int mi = 0;

        int evi = 0;
        float pkL = 0, pkR = 0;
        for (int i = 0; i < n; ++i)
        {
            while (mi < numMidi && midi[mi].offset <= i) handleMidi (p, midi[mi++]);
            if (playPending > 0 && --playPending == 0) { const auto c = heldChord(); if (c.count) triggerChord (c); }
            while (evi < blockEvCount && blockEv[evi].offset == i) fire (p, blockEv[evi++]);
            const float gate = playGate.next();

            // ---- voices ----
            const float kd = kickDuck.process(), hd = hatDuck.process(), rd = rumbleDuck.process(), pd = pumpDuck.process();
            const float le = leanEnv.process();
            float k = (p[kMuteKick] > 0.5f) ? 0.0f : kick.process();
            float rum = 0;
            if (p[kRumbleOn] > 0.5f) rum = rumble.process (k) * p[kRumbleAmt] * 3.0f * (1.0f - p[kRumbleDuck] * rd);
            float s = sub.process (p[kDrive] / 24.0f) * (1.0f - p[kDuck] * kd);
            float cl = 0, cr = 0;
            const float lfo = lfoValue (tr, i);
            chord.process (p[kCutoff] * std::pow (2.0f, lfo * p[kLfoDepth] * 3.0f), p[kRes], cl, cr);
            float ho, hc;
            hats.process (dbToGain (p[kOpenLvl]), dbToGain (p[kClosedLvl]), ho, hc);
            const float hatGain = 1.0f - p[kHatDuck] * hd;
            const float h = (ho + hc) * hatGain;
            float sl = 0, srr = 0;
            if (p[kMuteHiss] < 0.5f)
            {
                float mg = 1.0f;
                const int motion = (int) p[kHissMotion];
                if (motion == 1) mg = 0.55f + 0.45f * std::sin (kTwoPi * (float) breathPhase (tr, i));
                else if (motion == 2) mg = 1.0f - 0.85f * pd;
                hiss.process (hissColour, motion == 3, dbToGain (p[kHissLvl]) * 4.0f * mg * gate, sl, srr);
            }

            // ---- sends -> echo / room ----
            const float ksum = (k + rum);
            const float cg = lvl[0].next();   // chord level smoothed
            const float hg = lvl[1].next();   // hats level
            const float chL = cl * cg, chR = cr * cg;
            const float hatsOut = h * hg;
            float eInL = 0.45f * chL + p[kEchoHats] * hatsOut + p[kEchoHiss] * sl;
            float eInR = 0.45f * chR + p[kEchoHats] * hatsOut + p[kEchoHiss] * srr;
            if (p[kDubDrive] > 0) { const float g = 1.0f + p[kDubDrive] * 2.0f, nn = 1.0f / std::tanh (g); eInL = sendSatL.process (eInL * g) * nn; eInR = sendSatR.process (eInR * g) * nn; }
            float eL, eR;
            echo.process (eInL, eInR, echoSamples, p[kFeedback], p[kDubDrive], p[kWobble], p[kWobRate], eL, eR);
            const float rInL = 0.3f * chL + p[kRoomHats] * hatsOut + p[kRoomHiss] * sl + 0.25f * eL;
            const float rInR = 0.3f * chR + p[kRoomHats] * hatsOut + p[kRoomHiss] * srr + 0.25f * eR;
            float rL, rR;
            room.process (rInL, rInR, rL, rR);

            // ---- mix ----
            const float kg = lvl[2].next(), sg = lvl[3].next(), eg = lvl[4].next(), rg = lvl[5].next(), mg = lvl[6].next();
            float L = ksum * kg + s * sg + chL + hatsOut * 0.92f + sl + eL * eg + rL * rg;
            float R = ksum * kg + s * sg + chR + hatsOut * 1.0f + srr + eR * eg + rR * rg;

            // ---- master ----
            L = busLpL.process (busHpL.process (L)); R = busLpR.process (busHpR.process (R));
            glue.process (L, R);
            tilt.process (L, R);
            sat.process (p[kSaturate], L, R);
            width.process (p[kWidth], L, R);
            if (p[kTapeOn] > 0.5f) tape.process (L, R, p[kTapeDrive], p[kKickLean], le, p[kTapeOut], p[kWow], p[kFlutter], p[kGrain] * gate);
            tapeStopTick (tr, i);
            tape.varispeed (L, R);
            L *= mg; R *= mg;
            if (p[kLimit] > 0.5f) limiter.process (p[kCeiling], L, R);
            else { limiter.grDb = 0; }

            if (! std::isfinite (L) || ! std::isfinite (R)) { L = R = 0; }
            outL[i] = L; outR[i] = R;
            pkL = std::max (pkL, std::fabs (L)); pkR = std::max (pkR, std::fabs (R));
            lufs.process (L, R);
            bandMeter (0.5f * (L + R));
        }
        meters.glueGr = glue.grDb; meters.limGr = limiter.grDb; meters.lufsS = lufs.value;
        meters.peakL = gainToDb (pkL); meters.peakR = gainToDb (pkR);
        for (int b = 0; b < 4; ++b) meters.bands[(size_t) b] = gainToDb (std::sqrt (bandMs[b]) * 1.414f);
    }

    // exposed for tests
    struct FireRec { int lane; int offset; long long k; };
    std::vector<FireRec>* fireLog = nullptr;
    long long lastStep = -1;
    int currentCell = 0;
    int firedCount[kNumLanes] {};

private:
    float sr = 48000;
    Kick kick; Rumble rumble; Sub sub; Chord chord; Hats hats; Hiss hiss;
    Echo echo; Room room;
    Glue glue; Tilt tilt; Saturate sat; Width width; Tape tape; Limiter limiter; LufsS lufs;
    Biquad busHpL, busHpR, busLpL, busLpR;
    Ducker kickDuck, hatDuck, rumbleDuck, pumpDuck, leanEnv;
    TanhAdaa sendSatL, sendSatR;
    std::array<Smooth, 7> lvl;
    Smooth playGate;   // hiss and tape grain fade out when the transport stops
    std::array<bool, 128> held {}; int heldCount = 0; uint64_t phraseLo = 0, phraseHi = 0; int playPending = 0;
    float echoSamples = 10000;
    int hissColour = 1;
    double samplesPerPpq = 24000;
    double blockPpq = 0;
    bool wasPlaying = false;
    double lastEndPpq = -1e9;

    // chord path
    // the chords count bars from when play was pressed (HOME restarts the count)
    long long playBars = 0, lastBarSeen = 0; bool countStarted = false, homePending = false;
    bool prevHome = false, prevKeep = false; int keptCell = 0;
    // tape stop
    bool prevStop = false; int stopState = 0; double stopStartPpq = 0, stopLenPpq = 2;

    // events
    struct Ev { int offset; long long k; int lane; long long playBar = 0; };
    Ev blockEv[256]; int blockEvCount = 0;
    Ev pending[64]; int pendingCount = 0;

    // meters
    Biquad xoL[3]; float bandMs[4] {}; float bandCoef = 0.999f;

    void updateBlockParams (const float* p, const TransportInfo& tr)
    {
        kick.set (p[kKickTune], p[kSweep], p[kKickDec], p[kKnock], p[kDrive]);
        rumble.set (p[kRumbleLen], p[kRumbleTone]);
        sub.setNote ((int) p[kSubNote]);
        chord.setDetune (p[kDetune]); chord.setDecay (p[kStabDec]);
        hats.set (p[kOpenDec], p[kClosedDec]);
        if ((int) p[kHissColour] != hissColour) { hissColour = (int) p[kHissColour]; hiss.setColour (hissColour); }
        kickDuck.set (p[kDuckTime] * 0.001f, sr); hatDuck.set (p[kHDuckTime] * 0.001f, sr);
        echo.set (p[kEchoLC], p[kEchoHC]);
        room.set (p[kRoomDec], p[kRoomLP], p[kPreDelay], p[kRoomLC]);
        glue.set (p[kGlueThr], p[kRatio], p[kAttack], p[kRelease], p[kMakeup]);
        tilt.set (p[kTilt], sr);
        tape.setSpeed ((int) p[kSpeed]);
        const double bpm = tr.bpm > 1 ? tr.bpm : 120.0;
        samplesPerPpq = sr * 60.0 / bpm;
        echoSamples = (float) (echoBeats ((int) p[kEchoTime]) * samplesPerPpq);
        lvl[0].target = dbToGain (p[kChordLvl]) * (p[kMuteChord] > 0.5f ? 0.0f : 1.0f);
        lvl[1].target = dbToGain (p[kHatsLvl]);
        lvl[2].target = dbToGain (p[kKickLvl]);
        lvl[3].target = dbToGain (p[kSubLvl]) * (p[kMuteSub] > 0.5f ? 0.0f : 1.0f);
        lvl[4].target = dbToGain (p[kEchoLvl]);
        lvl[5].target = dbToGain (p[kRoomLvl]);
        lvl[6].target = dbToGain (p[kMasterLvl]);
        blockPpq = tr.ppq;

        // chord path buttons (rising edges)
        const bool home = p[kHome] > 0.5f, keep = p[kKeep] > 0.5f;
        if (home && ! prevHome) homePending = true;
        if (keep && ! prevKeep) keptCell = currentCell;
        prevHome = home; prevKeep = keep;
        // tape stop
        const bool stop = p[kTapeStop] > 0.5f;
        if (stop && ! prevStop && tr.playing && stopState == 0)
        {
            static const double lens[3] = { 1.0, 2.0, 4.0 };
            stopState = 1; stopStartPpq = tr.ppq; stopLenPpq = lens[(int) p[kStopTime]];
            tape.stopped = true; tape.speed = 1.0f;
        }
        prevStop = stop;
        if (! tr.playing && stopState != 0) { stopState = 0; tape.stopped = false; tape.speed = 1; }
    }

    void tapeStopTick (const TransportInfo& tr, int i)
    {
        if (stopState == 0) return;
        const double pos = tr.ppq + i / samplesPerPpq;
        if (stopState == 1)
        {
            const double t = (pos - stopStartPpq) / stopLenPpq;
            if (t >= 1.0) { tape.speed = 0.0f; stopState = 2; }
            else tape.speed = (float) std::pow (1.0 - t, 1.6);
        }
        if (stopState == 2)
        {
            // come back on the next bar line after the slow-down finished
            const double resumeAt = std::ceil ((stopStartPpq + stopLenPpq) / 4.0 - 1e-9) * 4.0;
            if (pos >= resumeAt) { stopState = 0; tape.stopped = false; tape.speed = 1.0f; }
        }
    }

    float lfoValue (const TransportInfo& tr, int i) const
    {
        // locked to song position, so the sweep repeats the same way every time the song plays
        const double sec = (tr.ppq + i / samplesPerPpq) * (samplesPerPpq / sr);
        const double cyc = sec * lfoRate;
        const double ph = cyc - std::floor (cyc);
        switch (lfoShape)
        {
            case 1: return std::sin (kTwoPi * (float) ph);
            case 2: return (float) (1.0 - 2.0 * ph);
            case 3: { const uint32_t h = hash32 ((uint32_t) (long long) std::floor (cyc) ^ 0xabcd1234u); return ((h >> 8) * (1.0f / 8388608.0f)) - 1.0f; }
            default: return (float) (ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph);
        }
    }
    double breathPhase (const TransportInfo& tr, int i) const { return (tr.ppq + i / samplesPerPpq) / 16.0; }   // one breath per 4 bars

public:
    float lfoRate = 0.15f; int lfoShape = 0;

private:
    void scheduleSteps (const float* p, const TransportInfo& tr, int n)
    {
        lfoRate = p[kLfoRate]; lfoShape = (int) p[kLfoShape];
        blockEvCount = 0;
        // pending (swung hats from the previous block) first
        {
            Ev keep[64]; int nk = 0;
            for (int i = 0; i < pendingCount; ++i)
            {
                if (pending[i].offset >= n) { Ev e = pending[i]; e.offset -= n; keep[nk++] = e; }   // still later than this block
                else addEvent (pending[i]);
            }
            pendingCount = nk; for (int i = 0; i < nk; ++i) pending[i] = keep[i];
        }
        if (! tr.playing) { wasPlaying = false; lastEndPpq = -1e9; meters.step = -1; sortEvents(); return; }

        const double ppqPerSample = 1.0 / samplesPerPpq;
        double start = tr.ppq;
        const double end = tr.ppq + n * ppqPerSample;
        // a jump (or start) - forget swung events that belonged to the old position
        if (! wasPlaying) countStarted = false;                                   // pressing play starts the chords at cell 1
        if (! wasPlaying || std::fabs (start - lastEndPpq) > 1.0e-3) { blockEvCount = 0; }
        wasPlaying = true; lastEndPpq = end;

        // a step belongs to the block that contains its rounded sample position (so a step on a block edge fires once)
        auto addRange = [&] (double a, double b, int sampleBase, double ppqAtBase, int segLen)
        {
            const long long k0 = (long long) std::floor (a * 4.0) - 1, k1 = (long long) std::ceil (b * 4.0) + 1;
            for (long long k = k0; k <= k1; ++k)
            {
                const long long off = std::llround ((k / 4.0 - ppqAtBase) * samplesPerPpq);
                if (off >= 0 && off < segLen) stepAt (p, k, sampleBase + (int) off, n);
            }
        };
        if (tr.looping && tr.loopEnd > tr.loopStart && start < tr.loopEnd && end > tr.loopEnd)
        {
            const int wrapAt = std::max (0, std::min (n, (int) std::llround ((tr.loopEnd - start) * samplesPerPpq)));
            addRange (start, tr.loopEnd, 0, start, wrapAt);
            addRange (tr.loopStart, tr.loopStart + (end - tr.loopEnd), wrapAt, tr.loopStart, n - wrapAt);
        }
        else addRange (start, end, 0, start, n);
        sortEvents();
    }

    void stepAt (const float* p, long long k, int off, int n)
    {
        lastStep = k;
        meters.step = (int) floorMod (k, 16);
        const long long songBar = floorDiv (k, 16);
        if (! countStarted) { countStarted = true; playBars = 0; lastBarSeen = songBar; }
        else if (songBar != lastBarSeen) { ++playBars; lastBarSeen = songBar; }   // every new bar played (loops and jumps keep counting)
        if (homePending) { homePending = false; playBars = 0; lastBarSeen = songBar; }
        for (int lane = 0; lane < kNumLanes; ++lane)
        {
            if (lane == LPitch) continue;
            const int pos = lanePosition (k, (int) p[kLenKick + lane], (int) p[kDirKick + lane]);
            meters.lanePos[(size_t) lane] = pos;
            if (! pattern || ! pattern->step (lane, pos)) continue;
            if (p[kMuteKick + lane] > 0.5f) continue;          // a muted lane is silent and doesn't duck anything
            int o = off;
            // swing (hats only): every second sixteenth is late by up to half a sixteenth (0.5 = 75% swing)
            if ((lane == LOpen || lane == LClosed) && (k & 1)) o += (int) (p[kSwing] * samplesPerPpq * 0.25);
            Ev e { o, k, lane, playBars };
            if (o >= n) { if (pendingCount < 64) { e.offset = o - n; pending[pendingCount++] = e; } }
            else addEvent (e);
        }
        const long long pk = ((int) p[kPitchRate] == 0) ? floorDiv (k, 16) : k;
        meters.lanePos[LPitch] = lanePosition (pk, (int) p[kLenPitch], (int) p[kDirPitch]);
    }

    void addEvent (const Ev& e) { if (blockEvCount < 256) blockEv[blockEvCount++] = e; }
    void sortEvents() { std::sort (blockEv, blockEv + blockEvCount, [] (const Ev& a, const Ev& b) { return a.offset < b.offset; }); }

    int chordCell (const float* p, long long bar)
    {
        static const int evolveBars[8] = { 0, 1, 2, 4, 8, 16, 32, -1 };
        const int ev = evolveBars[std::max (0, std::min (7, (int) p[kEvolve]))];
        int cell;
        if (p[kKeep] > 0.5f) cell = keptCell;
        else if (ev == 0) cell = 0;
        else if (ev < 0)
        {
            // PROG: cells 1..Prog Length in turn, each for its own number of bars
            const int cnt = std::max (1, std::min (8, (int) p[kProgLen]));
            int total = 0; for (int c = 0; c < cnt; ++c) total += pattern ? pattern->cell (c).bars() : 1;
            long long pos = floorMod (bar, total);
            cell = 0;
            for (int c = 0; c < cnt; ++c) { const int b = pattern ? pattern->cell (c).bars() : 1; if (pos < b) { cell = c; break; } pos -= b; }
        }
        else
        {
            const long long idx = floorDiv (bar, ev);
            cell = (int) floorMod (idx, 8);
            if (p[kDrift] > 0.0f && idx != 0)
            {
                const uint32_t h = hash32 ((uint32_t) idx * 2654435761u ^ 0x5bd1e995u);
                if ((h % 1000u) < (uint32_t) (p[kDrift] * 1000.0f)) cell = (int) (hash32 (h) % 8u);
            }
        }
        currentCell = cell; meters.cell = cell;
        return cell;
    }

    void fire (const float* p, const Ev& e)
    {
        ++firedCount[e.lane];
        if (fireLog) fireLog->push_back ({ e.lane, e.offset, e.k });
        switch (e.lane)
        {
            case LKick:
                kick.trigger(); kickDuck.hit(); hatDuck.hit(); rumbleDuck.hit(); pumpDuck.hit(); leanEnv.hit();
                break;
            case LSub:
                sub.trigger ((int) (2.0 * samplesPerPpq / 4.0));
                break;
            case LChord:
            {
                const int mode = (int) p[kChordInput];
                if (mode == 2) break;                                   // MIDI PLAY: you play the stabs
                if (mode == 1 && heldCount > 0) { triggerChord (heldChord()); break; }   // MIDI HOLD: stab the held notes
                const int cell = chordCell (p, e.playBar);
                int shift = 0;
                if (p[kMutePitch] < 0.5f && pattern)
                {
                    const long long pk = ((int) p[kPitchRate] == 0) ? floorDiv (e.k, 16) : e.k;
                    shift = pattern->pitch[(size_t) lanePosition (pk, (int) p[kLenPitch], (int) p[kDirPitch])].load();
                }
                const CellSpec spec = pattern ? pattern->cell (cell) : CellSpec();
                triggerChord (chordFromSpec ((int) p[kRoot], spec, (int) p[kChordMode], shift));
                break;
            }
            case LOpen: hats.open(); break;
            case LClosed: hats.closed(); break;
            default: break;
        }
    }

    void triggerChord (const ChordNotes& c)
    {
        if (c.count == 0) return;
        chord.setNotes (c.n.data(), c.count);
        chord.trigger();
        for (int i = 0; i < 6; ++i) meters.sounding[i] = i < c.count ? c.n[(size_t) i] : 0;
        meters.soundingCount = c.count;
    }

    ChordNotes heldChord() const
    {
        ChordNotes c;
        for (int k = 0; k < 128 && c.count < 6; ++k) if (held[(size_t) k]) c.n[(size_t) c.count++] = k;
        return c;
    }

    void handleMidi (const float* p, const MidiEv& m)
    {
        const int type = m.status & 0xf0;
        const int note = m.data1 & 0x7f;
        const bool on = type == 0x90 && m.data2 > 0;
        const bool off = type == 0x80 || (type == 0x90 && m.data2 == 0);
        if (type == 0xb0 && (m.data1 == 123 || m.data1 == 120)) { held.fill (false); heldCount = 0; publishHeld(); return; }
        if (on)
        {
            if (! held[(size_t) note]) { held[(size_t) note] = true; ++heldCount; }
            if (note < 64) phraseLo |= (1ull << note); else phraseHi |= (1ull << (note - 64));
            if ((int) p[kChordInput] == 2 && playPending == 0) playPending = std::max (1, (int) (0.008f * sr));   // gather the chord's notes for 8 ms
        }
        else if (off)
        {
            if (held[(size_t) note]) { held[(size_t) note] = false; --heldCount; }
            if (heldCount == 0 && (phraseLo | phraseHi))
            {
                // the whole chord was released: hand it to the UI (step record)
                meters.capLo = phraseLo; meters.capHi = phraseHi; meters.capCount = meters.capCount.load() + 1;
                phraseLo = phraseHi = 0;
            }
        }
        publishHeld();
    }

    void publishHeld()
    {
        uint64_t lo = 0, hi = 0;
        for (int k = 0; k < 128; ++k) if (held[(size_t) k]) { if (k < 64) lo |= 1ull << k; else hi |= 1ull << (k - 64); }
        meters.heldLo = lo; meters.heldHi = hi;
    }

    void bandMeter (float x)
    {
        const float a = xoL[0].process (x);          // < 100
        const float b2 = xoL[1].process (x);         // < 800
        const float c = xoL[2].process (x);          // < 5000
        const float v[4] = { a, b2 - a, c - b2, x - c };
        for (int i = 0; i < 4; ++i) bandMs[i] = v[i] * v[i] + bandCoef * (bandMs[i] - v[i] * v[i]);
    }
};

} // namespace dp
