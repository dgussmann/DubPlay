# Dubplay

A dub-techno groove box as a VST3 / AU instrument for macOS. Put it on a MIDI track and press play:
it follows the host's transport and tempo and needs no MIDI clip.

**v0.1 (build steps 1-5):** sequencer (6 lanes x 16 steps, LEN / DIR / mute / dice, swing on the hats, BACK, INIT / INIT 2),
synthesised kick + rumble, sub, chord stab with filter and LFO, hats, hiss; chord path (8 cells, diatonic / parallel minor,
Evolve, Drift, Home, Keep); echo, room and dub desk; master chain (25 Hz / 17 kHz bus filters, glue, tilt, saturate, width,
tape with stop, 1.5 ms lookahead limiter). The interface is a plain test UI for now.

**v0.2:** hiss and tape grain fade out when the transport stops. Chords: each of the 8 cells has a degree, a chord type
(Auto, min, m7, m9, m11, maj, maj7, maj9, 7, sus2, sus4, dim, m7b5, or Custom = a chord you played), inversion, octave and a
length in bars; Evolve = PROG plays cells 1..Prog Length, each for its own bars. Chord Input: PATH (the cells), MIDI HOLD
(the sequencer stabs whatever you hold on a MIDI keyboard or in a MIDI clip), MIDI PLAY (each chord you play is a stab,
also with the transport stopped). REC step-records: play a chord, release it, it goes into the selected cell and the next
cell is selected.

## Layout
- `Source/Engine` - parameters, pattern, transport-locked sequencer and the engine; grooves, dice, history
- `Source/Voices`, `Source/Fx`, `Source/Master`, `Source/Dsp` - the DSP (plain C++, no JUCE)
- `Source/PluginProcessor.*`, `Source/UI` - the JUCE plug-in and test editor
- `Tests/SelfTest.cpp` - `g++ -std=c++17 -O2 -ISource Tests/SelfTest.cpp -o /tmp/dptest && /tmp/dptest`

## Build
CI (`.github/workflows/build-macos.yml`) builds on every push to main and publishes the `latest` release
(`Dubplay-macOS-arm64.zip`). Locally: `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j`.

**v0.2.1:** the chords start at cell 1 when you press play and move one cell every *Bars per Chord* bars
(Hold, 1, 2, 4, 8, 16, 32, or PROG = each cell's own length), counting the bars you actually play, so loops and jumps
don't reshuffle them. HOME restarts at cell 1. ROLL leaves the chord cells and the PITCH lane alone.
