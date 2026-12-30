# Dubplay

A dub-techno groove box as a VST3 / AU instrument for macOS. Put it on a MIDI track and press play:
it follows the host's transport and tempo and needs no MIDI clip.

**v0.1 (build steps 1-5):** sequencer (6 lanes x 16 steps, LEN / DIR / mute / dice, swing on the hats, BACK, INIT / INIT 2),
synthesised kick + rumble, sub, chord stab with filter and LFO, hats, hiss; chord path (8 cells, diatonic / parallel minor,
Evolve, Drift, Home, Keep); echo, room and dub desk; master chain (25 Hz / 17 kHz bus filters, glue, tilt, saturate, width,
tape with stop, 1.5 ms lookahead limiter). The interface is a plain test UI for now.

## Layout
- `Source/Engine` - parameters, pattern, transport-locked sequencer and the engine; grooves, dice, history
- `Source/Voices`, `Source/Fx`, `Source/Master`, `Source/Dsp` - the DSP (plain C++, no JUCE)
- `Source/PluginProcessor.*`, `Source/UI` - the JUCE plug-in and test editor
- `Tests/SelfTest.cpp` - `g++ -std=c++17 -O2 -ISource Tests/SelfTest.cpp -o /tmp/dptest && /tmp/dptest`

## Build
CI (`.github/workflows/build-macos.yml`) builds on every push to main and publishes the `latest` release
(`Dubplay-macOS-arm64.zip`). Locally: `cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j`.
