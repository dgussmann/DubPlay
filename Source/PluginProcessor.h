#pragma once
#include <JuceHeader.h>
#include "Engine/Engine.h"
#include "Engine/Groove.h"

class DubplayProcessor : public juce::AudioProcessor
{
public:
    DubplayProcessor();
    ~DubplayProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Dubplay"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- message thread: grooves, dice, BACK ----
    dp::Snapshot snapshot() const;
    void applySnapshot (const dp::Snapshot& s);
    void rollAll();
    void rollLane (int lane);
    void rollSection (int section);
    void loadGroove (int which);   // 1 = INIT, 2 = INIT 2
    void back();
    void pushHistory() { history.push (snapshot()); }
    size_t historySize() const { return history.size(); }
    float param (int i) const { return raw[(size_t) i]->load(); }
    int selectedCell = 0;       // UI state: the chord cell being edited
    bool stepRecord = false;    // UI state: REC armed

    juce::AudioProcessorValueTreeState apvts;
    dp::PatternState pattern;
    dp::Engine engine;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::array<std::atomic<float>*, dp::kNumParams> raw {};
    std::array<juce::RangedAudioParameter*, dp::kNumParams> params {};
    std::array<float, dp::kNumParams> values {};
    dp::History history;
    juce::Random random;
    juce::AudioBuffer<float> scratch;
    std::array<dp::MidiEv, 1024> midiEv {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DubplayProcessor)
};
